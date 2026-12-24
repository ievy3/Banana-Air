#!/usr/bin/env python3
"""배너를 코드로 그린다: python3 tools/make_banner.py

    docs/banner/banner.png, banner.svg   README 머리. 320x80칸(1280x320), 모서리 밖은 투명
    docs/banner/social.png               저장소 링크를 공유할 때 보이는 그림. 256x128칸을 5화소로(1280x640)

바닷가 언덕의 TV가 밤하늘로 방송을 보내는 장면이다. 좌표는 모두 칸이고, 한 그림 안에서 칸의 크기는 하나다.
TV는 앱 아이콘(assets/icons/graphite-32.png)을 한 화소에 한 칸으로 그대로 쓴다. 파이썬 기본 라이브러리만 쓴다.
"""
import os
import random
import struct
import zlib
from math import hypot, sqrt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "docs", "banner")
TAG = "TV and radio for BananaOS"


# ---- 그림판 ----


def rgb(h):
    return (h >> 16, h >> 8 & 255, h & 255)


class Canvas:
    def __init__(self, w, h, color):
        self.w, self.h, self.px = w, h, [[color] * w for _ in range(h)]

    def dot(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h and c is not None:
            self.px[y][x] = c

    def rect(self, x, y, w, h, c):
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.dot(i, j, c)

    def art(self, x, y, rows, colors):
        """글자 그림: rows의 글자마다 colors[글자] 색. 없는 글자(공백, 점)는 비워 둔다"""
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                self.dot(x + i, y + j, colors.get(ch))

    def image(self, x, y, img):
        for j, row in enumerate(img):
            for i, c in enumerate(row):
                self.dot(x + i, y + j, c)

    def text(self, x, y, s, c, gap=1):
        """작은 글자(높이 7칸)"""
        for ch in s:
            g = SMALL[ch]
            self.art(x, y, g, {"#": c})
            x += len(g[0]) + gap


def text_width(s, gap=1):
    return sum(len(SMALL[ch][0]) + gap for ch in s) - gap


def read_png(path):
    """8비트 RGB/RGBA PNG를 칸의 표로. 투명한 칸은 None"""
    data = open(path, "rb").read()
    pos, body = 8, b""
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        part = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h, depth, color = struct.unpack(">IIBB", part[:10])
            assert depth == 8 and color in (2, 6), (depth, color)
        if kind == b"IDAT":
            body += part
        pos += 12 + n
    raw, bpp = zlib.decompress(body), 4 if color == 6 else 3
    line, rows = bytes(w * bpp), []
    for y in range(h):
        f, cur = raw[y * (w * bpp + 1)], bytearray(raw[y * (w * bpp + 1) + 1:(y + 1) * (w * bpp + 1)])
        for i in range(len(cur)):
            a, b, c = cur[i - bpp] if i >= bpp else 0, line[i], line[i - bpp] if i >= bpp else 0
            p = a + b - c
            cur[i] = cur[i] + (0, a, b, (a + b) // 2, min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2])[f] & 255
        line = bytes(cur)
        rows.append([tuple(line[x * bpp:x * bpp + 3]) if bpp == 3 or line[x * bpp + 3] else None for x in range(w)])
    return rows


def inside(w, h, x, y, r):
    """둥근 모서리(r칸) 안의 칸인지"""
    dx, dy = max(r - x - .5, x + .5 - (w - r), 0), max(r - y - .5, y + .5 - (h - r), 0)
    return dx * dx + dy * dy <= r * r


def write_png(path, cv, cell, corner=0):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    raw = b""
    for y, row in enumerate(cv.px):
        line = b"".join((bytes(c) + (b"\xff" if corner else b"") if not corner or inside(cv.w, cv.h, x, y, corner) else b"\0\0\0\0") * cell for x, c in enumerate(row))
        raw += (b"\0" + line) * cell
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", cv.w * cell, cv.h * cell, 8, 6 if corner else 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def write_svg(path, cv, cell, title, corner=0):
    """색마다 하나의 path. 같은 색이 이어진 칸은 가로로, 다시 세로로 묶는다"""
    runs = {}
    for y, row in enumerate(cv.px):
        x = 0
        while x < cv.w:
            if corner and not inside(cv.w, cv.h, x, y, corner):
                x += 1
                continue
            e = x + 1
            while e < cv.w and row[e] == row[x] and (not corner or inside(cv.w, cv.h, e, y, corner)):
                e += 1
            boxes = runs.setdefault(row[x], {})
            key = (x, e - x)
            if key in boxes and boxes[key][-1][1] == y:
                boxes[key][-1][1] = y + 1
            else:
                boxes.setdefault(key, []).append([y, y + 1])
            x = e
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {cv.w} {cv.h}" width="{cv.w * cell}" height="{cv.h * cell}" shape-rendering="crispEdges">', f"<title>{title}</title>"]
    for c, boxes in runs.items():
        d = "".join(f"M{x} {a}h{w}v{b - a}H{x}z" for (x, w), spans in boxes.items() for a, b in spans)
        out.append(f'<path fill="#{bytes(c).hex()}" d="{d}"/>')
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n</svg>\n")


def _font(block):
    names, *rows = block.strip("\n").split("\n")
    columns = zip(*(r.split(" ") for r in rows))
    return {" ": ["..."] * len(rows), **{ch: list(c) for ch, c in zip(names.split(" "), columns)}}


# 직접 그린 작은 글자. 배너에 쓰는 것만 있다
SMALL = _font("""
B O S T V a d f i n o r
####. .###. .#### ##### #...# ..... ....# ..## # ..... ..... ....
#...# #...# #.... ..#.. #...# ..... ....# .#.. . ..... ..... ....
#...# #...# #.... ..#.. #...# .###. .#### #### # ####. .###. #.##
####. #...# .###. ..#.. #...# ....# #...# .#.. # #...# #...# ##..
#...# #...# ....# ..#.. #...# .#### #...# .#.. # #...# #...# #...
#...# #...# ....# ..#.. .#.#. #...# #...# .#.. # #...# #...# #...
####. .###. ####. ..#.. ..#.. .#### .#### .#.. # #...# .###. #...
""")


ICON = read_png(os.path.join(ROOT, "assets", "icons", "graphite-32.png"))

# 어두운 쪽부터. 하늘과 먼 해안은 이 색만 쓴다
NIGHT = [rgb(c) for c in (0x111823, 0x151F2B, 0x172736, 0x193040, 0x1B3A49, 0x1F4754, 0x275864, 0x316B74)]
SEA = [rgb(c) for c in (0x3A7F88, 0x265865, 0x1E4756, 0x183A4A, 0x14303F, 0x112734)]
INK, DEEP, LAND, TURF, EDGE, GRASS = (rgb(c) for c in (0x0B0F17, 0x11212A, 0x15292F, 0x1C4145, 0x2C6A6A, 0x46AF9F))
CREAM, PALE, YELLOW, GOLD, AMBER, RUST = (rgb(c) for c in (0xF2F3E9, 0xFFEBB0, 0xFFDA76, 0xFFCA60, 0xD9954A, 0x8A5236))
GRAY, STEEL, SLATE = rgb(0xA4B6C6), rgb(0x6D8E9A), rgb(0x446073)
MINT, MINT2, MINT3 = rgb(0x6EF1CA), rgb(0x46AF9F), rgb(0x2F7F80)

# ---- 이름 글자 ----

# 모서리 반지름마다, 위에서부터 줄마다 깎을 칸 수
STEP = {0: [], 1: [1], 2: [2, 1], 3: [3, 1, 1], 4: [4, 2, 1, 1], 5: [5, 3, 2, 1, 1], 6: [6, 4, 3, 2, 1, 1]}


def block(w, h, tl=0, tr=0, br=0, bl=0, x=0, y=0):
    """네모를 칸의 집합으로. 모서리마다 반지름이 따로 있다"""
    cells = set()
    for j in range(h):
        up, down = j, h - 1 - j
        left = max([STEP[r][k] for r, k in ((tl, up), (bl, down)) if k < len(STEP[r])] or [0])
        right = max([STEP[r][k] for r, k in ((tr, up), (br, down)) if k < len(STEP[r])] or [0])
        cells |= {(x + i, y + j) for i in range(left, w - right)}
    return cells


# 대문자 높이 25, 소문자 18, 세로획 5, 가로획 4
LETTERS = {
    "B": (block(16, 14, 0, 5, 3) | block(17, 14, 0, 3, 5, y=11)) - block(6, 6, 0, 2, 2, x=5, y=4) - block(7, 7, 0, 2, 2, x=5, y=14),
    "a": block(14, 11, 2, 5, x=1, y=7) - block(10, 3, 0, 1, y=11) | block(15, 11, 4, 0, 0, 4, y=14) - block(5, 3, 1, 0, 0, 1, x=5, y=18),
    "n": block(15, 18, 0, 5, y=7) - block(5, 14, 0, 1, x=5, y=11),
    "A": block(17, 25, 6, 6) - block(7, 8, 2, 2, x=5, y=4) - block(7, 9, x=5, y=16),
    "i": block(5, 18, y=7) | block(5, 5, 1, 1, 1, 1, y=-1),
    "r": block(11, 18, 0, 3, y=7) - block(6, 14, x=5, y=11) | block(4, 2, x=7, y=11),
}


def word(s, x, y, gap=3, space=10):
    cells = set()
    for ch in s:
        if ch == " ":
            x += space - gap
            continue
        cells |= {(x + i, y + j) for i, j in LETTERS[ch]}
        x += max(i for i, _ in LETTERS[ch]) + 1 + gap
    return cells


NAME_W = max(i for i, _ in word("Banana Air", 0, 0)) + 1


def draw_name(cv, x, y):
    """왼쪽 위에서 빛을 받아 위와 왼쪽 가장자리가 밝고, 오른쪽 아래로 두께가 있다.
    획 사이의 빈 곳은 어둡게 채우고, 좁은 곳에서는 두께를 줄여 막혀 보이지 않게 한다"""
    cells = word("Banana Air", x, y)
    side = {(i + a, j + b) for i, j in cells for a, b in ((1, 1), (1, 2), (0, 1), (0, 2))}
    side -= {(i, j - b) for i, j in cells for b in (1, 2) if (i, j - 4) in cells or (i, j - 3) in cells or (i - 1, j - 4) in cells}
    for i, j in side:
        cv.rect(i, j, 2, 2, INK)
    for i, j in cells:
        below = next((k for k in range(1, 11) if (i, j + k) in cells), 1)
        cv.rect(i, j + 1, 1, below - 1, INK)
    for i, j in side:
        cv.dot(i, j, RUST)
    for i, j in cells:
        c = YELLOW if j - y < 17 else GOLD
        if (i, j - 1) not in cells:
            c = CREAM
        elif (i, j + 1) not in cells:
            c = AMBER
        elif (i - 1, j) not in cells:
            c = PALE
        cv.dot(i, j, c)


# ---- 글자로 그린 그림 ----


def mix(a, b, t):
    return tuple(round(p + (q - p) * t) for p, q in zip(a, b))


def rows(s):
    return s.strip("\n").split("\n")


LIGHTHOUSE = rows("""
.......e.......
.......e.......
......rdd......
.....rrddd.....
....rrrdddd....
...rrrrddddd...
....eoccgoe....
....eoccgoe....
....eoccgoe....
..llllleeeeee..
..l.l.l.e.e.e..
..llllleeeeee..
....kwwsssk....
....kwwsssk....
....krrdddk....
....krrdddk....
....krrdddk....
...kwwwssssk...
...kwwkkkssk...
...kwwkkkssk...
...kwwwssssk...
...krrrddddk...
...krrrddddk...
...krrrddddk...
..kwwwwsssssk..
..kwwwwkkkssk..
..kwwwwkykssk..
..kwwwwkykssk..
""")

COTTAGE = rows("""
.........kk....
...lllbbbkkb...
..llbbbbbbbbb..
.lbbbbbbbbbbbb.
.knnmmmmmmmmmk.
.knyymmyymmmmk.
.knyymmyymmkmk.
.knnmmmmmmmkmk.
""")

BOAT = rows("""
......y.......
......k.......
.....wk.......
.....wkv......
....wwkvv.....
...wwwkvvv....
...wwwkvvvv...
..wwwwk.......
......k.......
hhhhhhhhhhhhhh
.kkkkkkkkykkk.
..kkkkkkkkkk..
""")

PINE = rows("""
....p....
...qpp...
...qpp...
..qqppp..
...qpp...
..qqppp..
.qqqpppp.
..qqppp..
.qqqpppp.
qqqqppppp
....k....
....k....
""")

# 먼 마을: k 벽, l과 m은 지붕의 밝은 쪽과 어두운 쪽, y는 불 켜진 창
HOUSE = rows("""
...ll....
..lllm...
.lllllm..
lllllllm.
.kkkkkkk.
.kyykyyk.
.kkkkkkk.
""")
HALL = rows("""
..llllllllm..
.llllllllllm.
llllllllllllm
.kkkkkkkkkkk.
.kykykkyykyk.
.kkkkkkkkkkk.
""")
TOWER = rows("""
..l..
.llm.
.llm.
lllmm
.kkk.
.kyk.
.kkk.
.kyk.
.kkk.
""")
TALL = rows("""
...ll....
..lllm...
.lllllm..
lllllllm.
.kkkkkkk.
.kkykyyk.
.kkkkkkk.
.kyykkyk.
.kkkkkkk.
""")
TOWN = ((0, HOUSE), (9, HALL), (22, TOWER), (28, TALL), (37, HOUSE), (49, HALL))

# TV 옆의 작은 라디오. 앱이 둘 다 다룬다
RADIO = rows("""
...................ew
..................ee.
.................ee..
................ee...
.kkkkkkkkkkkkkkkkkkk.
khhhhhhhhhhhhhhhhhhdk
khrrrrrrrrrrrrrrrrrdk
khrnnnnnnnrmmmommmrdk
khrrrrrrrrrmmmommmrdk
khrnnnnnnnrrrrrrrrrdk
khrrrrrrrrrrccrccrrdk
khrnnnnnnnrrcsrcsrrdk
khrrrrrrrrrrrrrrrrrdk
kdddddddddddddddddddk
.kkkkkkkkkkkkkkkkkkk.
""")

PAINT = {"k": INK, "o": AMBER, "c": CREAM, "g": YELLOW, "y": GOLD, "w": rgb(0xDCE6DC), "s": rgb(0x6A97A0), "r": rgb(0xF4743F), "d": rgb(0x9C4A3A),
         "b": rgb(0x2C4252), "l": rgb(0x5F8290), "e": rgb(0x35505F), "m": rgb(0x5A3C34), "n": rgb(0x7C5040), "p": rgb(0x10252D), "q": rgb(0x2F706C)}
CASE = {"k": INK, "e": rgb(0x8C97AE), "w": CREAM, "h": rgb(0xE8A56C), "r": rgb(0xB5653F), "d": rgb(0x7A3F30), "n": rgb(0x4A2A26), "m": MINT, "o": rgb(0xF4743F), "c": CREAM, "s": AMBER}
SAIL = {"k": INK, "w": rgb(0xC4EDE2), "v": rgb(0x6FB3B0), "h": rgb(0x8A5236), "y": GOLD}
GLOW = rgb(0xB08E58), rgb(0x5F7465)
FAR = {"k": NIGHT[0], "m": NIGHT[1], "l": NIGHT[5], "y": GOLD}

# ---- 장면의 부분 ----


def sky(cv, horizon, cx, cy, rings, haze):
    """방송이 하늘을 밝힌다: 안테나에서 고리 하나씩 멀어질 때마다 한 단계 어둡고, 바깥 고리 앞에 가는 물결이 있다.
    haze 아래는 수평선이 묻히지 않을 만큼 밝다"""
    wave = lambda d, y: y < haze[0] and any(r + 4 <= d < r + 6 for r in rings[2:])
    for y in range(horizon):
        for x in range(cv.w):
            d = hypot(x - cx, y - cy)
            glow = 7 - sum(d >= r for r in rings) + wave(d, y)
            cv.dot(x, y, NIGHT[max(glow, 2 + sum(y >= b for b in haze))])


def arcs(cv, left, y0, radii, ups):
    """안테나 양쪽의 전파. left는 아이콘의 15번째 칸. 줄마다 두 칸이라 굵기가 고르다"""
    for r, c, up in zip(radii, (MINT, MINT2, MINT3), ups):
        for y in range(-up, up // 2 + 1):
            x = round(sqrt(r * r - y * y))
            for k in (x, x + 1):
                cv.dot(left + 1 + k, y0 + y, c)
                cv.dot(left - k, y0 + y, c)


def moon(cv, x, y, r):
    """바나나 모양의 달"""
    cells = {(i, j) for i in range(-r, r + 1) for j in range(-r, r + 1) if hypot(i, j) <= r + .3 and hypot(i - r * .5, j + r * .42) > r * .86}
    for i, j in cells:
        inner = hypot(i - r * .5, j + r * .42) < r * .86 + 1.5
        cv.dot(x + i, y + j, AMBER if inner else PALE if hypot(i, j) > r - 1.2 else YELLOW)
    i, j = min(cells, key=lambda p: (p[1], -p[0]))
    cv.art(x + i, y + j - 2, (".o", "oo", "o."), {"o": RUST})
    i, j = max(cells, key=lambda p: (p[0], p[1]))
    cv.dot(x + i, y + j, RUST)


def stars(cv, rnd, count, top, keep):
    """keep(x, y)가 허락하는 곳에 서로 떨어뜨려 놓는다. 열에 하나는 크다"""
    placed = []
    for _ in range(count * 60):
        x, y = rnd.randrange(4, cv.w - 4), rnd.randrange(3, top)
        if len(placed) >= count:
            break
        if all(keep(x + a, y + b) for a in (-2, 2) for b in (-2, 2)) and all(abs(x - a) + abs(y - b) > 9 for a, b in placed):
            large = len(placed) % 10 == 4
            if large and any(hypot(x - a, y - b) < 45 for k, (a, b) in enumerate(placed) if k % 10 == 4):
                continue
            if large:
                cv.art(x - 1, y - 1, (".s.", "sws", ".s."), {"s": STEEL, "w": CREAM})
            else:
                cv.dot(x, y, (GRAY, STEEL, SLATE)[len(placed) % 3])
            placed.append((x, y))


def profile(points, x):
    for (a, p), (b, q) in zip(points, points[1:]):
        if a <= x < b:
            return round(p + (q - p) * (x - a) / (b - a))
    return None


def ridge(cv, base, points, c):
    """위쪽 선이 points의 (x, y)를 지나는 먼 땅"""
    for x in range(cv.w):
        top = profile(points, x)
        if top is not None:
            cv.rect(x, top, 1, base - top, c)


def town(cv, x, base, houses):
    for at, art in houses:
        cv.art(x + at, base - len(art), art, FAR)
        for i, ch in enumerate(art[-2]):  # 맨 아래 창의 불빛이 물에 비친다
            if ch == "y":
                cv.dot(x + at + i, base + 2, GLOW[0])
                cv.dot(x + at + i + (i % 3 - 1), base + 4, GLOW[1])


def land(cv, points, lit, tufts=(), blades=(), shore=None):
    """가까운 땅. x가 lit보다 작은 쪽은 달빛을 받는다. shore는 물가의 선이고, 없으면 그림 끝까지 땅이다"""
    fringe, body = (0, 1, 3, 1, 0, 0, 2, 0, 1, 2, 4, 2, 0, 1, 0, 0, 3, 1, 0, 2, 0), {}
    for x in range(cv.w):
        top = profile(points, x)
        if top is not None:
            a, b = 3 + fringe[x % 21], 9 + fringe[x * 2 % 21]
            for y in range(top, profile(shore, x) if shore else cv.h):
                body[x, y] = TURF if y - top < a else LAND if y - top < b else DEEP
    for (x, y), c in body.items():
        cv.dot(x, y, c)
    for x, y in blades:
        cv.art(x, y, ("g...g", ".g.g.") if (x + y) % 2 else ("..g..", "g.g.."), {"g": mix(cv.px[y][x], GRASS, .3)})
    for x in range(cv.w):
        top = profile(points, x)
        if top is None:
            continue
        cv.dot(x, top, GRASS if x < lit else EDGE)
        if shore:
            end = profile(shore, x)
            if end - top > 2:
                cv.dot(x, end - 1, INK)
            if x * 5 % 23 < 14:
                cv.dot(x, end, MINT3 if x * 5 % 23 < 9 else SEA[0])
    for x in tufts:
        for a, h in ((0, 1), (2, 3), (4, 2)):
            cv.rect(x + a, profile(points, x + a) - h, 1, h, GRASS if x < lit else EDGE)


def sea(cv, top, rnd, steps):
    level = lambda t: 1 + sum(t >= b for b in steps)
    for y in range(top, cv.h):
        t = y - top
        cv.rect(0, y, cv.w, 1, SEA[0] if t == 0 else SEA[level(t)])
        x = rnd.randrange(0, 24)
        while t > 1 and x < cv.w:
            w = rnd.randrange(3, 7 + t // 2)
            cv.rect(x, y, w, 1, SEA[max(1, level(t) - 1)] if rnd.random() < .7 else SEA[min(5, level(t) + 1)])
            x += w + rnd.randrange(16, 60)


def glitter(cv, x, top, lines, colors):
    """물에 비친 빛: 줄마다 (떨어진 칸, 길이)의 목록"""
    for t, dashes in enumerate(lines):
        for off, w in dashes:
            cv.rect(x + off, top + t, w, 1, colors[t % len(colors)])


BEAM = [rgb(c) for c in (0xFFEBB0, 0xDDDDAF, 0xA9C2A6, 0x74A096, 0x4B7F82, 0x33636E, 0x275161, 0x1F4252)]


def beam(cv, x, y, length, side):
    """등대 불빛: 멀어질수록 벌어지며 하늘색에 묻힌다"""
    for k in range(length):
        half = 1 + (k + 2) * 3 // length
        for j in range(-half, half + 1):
            i, step = x + side * k, (k + (4, 1, 3, 0, 2, 0, 2, 1, 4)[j + 4]) * 8 // length
            if 0 <= i < cv.w and step < 8 and sum(BEAM[step]) > sum(cv.px[y + j][i]) + 12:
                cv.dot(i, y + j, BEAM[step])


def spill(cv, x, y):
    """TV 밑의 그림자와, 풀에 비친 화면 빛"""
    cv.rect(x + 4, y, 24, 1, LAND)
    for j, (a, b, c) in enumerate(((7, 25, 0x5E8F62), (5, 27, 0x47785A), (3, 29, 0x336152), (6, 26, 0x26504A))):
        for i in range(x + a, x + b):
            cv.dot(i, y + 1 + j, rgb(c))


def radio(cv, x, base):
    """base 위에 선다. 앞을 풀이 조금 가린다"""
    cv.art(x, base - len(RADIO), RADIO, CASE)
    cv.rect(x + 1, base, 19, 1, DEEP)
    for a, h in ((-1, 2), (1, 1), (7, 1), (15, 2), (17, 1), (21, 2)):
        cv.rect(x + a, base - h, 1, h + 1, EDGE)


def path(rnd, count, narrow, wide):
    """달빛이 비친 물결. 가까울수록 길다"""
    lines = []
    for t in range(count):
        w = round((narrow + (wide - narrow) * t / count) * rnd.uniform(.65, 1.1))
        off = -(w // 2) + rnd.randrange(-2, 3)
        lines.append(() if t % 4 == 2 else ((off, w),) if t % 3 else ((off, w * 2 // 3), (off + w * 2 // 3 + 3, max(2, w // 4))))
    return lines


MOONPATH = [((-3, 7),), ((-6, 11),), (), ((-4, 9),), ((-8, 5), (0, 7)), ((-5, 12),), (), ((-2, 9), (-9, 3)), ((-7, 8),), (), ((-4, 10),), ((1, 6),), ((-8, 7),), (), ((-3, 8),), (), ((-6, 6),)]


def banner():
    rnd = random.Random(11)
    cv = Canvas(320, 80, NIGHT[0])
    horizon, tx, ty = 62, 43, 27
    nx, ny = 110, 11
    lx, ly = 293, 36
    sky(cv, horizon, tx + 15.5, ty + 3, (22, 40, 64, 104, 170), (50, 55, 59))
    stars(cv, rnd, 34, 46, lambda x, y: not (nx - 6 <= x < nx + NAME_W + 5 and y < 52) and hypot(x - tx - 15, y - ty) > 34
          and not (x < 28 and y < 28) and not (y > 28 and x > 236))
    for x, y, c in ((117, 6, SLATE), (137, 9, STEEL), (147, 4, GRAY), (171, 8, STEEL), (199, 10, GRAY), (212, 4, SLATE), (229, 6, STEEL)):
        cv.dot(x, y, c)  # 이름 위에는 작은 별 몇 개만
    moon(cv, 15, 14, 9)
    ridge(cv, horizon, ((84, 62), (104, 60), (124, 58), (150, 59), (172, 58), (196, 59), (224, 57), (246, 56), (262, 55), (284, 57), (321, 54)), NIGHT[3])
    sea(cv, horizon, rnd, (3, 7, 11, 15))
    town(cv, 163, horizon, TOWN)
    glitter(cv, 15, horizon + 1, MOONPATH, (YELLOW, GOLD, AMBER))
    arcs(cv, tx + 15, ty + 3, (18, 23, 28), (10, 13, 16))
    land(cv, ((23, 80), (26, 77), (29, 73), (32, 69), (35, 65), (39, 61), (42, 59), (79, 59), (84, 62), (100, 64), (106, 68), (112, 71), (120, 76), (128, 80)), 79, (103,), ((34, 74), (51, 74), (63, 70), (75, 75), (88, 73), (102, 77)))
    spill(cv, tx, 59)
    cv.image(tx, ty, ICON)
    land(cv, ((261, 72), (265, 70), (270, 68), (274, 65), (279, 64), (321, 64)), 279, shore=((261, 73), (270, 74), (292, 75), (321, 73)))
    radio(cv, 80, 66)
    beam(cv, lx + 3, ly + 7, 31, -1)
    cv.art(lx, ly, LIGHTHOUSE, PAINT)
    cv.art(276, 56, COTTAGE, PAINT)
    cv.art(239, 60, BOAT, SAIL)
    glitter(cv, 239, 72, (((1, 12),), ((3, 4), (10, 2)), (), ((4, 7),)), (MINT2, MINT3))
    draw_name(cv, nx, ny)
    cv.text(nx, ny + 32, TAG, CREAM)
    return cv


def social():
    rnd = random.Random(5)
    cv = Canvas(256, 128, NIGHT[0])
    horizon, tx, ty = 97, 112, 75
    nx, ny = (256 - NAME_W) // 2, 15
    lx, ly = 203, 70
    sky(cv, horizon, tx + 15.5, ty + 3, (24, 42, 66, 94, 126), (82, 89, 94))
    stars(cv, rnd, 46, 80, lambda x, y: not (nx - 4 <= x < nx + NAME_W + 6 and ny - 4 <= y < 59) and hypot(x - tx - 15, y - ty) > 36
          and hypot(x - 32, y - 62) > 18 and not (y > 64 and x > 160))
    moon(cv, 32, 63, 13)
    ridge(cv, horizon, ((-1, 93), (16, 92), (36, 90), (50, 87), (64, 86), (90, 87), (104, 90), (130, 92), (160, 93), (186, 91), (214, 90), (257, 87)), NIGHT[3])
    sea(cv, horizon, rnd, (5, 10, 17, 25))
    town(cv, 60, horizon, TOWN[:4])
    glitter(cv, 32, horizon + 1, path(random.Random(3), 29, 8, 22), (YELLOW, GOLD, AMBER))
    arcs(cv, tx + 15, ty + 3, (18, 24, 30), (8, 11, 14))
    land(cv, ((178, 108), (184, 105), (190, 101), (197, 98), (257, 98)), 197, shore=((178, 109), (196, 111), (226, 112), (257, 110)))
    for x, y in ((239, 86), (246, 87)):
        cv.art(x, y, PINE, PAINT)
    land(cv, ((58, 128), (66, 123), (75, 119), (82, 114), (91, 110), (100, 108), (110, 107), (148, 107), (154, 109), (171, 111), (178, 115), (186, 119), (195, 123), (206, 128)), 148, (92, 103), ((84, 120), (97, 116), (108, 123), (124, 120), (138, 124), (146, 117), (161, 119), (174, 122)))
    spill(cv, tx, 107)
    cv.image(tx, ty, ICON)
    radio(cv, 152, 113)
    beam(cv, lx + 3, ly + 7, 36, -1)
    cv.art(lx, ly, LIGHTHOUSE, PAINT)
    cv.art(224, 90, COTTAGE, PAINT)
    cv.art(57, 103, BOAT, SAIL)
    glitter(cv, 57, 115, (((1, 12),), ((3, 4), (10, 2)), (), ((4, 7),)), (MINT2, MINT3))
    draw_name(cv, nx, ny)
    cv.text((256 - text_width(TAG)) // 2, ny + 33, TAG, CREAM)
    return cv


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    wide = banner()
    write_png(os.path.join(OUT, "banner.png"), wide, 8, 7)     # README에서 줄어들어도 또렷하게 두 배 크기로 쓴다
    write_svg(os.path.join(OUT, "banner.svg"), wide, 4, "Banana Air: " + TAG, 7)
    write_png(os.path.join(OUT, "social.png"), social(), 5)
