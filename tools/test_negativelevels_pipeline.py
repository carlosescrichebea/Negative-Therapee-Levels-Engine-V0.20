"""Integration checks using the built CLI; Python standard library only.

Usage: python3 tools/test_negativelevels_pipeline.py build/Release/MacOS/rawtherapee-cli
"""
import configparser
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))


def ramp(path, color=False):
    row = bytes(v for x in range(256) for v in ((x, 255 - x, x // 2) if color else (x, x, x)))
    data = b'\x89PNG\r\n\x1a\n'
    data += chunk(b'IHDR', struct.pack('>IIBBBBB', 256, 32, 8, 2, 0, 0, 0))
    data += chunk(b'IDAT', zlib.compress((b'\0' + row) * 32))
    path.write_bytes(data + chunk(b'IEND', b''))


def pixels(path):
    data = path.read_bytes()
    offset = 8
    compressed = b''
    while offset < len(data):
        length = struct.unpack_from('>I', data, offset)[0]
        kind = data[offset + 4:offset + 8]
        payload = data[offset + 8:offset + 8 + length]
        if kind == b'IHDR':
            width, height, depth, color, _, _, interlace = struct.unpack('>IIBBBBB', payload)
            assert depth in (8, 16) and (color, interlace) == (2, 0)
        if kind == b'IDAT':
            compressed += payload
        offset += length + 12
    raw = zlib.decompress(compressed)
    bpp = 3 * depth // 8
    stride = width * bpp
    previous = bytearray(stride)
    rows = []
    for y in range(height):
        pos = y * (stride + 1)
        mode = raw[pos]
        row = bytearray(raw[pos + 1:pos + 1 + stride])
        for i in range(stride):
            a = row[i - bpp] if i >= bpp else 0
            b = previous[i]
            c = previous[i - bpp] if i >= bpp else 0
            p = a + b - c
            distances = (abs(p - a), abs(p - b), abs(p - c))
            paeth = (a, b, c)[distances.index(min(distances))]
            prediction = (0, a, b, (a + b) // 2, paeth)[mode]
            row[i] = (row[i] + prediction) & 255
        rows.append(row)
        previous = row
    row = rows[height // 2]
    return list(struct.unpack('>' + 'H' * (width * 3), row)) if depth == 16 else row


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='rt-levels-pipeline-') as directory:
        root = Path(directory)
        source = root / 'ramp.png'
        ramp(source)
        env = dict(os.environ, RT_SETTINGS=str(root / 'settings'), RT_CACHE=str(root / 'cache'))
        base = '[Version]\nVersion=352\n[Negative Levels]\nEnabled=true\nBorder=5\n'

        def render(name, settings=None, profile=None, depth=8):
            output = root / (name + '.png')
            if profile is None:
                profile = root / (name + '.pp3')
                profile.write_text(settings)
            result = subprocess.run([binary, '-q', '-Y', '-n', '-b'+str(depth), '-O', str(output),
                                     '-p', str(profile), '-c', str(source)],
                                    env=env, capture_output=True, text=True)
            assert result.returncode == 0, result.stdout + result.stderr
            return pixels(output), Path(str(output) + '.pp3')

        normal, _ = render('normal', '[Version]\nVersion=352\n')
        inverse, _ = render('inverse', base)
        brighter, _ = render('exposure', base + '[Exposure]\nCompensation=1\n')
        darker, _ = render('curve', base + '[Exposure]\nCurve=1;0;0;1;0.5;\n')
        mid, saved = render('midtones', base + 'RBlack=0.1\nRWhite=0.9\nRGamma=2\nGGamma=1\nBGamma=1\n')
        border_only, _ = render('border', base.replace('Border=5', 'Border=25'))
        area_only, area_saved = render('area', base + 'Area0=0.2\nArea1=0.1\nArea2=0.7\nArea3=0.9\nHasAuto=true\nLastAutoBlack0=0.15\nLastAutoWhite0=0.85\nLastAutoGamma0=1.6\n')
        mono, mono_saved = render('mono', base + 'Monochrome=true\nRGamma=1.5\nGGamma=0.2\nBGamma=4\n[Black & White]\nEnabled=true\n')
        mono_reopened, _ = render('mono-reopened', profile=mono_saved)
        mono_reference, _ = render('mono-reference', base + 'Monochrome=true\nRGamma=1.5\n[Black & White]\nEnabled=true\n')
        assert mono == mono_reference, 'Hidden RGB controls affected monochrome levels'
        assert mono == mono_reopened, 'Monochrome PP3 round-trip changed output'
        assert all(max(mono[i:i+3]) - min(mono[i:i+3]) <= 1 for i in range(0, len(mono), 3)), 'Monochrome used independent RGB levels'
        assert area_only == inverse, 'Selection or saved Auto values changed rendered pixels'
        area_pp = configparser.ConfigParser(interpolation=None)
        area_pp.read(area_saved)
        assert area_pp.getfloat('Negative Levels', 'Area0') == 0.2
        assert area_pp.getfloat('Negative Levels', 'Area3') == 0.9
        assert area_pp.getboolean('Negative Levels', 'HasAuto')
        assert area_pp.getfloat('Negative Levels', 'LastAutoGamma0') == 1.6
        output_levels, output_saved = render('output-levels', base + 'OutputBlack0=0.2\nOutputWhite0=0.8\n')
        output_reopened, _ = render('output-reopened', profile=output_saved)
        assert output_levels == output_reopened
        assert output_levels[-3] > inverse[-3], 'Output black did not lift red shadows'
        assert output_levels[0] < inverse[0], 'Output white did not lower red highlights'
        flag_only, flag_saved = render('auto-brightness-flag', base + 'AutoBrightness=true\nAutoRGBBalance=true\nAutoMicrocontrast=true\nAutoImpulseDenoise=true\nAutoDenoise=true\nAutoSharpening=true\n')
        assert flag_only == inverse, 'Auto brightness flag rendered a separate correction'
        policy_only, _ = render('protection-policy-only', base + 'ProtectAutoLevels=true\n')
        assert policy_only == inverse, 'Auto protection added a separate render correction'
        margins = ''.join(f'OutputBlack{c}={9/255:.17g}\nOutputWhite{c}={252/255:.17g}\n' for c in range(3))
        protected, protected_saved = render('protected-output', base + 'ProtectAutoLevels=true\nHasAuto=true\n' + margins)
        assert min(protected) > 0 and max(protected) < 255, 'Protected neutral export reached clipping endpoints'
        assert all(protected[x*3] >= protected[(x+1)*3] for x in range(255)), 'Protected export lost tonal ordering'
        for x in range(256):
            assert max(protected[x*3:x*3+3])-min(protected[x*3:x*3+3]) <= 1, 'Common output margins tinted a neutral'
        protected_reopened, _ = render('protected-reopened', profile=protected_saved)
        assert protected == protected_reopened, 'Protected levels PP3 round-trip changed output'
        protected16, _ = render('protected-16bit', profile=protected_saved, depth=16)
        assert min(protected16) > 0 and max(protected16) < 65535, 'Protected 16-bit export reached endpoints'
        assert all(protected16[x*3] >= protected16[(x+1)*3] for x in range(255)), '16-bit tonal ordering changed'
        narrow = base + 'ProtectAutoLevels=true\nHasAuto=true\n' + margins + ''.join(f'{c}Black=0.2\n{c}White=0.8\n' for c in 'RGB')
        tails16, _ = render('protected-unmeasured-tails', narrow, depth=16)
        assert len(set(tails16[:40*3:3])) > 5 and len(set(tails16[-40*3::3])) > 5, 'Full-resolution tails were hard-clipped'
        protected_pp = configparser.ConfigParser(interpolation=None); protected_pp.read(protected_saved)
        assert protected_pp.getboolean('Negative Levels', 'ProtectAutoLevels')
        for working in ['sRGB', 'ProPhoto']:
            alternate, _ = render('protected-'+working, base + 'ProtectAutoLevels=true\nHasAuto=true\n' + margins + '[Color Management]\nWorkingProfile='+working+'\n')
            assert max(abs(a-b) for a,b in zip(protected, alternate)) <= 2, 'Protected output depended on working profile'
        non_raw, _ = render('raw-color-nonraw', base + '[RAW Color Neutralization]\nEnabled=true\nNeutralization=100\nCompression=100\n')
        assert non_raw == inverse, 'Positive color correction changed a neutral grayscale ramp'
        flag_pp = configparser.ConfigParser(interpolation=None)
        flag_pp.read(flag_saved)
        assert flag_pp.getboolean('Negative Levels', 'AutoBrightness')
        assert flag_pp.getboolean('Negative Levels', 'AutoRGBBalance')
        for key in ['AutoMicrocontrast', 'AutoImpulseDenoise', 'AutoDenoise', 'AutoSharpening']:
            assert flag_pp.getboolean('Negative Levels', key)
        frontier_zero, _ = render('frontier-zero', base + 'FrontierEnabled=true\nFrontierStrength=0\n')
        frontier_off, _ = render('frontier-off', base + 'FrontierEnabled=false\nFrontierStrength=100\n')
        frontier_quarter, _ = render('frontier-quarter', base + 'FrontierEnabled=true\nFrontierStrength=25\n')
        frontier_full, frontier_saved = render('frontier-full', base + 'FrontierEnabled=true\nFrontierStrength=100\n')
        frontier_reopened, _ = render('frontier-reopened', profile=frontier_saved)
        assert frontier_zero == inverse and frontier_off == inverse, 'Disabled/zero Frontier changed pixels'
        assert frontier_full == frontier_reopened, 'Frontier PP3 round-trip changed pixels'
        middle = slice(48 * 3, 208 * 3)
        deviation = lambda row: sum(abs(a-b) for a,b in zip(row[middle], inverse[middle]))
        assert 0 < deviation(frontier_quarter) < deviation(frontier_full), 'Frontier intensity did not blend'
        frontier_srgb, _ = render('frontier-srgb', base + 'FrontierEnabled=true\nFrontierStrength=100\n[Color Management]\nWorkingProfile=sRGB\n')
        frontier_prophoto, _ = render('frontier-prophoto', base + 'FrontierEnabled=true\nFrontierStrength=100\n[Color Management]\nWorkingProfile=ProPhoto\n')
        assert max(abs(a-b) for a,b in zip(frontier_srgb, frontier_prophoto)) <= 2, 'Frontier depended on working RGB primaries'
        frontier_mono, _ = render('frontier-mono', base + 'Monochrome=true\nRGamma=1.5\nFrontierEnabled=true\nFrontierStrength=100\n[Black & White]\nEnabled=true\n')
        assert frontier_mono == mono_reference, 'Frontier tinted monochrome output'
        frontier_pp = configparser.ConfigParser(interpolation=None)
        frontier_pp.read(frontier_saved)
        assert frontier_pp.getboolean('Negative Levels','FrontierEnabled')
        assert frontier_pp.getfloat('Negative Levels','FrontierStrength') == 100.
        reopened, _ = render('reopened', profile=saved)

        # Positive exposure and tone curves must operate AFTER inversion.
        sample = slice(32 * 3, 224 * 3)
        assert normal[30 * 3] < normal[220 * 3]
        assert inverse[30 * 3] > inverse[220 * 3]
        assert sum(brighter[sample]) > sum(inverse[sample])
        assert sum(darker[sample]) < sum(inverse[sample])
        assert mid[128 * 3] > inverse[128 * 3]
        assert inverse == border_only, 'Sampling margin changed rendered pixels'
        assert mid == reopened, 'PP3 round-trip changed output'
        pp = configparser.ConfigParser(interpolation=None)
        pp.read(saved)
        assert pp.getfloat('Negative Levels', 'RGamma') == 2.
        assert pp.getfloat('Negative Levels', 'RBlack') == 0.1
        assert pp.getfloat('Negative Levels', 'RWhite') == 0.9
        assert pp.getfloat('Negative Levels', 'Border') == 5.
        assert pp.get('RGB Curves', 'rCurve').startswith('0;'), 'Levels overwrote RGB curves'
        ramp(source, color=True)
        color_mono, _ = render('color-mono', base + 'Monochrome=true\nRGamma=1.5\nGGamma=0.2\nBGamma=4\n')
        assert all(max(color_mono[i:i+3]) - min(color_mono[i:i+3]) <= 1 for i in range(0, len(color_mono), 3)), 'Colored input was not converted to a single channel'
        print('PASS: inversion, subsequent exposure/curve, midtones, border/area invariance, monochrome, saved Auto, protected 8/16-bit output, PP3 round-trip')


if __name__ == '__main__':
    main()
