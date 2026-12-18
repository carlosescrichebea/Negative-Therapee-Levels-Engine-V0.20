"""Build and run Hotfolder and negative UI integration tests using an existing Ninja build.

Requires GTK and a graphical session (on Linux, Xvfb is also suitable).
Temporary captures, settings, caches and logs are kept in the printed directory.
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
    parser.add_argument('--tests', nargs='+', choices=['core', 'failures', 'resources', 'ui', 'tabs', 'horizontal',
                                                    'comparison', 'comparison-single', 'filmnegative', 'negative-area', 'levels', 'point-curves', 'spot-brush', 'history', 'raw-wb', 'raw-wb-rebase',
                                                    'auto-brightness', 'auto-settings', 'auto-detail', 'raw-color', 'positive-color', 'print-tone', 'print-color', 'pointer-lifecycle', 'print-auto', 'virtual-copies', 'virtual-copies-single'],
                        default=['core', 'failures', 'resources', 'ui', 'tabs', 'horizontal'])
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    build = args.build.resolve()
    resources = (args.resources or build / 'Release/Resources/share').resolve()
    if not resources.is_dir():
        parser.error('Provide the installed resources directory with --resources')
    work = Path(tempfile.mkdtemp(prefix='rt-hotfolder-checks-'))
    print(f'Test files and logs: {work}', flush=True)
    fixture = work / 'source.dng'
    subprocess.run([sys.executable, str(root / 'tools/make_hotfolder_test_raw.py'), str(fixture)], check=True)
    unit = next(u for u in json.loads((build / 'compile_commands.json').read_text())
                if u['file'].endswith('/rtgui/tools/negativelevels.cc'))
    commands = subprocess.check_output(['ninja', '-C', str(build), '-t', 'commands', 'rawtherapee'], text=True)
    # CMake may surround the actual linker invocation with ': && ... && :'.
    segments = [[]]
    for token in shlex.split(commands.splitlines()[-1]):
        if token in ('&&', ';'):
            segments.append([])
        else:
            segments[-1].append(token)
    link = next(s for s in segments if '-o' in s and any(t.endswith('/main.cc.o') for t in s))
    link = [t for t in link if not t.endswith('/main.cc.o')]
    sources = {'core': 'test_hotfolder', 'failures': 'test_hotfolder_failures',
               'resources': 'test_hotfolder_resources', 'ui': 'test_hotfolder_ui', 'tabs': 'test_hotfolder_ui',
               'horizontal': 'test_hotfolder_ui', 'filmnegative': 'test_filmnegative_border_ui',
               'negative-area': 'test_negative_area_ui', 'levels': 'test_levels_editor_ui',
               'point-curves': 'test_point_curves_ui', 'spot-brush': 'test_spot_brush_ui', 'history': 'test_history_gestures_ui', 'raw-wb': 'test_negative_raw_wb_ui',
               'raw-wb-rebase': 'test_negative_raw_wb_rebase_ui',
               'auto-brightness': 'test_negative_autobrightness_ui', 'auto-settings': 'test_negative_auto_settings_ui',
               'auto-detail': 'test_negative_auto_detail_ui', 'raw-color': 'test_raw_color_ui', 'positive-color': 'test_raw_color_ui', 'print-tone': 'test_print_tone_ui', 'print-color': 'test_print_color_ui', 'pointer-lifecycle': 'test_pointer_lifecycle_ui', 'print-auto': 'test_print_auto_ui'}
    sources.update({'virtual-copies': 'test_virtual_copies_ui', 'virtual-copies-single': 'test_virtual_copies_ui'})
    sources.update({'comparison': 'test_image_comparison_ui', 'comparison-single': 'test_image_comparison_ui'})
    built = {}
    for test in args.tests:
        name = sources[test]
        if name not in built:
            obj, binary = work / (name + '.o'), work / name
            compile_args = shlex.split(unit['command'])
            compile_args[compile_args.index('-c') + 1] = str(root / 'tools' / (name + '.cc'))
            compile_args[compile_args.index('-o') + 1] = str(obj)
            link_args = list(link)
            link_args[link_args.index('-o') + 1] = str(binary)
            link_args.insert(link_args.index('-o'), str(obj))
            with (work / (name + '-build.log')).open('w') as log:
                subprocess.run(compile_args, cwd=unit['directory'], stdout=log, stderr=subprocess.STDOUT, check=True)
                subprocess.run(link_args, cwd=build, stdout=log, stderr=subprocess.STDOUT, check=True)
            built[name] = binary
        environment = dict(os.environ, RT_SETTINGS=str(work / (test + '-settings')),
                           RT_CACHE=str(work / (test + '-cache')))
        command = [str(built[name]), str(resources), str(fixture), str(work / test)]
        if test == 'filmnegative':
            command = command[:2]
        elif test in ('negative-area', 'levels', 'point-curves', 'spot-brush', 'history', 'raw-wb', 'raw-wb-rebase', 'auto-brightness', 'auto-settings', 'auto-detail', 'print-tone', 'print-color', 'pointer-lifecycle', 'print-auto'):
            command = command[:2] + [str(work / (test + '.pp3'))]
        if test in ('ui', 'tabs', 'horizontal'):
            command.append('single' if test == 'ui' else test)
        if test in ('virtual-copies', 'virtual-copies-single'):
            command.append('tabs' if test == 'virtual-copies' else 'single')
        if test in ('comparison', 'comparison-single'):
            command.append('tabs' if test == 'comparison' else 'single')
        with (work / (test + '.log')).open('w') as log:
            subprocess.run(command, env=environment, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=240)
        print(f'PASS: {test}', flush=True)


if __name__ == '__main__':
    main()
