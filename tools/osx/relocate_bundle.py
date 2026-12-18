"""Make a macOS application self-contained before its final codesign step."""
import os
from pathlib import Path
import plistlib
import subprocess
import sys


def output(*args):
    return subprocess.check_output(args, text=True)


def relocate(bundle):
    contents = bundle.resolve() / 'Contents'
    frameworks = contents / 'Frameworks'
    count = 0
    for directory in [contents / 'MacOS', frameworks]:
        for binary in directory.rglob('*'):
            if not binary.is_file() or binary.is_symlink():
                continue
            with binary.open('rb') as stream:
                magic = stream.read(4)
            if magic not in (b'\xcf\xfa\xed\xfe', b'\xfe\xed\xfa\xcf', b'\xca\xfe\xba\xbe', b'\xbe\xba\xfe\xca'):
                continue
            changes = []
            changed_dependencies = set()
            for line in output('otool', '-L', str(binary)).splitlines()[1:]:
                if ' (compatibility version ' not in line:
                    continue
                dependency = line.strip().split(' (compatibility')[0]
                if dependency.startswith(('/System/', '/usr/lib/')):
                    continue
                name = os.path.basename(dependency)
                if name == 'libgomp.1.dylib' and not (frameworks / name).exists():
                    name = 'libomp.dylib'
                if not (frameworks / name).is_file():
                    raise RuntimeError(f'Unbundled dependency: {binary}: {dependency}')
                target = '@rpath/' + name
                if dependency != target and dependency not in changed_dependencies:
                    changed_dependencies.add(dependency)
                    changes += ['-change', dependency, target]
            if binary.suffix == '.dylib':
                changes += ['-id', '@rpath/' + binary.name]
            relative = os.path.relpath(frameworks, binary.parent)
            wanted_rpath = '@loader_path' + ('/' + relative if relative != '.' else '')
            lines = output('otool', '-l', str(binary)).splitlines()
            rpaths = set()
            for index, line in enumerate(lines):
                if line.strip() == 'cmd LC_RPATH':
                    path = next(x.strip()[5:].rsplit(' (offset', 1)[0] for x in lines[index+1:index+5] if x.strip().startswith('path '))
                    if path not in rpaths:
                        rpaths.add(path)
                        if path != wanted_rpath:
                            changes += ['-delete_rpath', path]
            if wanted_rpath not in rpaths:
                changes += ['-add_rpath', wanted_rpath]
            if changes:
                subprocess.run(['install_name_tool', *changes, str(binary)], check=True, stdout=subprocess.DEVNULL)
            count += 1
    for name in ['gdk-pixbuf.loaders', 'gtk.immodules']:
        cache = contents / 'Resources/etc/gtk-3.0' / name
        text = cache.read_text()
        for source in ['/Applications/RawTherapee.app/Contents', str(contents)]:
            text = text.replace(source, '@RT_BUNDLE_CONTENTS@')
        cache.write_text(text)
    info = contents / 'Info.plist'
    with info.open('rb') as stream:
        data = plistlib.load(stream)
    # Dynamic resource paths are set by main.cc before GTK initialisation.
    # Launch Services must not inject paths to another installed application.
    data['LSEnvironment'] = {'GDK_RENDERING': 'similar', 'GTK_OVERLAY_SCROLLING': '0'}
    with info.open('wb') as stream:
        plistlib.dump(data, stream)
    print(f'Relocated {count} Mach-O files and GTK resource databases')


if __name__ == '__main__':
    relocate(Path(sys.argv[1]))
