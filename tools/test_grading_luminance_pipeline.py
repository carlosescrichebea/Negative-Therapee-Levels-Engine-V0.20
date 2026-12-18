"""CLI regression: python3 tools/test_grading_luminance_pipeline.py <rawtherapee-cli>."""
import configparser
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from test_negativelevels_pipeline import pixels, ramp


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='rt-grading-luminance-') as directory:
        root = Path(directory)
        source = root / 'ramp.png'
        ramp(source)
        env = dict(os.environ, RT_SETTINGS=str(root / 'settings'), RT_CACHE=str(root / 'cache'))
        base = '[Version]\nVersion=352\n[ColorToning]\nEnabled=true\nMethod=Splitco\nStrength=100\nLumamode=false\n'

        def render(name, extra='', profile=None):
            output = root / (name + '.png')
            if profile is None:
                profile = root / (name + '.pp3')
                profile.write_text(base + extra)
            result = subprocess.run([binary, '-q', '-Y', '-n', '-b8', '-O', str(output),
                                     '-p', str(profile), '-c', str(source)],
                                    env=env, capture_output=True, text=True)
            assert result.returncode == 0, result.stdout + result.stderr
            row = pixels(output)
            # ICC conversion and 8-bit rounding may differ by one code value.
            assert all(max(row[i:i + 3]) - min(row[i:i + 3]) <= 1 for i in range(0, len(row), 3))
            return row[::3], Path(str(output) + '.pp3')

        neutral, _ = render('neutral')
        zero, _ = render('zero', 'GradingLuminance0=0\nGradingLuminance1=0\nGradingLuminance2=0\n')
        assert zero == neutral
        light_shadows, saved = render('light-shadows', 'GradingLuminance0=50\n')
        dark_shadows, _ = render('dark-shadows', 'GradingLuminance0=-50\n')
        assert dark_shadows[64] < neutral[64] < light_shadows[64]
        assert light_shadows[240] == dark_shadows[240] == neutral[240]
        midtones, _ = render('midtones', 'GradingLuminance1=20\n')
        assert midtones[188] > neutral[188]
        assert midtones[16] == neutral[16] and midtones[255] == neutral[255]
        highlights, _ = render('highlights', 'GradingLuminance2=-50\n')
        assert highlights[248] < neutral[248] and highlights[32] == neutral[32]
        preserve, _ = render('preserve', 'GradingLuminance0=50\nLumamode=true\n')
        assert preserve == light_shadows
        muted, _ = render('muted', 'Strength=0\nGradingLuminance0=50\n')
        assert muted == neutral
        restored, _ = render('restored', profile=saved)
        assert restored == light_shadows
        parsed = configparser.ConfigParser()
        parsed.read(saved)
        assert parsed.getfloat('ColorToning', 'GradingLuminance0') == 50.
        assert parsed.getfloat('ColorToning', 'GradingLuminance1') == 0.
        bw_neutral, _ = render('bw-neutral', '[Black & White]\nEnabled=true\n')
        bw_bright, _ = render('bw-bright', 'GradingLuminance0=50\n[Black & White]\nEnabled=true\n')
        assert bw_bright[64] > bw_neutral[64] and bw_bright[240] == bw_neutral[240]
    print('CLI luminance: range isolation, neutral output, preservation mode, strength, PP3 and B&W passed')


if __name__ == '__main__':
    main()
