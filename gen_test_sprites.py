#!/usr/bin/env python3
"""生成测试用 32x32 PNG 精灵图片"""

import struct
import zlib
import os

def write_png(filename, r, g, b):
    w, h = 32, 32

    def chunk(ctype, data):
        c = ctype + data
        return (struct.pack('>I', len(data)) + c +
                struct.pack('>I', zlib.crc32(c) & 0xffffffff))

    raw = b''
    for y in range(h):
        raw += b'\x00'  # filter none
        for x in range(w):
            if x == 0 or x == w-1 or y == 0 or y == h-1:
                raw += struct.pack('BBBB', 255, 255, 255, 255)
            else:
                rr = min(255, r + (x * 8) % 64)
                gg = min(255, g + (y * 8) % 64)
                bb = min(255, b + ((x+y) * 4) % 64)
                raw += struct.pack('BBBB', rr, gg, bb, 255)

    ihdr = struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)
    sig = b'\x89PNG\r\n\x1a\n'

    with open(filename, 'wb') as f:
        f.write(sig)
        f.write(chunk(b'IHDR', ihdr))
        f.write(chunk(b'IDAT', zlib.compress(raw)))
        f.write(chunk(b'IEND', b''))


if __name__ == '__main__':
    os.makedirs('test_sprites', exist_ok=True)

    colors = [
        (200, 50, 50), (50, 200, 50), (50, 50, 200), (200, 200, 50),
        (200, 50, 200), (50, 200, 200), (150, 100, 50), (100, 150, 50),
        (50, 100, 150), (150, 50, 100), (100, 50, 150), (50, 150, 100),
    ]

    for i, (r, g, b) in enumerate(colors):
        fname = f'test_sprites/sprite_{i:02d}.png'
        write_png(fname, r, g, b)
        print(f'  生成 {fname}')
