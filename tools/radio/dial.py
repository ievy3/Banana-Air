from pixart import *
from random import Random

# 색은 모두 어두운 쪽에서 밝은 쪽으로
WALL = ramp(0x241B1A, 0x30221F, 0x3F2B25, 0x55382C, 0x704A34, 0x936140, 0xBB8150)
WOOD = ramp(0x26131A, 0x46201F, 0x6E3122, 0x9C4A28, 0xC96F35, 0xEE9F55, 0xFFD592)     # 라디오 몸통, 커피
IVORY = ramp(0x8A5A48, 0xBC8A66, 0xE0B98C, 0xF7DDB4, 0xFFEED6)                         # 도자기, 손잡이
CLOTH = ramp(0x5E3A2C, 0x865432, 0xB0783F, 0xD8A052, 0xF3C878)                         # 스피커 천
DIAL = ramp(0x1D3B38, 0x3C6C5C, 0x74AF8C, 0xB3DDBB, 0xEAF9D6)
DUSK = ramp(0x161A2E, 0x1F2946, 0x2B3D60, 0x3E5A7E, 0x5D809C, 0x92B2BA)                # 비 오는 저녁
LAMP = ramp(0x8E3A26, 0xC9592E, 0xF38B45, 0xFFB565, 0xFFDD94, 0xFFF8D8)
BAR = ramp(0x34201F, 0x4C2B26, 0x6C3B2B, 0x935337, 0xBF7A48, 0xE5AC68)                 # 탁자
PLANK = WALL[:4] + ramp(0x624130) + WALL[4:5] + ramp(0x815539) + WALL[5:6]             # 벽널: 등불 가까이는 단계를 더 촘촘히
JACKET = DUSK[1:3] + ramp(0x35496C) + DUSK[3:4] + ramp(0x4B6A8A) + DUSK[4:]            # 음반 재킷
VARNISH = ramp(0x43433B) + DIAL[1:3]                                                   # 니스에 비친 다이얼 빛
RED, PEACH, CAT = rgb(0xE8503A), rgb(0xFFA080), rgb(0x2A1C27)

LX, LY = 279, 42                          # 전등갓 아랫단의 가운데
WX0, WY0, WX1, WY1 = 8, 10, 112, 100      # 유리창
RX0, RY0, RX1, RY1 = 94, 47, 222, 130     # 라디오
DROPS = ((15, 16, 7), (31, 28, 5), (72, 13, 7), (98, 27, 6), (66, 52, 5), (88, 54, 4), (51, 62, 4))   # 유리에 맺힌 물방울: x, y, 꼬리 길이


def layer():
    return Canvas(320, 160, None)


def step(colors, i):
    return colors[max(0, min(len(colors) - 1, i))]


def settle(cv, colors):
    """다른 물체에 잘려 한 칸만 남은 무늬를 옆 칸 색으로 덮는다"""
    old = [row[:] for row in cv.px]
    for y in range(1, cv.h - 1):
        for x in range(1, cv.w - 1):
            c = old[y][x]
            if c in colors and sum(row[x - 1:x + 2].count(c) for row in old[y - 1:y + 2]) == 1:
                cv.dot(x, y, next((k for k in (old[y][x - 1], old[y][x + 1]) if k in colors), None))


def shift(colors, c, by):
    return step(colors, colors.index(c) + by)


def rounded(x, y, x0, y0, x1, y1, rt, rb):
    """둥근 네모(위 모서리 rt, 아래 rb) 안쪽으로 들어간 깊이와 바깥을 향한 방향"""
    px, py = x + .5, y + .5
    for top, r, cy in ((1, rt, y0 + rt), (0, rb, y1 - rb)):
        if (py < cy) if top else (py > cy):
            for cx, s in ((x0 + r, -1), (x1 - r, 1)):
                if (px - cx) * s > 0:
                    vx, vy = px - cx, py - cy
                    h = hypot(vx, vy) or 1
                    return r - h, vx / h, vy / h
    return min((px - x0, -1, 0), (x1 - px, 1, 0), (py - y0, 0, -1), (y1 - py, 0, 1))


