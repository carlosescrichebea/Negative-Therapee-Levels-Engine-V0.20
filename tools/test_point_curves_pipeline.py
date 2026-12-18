"""Check the new point curves in real CLI exports, for positives and RAWs."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from test_negativelevels_pipeline import ramp, pixels


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='rt-point-curves-pipeline-') as directory:
        root = Path(directory)
        source = root / 'ramp.png'
        ramp(source, color=True)
        environment = dict(os.environ, RT_SETTINGS=str(root / 'settings'), RT_CACHE=str(root / 'cache'))
        base = '[Version]\nVersion=352\n[Color Management]\nWorkingProfile=sRGB\nOutputProfile=RTv4_sRGB\n'
        identity = '1;0;0;1;1;'
        lift = '1;0;0;0.5;0.7;1;1;'

        def render(name, settings='', image=source, profile=None):
            output = root / (name + '.png')
            if profile is None:
                profile = root / (name + '.pp3')
                profile.write_text(base + settings)
            result = subprocess.run([binary, '-q', '-Y', '-n', '-b8', '-O', str(output),
                                     '-p', str(profile), '-c', str(image)], env=environment,
                                    capture_output=True, text=True, timeout=120)
            assert result.returncode == 0, result.stdout + result.stderr
            return pixels(output), Path(str(output) + '.pp3')

        def mean(row, channel=None):
            values = row if channel is None else row[channel::3]
            return sum(values) / len(values)

        normal, _ = render('normal')
        neutral, _ = render('identity', '[Point Curves]\nEnabled=true\n' + ''.join(f'Curve{c}={identity}\n' for c in range(4)))
        disabled, _ = render('disabled', f'[Point Curves]\nEnabled=false\nCurve0={lift}\n')
        assert normal == neutral == disabled, 'Identity/disabled changed existing rendering'
        brighter, saved = render('master', f'[Point Curves]\nEnabled=true\nCurve0={lift}\n')
        reopened, _ = render('reopened', profile=saved)
        assert brighter == reopened and mean(brighter) > mean(normal) + 8
        red, _ = render('red', f'[Point Curves]\nEnabled=true\nCurve1={lift}\n')
        assert mean(red, 0) > mean(normal, 0) + 8
        assert abs(mean(red, 1) - mean(normal, 1)) < 1 and abs(mean(red, 2) - mean(normal, 2)) < 1
        inverse = '[Negative Levels]\nEnabled=true\n'
        positive, _ = render('positive', inverse)
        positive_lift, _ = render('positive-lift', inverse + f'[Point Curves]\nEnabled=true\nCurve0={lift}\n')
        assert mean(positive_lift) > mean(positive) + 8, 'Curve acted before inversion'
        native, _ = render('native-negative', '[Film Negative]\nEnabled=true\n')
        native_lift, _ = render('native-negative-lift', f'[Film Negative]\nEnabled=true\n[Point Curves]\nEnabled=true\nCurve0={lift}\n')
        assert mean(native_lift) > mean(native), 'Native negative does not use point curves'
        malformed, _ = render('malformed', '[Point Curves]\nEnabled=true\nCurve0=1;0;0;0.5;0.8;0.5;0.2;1;1;\n')
        assert malformed == normal
        # The same stage is shared by ordinary demosaiced RAWs.
        raw = root / 'source.dng'
        subprocess.run([sys.executable, str(Path(__file__).with_name('make_hotfolder_test_raw.py')), str(raw)], check=True)
        raw_normal, _ = render('raw-normal', image=raw)
        raw_lift, _ = render('raw-lift', f'[Point Curves]\nEnabled=true\nCurve0={lift}\n', image=raw)
        assert mean(raw_lift) > mean(raw_normal) + 2
        print('PASS: identity, disabled, RGB/channel independence, PP3 round-trip, after both inversions, malformed curves, ordinary RAW')


if __name__ == '__main__':
    main()
