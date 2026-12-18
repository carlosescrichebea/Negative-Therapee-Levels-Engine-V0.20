"""Check thumbnail fidelity/cache behavior using the current Ninja build.

Requires a graphical session for GTK. --large measures a synthetic 24 MP RAW.
All captures, settings, caches and logs are temporary; no real photos are used.
"""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--resources', type=Path)
    parser.add_argument('--large', action='store_true')
    parser.add_argument('--gallery', action='store_true', help='Measure a real browser with 24 cached 24 MP negatives')
    parser.add_argument('--untouched', action='store_true', help='Check camera JPEG thumbnails without any processing profiles')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    build = args.build.resolve()
    resources = (args.resources or build / 'Release/Resources/share').resolve()
    work = Path(tempfile.mkdtemp(prefix='rt-thumbnail-fidelity-'))
    print(f'Test files and logs: {work}', flush=True)
    source = work / 'source.dng'
    # run_path avoids writing bytecode into the user's Python cache directory.
    import runpy
    fixtures = runpy.run_path(str(root / 'tools/make_hotfolder_test_raw.py'))
    generate = fixtures['make_raw']
    generate(source, 6000 if args.large or args.gallery else 640, 4000 if args.large or args.gallery else 480)
    unit = next(u for u in json.loads((build / 'compile_commands.json').read_text())
                if u['file'].endswith('/rtgui/tools/negativelevels.cc'))
    obj, binary = work / 'check.o', work / 'check'
    compile_args = shlex.split(unit['command'])
    compile_args[compile_args.index('-c')+1] = str(root / 'tools/test_thumbnail_fidelity.cc')
    compile_args[compile_args.index('-o')+1] = str(obj)
    command = subprocess.check_output(['ninja', '-C', str(build), '-t', 'commands', 'rawtherapee'], text=True).splitlines()[-1]
    segments = [[]]
    for token in shlex.split(command):
        if token in ('&&', ';'):
            segments.append([])
        else:
            segments[-1].append(token)
    link_args = next(s for s in segments if '-o' in s and any(t.endswith('/main.cc.o') for t in s))
    link_args = [t for t in link_args if not t.endswith('/main.cc.o')]
    link_args[link_args.index('-o')+1] = str(binary)
    link_args.insert(link_args.index('-o'), str(obj))
    with (work / 'build.log').open('w') as log:
        subprocess.run(compile_args, cwd=unit['directory'], stdout=log, stderr=subprocess.STDOUT, check=True)
        subprocess.run(link_args, cwd=build, stdout=log, stderr=subprocess.STDOUT, check=True)
    environment = dict(os.environ, RT_SETTINGS=str(work / 'settings'), RT_CACHE=str(work / 'cache'))
    if args.large:
        environment['RT_THUMBNAIL_BENCHMARK'] = '1'
    with (work / 'result.log').open('w') as log:
        if args.gallery or args.untouched:
            if args.untouched:
                preview = work / 'camera.jpg'
                subprocess.run([str(binary), str(resources), str(source), str(preview), 'make_preview'],
                               env=environment, stdout=log, stderr=subprocess.STDOUT, check=True)
                fixtures['add_jpeg_preview'](source, preview)
            captures = work / 'captures'
            captures.mkdir()
            for i in range(24):
                os.link(source, captures / f'capture-{100+i}.dng')
            command = [str(binary), str(resources), str(source), str(captures)]
            if args.untouched:
                for i in range(3):
                    subprocess.run(command + ['gallery_untouched'], env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
                assert not list((work / 'cache').glob('images/capture-*.preview*')), 'Untouched RAWs were unnecessarily developed'
                assert not list(captures.glob('*.pp3')), 'Untouched RAWs acquired processing profiles'
                subprocess.run(command + ['camera_conversion'], env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
                print((work / 'result.log').read_text(), end='')
                return
            subprocess.run(command + ['gallery_prepare'], env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=180)
            for i in range(3):
                subprocess.run(command + ['gallery'], env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
            for i in range(3):
                subprocess.run(command + ['gallery_navigation'], env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
            print((work / 'result.log').read_text(), end='')
            return
        subprocess.run([str(binary), str(resources), str(source), str(work / 'captures')],
                       env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=180)
        if not args.large:
            subprocess.run([str(binary), str(resources), str(source), str(work / 'captures'), 'restore'],
                           env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=180)
    print((work / 'result.log').read_text(), end='')


if __name__ == '__main__':
    main()
