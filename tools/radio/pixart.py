"""라디오 그림을 그리는 판. 파이썬 기본 라이브러리만 쓴다. 좌표는 모두 칸이고 칸 하나가 화소 하나다."""
import os
import struct
import zlib
from math import cos, floor, hypot, pi, sin, sqrt

BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))


def rgb(h):
    return (h >> 16, h >> 8 & 255, h & 255)


def ramp(*hexes):
    return [rgb(h) for h in hexes]


class Canvas:
    def __init__(self, w=320, h=160, color=(0, 0, 0)):
        self.w, self.h, self.px = w, h, [[color] * w for _ in range(h)]

    def dot(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h and c is not None:
            self.px[y][x] = c

    def get(self, x, y):
        return self.px[y][x] if 0 <= x < self.w and 0 <= y < self.h else None

    def rect(self, x, y, w, h, c):
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.dot(i, j, c)

    def shade(self, x0, y0, x1, y1, f):
        """f(x, y, 지금 색) -> 새 색 또는 None. 네모 안(끝 칸은 뺌)의 칸마다 부른다. 곡면과 빛을 칠할 때 쓴다"""
        for y in range(max(0, y0), min(self.h, y1)):
            for x in range(max(0, x0), min(self.w, x1)):
                c = f(x, y, self.px[y][x])
                if c is not None:
                    self.px[y][x] = c

    def ellipse(self, cx, cy, rx, ry, c):
        """c는 색이거나 f(x, y, dx, dy) -> 색. dx, dy는 -1..1"""
        for y in range(floor(cy - ry), floor(cy + ry) + 2):
            for x in range(floor(cx - rx), floor(cx + rx) + 2):
                dx, dy = (x + .5 - cx) / rx, (y + .5 - cy) / ry
                if dx * dx + dy * dy <= 1:
                    self.dot(x, y, c(x, y, dx, dy) if callable(c) else c)

    def poly(self, pts, c):
        """다각형 채우기. pts는 (x, y) 목록(소수 가능), c는 색이거나 f(x, y) -> 색"""
        lo, hi = floor(min(p[1] for p in pts)), floor(max(p[1] for p in pts)) + 1
        for y in range(lo, hi + 1):
            xs, m = [], y + .5
            for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]):
                if (y0 <= m) != (y1 <= m):
                    xs.append(x0 + (m - y0) * (x1 - x0) / (y1 - y0))
            xs.sort()
            for a, b in zip(xs[::2], xs[1::2]):
                for x in range(round(a), round(b)):
                    self.dot(x, y, c(x, y) if callable(c) else c)

    def line(self, x0, y0, x1, y1, c, width=1):
        """계단이 고른 1칸 선(브레젠험). width는 가로세로 붓 크기"""
        dx, dy = abs(x1 - x0), -abs(y1 - y0)
        sx, sy, e = 1 if x0 < x1 else -1, 1 if y0 < y1 else -1, dx + dy
        while True:
            self.rect(x0, y0, width, width, c)
            if (x0, y0) == (x1, y1):
                return
            e2 = 2 * e
            if e2 >= dy:
                e += dy
                x0 += sx
            if e2 <= dx:
                e += dx
                y0 += sy

    def curve(self, pts, c, width=1, steps=60):
        """점들을 지나는 매끈한 선(캣멀롬)"""
        p, last = [pts[0]] + list(pts) + [pts[-1]], None
        for i in range(1, len(p) - 2):
            for k in range(steps + 1):
                t = k / steps
                q = [round(.5 * (2 * p[i][n] + (p[i + 1][n] - p[i - 1][n]) * t + (2 * p[i - 1][n] - 5 * p[i][n] + 4 * p[i + 1][n] - p[i + 2][n]) * t * t + (3 * p[i][n] - p[i - 1][n] - 3 * p[i + 1][n] + p[i + 2][n]) * t ** 3)) for n in (0, 1)]
                if q != last:
                    self.line(*(last or q), *q, c, width)
                    last = q

    def art(self, x, y, rows, colors, flip=False):
        """글자 그림: rows의 글자마다 colors[글자] 색. 없는 글자(공백, 점)는 비워 둔다"""
        for j, row in enumerate(rows):
            for i, ch in enumerate(reversed(row) if flip else row):
                self.dot(x + i, y + j, colors.get(ch))

    def paste(self, x, y, other):
        """None인 칸은 비치게 겹쳐 놓는다. 물체를 Canvas(w, h, None)에 따로 그린 뒤 놓을 때 쓴다"""
        for j, row in enumerate(other.px):
            for i, c in enumerate(row):
                self.dot(x + i, y + j, c)

    def outline(self, c, corners=False):
        """None 바탕에 그린 물체의 바깥에 1칸 테두리. c는 색이거나 f(x, y, 안쪽 색) -> 색(부분 테두리는 None)"""
        around = [(0, 1), (0, -1), (1, 0), (-1, 0)] + ([(1, 1), (1, -1), (-1, 1), (-1, -1)] if corners else [])
        new = []
        for y in range(self.h):
            for x in range(self.w):
                if self.px[y][x] is None:
                    near = next((n for n in (self.get(x + i, y + j) for i, j in around) if n is not None), None)
                    if near is not None:
                        new.append((x, y, c(x, y, near) if callable(c) else c))
        for x, y, k in new:
            self.dot(x, y, k)


def pick(colors, t, x=0, y=0, dither=0.0):
    """t(0..1)를 색 단계로. dither(0..1)만큼 경계를 4x4 무늬로 섞는다. 넓은 면은 0, 하늘과 안개는 0.3~0.8"""
    n = len(colors)
    v = t * n + (BAYER[y & 3][x & 3] / 16 - .47) * dither
    return colors[max(0, min(n - 1, floor(v)))]


def mix(a, b, t):
    return tuple(round(p + (q - p) * t) for p, q in zip(a, b))


def profile(points, x):
    """(x, y) 꼭짓점을 잇는 능선의 높이"""
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        if x0 <= x <= x1:
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
    return points[0][1] if x < points[0][0] else points[-1][1]


def save(theme, cv):
    """assets/radio/<테마>.png로 저장한다"""
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    raw = b"".join(b"\0" + b"".join(bytes(c) for c in row) for row in cv.px)
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    with open(os.path.join(root, "assets", "radio", theme + ".png"), "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", cv.w, cv.h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
