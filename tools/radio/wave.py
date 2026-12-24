from pixart import *
import random

# 여름 바다에 뜬 오리 튜브. 해는 왼쪽 위 앞에 있다
W, H, HZ = 320, 160, 84     # HZ는 수평선

# ---------------------------------------------------------------- 색 (어두움 -> 밝음)
SKY = ramp(0x1C58A8, 0x2474C8, 0x3A92DE, 0x5DB2EE, 0x92D9FF, 0xC6EFFF)
CLO = ramp(0x6FAEE4, 0x9CCDF2, 0xCDE8FB, 0xF2F8FF)
SEA = ramp(0x0B2047, 0x103468, 0x15549A, 0x1B7CC4, 0x259FDC, 0x43C2EA, 0x70F1E7, 0xC2FAF0)
YEL = ramp(0xB4500F, 0xE07F14, 0xF8A81C, 0xFFCB2C, 0xFFE14E, 0xFFF29A, 0xFFFDE8)
COR = ramp(0x7A2148, 0xB83A5C, 0xEC6476, 0xFF8F92, 0xFFAEAB)
NAV = ramp(0x141B45, 0x24346E, 0x3D5A9E, 0x6E93CC)
BEA = ramp(0x93301C, 0xDB521A, 0xFF7F22, 0xFFA743, 0xFFD68C)
GRN = ramp(0x0F4A52, 0x16745C, 0x2FA356, 0x74CE4C, 0xC4EC66)
WOD = ramp(0x55293A, 0x8A4C33, 0xBE7C44, 0xE8B46C)
SAN = [WOD[3], BEA[4], rgb(0xFFEBBE)]
SUB = [SEA[4]] + ramp(0x36B6BE, 0x78D49E, 0xC0E684)     # 물에 잠긴 노랑
MET = [NAV[2]] + CLO[1:]
CREAM = CLO[3]
BNC = rgb(0xD9D94E)                     # 물에서 되비친 노랑
INK, OUT = rgb(0x4A1B34), BEA[0]        # 오리 테두리: 그늘 쪽, 빛 쪽
LIGHT = {SUB[1]: SUB[2], SUB[2]: SUB[3], **dict(zip(SEA, SEA[1:]))}       # 물빛을 한 단계 밝게


# ---------------------------------------------------------------- 곡면과 빛
def norm(*v):
    k = sqrt(sum(a * a for a in v))
    return tuple(a / k for a in v)


SUN = norm(-.50, -.68, .54)


def lit(n):
    return sum(p * q for p, q in zip(n, SUN))


def step(colors, cuts, v):
    return colors[sum(v >= c for c in cuts)]


def spline(pts, n=10):
    """점들을 지나는 닫힌 곡선"""
    out, m = [], len(pts)
    for i in range(m):
        a, b, c, d = pts[i - 1], pts[i], pts[(i + 1) % m], pts[(i + 2) % m]
        for t in (k / n for k in range(n)):
            weight = (-t + 2 * t ** 2 - t ** 3, 2 - 5 * t ** 2 + 3 * t ** 3, t + 4 * t ** 2 - 3 * t ** 3, t ** 3 - t ** 2)
            out.append(tuple(sum(w * p[q] for w, p in zip(weight, (a, b, c, d))) / 2 for q in (0, 1)))
    return out


def ball(cx, cy, rx, ry):
    """공의 {(x, y): 법선}"""
    out = {}
    for y in range(floor(cy - ry), floor(cy + ry) + 2):
        for x in range(floor(cx - rx), floor(cx + rx) + 2):
            dx, dy = (x + .5 - cx) / rx, (y + .5 - cy) / ry
            if dx * dx + dy * dy <= 1:
                out[x, y] = (dx, dy, sqrt(1 - dx * dx - dy * dy))
    return out


