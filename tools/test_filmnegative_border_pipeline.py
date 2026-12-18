"""Check native film-negative sampling with a synthetic film holder.

Usage: python3 tools/test_filmnegative_border_pipeline.py build/Release/MacOS/rawtherapee-cli
"""
import configparser
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

from test_negativelevels_pipeline import chunk, pixels


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='rt-film-border-') as directory:
        root = Path(directory)
        source = root / 'framed.png'
        size = 100
        rows = b''.join(b'\0' + bytes(v for x in range(size) for v in
                        ((100, 120, 140) if 20 <= x < 80 and 20 <= y < 80 else (220, 230, 240)))
                        for y in range(size))
        source.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))
        env = dict(os.environ, RT_SETTINGS=str(root / 'settings'), RT_CACHE=str(root / 'cache'))
        base = '[Version]\nVersion=352\n[Film Negative]\nEnabled=true\nColorSpace=0\nRefInput=0;0;0;\n'

        def render(name, settings='', profile=None):
            output = root / (name + '.png')
            if profile is None:
                profile = root / (name + '.pp3')
                profile.write_text(base + settings)
            result = subprocess.run([binary, '-q', '-Y', '-n', '-b8', '-O', str(output),
                                     '-p', str(profile), '-c', str(source)], env=env, capture_output=True, text=True)
            assert result.returncode == 0, result.stdout + result.stderr
            assert struct.unpack_from('>II', output.read_bytes(), 16) == (size, size), 'Sampling cropped the image'
            saved = Path(str(output) + '.pp3')
            pp = configparser.ConfigParser(interpolation=None)
            pp.read(saved)
            return pixels(output), saved, pp

        default, _, default_pp = render('default')
        center, _, _ = render('center', 'Border=20\n')
        whole, _, _ = render('whole', 'Border=0\n')
        assert default == center, 'Missing Border changed the existing 20% default'
        assert center != whole, 'Film holder was not excluded from automatic reference'
        assert default_pp.getfloat('Film Negative', 'Border') == 20
        fractional, saved, pp = render('fractional', 'Border=20.1\n')
        assert pp.getfloat('Film Negative', 'Border') == 20.1
        reopened, _, _ = render('reopened', profile=saved)
        assert fractional == reopened, 'Border PP3 round-trip changed output'
        area_settings = 'Border=0\nArea0=0.2\nArea1=0.2\nArea2=0.8\nArea3=0.8\n'
        selected, area_saved, area_pp = render('selected', area_settings)
        assert selected == center, 'Manual area did not override border exclusion'
        holder, _, _ = render('holder', 'Border=49\nArea0=0\nArea1=0\nArea2=0.1\nArea3=1\n')
        assert holder == whole, 'Selected holder area did not control the reference'
        restored, _, _ = render('area-reopened', profile=area_saved)
        assert restored == selected, 'Manual area PP3 round-trip changed output'
        explicit_full, full_saved, full_pp = render('explicit-full', 'Border=20\nAreaFollowsBorder=true\n')
        assert explicit_full == whole, 'A full edited percentage area reapplied the margin'
        assert full_pp.getboolean('Film Negative', 'AreaFollowsBorder')
        full_reopened, _, _ = render('full-reopened', profile=full_saved)
        assert full_reopened == explicit_full, 'Edited percentage area did not survive PP3 round-trip'
        assert [area_pp.getfloat('Film Negative', 'Area' + str(i)) for i in range(4)] == [0.2, 0.2, 0.8, 0.8]
        invalid, _, _ = render('invalid-area', 'Border=20\nArea0=0.8\nArea2=0.2\n')
        assert invalid == center, 'Invalid area did not fall back to the border'
        tiny, _, _ = render('tiny-area', 'Area0=0.5\nArea1=0.5\nArea2=0.50001\nArea3=0.50001\n')
        assert tiny == center, 'Subpixel selection did not retain a sample'
        rotated, _, _ = render('rotated-area', area_settings + '[Coarse Transformation]\nRotate=90\n')
        assert rotated == selected, 'Rotation changed centered area sampling'

        fixed = 'RefInput=10000;12000;14000;\nRefOutput=2500;2500;2500;\n'
        fixed0, _, _ = render('fixed0', fixed + 'Border=0\n')
        fixed49, _, _ = render('fixed49', fixed + 'Border=49\nArea0=0.2\nArea1=0.2\nArea2=0.8\nArea3=0.8\n')
        assert fixed0 == fixed49, 'Sampling margin altered explicit reference processing'
        neutral, _, _ = render('neutral-levels', fixed + 'LevelBlack=0\nLevelWhite=1\nLevelGamma=1\n')
        assert neutral == fixed0, 'Neutral native levels changed existing output'
        lifted, lifted_saved, lifted_pp = render('lifted-levels', fixed + 'LevelBlack=0\nLevelWhite=0.7\nLevelGamma=1.4\n')
        assert sum(lifted) > sum(fixed0), 'Native positive levels did not lift the image'
        assert lifted_pp.getfloat('Film Negative', 'LevelWhite') == 0.7
        assert lifted_pp.getfloat('Film Negative', 'LevelGamma') == 1.4
        roundtrip, _, _ = render('lifted-reopened', profile=lifted_saved)
        assert roundtrip == lifted, 'Native levels PP3 round-trip changed output'
        contrast, _, _ = render('contrast-levels', fixed + 'LevelBlack=0\nLevelWhite=0.05\nLevelGamma=1\n')
        assert max(contrast) - min(contrast) > max(fixed0) - min(fixed0), 'Levels did not expand the tonal range'
        positive_exposure, _, _ = render('levels-exposure', fixed + 'LevelGamma=1.4\n[Exposure]\nCompensation=1\n')
        gamma_only, _, _ = render('levels-gamma', fixed + 'LevelGamma=1.4\n')
        assert sum(positive_exposure) > sum(gamma_only), 'Exposure did not operate after positive levels'
        disabled, _, _ = render('disabled-levels', fixed + 'Enabled=false\nLevelBlack=0.1\nLevelWhite=0.5\nLevelGamma=2\n')
        disabled_neutral, _, _ = render('disabled-neutral', fixed + 'Enabled=false\n')
        assert disabled == disabled_neutral, 'Native positive levels affected a disabled tool'

        for name, value in [('maximum', '49'), ('oversized', '100'), ('negative', '-5'), ('nonfinite', 'nan')]:
            result, _, _ = render(name, 'Border=' + value + '\n')
            assert len(result) == size * 3, 'Border cropped the image'
        print('PASS: native border sampling, 20% compatibility, fractional PP3 round-trip, fixed references, manual area, area precedence, tiny/invalid selections, rotation, positive levels, brightness/contrast, exposure ordering, disabled/neutral compatibility, limits, no crop')


if __name__ == '__main__':
    main()
