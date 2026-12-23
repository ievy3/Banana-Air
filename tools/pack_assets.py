#!/usr/bin/env python3
"""PNG를 앱이 바로 읽는 .img(머리글 12바이트 + RGBA)로 바꾼다. 표준 라이브러리만 쓴다.

사용: pack_assets.py <출력 폴더> <이름=파일.png> ...
"""
import struct
import sys
import zlib


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit(f"{path}: PNG가 아닙니다")
    pos, idat, plte, trns = 8, b"", b"", b""
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            w, h, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            plte = body
        elif kind == b"tRNS":
            trns = body
        elif kind == b"IDAT":
            idat += body
    if interlace or (depth != 8 and color != 3):
        raise SystemExit(f"{path}: 지원하지 않는 PNG입니다")
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color]
    raw, stride, bpp = zlib.decompress(idat), (w * ch * depth + 7) // 8, max(1, ch * depth // 8)
    out, prev = bytearray(), bytearray(stride)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b, c = prev[i], prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
        for x in range(w):
            if color == 3:
                v = line[x * depth // 8] >> (8 - depth - x * depth % 8) & ((1 << depth) - 1)
                out += plte[v * 3:v * 3 + 3] + bytes([trns[v] if v < len(trns) else 255])
            elif color == 6:
                out += line[x * 4:x * 4 + 4]
            elif color == 2:
                out += line[x * 3:x * 3 + 3] + b"\xff"
            else:
                out += bytes([line[x * ch]]) * 3 + (bytes([line[x * ch + 1]]) if ch == 2 else b"\xff")
    return w, h, bytes(out)


for item in sys.argv[2:]:
    name, path = item.split("=", 1)
    w, h, rgba = read_png(path)
    with open(f"{sys.argv[1]}/{name}.img", "wb") as f:
        f.write(b"BAIM" + struct.pack("<II", w, h) + rgba)
