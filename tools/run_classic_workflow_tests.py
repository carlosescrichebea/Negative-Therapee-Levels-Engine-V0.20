"""Build and run classic Auto Levels and before/after regression tests.

Requires a configured, built Ninja GUI target. GTK tests open temporary windows.
Example: python3 tools/run_classic_workflow_tests.py --work /tmp/rt-workflow-check
Use --compile-only to build without opening windows, or --skip-gui for CLI only.
Optional --raw paths are read only and produce diagnostic previews/profiles.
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
    parser.add_argument('--work', type=Path)
    parser.add_argument('--compile-only', action='store_true')
    parser.add_argument('--skip-gui', action='store_true')
    parser.add_argument('--raw', type=Path, nargs='*', default=[])
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    build = args.build.resolve()
    work = (args.work or Path(tempfile.mkdtemp(prefix='rt-classic-workflow-'))).resolve()
    work.mkdir(parents=True, exist_ok=True)
    resources = (args.resources or build / 'Release/Resources/share').resolve()
    unit = next(u for u in json.loads((build / 'compile_commands.json').read_text())
                if u['file'].endswith('/tools/hsvequalizer.cc'))
    command = subprocess.check_output(['ninja', '-C', str(build), '-t', 'commands', 'rawtherapee'], text=True)
    link = shlex.split(command.splitlines()[-1].removeprefix(': && ').removesuffix(' && :'))
    link = [arg for arg in link if not arg.endswith('/main.cc.o')]
    names = [] if args.skip_gui else ['autolevel_protection_ui', 'negative_autobrightness_ui', 'print_auto_ui', 'image_comparison_ui', 'histogram_delivery_ui', 'jpeg_export_ui', 'virtual_copies_ui']
    if args.raw:
        names.append('autolevel_protection_raw')
    for name in names:
        compile_args = shlex.split(unit['command'])
        compile_args[compile_args.index('-c') + 1] = str(root / 'tools' / ('test_' + name + '.cc'))
        compile_args[compile_args.index('-o') + 1] = str(work / (name + '.o'))
        compile_args.append('-g')
        # Preserve NDEBUG: it affects MyMutex's ABI in the linked GUI objects.
        subprocess.run(compile_args, cwd=unit['directory'], check=True)
        link_args = link.copy()
        link_args[link_args.index('-o') + 1] = str(work / name)
        link_args.insert(link_args.index('-o'), str(work / (name + '.o')))
        subprocess.run(link_args, cwd=build, check=True)
    subprocess.run(['c++', '-std=c++11', '-I' + str(root), str(root / 'tools/test_negativelevels.cc'),
                    '-o', str(work / 'levels-unit')], check=True)
    if args.compile_only:
        return
    subprocess.run([str(work / 'levels-unit')], check=True)
    subprocess.run([sys.executable, str(root / 'tools/test_negativelevels_pipeline.py'),
                    str(build / 'rtgui/rawtherapee-cli')], check=True)
    cases = []
    if not args.skip_gui:
        fixture = work / 'source.dng'
        subprocess.run([sys.executable, str(root / 'tools/make_hotfolder_test_raw.py'), str(fixture)], check=True)
        cases = [('autolevel_protection_ui', [str(work / 'protected.pp3')]),
                 ('negative_autobrightness_ui', [str(work / 'brightness.pp3')]),
                 ('print_auto_ui', [str(work / 'print-auto.pp3')]),
                 ('histogram_delivery_ui', []),
                 ('jpeg_export_ui', [str(work / 'jpeg-export'), str(fixture)])]
        for mode in ['tabs', 'single']:
            cases.append(('image_comparison_ui', [str(fixture), str(work / ('comparison-' + mode)), mode]))
            cases.append(('virtual_copies_ui', [str(fixture), str(work / ('copies-' + mode)), mode]))
    for index, (name, extra) in enumerate(cases):
        env = dict(os.environ, RT_SETTINGS=str(work / ('settings-' + str(index))),
                   RT_CACHE=str(work / ('cache-' + str(index))))
        with (work / (name + '-' + str(index) + '.log')).open('w') as log:
            subprocess.run([str(work / name), str(resources), *extra], env=env,
                           stdout=log, stderr=subprocess.STDOUT, timeout=240, check=True)
    for index, raw in enumerate(args.raw):
        env = dict(os.environ, RT_SETTINGS=str(work / 'settings-raw'), RT_CACHE=str(work / 'cache-raw'))
        subprocess.run([str(work / 'autolevel_protection_raw'), str(resources), str(raw.resolve()),
                        str(work / ('raw-' + str(index)))], env=env, timeout=240, check=True)
    print('PASS: classic workflow checks; logs and fixtures:', work)


if __name__ == '__main__':
    main()
