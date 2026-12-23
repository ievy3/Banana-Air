#!/usr/bin/env python3
"""테마의 라디오 그림을 시안의 SVG에서 만든다: python3 tools/radio_art.py

design/<시안>/radio.svg(160x80, 칸마다 정수 좌표의 네모) -> assets/radio/<테마>.png
"""
import os
import re
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 160, 80


def draw(svg):
    px = [[None] * W for _ in range(H)]
    for color, d in re.findall(r'<path fill="#([0-9a-fA-F]{6})" d="([^"]*)"', svg):
        rgb = bytes.fromhex(color)
        rest = re.sub(r"M(\d+) (\d+)h(\d+)v(\d+)H\1z", lambda m: fill(px, rgb, *map(int, m.groups())), d)
        if rest.strip():
            raise SystemExit(f"읽을 수 없는 도형: {rest[:60]}")
    if any(p is None for r in px for p in r):
        raise SystemExit("빈칸이 있음")
    return px


def fill(px, rgb, x, y, w, h):
    for r in px[y:y + h]:
        r[x:x + w] = [rgb] * w
    return ""


def chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))


for theme, folder in {"night": "a-night", "dial": "b-dial", "wave": "c-wave"}.items():
    svg = open(os.path.join(ROOT, "design", folder, "radio.svg"), encoding="utf-8").read()
    raw = b"".join(b"\0" + b"".join(r) for r in draw(svg))
    with open(os.path.join(ROOT, "assets", "radio", theme + ".png"), "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    print(theme)
