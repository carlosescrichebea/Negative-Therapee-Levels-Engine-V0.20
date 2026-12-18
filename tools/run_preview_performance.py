"""Build and run preview regressions/benchmarks against the current engine.

Usage: python3 tools/run_preview_performance.py [--build build] [--serial]
Run benchmarks without other CPU-heavy work for comparable measurements.
"""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--resources', type=Path)
    parser.add_argument('--serial', action='store_true', help='Check the histogram implementation without OpenMP')
    parser.add_argument('--editor', action='store_true', help='Measure full preview updates with point curves off/on')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    build = args.build.resolve()
    resources = (args.resources or build / 'Release/Resources/share').resolve()
    output = build / 'performance-tests'
    output.mkdir(exist_ok=True)
    unit = next(unit for unit in json.loads((build / 'compile_commands.json').read_text())
                if unit['file'].endswith('/tools/hsvequalizer.cc'))
    compile_args = shlex.split(unit['command'])
    compile_args[compile_args.index('-c') + 1] = str(root / 'tools' / ('test_editor_updates.cc' if args.editor else 'test_preview_performance.cc'))
    compile_args[compile_args.index('-o') + 1] = str(output / 'preview.o')
    if args.serial:
        compile_args.append('-U_OPENMP')
    subprocess.run(compile_args, cwd=unit['directory'], check=True)
    commands = subprocess.check_output(['ninja', '-C', str(build), '-t', 'commands', 'rawtherapee'], text=True)
    link_args = shlex.split(commands.splitlines()[-1].removeprefix(': && ').removesuffix(' && :'))
    link_args = [arg for arg in link_args if not arg.endswith('/main.cc.o')]
    link_args[link_args.index('-o') + 1] = str(output / 'preview')
    link_args.insert(link_args.index('-o'), str(output / 'preview.o'))
    subprocess.run(link_args, cwd=build, check=True)
    environment = dict(os.environ, RT_SETTINGS=str(output / 'settings'), RT_CACHE=str(output / 'cache'))
    command = [str(output / 'preview'), str(resources)]
    if args.editor:
        command.append(str(output / 'editor-fixture'))
    subprocess.run(command, env=environment, check=True)


if __name__ == '__main__':
    main()