def inflate(mask, rounds=150):
    """칠한 모양을 고무 풍선처럼 부풀린 곡면의 {(x, y): 법선}"""
    cells = [y * W + x for y in range(1, H - 1) for x in range(1, W - 1) if mask.px[y][x]]
    u = [0.0] * (W * H)
    for _ in range(rounds):
        for i in cells:
            u[i] += 1.85 * ((u[i - 1] + u[i + 1] + u[i - W] + u[i + W] + 4) / 4 - u[i])
    return {(i % W, i // W): norm((u[i - 1] - u[i + 1]) / 4, (u[i - W] - u[i + W]) / 4, sqrt(max(.01, u[i]))) for i in cells}


# ---------------------------------------------------------------- 다듬기
def layer():
    return Canvas(W, H, None)


def tidy(c, times=1):
    """혼자 떨어진 칸을 이웃 색으로 메운다"""
    for _ in range(times):
        for y in range(1, c.h - 1):
            for x in range(1, c.w - 1):
                k = c.px[y][x]
                near = [c.px[y - 1][x], c.px[y + 1][x], c.px[y][x - 1], c.px[y][x + 1]]
                if k is not None and k not in near:
                    near = [q for q in near if q is not None]
                    if near:
                        c.px[y][x] = max(set(near), key=lambda q: (near.count(q), q))


def smooth(c, times):
    """3x3 안에 가장 흔한 색으로 바꿔 둘레와 얼룩을 둥글린다"""
    for _ in range(times):
        old = [row[:] for row in c.px]
        for y in range(1, c.h - 1):
            for x in range(1, c.w - 1):
                if old[y][x] is not None:
                    near = [old[y + j][x + i] for j in (-1, 0, 1) for i in (-1, 0, 1)]
                    c.px[y][x] = next((q for q in near if q is not None and near.count(q) > 4), old[y][x])


def sweep(c, size, y0=0, y1=H, x0=0, x1=W):
    """size칸보다 작은 얼룩을 둘레에서 가장 많은 색으로 메운다"""
    seen = set()
    for y in range(y0, y1):
        for x in range(x0, x1):
            k = c.px[y][x]
            if k is None or (x, y) in seen:
                continue
            blob, rim, todo = [], [], [(x, y)]
            seen.add((x, y))
            while todo:
                a, b = todo.pop()
                blob.append((a, b))
                for q in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                    g = c.get(*q)
                    if g == k and q not in seen:
                        seen.add(q)
                        todo.append(q)
                    elif g not in (k, None):
                        rim.append(g)
            if len(blob) < size and rim:
                for a, b in blob:
                    c.px[b][a] = max(rim, key=rim.count)


# ---------------------------------------------------------------- 하늘과 먼바다
def sky(cv):
    cv.shade(0, 0, W, HZ, lambda x, y, c: SKY[max(0, min(5, floor(6.18 - 6 * hypot((x - 200) / 560, (y - 98) / 106))))])


def heap(cv, groups, base, tones, seed):
    """뭉게구름과 덤불. groups는 뒤에서 앞으로 (cx, cy, 반지름, 작은 덩이 크기, 어두운 정도). 큰 덩이마다 작은 덩이를 둘러 붙이고, 밑은 base에서 평평하다"""
    c, top = layer(), min(g[1] - g[2] for g in groups)
    for cx, cy, r, bump, dim in groups:
        R, balls, front = random.Random(seed + round(cx)), [(cx, cy, r * .9, 0)], {}
        for ring in (.86, .45):
            n, turn = round(2 * pi * ring * r / (bump * 1.4)), R.random() * 2 * pi
            for i in range(n):
                a, q = turn + 2 * pi * i / n + R.uniform(-.2, .2), ring * r * R.uniform(.92, 1.05)
                balls.append((cx + cos(a) * q, cy + sin(a) * q * .94, bump * R.uniform(.8, 1.25), r * sqrt(1 - ring ** 2) * .8))
        for x0, y0, size, z in balls:
            for p, n in ball(x0, y0, size, size * .95).items():
                if p[1] < base and z + size * n[2] > front.get(p, (-1,))[0]:
                    front[p] = (z + size * n[2], n)
        for (x, y), (z, n) in front.items():
            dx, dy = (x + .5 - cx) / r, (y + .5 - cy) / r
            whole = norm(dx, dy, sqrt(max(.05, 1 - dx * dx - dy * dy)))
            c.dot(x, y, step(tones, (-.1, .21, .46), .32 * lit(n) + .5 * lit(whole) + .3 - .6 * (y - top) / (base - top) - dim))
    smooth(c, 2)
    tidy(c)
    sweep(c, 7)
    cv.paste(0, 0, c)


def clouds(cv):
    heap(cv, [(325, 36, 24, 7.3, -.12), (303, 41, 15, 6, -.06), (285, 53, 12, 5, -.02), (315, 57, 16, 6, 0), (269, 67, 13, 5, .1), (251, 75, 8, 3.6, .14),
              (289, 73, 15, 5.5, .08), (315, 77, 15, 6, .08), (264, 79, 6, 3, .14)], 80, CLO, 10)
    heap(cv, [(110, 52, 9, 3.6, -.04), (124, 56, 7.5, 3.2, 0), (96, 59, 6.5, 3, 0), (88, 62, 3.6, 2.2, .02), (108, 63, 8, 3.6, .04),
              (118, 64, 7, 3, .06), (131, 63, 5, 2.6, .04)], 64, CLO, 3)


def island(cv):
    line = [(244, 84), (253, 81), (260, 79.5), (267, 76), (273, 73.5), (277, 74.5), (283, 77.5), (288, 75.5),
            (293, 71.5), (296, 70.5), (300, 72), (305, 75.5), (309, 74.5), (314, 72), (320, 71)]
    slope = [(244, 2), (262, 3), (272, 5), (276, 2), (283, 1), (286, 3), (295, 7), (299, 2), (305, 1), (309, 3), (320, 6)]     # 볕 드는 두께
    for x in range(244, W):
        top = profile(line, x)
        for y in range(round(top), HZ):
            cv.dot(x, y, SKY[2] if y < top + profile(slope, x) else SKY[1])


def far_sea(cv):
    cv.shade(0, HZ, W, H, lambda x, y, c: SEA[5] if y < HZ + 2 else SEA[4] if y < HZ + 10 else SEA[3])


def far_ripples(cv):
    R = random.Random(7)
    for y in range(HZ + 2, 124, 2):
        d, x = y - HZ, R.randrange(-20, 10)
        while x < W:
            n, up = R.randrange(5 + d // 4, 10 + d // 2), R.random() < .74
            c = (SEA[5] if d < 14 else SEA[4]) if up else (SEA[3] if d < 10 else SEA[2])
            cv.rect(x, y, n, 1, c)
            if d > 14:
                cv.rect(x + n // 4, y + 1 if up else y - 1, n // 2, 1, c)
            x += n + R.randrange(16, 44)
    for y in range(HZ + 1, 122, 2):         # 해 아래 물길
        w = 5 + (y - HZ) * .55
        x = 113 - w + R.randrange(6)
        while x < 113 + w:
            n = R.randrange(2, 4 + (y - HZ) // 9)
            if x + n < 131:
                cv.rect(round(x), y, n, 1, CREAM if abs(x - 113) < w * .5 else SEA[6])
            x += n + R.randrange(5, 17)


def sailboat(cv):
    cv.art(104, 68, [
        '...........i.......',
        '...........mr......',
        '..........wmrr.....',
        '..........wm.......',
        '.........wwmc......',
        '.........wwmcc.....',
        '........wwwmccc....',
        '........wwwmcccd...',
        '.......wwwsmccccd..',
        '.......wwwsmccccd..',
        '......wwwwsmcccccd.',
        '......wwwssmcccccdd',
        '.....wwwwssmccccddd',
        '.....wwwsssmddddddd',
        '...........m.......',
        '.nnnnnnnnnnnnnnnnnn',
        '.ooooooooooooooook.',
        '..kkkkkkkkkkkkkkk..',
        '...kkkkkkkkkkkkk...',
        '..uuuuuuuuuuuuuuu..',
        '....wwwwww.........',
        '......rrrrrrrrrrr..',
        '...ttttt...........'], {'i': COR[2], 'm': WOD[0], 'r': COR[2], 'w': CREAM, 's': CLO[1], 'c': COR[3], 'd': COR[2],
                                 'n': WOD[3], 'o': WOD[2], 'k': WOD[0], 'u': SEA[2], 't': SEA[6]})


def gulls(cv):
    for x, y in ((236, 50), (247, 43)):
        cv.art(x, y, ['ww...ww', '.sw.ws.', '..sws..'], {'w': CREAM, 's': CLO[1]})


# ---------------------------------------------------------------- 해변
def beach(cv):
    for x in range(97):
        s = profile([(0, 113), (18, 111), (40, 106), (58, 100), (74, 93), (86, 88), (95, 84)], x) + 1.2 * sin(x / 5)
        far = 1 - x / 100
        for y in range(HZ, 125):
            d = y - s
            if d >= 0:
                cv.dot(x, y, CREAM if d < 1.5 else SEA[6] if d < 1.5 + 7 * far else SEA[5] if d < 1.5 + 13 * far else None)
            else:
                cv.dot(x, y, SAN[0] if d > -2 else SAN[1] if d > -7 - 2 * sin(x / 7) else SAN[2])
    sweep(cv, 2, HZ + 2, 125)


def forest(cv):
    heap(cv, [(4, 70, 10, 3.6, .1), (18, 69, 9, 3.4, .13), (32, 73, 8, 3.2, .15), (44, 77, 6, 2.8, .16), (56, 81, 4.2, 2.3, .16), (66, 84, 3.3, 1.9, .12),
              (11, 83, 8, 3.4, .26), (26, 83, 8, 3.2, .26), (39, 85, 6, 2.6, .24), (-1, 85, 5, 2.4, .26), (49, 84, 3.6, 2.1, .24)], 87, GRN[:4], 2)


def shadow(cv, cx, cy, rx, ry, c):
    """모래 위에만 지는 그림자"""
    cv.ellipse(cx, cy, rx, ry, lambda x, y, dx, dy: c if cv.get(x, y) in SAN else None)


def frond(cv, x0, y0, cx, cy, x1, y1, leaf, tones):
    """야자 잎: 휜 줄기 양쪽으로 비스듬히 난 작은 잎들. 위쪽은 짧고 밝게, 아래쪽은 길고 어둡게"""
    c, n, spine = layer(), round(hypot(x1 - x0, y1 - y0) * 2), []
    for k in range(n + 1):
        t = k / n
        x, y = ((1 - t) ** 2 * a + 2 * t * (1 - t) * b + t * t * e for a, b, e in ((x0, cx, x1), (y0, cy, y1)))
        tx, ty = norm((1 - t) * (cx - x0) + t * (x1 - cx), (1 - t) * (cy - y0) + t * (y1 - cy))
        nx, ny = (-ty, tx) if tx > 0 else (ty, -tx)         # 아래쪽 법선
        spine.append((x, y))
        m = leaf * sin(pi * min(1, .16 + .84 * t)) ** .7 * (1 if k % 8 < 5 else .4)
        for side, size, tone in ((1, 1, tones[2]), (-1, .45, tones[1])):
            for q in (j / 2 for j in range(round(m * size * 2) + 1)):
                far = side > 0 and q * 2 >= m * size * 1.2
                c.dot(round(x + (nx * side + tx * .8) * q * .78), round(y + (ny * side + ty * .8) * q * .78), tones[3] if far else tone)
    sweep(c, 7, 0, 100, 0, 100)
    for x, y in spine:
        c.dot(round(x), round(y), tones[0])
    cv.paste(0, 0, c)


FRONDS = ((28, 0, 6), (-27, -3, 6), (-17, 20, 6), (18, -9, 5), (-18, -9, 5), (19, 20, 6))         # 끝점과 잎 길이


def palm(cv, x0, y0, bend, x1, y1, w, fronds):
    """밑동 (x0, y0)에서 bend 쪽으로 휘어 (x1, y1)에서 잎이 난다"""
    c, n = layer(), y0 - y1
    for tx, ty, leaf in ((-25, 13, 6), (23, 17, 6), (8, 21, 5), (-6, -17, 5)):
        frond(c, x1, y1, x1 + tx * .55, y1 - 8, x1 + tx, y1 + ty, leaf, (GRN[1], GRN[1], GRN[0], GRN[0]))
    for k in range(n + 1):
        t = k / n
        x = (1 - t) ** 2 * x0 + 2 * t * (1 - t) * bend + t * t * x1
        b = w * (1 - .45 * t) + (2 if t < .06 else 0)
        for i in range(floor(x - b / 2), floor(x + b / 2) + 1):
            u = (i - x + b / 2) / b
            c.dot(i, y0 - k, WOD[0] if k % 5 == 0 and u > .3 else WOD[3] if u < .25 else WOD[2] if u < .6 else WOD[1])
    for tx, ty, leaf in fronds:
        frond(c, x1, y1, x1 + tx * .5, y1 - 11 + min(0, ty) * .6, x1 + tx, y1 + ty, leaf, (GRN[4], GRN[3], GRN[2], GRN[1]))
    for _ in range(2):                      # 잎 사이의 바늘구멍 메우기
        for y in range(1, H - 1):
            for x in range(1, 100):
                near = [k for k in (c.get(x - 1, y), c.get(x + 1, y), c.get(x, y - 1), c.get(x, y + 1)) if k]
                if c.px[y][x] is None and len(near) > 2:
                    c.px[y][x] = near[-1]
    sweep(c, 3)
    c.art(x1 - 4, y1, ['.hc..hc.', 'hccohcco', 'cco.ccco', '.o.hco..', '..hccoo.', '..ccco..', '...oo...'], {'h': WOD[3], 'c': WOD[1], 'o': WOD[0]})
    cv.paste(0, 0, c)


def beach_things(cv):
    for x, y, n in ((6, 95, 4), (20, 101, 3), (24, 92, 3), (42, 95, 4), (8, 103, 3), (48, 89, 3)):
        cv.rect(x, y, n, 1, SAN[1])
    cv.art(16, 105, ['..r..', 'rrrrr', '.rrr.', '.r.r.'], {'r': COR[2]})
    shadow(cv, 76, 91, 8, 1.6, SAN[0])
    cv.line(68, 77, 70, 90, WOD[1])
    cv.art(60, 70, [
        '........i........',
        '......wrrcc......',
        '....wwrrrrccc....',
        '...wwwrrrrcccd...',
        '..wwwwrrrrcccdd..',
        '.wwwwrrrrrcccddd.',
        'wwwwwrrrrrccccddd',
        '.www..rrr..cc..d.'], {'i': WOD[1], 'w': CREAM, 'r': COR[2], 'c': CLO[2], 'd': COR[1]})
    cv.art(51, 81, [
        '..aa..',
        '.aacb.',
        '.aacb.',
        'aaacbb',
        'aaacbb',
        'aaacbb',
        'aaacbb',
        'rrrrrr',
        'aaacbb',
        'aaacbb',
        '.aacb.',
        '.aacb.',
        '..ab..'], {'a': SEA[6], 'b': SEA[4], 'c': CREAM, 'r': COR[2]})
    cv.ellipse(56, 95, 5, 1.2, SAN[0])


# ---------------------------------------------------------------- 앞 너울
def crest(x):
    """앞 너울 마루의 높이"""
    line = [(0, 128), (24, 124), (56, 126), (96, 129), (140, 123), (200, 119), (248, 118), (286, 112), (320, 116)]
    return sum(profile(line, max(0, min(319, x + i))) for i in range(-14, 15, 2)) / 15


def streak(cv, x, y, n, bend, thick):
    """너울을 따라 누운 얇은 빛. 밑색보다 한 단계 밝다"""
    for i in range(n):
        t = i / (n - 1)
        yy = round(crest(x + i) + y + bend * (1 - (2 * t - 1) ** 2))
        for j in range(thick if .2 < t < .8 else 1):
            k = cv.get(x + i, yy + j)
            cv.dot(x + i, yy + j, LIGHT.get(k, k))


def wavelet(cv, x0, y0, x1, y1, rise, lean, k):
    """너울 앞면의 잔물결 하나. 마루에 빛(SEA[k])이 앉고 아래로 풀리며, 마루 뒤에는 어두운 골이 있다. lean이 1보다 작으면 마루가 왼쪽으로 쏠린다"""
    for x in range(x0, x1 + 1):
        t = (x - x0) / (x1 - x0)
        arch, base = rise * sin(pi * t ** lean), y0 + (y1 - y0) * t
        top, middle, low = round(base - arch), round(base - arch * .35), round(base + arch * .3)
        if .1 < t < .9:
            cv.rect(x, top - 1 - (.28 < t < .68), 1, 2, SEA[max(2, k - 3)])
        cv.rect(x, middle, 1, low - middle, SEA[k - 2])
        cv.rect(x, top, 1, middle - top, SEA[k - 1])
        if .16 < t < .78:
            cv.dot(x, top, SEA[k])


def swell(cv):
    for x in range(W):
        c = crest(x)
        for y in range(floor(c), H):
            d = (y - c) / (158 - c)
            k = sum(d > cut + .032 * sin(x / 14 + i * 1.7) + .014 * sin(x / 5.6 + i * 2.9) for i, cut in enumerate((.09, .24, .42, .60, .79, .97)))
            cv.dot(x, y, SEA[6 - k])
        cv.dot(x, floor(c), SEA[7])
    for x, n in ((3, 9), (36, 13), (55, 6), (76, 9), (106, 12), (268, 7), (303, 11)):       # 마루의 거품 띠가 도톰한 곳
        for i in range(n):
            cv.dot(x + i, floor(crest(x + i)) + 1, SEA[7])
    for w in ((-22, 139, 33, 141, 5, .9, 6), (35, 141, 92, 143, 5, .8, 6), (6, 150, 52, 149, 3.6, 1, 4), (58, 151, 124, 147, 5, 1.15, 4), (252, 148, 306, 147, 4, .9, 4)):
        wavelet(cv, *w)
    for s in ((100, 9, 26, 2, 2), (270, 9, 26, 2, 2), (296, 20, 24, 2, 1), (276, 28, 30, 1, 1)):
        streak(cv, *s)


def foam(cv, blobs, under=True):
    """거품 덩이: 위는 크림, 아래는 물빛"""
    f = layer()
    if under:
        for x, y, r in blobs:
            f.ellipse(x, y + 1.4, r + .8, r * .8, SEA[6])
    for x, y, r in blobs:
        f.ellipse(x, y, r, r * .85, SEA[7])
    for x, y, r in blobs:
        f.ellipse(x - .3, y - .7, r - .2, r * .62, CREAM)
    tidy(f)
    cv.paste(0, 0, f)


def duckling(cv):
    cv.art(275, 96, [
        '.....ooooo.........',
        '....ollllyoo.......',
        '...olhhllyyyo......',
        '...olhlyyyyyo......',
        '...olKWyyyyymo.....',
        '.bbblKKyyyyymo.....',
        'bfBBbKKyyyymmo...o.',
        '.bBBbyppyymmo...oyo',
        '..bboyyymmmo..ooyyo',
        '...ooymmmmooooyyymo',
        '..olllyyyyyllyyyymo',
        '.olhhlyyyllyyyymmo.',
        '.olhlyyyyyyyyymmmo.',
        '.olyyyyyyymmmmmmo..',
        '..oyyyyyyyyymmmo...'], {'o': INK, 'l': YEL[4], 'h': YEL[6], 'y': YEL[3], 'm': YEL[1], 'K': NAV[0],
                                'W': CREAM, 'b': BEA[0], 'B': BEA[2], 'f': BEA[3], 'p': COR[3]})


def small_waves(cv):
    foam(cv, [(272, 115, 2.5), (277, 113.5, 3.4), (283, 112.5, 4), (289, 112.5, 3.2), (294, 113.5, 2.3), (301, 114, 1.8)])
    white = {'w': CREAM, 's': SEA[7], 'a': SEA[5]}
    cv.art(12, 122, [
        '.........www............',
        '....ww..wwwww..www......',
        '..wwwwwwwwwwwwwwwwww....',
        '.wwwwwwsswwwwwsswwwwwww.',
        'sswwsssssswwwssssswwssss',
        '...ss....sss....ss......'], white)
    cv.art(86, 126, [
        '.......ww......',
        '...ww.wwwww....',
        '..wwwwwwwwwww..',
        '.sswwssswwsssss',
        '...ss...sss....'], white)
    for x, y in ((263, 96), (300, 103)):
        cv.art(x, y, ['...www......', '.wwwwwww....', 'wwsaaaawwwww', '...aaaaaa...'], white)


# ---------------------------------------------------------------- 오리
HX, HY = 178, 71                        # 머리 가운데
GLOSS = {'a': YEL[5], 'w': YEL[6]}


def edge(x, y, k):
    return OUT if x + y < 262 else INK


def rubber(n, dark=0.0):
    return step(YEL, (-.42, -.08, .28, .74), lit(n) - dark)


def water_line(x):
    return min(128.9, 129.2 - ((x - 195) / 53) ** 2 * 8)


def body_shape():
    m = layer()
    m.poly(spline([(150, 98), (142, 108), (143, 122), (158, 135), (192, 141), (222, 136), (238, 123),
                   (246, 108), (250, 95), (251, 85), (246, 86), (240, 93), (231, 99), (217, 101), (202, 95), (174, 88)]), 1)
    return inflate(m)


def wing(duck):
    """깃 셋을 겹친 날개. 위는 볕, 아래는 그늘이고 깃 끝은 뒤로 들려 있다"""
    duck.art(188, 100, [
        '.........................................llllllll',
        '................................llllllllllllllyyyyd',
        '........llllllllllllllllllllllllllllllllllyyyyyyaado',
        '.....llllllllllllllllllllllllllllllllllyyyyaaaaaaado',
        '....lllllllllllllllllllllllllllllllyyyyyaaaaaaadddo',
        '..alllllllllllllllllllllllllllllyyyyyaaaaaadddddooo',
        '..alllllllllllllllllllllllllyyyyyaaaadddddddddoo',
        '..alllllllllllllllllllllyyyyyyaddddddoooooooooodo',
        '..olllllllllllllllllyyyyyooddddooooooooooyyyyyado',
        '..oyllllllllllllyyyaaaoooooaaaaaaaaayyyyyyyaaaado',
        '..oyyyyyyyyyyyyyyyyyyyyaaaayyyyyyyyyyyaaaaaaaaado',
        '..oyyyyyyyyyyyyyyyyyyyaaaaaaaaaaaaaaaaaaaaaddddo',
        '...oyyyyyyyyyyyyyyyyaaaaaaaaaaaaaaaaoodddddooo',
        '...oyyyyyyyyyyyyyyaaaaaaaaaaaaoodddddddooo',
        '....oyyyyyyyyyyaaaaaaaaaodddddddoooooooodo',
        '....oaaaaaaaaaaaaaooooooooooooaaaaaaaaaado',
        '.....oaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaado',
        '......ooaaaaaaaaaaaaaaaaaaaaaaoooooaaaaado',
        '........oooaaaaaaaaaooooooooooooooooddddo',
        '...........oooooooooooooooooddddddddoo',
        '...............dddddddddddddoooooo',
        '.................ooooooooooo'], {'l': YEL[4], 'y': YEL[3], 'a': YEL[2], 'o': YEL[1], 'd': YEL[0]})


def duck_body(cv, shape):
    duck = layer()
    for (x, y), n in shape.items():
        if y <= water_line(x):
            under = 1.05 if ((x - 183) / 34) ** 2 + ((y - 78) / 26) ** 2 < 1 else .62 if ((x - 190) / 35) ** 2 + ((y - 80) / 28) ** 2 < 1 else 0      # 머리 그림자
            k = rubber(n, under)
            duck.dot(x, y, BNC if n[0] > .8 + max(0, 104 - y) * .02 and n[1] > .12 else YEL[1] if under and k == YEL[0] else k)
    wing(duck)
    for x in range(150, 244):               # 물에서 올라온 빛
        w = floor(water_line(x))
        for j, on in ((0, 1), (1, 1), (2, sin(x / 5.6) > -.45), (3, sin(x / 5.6) > .6)):
            if on and duck.get(x, w - j) in YEL:
                duck.dot(x, w - j, BNC)
    tidy(duck, 2)
    duck.art(150, 104, ['...aaaaa', '.aawwwa.', 'aawwaa..', 'awaa....', 'aaa.....', '.a......'], GLOSS)
    duck.outline(edge)
    cv.paste(0, 0, duck)
    return duck


def duck_in_water(cv, shape, duck):
    for (x, y), n in shape.items():         # 물에 잠긴 몸
        d = y - water_line(x)
        if d > 0:
            cv.dot(x + 3 + round(1.4 * sin(y * 1.1)), y, step(SUB, (.12, .4, .7), 1 - d / 14 + lit(n) * .25))
    # 퍼지는 물결
    for rx, ry, gaps in ((60, 16, ((150, 158), (222, 226))), (76, 22, ((132, 146), (188, 193), (246, 262))), (92, 28, ((104, 158), (212, 218), (240, 288)))):
        for x in range(195 - rx, 196 + rx):
            t = (x - 195) / rx
            y = round(118 + ry * sqrt(max(0, 1 - t * t)))
            if y > crest(x) + 4 and abs(t) < .93 and not any(a <= x <= b for a, b in gaps):
                for j in range(2 if abs(t) < .5 and all(abs(x - q) > 4 for g in gaps for q in g) else 1):
                    k = cv.get(x, y + j)
                    cv.dot(x, y + j, LIGHT.get(k, k))
    for x in range(142, 250):               # 몸에 닿은 물가
        w = floor(water_line(x)) + 1
        if duck.get(x, w - 1) or duck.get(x, w - 2):
            g = sin(x / 5.2 + .8) + .5 * sin(x / 2.9)
            cv.dot(x, w, CREAM if g > -.2 else SEA[7])
            cv.dot(x, w + 1, SEA[7] if g > .3 else SEA[6] if g > -.7 else None)
    foam(cv, [(161, 129.4, 1.5), (158, 128.8, 1.9), (154.5, 127.7, 2.4), (150, 126, 3), (128.5, 123.6, 1.5),
              (133, 122.8, 2.3), (144, 123.4, 3.8), (138.5, 121.8, 3.4)], False)
    foam(cv, [(231, 126.6, 1.6), (235, 125, 2.3), (262, 118, 1.4), (258, 117.6, 2), (253, 117.8, 2.6), (240, 122.6, 3), (243.5, 121, 2.6), (247.5, 119, 3.5)], False)
    sweep(cv, 4, 126, H)
    sweep(cv, 4, 119, 136, 230, W)


def head():
    c = layer()
    for (x, y), n in ball(HX, HY, 32, 30).items():
        c.dot(x, y, YEL[2] if n[1] > .93 and n[0] < .34 else YEL[1] if n[1] > .86 and n[0] < .5 else rubber(n))
    tidy(c, 2)
    c.art(155, 47, ['.......aaaaa.', '....aaawwwwaa', '..aaawwwwaaa.', '.aawwwaaa....', '.awwaaa......', 'aawaa........', 'aaaa.........', '.aa..........'], GLOSS)
    c.art(172, 45, ['.aaa.', 'awwaa', '.aaa.'], GLOSS)
    c.outline(edge)
    return c


def headband():
    """머리띠를 머리 뒤로 갈 왼쪽과 앞에 올 오른쪽으로 나눠 준다"""
    band = layer()
    for y in range(20, 74):
        for x in range(130, 226):
            dx, dy = x + .5 - HX - 3, y + .5 - HY - 1
            q = hypot(dx / 38, dy / 37.5)
            if q > 1 or hypot(dx / 31, dy / 31) < 1:
                continue
            if q > .91 or x < 168:
                shine = .945 < q < .975 and -.99 < dx / 38 < -.1 and dy < 0
                k = SAN[2] if shine else step(COR, (-.6, -.2, .3, .74), (dx * SUN[0] + dy * SUN[1]) / 37)
            else:
                k = NAV[2] if q > .87 else NAV[1]
            if x >= 200 and 46 <= y < 60 and q > .87:       # 길이 조절쇠
                s = x + y * .75
                k = INK if y in (46, 52) else COR[2] if y > 52 else NAV[3] if s < 243 else CLO[2] if s < 245.5 else NAV[3] if s < 248 else NAV[2]
            band.dot(x, y, k)
    band.outline(INK)
    back, front = layer(), layer()
    back.shade(0, 0, HX, H, lambda x, y, c: band.px[y][x])
    front.shade(HX, 0, W, H, lambda x, y, c: band.px[y][x])
    return back, front


def far_cup(cv):
    c = layer()
    c.ellipse(148, 74, 8, 14.5, lambda x, y, dx, dy: NAV[1] if dx > -.42 else step(COR[1:], (.16, .4, .8), .5 - dy * .5))
    c.outline(INK)
    cv.paste(0, 0, c)


def near_cup(cv):
    c = layer()
    c.ellipse(205, 74, 10, 18, lambda x, y, dx, dy: step(NAV, (.25, .6, .93), .5 - dx * .3 - dy * .5))
    for i in range(6):
        c.ellipse(210 + i, 74, 9.5, 16, lambda x, y, dx, dy: step(COR, (.1, .35, .72, .95), .5 - dy * .55))
    c.ellipse(216, 74, 9.5, 16, lambda x, y, dx, dy: COR[4] if dx + dy < 0 else COR[1])
    c.ellipse(216, 74, 8.2, 14.4, lambda x, y, dx, dy: COR[2] if dx + dy < .3 else COR[1])
    c.ellipse(216.5, 74, 5.6, 10, lambda x, y, dx, dy: MET[2] if dx + dy < -.2 else MET[1] if dx + dy < .6 else MET[0])
    c.ellipse(216.5, 74, 4.2, 8, lambda x, y, dx, dy: SEA[6] if dx + dy < .2 else SEA[4])
    c.outline(INK)
    cv.paste(0, 0, c)


def face(cv, hd):
    eye = {'K': NAV[0], 'B': NAV[2], 'C': SEA[6], 'W': CREAM}
    cv.art(177, 62, [
        '...KKKK...',
        '..KKKKKK..',
        '.KKWWWKKK.',
        '.KWWWWWKKK',
        'KKWWWWWKKK',
        'KKWWWWWKKK',
        'KKKWWWKKKK',
        'KKKKKKKKKK',
        'KKKKKKKWKK',
        'KKKKKKKKKK',
        '.KKBBBBKK.',
        '.KBBCCBBK.',
        '..KBCCBK..',
        '...KKKK...'], eye)
    cv.art(151, 63, [
        '...KKK..',
        '..KKKKK.',
        '.KWWWKKK',
        '.WWWWKKK',
        'KWWWWKKK',
        'KWWWKKKK',
        'KKKKKKKK',
        'KKKKKKKK',
        'KKKKKWKK',
        '.KKKKKKK',
        '.KBBBKK.',
        '..BCCBK.',
        '...KKK..'], eye)
    for cheek in ((190, 81, 4.6, 2.8), (150.5, 80.5, 3.4, 2.6)):
        cv.ellipse(*cheek, lambda x, y, dx, dy: COR[3] if hd.get(x, y) in YEL else None)
    cv.art(150, 77, [
        '..........oooooo............',
        '.......ooolhhhlloo..........',
        '.....oolllhhhhllmmoo........',
        '...oollllllddllmmmddooo.....',
        '.oolllllllllmmmmmmmmmmdooo..',
        'ohhllllllmmmmmmmmmmmmmdddddo',
        'ohllllmmmmmmmmmmmmmmmdddddo.',
        '.ommmmmmmmdddmmmmmdddddddo..',
        '..oodddddoooooooddddddooo...',
        '...ooooooRRRRRRRooooooRo....',
        '....oRRRRRRRRRRRRRRRRRo.....',
        '.....oRRRRTTTTTTRRRRRo......',
        '.....omRRTTTTTTTTRRmdo......',
        '......olmmmmmmmmmmmdo.......',
        '.......oomllmmmmddoo........',
        '.........ooooooooo..........'], {'o': BEA[0], 'd': BEA[1], 'm': BEA[2], 'l': BEA[3], 'h': BEA[4], 'R': COR[0], 'T': COR[2]})


def big_duck(cv):
    shape, hd, (back, front) = body_shape(), head(), headband()
    duck_in_water(cv, shape, duck_body(cv, shape))
    cv.paste(0, 0, back)
    far_cup(cv)
    cv.paste(0, 0, hd)
    cv.paste(0, 0, front)
    near_cup(cv)
    face(cv, hd)


def sparkles(cv):
    for x, y, r in ((223, 61, 3), (60, 130, 2), (96, 134, 1), (28, 137, 1), (284, 124, 2), (308, 131, 1), (118, 142, 1)):
        for i in range(-r, r + 1):
            c = SEA[7] if abs(i) == r > 1 else CREAM
            cv.dot(x + i, y, c)
            cv.dot(x, y + i, c)


# ---------------------------------------------------------------- 뒤에서 앞으로
cv = Canvas(W, H)
for draw in (sky, clouds, far_sea, island, far_ripples, sailboat, gulls, beach, forest):
    draw(cv)
for spot in ((25, 96.5, 11, 1.6, SAN[1]), (22, 96.5, 7, 1.1, SAN[0]), (46, 102.5, 11, 1.6, SAN[0])):
    shadow(cv, *spot)
palm(cv, 14, 96, 2, 10, 50, 5, FRONDS[1:])
palm(cv, 34, 102, 34, 46, 34, 6, FRONDS)
for draw in (beach_things, swell, duckling, small_waves, big_duck, sparkles):
    draw(cv)
save('wave', cv)
