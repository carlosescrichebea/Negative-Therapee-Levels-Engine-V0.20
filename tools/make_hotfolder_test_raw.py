"""Write a small, uncompressed Bayer DNG for Hotfolder integration checks."""
import struct
import sys
from pathlib import Path


def make_raw(path, width=640, height=480):
    tags = []
    def tag(number, kind, values):
        if kind == 2:
            data = values.encode() + b'\0'; count = len(data)
        elif kind == 1:
            data = bytes(values); count = len(values)
        elif kind in (3, 4):
            data = struct.pack('<' + ('H' if kind == 3 else 'I') * len(values), *values); count = len(values)
        else:
            data = b''.join(struct.pack('<ii' if kind == 10 else '<II', *v) for v in values); count = len(values)
        tags.append((number, kind, count, data))
    for number, kind, values in [(256,4,[width]),(257,4,[height]),(258,3,[16]),(259,3,[1]),
            (262,3,[32803]),(271,2,'RawTherapee'),(272,2,'Hotfolder Test DNG'),(273,4,[0]),
            (274,3,[1]),(277,3,[1]),(278,4,[height]),(279,4,[width*height*2]),(284,3,[1]),
            (33421,3,[2,2]),(33422,1,[0,1,1,2]),(50706,1,[1,4,0,0]),(50707,1,[1,1,0,0]),
            (50708,2,'RawTherapee Hotfolder Test'),(50710,1,[0,1,2]),(50711,3,[1]),
            (50714,5,[(256,1)]),(50717,4,[65535]),(50719,4,[0,0]),(50720,4,[width,height]),
            (50721,10,[(1,1),(0,1),(0,1),(0,1),(1,1),(0,1),(0,1),(0,1),(1,1)]),
            (50728,5,[(1,1),(1,1),(1,1)]),(50778,3,[21]),(50829,4,[0,0,height,width])]:
        tag(number, kind, values)
    tags.sort()
    offset = 8 + 2 + len(tags) * 12 + 4
    extra = bytearray(); entries = []
    for number, kind, count, data in tags:
        if len(data) <= 4:
            value = data.ljust(4,b'\0')
        else:
            value = struct.pack('<I', offset + len(extra)); extra.extend(data)
            if len(extra)%2: extra.append(0)
        entries.append([number,kind,count,value])
    pixel_offset = offset + len(extra)
    for entry in entries:
        if entry[0] == 273: entry[3] = struct.pack('<I',pixel_offset)
    header = b'II' + struct.pack('<HIH',42,8,len(entries))
    header += b''.join(struct.pack('<HHI',n,k,c)+v for n,k,c,v in entries) + b'\0'*4 + extra
    pixels = bytearray()
    gains = (0.9,0.8,0.8,0.65)
    for y in range(height):
        for x in range(width):
            value = 1000 + int((4000 + 52000*x/(width-1)) * gains[(y%2)*2+x%2] * (0.85+0.15*y/(height-1)))
            pixels += struct.pack('<H',value)
    Path(path).write_bytes(header+pixels)


def add_jpeg_preview(path, jpeg_path, width=192, height=128):
    """Append a reduced-image IFD so the camera-JPEG path can be tested too."""
    data = bytearray(Path(path).read_bytes())
    jpeg = Path(jpeg_path).read_bytes()
    count = struct.unpack_from('<H', data, 8)[0]
    struct.pack_into('<I', data, 10 + count * 12, len(data))
    tags = [(254,4,1,1),(256,4,1,width),(257,4,1,height),(258,3,1,8),
            (259,3,1,6),(262,3,1,6),(273,4,1,0),(277,3,1,3),
            (278,4,1,height),(279,4,1,len(jpeg)),(513,4,1,0),(514,4,1,len(jpeg))]
    jpeg_offset = len(data) + 2 + 12 * len(tags) + 4
    data += struct.pack('<H', len(tags))
    for tag, kind, n, value in tags:
        if tag in (273, 513): value = jpeg_offset
        data += struct.pack('<HHII', tag, kind, n, value)
    data += b'\0' * 4 + jpeg
    Path(path).write_bytes(data)

if __name__ == '__main__':
    make_raw(sys.argv[1])
