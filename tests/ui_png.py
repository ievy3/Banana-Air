#!/usr/bin/env python3
"""ui-shots.sh가 찍은 BMP를 PNG로 바꾼다. 표준 라이브러리만 쓴다.

사용: ui_png.py <BMP 폴더> <출력 폴더>

  <출력>/<언어>/<해상도>/06-tv.png   위 화면과 아래 화면을 붙인 원래 크기의 그림
  <출력>/<언어>/sheet-1.png ...      640x480 화면을 반으로 줄여 10장씩 모은 그림(왼쪽 위 숫자가 파일 번호)
"""
import concurrent.futures
import os
import re
import struct
import sys
import zlib

GAP, BACK, COLS, ROWS = 8, b"\x5a\x5a\x5a", 5, 2
FONT = ["75557", "26227", "71747", "71717", "55711", "74717", "74757", "71122", "75757", "75717"]


def read_bmp(path):
    d = open(path, "rb").read()
    off, w, h, bpp = struct.unpack_from("<I", d, 10)[0], *struct.unpack_from("<ii", d, 18), struct.unpack_from("<H", d, 28)[0]
    if d[:2] != b"BM" or bpp not in (24, 32):
        raise SystemExit(f"{path}: 읽을 수 없는 BMP")
    n, stride = bpp // 8, (w * bpp // 8 + 3) // 4 * 4
    rows = []
    for y in range(abs(h)):
        r = d[off + y * stride:off + y * stride + w * n]
        out = bytearray(w * 3)
        out[0::3], out[1::3], out[2::3] = r[2::n], r[1::n], r[0::n]
        rows.append(bytes(out))
    return rows[::-1] if h > 0 else rows


def write_png(path, rows):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    head = struct.pack(">IIBBBBB", len(rows[0]) // 3, len(rows), 8, 2, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(b"".join(b"\0" + r for r in rows), 6)) + chunk(b"IEND", b""))


def half(rows):
    """픽셀 그림 한 칸이 2픽셀이라 하나씩 건너뛰면 모양이 그대로 남는다"""
    out = []
    for r in rows[::2]:
        n = len(r) // 6
        b = bytearray(n * 3)
        b[0::3], b[1::3], b[2::3] = r[0::6], r[1::6], r[2::6]
        out.append(bytes(b))
    return out


def label(text, width):
    """그림 위에 붙이는 번호 띠"""
    rows = [bytearray(BACK * width) for _ in range(20)]
    for i, ch in enumerate(text):
        for y, bits in enumerate(FONT[int(ch)]):
            for x in range(3):
                if int(bits) >> (2 - x) & 1:
                    for k in range(3):
                        p = (2 + i * 12 + x * 3) * 3
                        rows[2 + y * 3 + k][p:p + 9] = b"\xff" * 9
    return [bytes(r) for r in rows]


def main(src, dst):
    made, jobs = 0, []
    # Windows 드라이브에는 파일 하나를 쓰는 데 몇 초가 걸리기도 해서 여러 장을 함께 쓴다
    pool = concurrent.futures.ThreadPoolExecutor(12)
    for lang in sorted(os.listdir(src)):
        for size in sorted(os.listdir(os.path.join(src, lang))):
            folder, cells = os.path.join(src, lang, size), []
            for f in sorted(os.listdir(folder)):
                m = re.fullmatch(r"(\d+)-(.+)-top\.bmp", f)
                if not m:
                    continue
                top, bottom = read_bmp(os.path.join(folder, f)), read_bmp(os.path.join(folder, f[:-7] + "bottom.bmp"))
                line = [BACK * (len(top[0]) // 3)] * GAP
                jobs.append(pool.submit(write_png, os.path.join(dst, lang, size, f[:-8] + ".png"), top + line + bottom))
                made += 1
                if size == "640x480":
                    t = half(top)
                    cells.append(label(m[1], len(t[0]) // 3) + t + [BACK * (len(t[0]) // 3)] * 4 + half(bottom))
            for s in range(0, len(cells), COLS * ROWS):
                part, rows = cells[s:s + COLS * ROWS], []
                blank = [BACK * (len(cells[0][0]) // 3)] * len(cells[0])
                for r in range(0, len(part), COLS):
                    line = (part[r:r + COLS] + [blank] * COLS)[:COLS]
                    rows += [(BACK * GAP).join(c[y] for c in line) for y in range(len(blank))]
                jobs.append(pool.submit(write_png, os.path.join(dst, lang, f"sheet-{s // (COLS * ROWS) + 1}.png"), rows))
    for j in jobs:
        j.result()
    return made


if __name__ == "__main__":
    n = main(sys.argv[1], sys.argv[2])
    print(f"화면 {n}장")
    sys.exit(not n)