def wall(cv):
    lean = (0, 0, 0, 0, 0, 10, 6, 3, -3, 3, -2, 2, 0)      # 널마다 조금씩 다르게 빛을 받는다

    def light(x, y):
        around = hypot(x - LX, (y - 36) * 1.1) - 46
        cone = abs(x + .5 - LX) - 27 - (y - 43) * .5         # 갓 아래로 퍼지는 빛
        if y > 43 and cone < min(9, (y - 43) * .4):
            return 7 if cone < 0 else 6
        near = max(0, 1 - abs(around - cone + 16) / 30)
        d = min(around, cone - 16) - near * near * 7.5 + lean[(x + 8) // 27]
        return 5 if d < 0 else 4 if d < 20 else 3 if d < 48 else 2 if d < 82 else 1

    def plank(x, y, _):
        if (x - (9 if x < 60 and y > 107 else 19)) % 27:
            return PLANK[light(x, y)]
        i = min(light(x - 1, y), light(x + 1, y))            # 틈은 양옆 널보다 늘 어둡다
        return PLANK[i - 1 - (i > 5)]
    cv.shade(0, 0, 320, 120, plank)
    cv.rect(0, 0, 320, 3, WALL[0])


def city(rnd):
    v = Canvas(320, 160, DUSK[1])
    sky = [(10, .2), (24, 1), (51, 2), (64, 3), (80, 3.9)]
    drift = lambda x: 1.6 * sin(x / 9 + 1) + .8 * sin(x / 4.3)          # 비구름의 가장자리
    v.shade(0, 0, 120, 110, lambda x, y, _: pick(DUSK[1:5], (profile(sky, y + drift(x) * (y < 58)) + (((x + y) % 2) * .16 - .08) * (y < 58)) / 4))
    hill = [(0, 74), (12, 69), (19, 65), (25, 63), (32, 59), (38, 57), (47, 57), (53, 59), (58, 62), (66, 64), (76, 67), (96, 70), (120, 74)]
    v.shade(0, 0, 120, 110, lambda x, y, _: DUSK[2 if y < 69 + drift(x) * .5 else 3] if y >= profile(hill, x) else None)
    v.line(41, 45, 33, 59, DUSK[2]); v.line(43, 45, 51, 59, DUSK[2])      # 철탑을 잡아 주는 줄
    v.art(39, 34, ['...r...', '...r...', '...a...', '...a...', '...aa..', '...a...', '.aaa...', '...a...', '..aaa..', '..aaa..', '..aaa..', '..aoa..',
                   '..aoa..', '..aaa..', '..aoa..', '..aoa..', '..aaa..', '..apa..', '..apa..', '..aaa..', '..apa..', '..apa..', '..aaa..', '.aaaaa.'],
          {'a': DUSK[1], 'o': DUSK[2], 'p': DUSK[3], 'r': RED})       # 작은 송신 철탑
    # 먼 지붕
    for x, y, w, h in ((8, 84, 26, 40), (34, 78, 14, 40), (48, 82, 12, 40), (62, 75, 15, 40), (77, 79, 34, 40), (37, 74, 5, 4), (65, 71, 6, 4), (86, 75, 2, 4)):
        v.rect(x, y, w, h, DUSK[2])
    for x, y in ((37, 81), (42, 81), (65, 78), (69, 78), (80, 80)):
        v.rect(x, y, 2, 3, LAMP[2])
    # 가까운 지붕
    v.rect(8, 91, 32, 40, DUSK[1])
    v.poly([(36, 92), (43, 86), (54, 86), (61, 92)], DUSK[0]); v.rect(38, 92, 21, 20, DUSK[1])
    v.poly([(62, 88), (68, 82), (92, 82), (99, 88)], DUSK[0]); v.rect(64, 88, 33, 20, DUSK[1]); v.rect(72, 78, 3, 5, DUSK[0])
    for x, y in ((68, 90), (75, 90), (85, 90)):
        v.rect(x, y, 4, 5, LAMP[3]); v.rect(x, y, 4, 1, LAMP[2])
    rain(v, rnd)
    for x, y, n in DROPS:
        for k in range(n):
            v.dot(x, y + k, shift(DUSK, v.get(x, y + k), 1))
        v.rect(x, y + n, 2, 3, DUSK[4]); v.rect(x, y + n, 1, 2, DUSK[5])
    return v


def rain(v, rnd):
    """빗줄기는 지나는 곳보다 한 단계 밝다. 물방울, 고양이, 다른 빗줄기와 겹치지 않게 놓는다"""
    taken = {(x + i, y + k) for x, y, n in DROPS for k in range(-4, n + 6) for i in range(-3, 5)}
    taken.update((x, y) for x in range(12, 38) for y in range(62, 84))
    drawn = []
    for _ in range(260):
        x, y, n = rnd.randrange(10, 114), rnd.randrange(8, 88), rnd.choice((6, 6, 9))
        cells = [(x - k // 3, y + k) for k in range(n)]
        flat = v.get(x, y) in DUSK[1:5] and all(v.get(p + i, q) == v.get(x, y) for p, q in cells for i in (-1, 0, 1))
        if flat and all((p + i, q) not in taken for p, q in cells for i in range(-6, 7)):
            taken.update(cells)
            drawn.extend(cells)
    for p in drawn:
        v.dot(*p, shift(DUSK, v.get(*p), 1))


def window(cv, rnd):
    v = city(rnd)
    w, h = WX1 - WX0, WY1 - WY0
    cv.rect(WX0 - 5, WY0 - 5, w + 10, h + 5, WALL[2])
    cv.rect(WX0 - 5, WY0 - 5, w + 10, 1, WALL[3])
    cv.rect(WX1 + 4, WY0 - 5, 1, h + 5, WALL[4])
    cv.rect(WX0 - 1, WY0 - 1, w + 2, h + 1, WALL[0])
    cv.shade(WX0, WY0, WX1, WY1, lambda x, y, _: v.px[y][x])
    cv.rect(58, WY0, 4, h, WALL[1]); cv.rect(61, WY0, 1, h, WALL[3])
    cv.rect(WX0, 42, w, 3, WALL[1]); cv.rect(WX0, 42, w, 1, WALL[3])
    cv.rect(0, WY1, WX1 + 9, 2, WALL[4]); cv.rect(0, WY1 + 2, WX1 + 9, 4, WALL[3]); cv.rect(0, WY1 + 6, WX1 + 9, 2, WALL[0])


def counter(cv, rnd, rows):
    def light(x, y):
        d = hypot(x - 258, (y - 136) * 4) + rows[(y - 118) // 2]
        return 5 if d < 40 else 4 if d < 74 else 3 if d < 122 else 2 if d < 196 else 1

    def top(x, y, _):
        return BAR[0] if y == 118 else step(BAR, light(x, y) + (y == 149))

    def front(x, y, _):
        d = abs(x - 258) + (y - 150) * 9
        return WALL[0 if y > 155 else 4 if d < 48 else 3 if d < 96 else 2 if d < 170 else 1]
    cv.shade(0, 118, 320, 150, top)
    cv.shade(0, 150, 320, 160, front)
    grain = [(rnd.randrange(0, 316), rnd.randrange(121, 148), rnd.randrange(7, 24)) for _ in range(46)]
    darken(cv, {(x + i, y) for x, y, n in grain for i in range(n)}, 1, 0)


def darken(cv, cells, by, floor_):
    """탁자 위의 칸만 by단계 어둡게. floor_보다 어두워지지는 않는다"""
    for x, y in cells:
        c = cv.get(x, y)
        if c in BAR:
            cv.dot(x, y, BAR[max(floor_, BAR.index(c) - by)])


def lamp(cv):
    g = layer()
    g.rect(LX, 0, 1, 12, WOOD[0])
    g.art(LX - 4, 11, ['...aba...', '..abcba..', '..bbcbb..', '.bbbcbbb.'], {'a': IVORY[0], 'b': IVORY[1], 'c': IVORY[3]})

    def glass(x, y, dx, dy):
        if y >= LY:
            return None
        half = sqrt(max(0, 1 - ((y + .5 - LY) / 27) ** 2)) * 27
        rib = next((k for k in (0, .36, .70) if abs(abs(x - LX) - half * k) < .5 and (y > 16 or k == 0)), None)     # 유리 조각 사이의 살
        i = max(0, min(4, floor(5.2 - hypot(dx, dy + .12) * 4.6))) - (y == 35) - (rib is not None)
        return LAMP[0 if rib == .70 else max(0, i)]
    g.ellipse(LX + .5, LY, 27, 27, glass)
    g.rect(LX - 27, 41, 55, 1, IVORY[2]); g.rect(LX - 22, 41, 45, 1, IVORY[3]); g.rect(LX - 11, 41, 23, 1, IVORY[4])
    g.rect(LX - 27, 42, 55, 1, IVORY[1]); g.rect(LX - 14, 42, 29, 1, IVORY[2])
    for k in range(-4, 5):                # 물결 모양 유리 단
        g.art(LX + k * 6 - 3, 43, ['abbbbba', '.abbba.', '..aaa..'], {'a': LAMP[2], 'b': LAMP[4]})
    g.ellipse(LX + .5, 46, 7, 5, lambda x, y, dx, dy: None if y < 43 else LAMP[4] if hypot(dx, dy) > .8 and y > 46 else LAMP[5])
    cv.paste(0, 0, g)


def radio_shadow(cv, rows):
    """등불 반대쪽으로 지는 그림자와, 니스 칠에 번져 비친 다이얼 빛"""
    for y in range(126, 141):
        a = 62 + abs(y - 130) * 2.6 + rows[y // 2 % 30] * .5
        b = 222 if y < 133 else 216 - (y - 133) * 4 + rows[y // 2 % 30] * .5
        for x in range(round(a), round(b)):
            if cv.get(x, y) in BAR:
                cv.dot(x, y, BAR[1] if y > 126 else BAR[0])
        for x in range(0, 110):
            cv.dot(x, y, BAR[1] if cv.get(x, y) == BAR[2] else None)
    for tone, spans in ((0, ((134, 141, 177), (135, 131, 187), (136, 137, 183), (137, 129, 181), (138, 134, 188), (139, 139, 180), (140, 135, 179), (141, 146, 170))),
                        (1, ((135, 136, 182), (137, 133, 169), (138, 146, 183), (140, 141, 173))),
                        (2, ((135, 143, 174), (137, 140, 159), (138, 153, 173), (140, 150, 163)))):      # 옅은 번짐 위에 끝이 흐려지는 물결
        for y, a, b in spans:
            cv.rect(a, y, b - a, 1, VARNISH[tone])
    for x, y in ((167, 135), (166, 137), (166, 138), (165, 140)):
        cv.rect(x, y, 2, 1, LAMP[0])
    for x, y, n in ((111, 135, 9), (113, 136, 8), (110, 137, 7), (194, 135, 9), (196, 136, 7)):      # 손잡이
        cv.rect(x, y, n, 1, BAR[2])


def radio_body(g, rows):
    bands = (.2, .9, .5, 0, -.5, -1.1, -1.7)      # 테두리의 둥근 단면, 바깥에서 안으로

    def body(x, y, _):
        d, nx, ny = rounded(x, y, RX0, RY0, RX1, RY1, 21, 6)
        if d <= 0:
            return None
        if d < 7 and ny > .7:
            return WOOD[(1, 2, 2, 1, 1, 1, 1)[int(d)]]
        if ny < -.9 and int(d) in (1, 2) and x < (134, 122)[int(d) - 1]:
            return WOOD[5]                # 등불에서 먼 쪽은 덜 밝다
        if d < 7:
            k = max(0, min(5.99, d - .5))
            band = bands[int(k)] + (bands[int(k) + 1] - bands[int(k)]) * (k % 1)
            return WOOD[max(1, min(6, round(3.1 + (nx * .45 - ny * .89) * 2.4 + band)))]
        if d < 8:
            return WOOD[0]
        return WOOD[3 if x + rows[(y - 40) // 2] > 150 else 2]
    g.shade(RX0, RY0, RX1, RY1, body)
    for _ in range(3):                    # 모서리에서 띠가 꺾이며 남는 외톨이 칸을 정리
        for bx in (RX0, RX1 - 22):
            old = [row[:] for row in g.px]
            for y in range(RY0, RY0 + 23):
                for x in range(bx, bx + 22):
                    c = old[y][x]
                    if c is None or c == WOOD[0]:
                        continue
                    ring = [old[y + j][x + i] for i in (-1, 0, 1) for j in (-1, 0, 1) if i or j]
                    if [old[y + 1][x], old[y - 1][x], old[y][x + 1], old[y][x - 1]].count(c) < 2:
                        best = max((k for k in ring if k and k != WOOD[0]), key=ring.count)
                        if ring.count(best) > ring.count(c):
                            g.dot(x, y, best)
    for x, y, n in ((104, 97, 15), (108, 98, 7), (110, 121, 24), (127, 97, 14), (152, 97, 25), (156, 121, 33), (192, 97, 17), (198, 98, 7)):
        g.rect(x, y, n, 1, WOOD[2 if x >= 150 else 1])
    g.rect(102, 122, 112, 1, WOOD[3]); g.rect(146, 122, 68, 1, WOOD[4])
    for x in (104, 197):
        g.rect(x, 130, 15, 3, WOOD[0]); g.rect(x + 1, 130, 13, 1, WOOD[1])


def speaker(g):
    """안쪽 진공관 불빛이 비치는 천과 햇살 모양 살"""
    fx, fy = 158, 96
    glow = (16, 24, 33, 99)

    def cloth(x, y, _):
        d, nx, ny = rounded(x, y, 105, 57, 211, 95, 12, 2)
        if d <= 0:
            return None
        if d < 1:
            return IVORY[1 if ny < 0 or nx < 0 else 3]
        if d < 2:
            return WOOD[0]
        px, py = x + .5 - fx, fy - y - .5
        h = hypot(px / 1.3, py)
        if h < 10.4:
            return LAMP[5] if h < 5 else LAMP[4] if h < 9 else WOOD[1]
        for k in (0, .5, 1, 2):
            q = (abs(px) - k * py) / hypot(1, k)
            if abs(q) < 1.5:
                s = -q if k >= 1 or px < 0 else q
                return WOOD[5 if s > (.4 if k else 0) else 3 if s > -.6 else 2]
        u = (x + y // 2 % 2 * 2) % 4
        thread = y % 2 and u < 2
        if thread:                        # 실 한 올은 늘 두 칸
            h = hypot((x - u + 1 - fx) / 1.3, py)
        i = next(k for k in range(4) if h < glow[k])
        return CLOTH[4 - i - (thread and h > glow[i] - 3.5 and i < 3)]
    g.shade(100, 50, 220, 96, cloth)
    settle(g, CLOTH)


def dial(g):
    def face(x, y, _):
        d, nx, ny = rounded(x, y, 129, 99, 187, 120, 3, 3)
        if d <= 0:
            return None
        lit = ny < 0 or nx > 0
        if d < 3:
            return IVORY[3 if lit else 1] if d < 2 else DIAL[0 if lit else 1]
        h = (abs(x + .5 - 158) / 27) ** 3 + (abs(y + .5 - 109.5) / 8.6) ** 3
        return DIAL[4 if h < .42 else 3 if h < .98 else 2]
    g.shade(129, 99, 187, 120, face)
    for i, x in enumerate(range(134, 184, 3)):
        g.rect(x, 103, 1, 3 if i % 4 else 5, DIAL[1])
        if i % 2 == 0:
            g.rect(x, 114, 1, 2, DIAL[1])
    g.rect(167, 102, 1, 15, RED); g.rect(168, 102, 1, 15, PEACH)


def knob(g, cx, lean):
    cy = 109.5
    g.ellipse(cx - 1.5, cy + 2, 9.4, 9.4, WOOD[1])
    g.ellipse(cx, cy, 9.4, 9.4, lambda x, y, dx, dy: IVORY[0 if dy - dx * .5 > .35 else 1])
    g.ellipse(cx, cy, 7.8, 7.8, IVORY[2])
    g.ellipse(cx + 1, cy - 1, 6.7, 6.7, IVORY[3])
    g.ellipse(cx + 1.5, cy - 1.5, 5.2, 5.2, IVORY[4])
    g.ellipse(cx + .5, cy - .5, 5.2, 5.2, IVORY[3])
    for k in range(1, 7):
        g.dot(floor(cx) - k * lean, floor(cy) - k, WOOD[2])


def radio(cv, rnd, rows):
    radio_shadow(cv, rows)
    g = layer()
    radio_body(g, [rnd.choice((-14, -6, 0, 7, 13)) for _ in range(50)])
    speaker(g)
    dial(g)
    knob(g, 116.5, 1)
    knob(g, 199.5, 0)
    g.outline(WOOD[0])
    cv.paste(0, 0, g)


def cup(cv):
    cx = 250
    darken(cv, [(x, y) for y in range(133, 142) for x in range(222 + (y - 133), 268) if ((x - 246) / 25) ** 2 + ((y - 136.5) / 5) ** 2 < 1], 2, 1)
    saucer = layer()
    saucer.ellipse(cx, 134, 24, 5.5, IVORY[1])
    saucer.ellipse(cx, 133, 24, 5.5, lambda x, y, dx, dy: IVORY[4 if dx > .3 and dx * dx + dy * dy > .75 else 3 if dx > -.3 else 2])
    saucer.ellipse(cx, 133, 14, 3, IVORY[2])
    saucer.ellipse(cx - 4, 133, 12, 2.5, IVORY[1])
    saucer.outline(WOOD[1])
    cv.paste(0, 0, saucer)

    g = layer()
    half = lambda y: 15 * sqrt(max(0, 1 - ((y + .5 - 112) / 20) ** 2))

    def bowl(x, y, _):
        u = (x + .5 - cx) / half(y)       # 빛의 경계가 잔의 곡선을 따라 좁아진다
        return IVORY[2 if u > .9 else 4 if u > .45 else 3 if u > -.2 else 2 if u > -.68 else 1] if abs(u) <= 1 else None
    g.art(261, 113, ['aaaaaaaa....', '..aaaaaaaa..', '.......aaab.', '........aab.', '.........bb.', '.........bb.', '.........bc.', '........bbc.', '........bc..',
                     '.....bbbcc..', '.cccccccc...', '.cccccc.....'], {'a': IVORY[4], 'b': IVORY[3], 'c': IVORY[2]})
    g.shade(cx - 15, 112, cx + 15, 130, bowl)
    g.art(cx - 7, 130, ['bbccccddddcc..', '.bbccccddddc..'], {'b': IVORY[1], 'c': IVORY[2], 'd': IVORY[3]})
    for x in range(cx - 15, cx + 15):     # 잔의 둥근 면을 따라 도는 무늬
        y = 117 + round(3 * sqrt(1 - ((x + .5 - cx) / 15) ** 2))
        for j in (0, 1, 3):
            if abs(x + .5 - cx) <= half(y + j):
                g.dot(x, y + j, IVORY[1] if j == 3 else LAMP[1 if x < cx - 6 else 2 if x < cx + 7 else 3])
    g.ellipse(cx, 112, 15, 4, IVORY[4])
    g.ellipse(cx, 112.5, 13, 3, WOOD[1])
    g.ellipse(cx + 1, 113.2, 11, 2.2, WOOD[2])
    g.rect(cx + 3, 113, 6, 1, WOOD[4])
    g.outline(lambda x, y, _: IVORY[0] if saucer.get(x, y) in IVORY else WOOD[1])
    cv.paste(0, 0, g)


def steam(cv, x0, wave, bottom, top, length, phase, widest, brightest):
    for y in range(top, bottom):
        t = (bottom - y) / (bottom - top)
        x = x0 + wave * (.6 + t * .5) * sin((bottom - y) / length + phase) + t * 2
        w = 1 if t > .84 or t < .06 else widest if .27 < t < .6 else 2
        cv.rect(round(x) - 1, y, w, 1, IVORY[min(brightest, 4 if t < .4 else 3 if t < .66 else 2 if t < .86 else 1)])


def beans(g, x0, top):
    """병 속 커피콩. 방향이 다른 콩을 아래부터 손으로 쌓고, 콩마다 어두운 테두리로 떼어 놓는다"""
    lying, creased, small = ('.hhh.', 'hmmmm', '.mmm.'), ('.hhh.', 'mssmm', '.mmm.'), ('hhm', 'mmm')
    rising, upright = ('..hh.', '.hhmm', 'hmmm.', '.mm..'), ('.hh.', 'hhmm', 'mmmm', '.mm.')
    pile = ((small, 5, 22), (lying, 0, 20), (rising, 6, 18), (lying, 11, 20), (upright, -2, 15), (creased, 3, 15), (small, 10, 16), (rising, 13, 14),
            (rising, 0, 10), (lying, 7, 12), (upright, 12, 10), (small, 5, 10), (lying, -2, 7), (upright, 4, 6), (rising, 9, 7), (lying, 14, 6),
            (creased, 0, 3), (rising, 6, 2), (lying, 11, 3), (small, 2, 0), (small, 9, -1), (small, 14, 0))
    for shape, x, y in pile:
        one = Canvas(7, 6, None)
        one.art(1, 1, shape, {'h': WOOD[3 if y < 12 else 2], 'm': WOOD[2], 's': WOOD[1]})
        one.outline(WOOD[1])
        g.paste(x0 + x - 1, top + y - 1, one)


def jar(cv, x0, y0, x1, y1, coffee):
    g = layer()
    top = y0 + 9

    def glass(x, y, _):
        d, nx, ny = rounded(x, y, x0, y0, x1, y1, 6, 3)
        if d <= 0:
            return None
        if d < 1 and (ny < -.3 or nx < 0):
            return IVORY[1]
        if coffee:
            return WALL[4] if d < 2 or y < top + (abs(x - x0 - 9) > 4) else WOOD[1]
        heap = y0 + 10 + round(abs(x - (x0 + x1) / 2 + 3) * .22)
        if d < 2 or y < heap:
            return WALL[4]
        return IVORY[4 if y == heap else (3 if x < x1 - 14 else 2) - (y >= y1 - 7)]
    g.shade(x0, y0, x1, y1, glass)
    if coffee:
        pile = layer()
        beans(pile, x0 + 2, top)
        g.shade(x0, y0, x1, y1, lambda x, y, c: pile.get(x, y) if c == WOOD[1] and x > x0 + 2 else None)
    gleam = x0 + (3 if coffee else 8)
    g.rect(gleam, y0 + 7, 1, y1 - y0 - 17, IVORY[3 if coffee else 4]); g.rect(gleam, y1 - 8, 1, 3, IVORY[3])
    for y, h, c in ((-3, 1, 3), (-2, 2, 1), (0, 1, 0)):
        g.rect(x0 + 2, y0 + y, x1 - x0 - 4, h, IVORY[c])
    g.art((x0 + x1) // 2 - 3, y0 - 8, ['.dccb.', 'dccbba', 'ccbbba', '.bbaa.', '.bbaa.'], {'a': IVORY[0], 'b': IVORY[1], 'c': IVORY[2], 'd': IVORY[4]})
    g.outline(WOOD[0])
    for y, a, b in ((-2, -2, 4), (-1, -4, 6), (0, -5, 7), (1, -3, 5), (2, 1, 1)):
        darken(cv, [(x, y1 + y) for x in range(x0 + a, x1 + b)], 2, 1)
    cv.paste(0, 0, g)


def record(cv):
    g = layer()

    def disc(x, y, dx, dy):
        h = hypot(dx, dy) * 17
        if h < 6:
            return WOOD[0] if h < 1.3 else LAMP[2 if h < 5 else 1]
        groove = floor(h) in (9, 12, 15)
        if abs(dx * .5 - dy * .86) < h * .013 and dx < 0:      # 홈을 비스듬히 스치는 빛
            return WALL[4 if groove else 3]
        return WALL[2] if groove else WOOD[0]
    g.ellipse(56, 107, 17, 17, disc)
    sleeve(g, 55, 87)
    g.outline(WOOD[0])
    for y, a, b in ((123, 50, 93), (124, 45, 93), (125, 41, 95), (126, 40, 95), (127, 44, 92), (128, 52, 84)):
        cv.rect(a, y, b - a, 1, BAR[0])
    cv.paste(0, 0, g)


def sleeve(g, x, y):
    """왼쪽 3칸은 음반을 꺼내는 옆면, 나머지는 등불이 오른쪽 위에서 비치는 앞면"""
    s = 38

    def front(a, b, _):
        d = (a - x) - (b - y) * .5        # 오른쪽 위로 갈수록 밝다
        return JACKET[4 if d > 22 else 3 if d > 2 else 2]
    g.shade(x + 3, y, x + s, y + s, front)
    for r, c in ((13, IVORY[3]), (9, LAMP[2])):
        g.ellipse(x + 20, y + 21, r, r, lambda a, b, dx, dy: c if dy < 0 else None)
    for k in range(3):
        g.rect(x + 7 + k * 3, y + 23 + k * 3, 26 - k * 6, 1, IVORY[2 - k // 2])
    g.rect(x + 3, y + s - 1, s - 3, 1, JACKET[1])
    g.rect(x + 3, y, s - 3, 1, JACKET[6]); g.rect(x + s - 1, y + 1, 1, s - 1, JACKET[5])
    for k, c in enumerate((JACKET[0], IVORY[0], JACKET[1])):   # 뒤로 물러나는 옆면과 그 사이의 속지
        g.rect(x + k, y + 3 - k, 1, s - 4 + k, c)


def cat(cv):
    g = layer()
    g.curve([(20, 100), (15, 103), (14, 109), (18, 114), (22, 112)], CAT, 3)
    cv.paste(0, 0, g)
    cv.art(17, 75, [                      # b: 창밖의 푸른빛, w: 등불
        '..b.........b...',
        '..bb.......wb...',
        '..bfb.....wfw...',
        '..bffbbbbbffw...',
        '..bfffffffffw...',
        '.bfffffffffffw..',
        '.bfffffffffffw..',
        '.bfffffffffffw..',
        '.bfffffffffffw..',
        '..fffffffffff...',
        '...fffffffff....',
        '....fffffff.....',
        '....fffffffw....',
        '...bffffffffw...',
        '...bfffffffffw..',
        '..bffffffffffw..',
        '..bfffffffffffw.',
        '..bfffffffffffw.',
        '.bffffffffffffw.',
        '.bfffffffffffffw',
        '.bfffffffffffffw',
        '.bfffffffffffffw',
        '.fffffffffffffff',
        '.fffffffffffffff',
        '.fffffffffffffff',
        '.fffffffffffffff',
        '..fffffffffffff.'], {'f': CAT, 'b': DUSK[4], 'w': WALL[5]})


def matches(cv):
    cv.rect(19, 143, 20, 1, BAR[0]); cv.rect(18, 142, 2, 1, BAR[0])
    cv.art(20, 134, ['...aaaaaaaaaaaaab...',
                     '..aaaaaccccccaaaab..',
                     '.aaaaaccccccccaaaab.',
                     'aaaaaaccccccccaaaaab',
                     'aaaaaaaaaaaaaaaaaaab',
                     'eeeeeeeeeeeeeeeeeeed',
                     'ffffffffffffffffffff',
                     'ffffffffffffffffffff',
                     'gggggggggggggggggggg'], {'a': LAMP[0], 'b': LAMP[1], 'c': IVORY[1], 'd': IVORY[1], 'e': IVORY[0], 'f': WOOD[1], 'g': WOOD[0]})
    for k in range(4):
        cv.rect(45 + k * 3, 143 - k, 3, 1, BAR[0])
    for k in range(4):
        cv.rect(46 + k * 3, 142 - k, 3, 1, IVORY[1 + (k > 1)])
    cv.rect(58, 138, 2, 2, LAMP[1])


def main():
    """뒤에서 앞으로"""
    cv, rnd = Canvas(320, 160, WALL[0]), Random(7)
    wall(cv)
    window(cv, rnd)
    rows = [rnd.choice((-9, -4, 0, 5, 10)) for _ in range(30)]      # 탁자의 빛이 두 줄마다 들쭉날쭉한 정도
    counter(cv, rnd, rows)
    lamp(cv)
    radio(cv, rnd, rows)
    jar(cv, 300, 82, 328, 122, coffee=False)
    jar(cv, 283, 92, 303, 126, coffee=True)
    cup(cv)
    steam(cv, 246, 3.2, 107, 62, 7.6, 0, 3, 4)
    steam(cv, 255, 2.3, 106, 81, 4.6, 3.6, 2, 2)
    record(cv)
    cat(cv)
    matches(cv)
    settle(cv, BAR)
    settle(cv, DUSK)
    settle(cv, PLANK)
    save('dial', cv)


main()
