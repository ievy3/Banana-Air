from pixart import *
import random
from math import log

# 하늘과 바다는 한 줄기 색을 나눠 쓴다: 깊은 밤 -> 청록 안개 -> 등불. 빛은 이 줄기에서 몇 단계 올리는 일이다
NIGHT = ramp(0x0E1622, 0x121C29, 0x162534, 0x193040, 0x1B3A49, 0x1F4754, 0x275864, 0x316B74, 0x43838A, 0x609F9C, 0x8DBDA9, 0xBFD8B5, 0xF1E7BA, 0xFFF8E4)
WHITE = ramp(0x22364A, 0x35566A, 0x54808F, 0x86B0B6, 0xBAD8D6, 0xE4F1EA)      # 달빛 받은 흰 벽, 돛
RED = ramp(0x3B2438, 0x642F3E, 0x963F44, 0xCB5B4B, 0xEE8562)
ROCK = ramp(0x0F1824, 0x172534, 0x203547, 0x2F4B5D, 0x476B7A, 0x6E96A0)
GRASS = ramp(0x13262F, 0x183538, 0x20504B, 0x2F7263, 0x55A286)
WARM = ramp(0x8A4B3A, 0xC9764F, 0xFFA079, 0xFFCF7B, 0xFFE9B0)                # 불빛, 달, 노란 비옷
LAWN = ramp(0x47644C, 0x8A8A57)                                              # 불빛 비친 풀
CREAM, MINT, FOAM, INK = ramp(0xEFF4F7, 0x83DACA, 0xBDEBE0, 0x0B111B)

HORIZON = 96
AXIS, LAMP = 58, 31.5           # 등대 가운데, 등불 높이
MOON_X, MOON_Y, MOON_R = 279, 25, 16
TOWN_X = 124
CROSS = ((1, 0), (-1, 0), (0, 1), (0, -1))

cv = Canvas()
level = [[0.0] * 320 for _ in range(160)]       # 칸마다의 하늘, 바다 밝기(NIGHT 단계)


def streaks(seed, lo, hi, amp, tall=1):
    """가로로 짧게 이어지는 흔들림. 색 띠의 경계가 손가락처럼 맞물린다"""
    q, out = random.Random(seed), []
    for y in range(160):
        row = out[-1] if y % tall else []
        while len(row) < 340:
            row += [q.uniform(-amp, amp)] * q.randint(lo, hi)
        out.append(row)
    return out


def tidy(x0, y0, x1, y1):
    """이웃 여덟 칸과 모두 다른 칸을 둘레에서 가장 흔한 색으로 바꾼다"""
    new = []
    for y in range(y0, y1):
        for x in range(x0, x1):
            around = [cv.get(x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1) if i or j]
            if cv.get(x, y) not in around:
                near = [k for k in around if k]
                new.append((x, y, max(near, key=near.count)))
    for x, y, k in new:
        cv.dot(x, y, k)


# ---------------------------------------------------------------- 하늘
def beam(x, y):
    """등불에서 양쪽으로 퍼지는 빛줄기의 세기. 뒤쪽 줄기는 조금 약하다"""
    dx, dy = x + .5 - AXIS, y + .5 - LAMP
    weak = .75 if dx < 0 else 1
    if dx < 0:
        dx, dy = -dx, -dy
    lo, hi = dx / 8 - 2.5, dx / 4 + 2.2
    if dx < 5 or not lo <= dy <= hi:
        return 0
    core = abs((dy - lo) / (hi - lo) - .5) * 2 < .55
    return (11.5 * 2.718 ** (-dx / 66) + 1.5) * (1 if core else .6) * weak


def sky():
    air, near, far = streaks(3, 14, 40, .2, 2), streaks(5, 6, 14, .5), streaks(6, 12, 34, .16, 2)
    for y in range(HORIZON):
        for x in range(320):
            v = .7 + 4.6 * (y / HORIZON) ** 1.25 + air[y][x]
            b, calm = beam(x, y), v - air[y][x]
            lamp, moon = hypot(x + .5 - AXIS, y + .5 - LAMP), hypot(x + .5 - MOON_X, y + .5 - MOON_Y)
            v = int(v) + sum(lamp < r for r in (17, 29, 44)) + sum(moon < r for r in (24, 38))
            level[y][x] = max(v + 1, calm + b + (near if abs(x - AXIS) < 80 else far)[y][x]) if b else v


def clouds():
    """둥근 덩이를 달 반대쪽으로 어긋나게 겹쳐 달 쪽 테만 밝게 남긴다"""
    back = [(84, 90, 10), (96, 84, 9), (108, 88, 11), (150, 88, 12), (163, 79, 10), (176, 72, 11), (190, 77, 12), (205, 84, 11),
            (219, 88, 9), (231, 91, 7), (126, 90, 10), (138, 85, 9)]
    front = [(95, 92, 7), (187, 84, 8), (207, 91, 7), (222, 93, 6)]
    for puffs, rim in ((back, 7), (front, 6)):
        for ox, oy, v in ((0, 0, rim), (-1.6, 1.4, 6), (-4, 4, 5)):
            for a, b, r in puffs:
                for y in range(int(b - r) - 1, HORIZON):
                    for x in range(int(a - r) - 6, int(a + r) + 2):
                        if (x + .5 - a - ox) ** 2 + (y + .5 - b - oy) ** 2 <= r * r:
                            level[y][x] = v + min(3, beam(x, y))


def hills():
    far = [(84, 97), (100, 90), (112, 82), (122, 78), (130, 80), (142, 84), (152, 81), (164, 76), (172, 78), (186, 85), (204, 89), (222, 93), (236, 96)]
    near = [(84, 97), (110, 94), (126, 89), (140, 88), (156, 91), (176, 90), (192, 92), (210, 94), (224, 96)]
    for line, x1, v in ((far, 236, 4), (near, 224, 2)):
        for x in range(85, x1):
            for y in range(round(profile(line, x)), HORIZON):
                level[y][x] = v + min(2, int(beam(x, y)))


def stars():
    plough = ((117, 12), (131, 9), (141, 15), (153, 19), (157, 30), (178, 32), (181, 18))
    q = random.Random(7)
    for _ in range(110):
        x, y = q.randrange(320), int(q.random() ** 1.3 * 74)
        if level[y][x] <= 3 and hypot(x - MOON_X, y - MOON_Y) > 21 and all(hypot(x - i, y - j) > 5 for i, j in plough):
            cv.dot(x, y, NIGHT[int(level[y][x]) + q.choice((3, 4, 4, 5, 6, 8))])
    for x, y in plough:
        cv.dot(x, y, CREAM)
        for i, j in CROSS:
            cv.dot(x + i, y + j, NIGHT[5])
    for x, y in ((224, 11), (12, 9), (100, 62)):
        cv.dot(x, y, CREAM)
        for i, j in CROSS:
            cv.dot(x + i, y + j, NIGHT[9])
            cv.dot(x + 2 * i, y + 2 * j, NIGHT[5])


def moon():
    def face(x, y, dx, dy):
        X, Y = x + .5 - MOON_X, y + .5 - MOON_Y
        lit = hypot(X - 6.5, Y + 5.5) - 13          # 그늘 경계에서 밝은 쪽으로 들어온 거리
        limb = MOON_R - hypot(X, Y)
        side = (Y - X) / 1.42 / MOON_R              # 초승달 한가운데 1, 두 뿔 0
        if lit < 0:
            sea = (X - 7) ** 2 / 15 + (Y + 4) ** 2 / 5 < 1 or (X - 2) ** 2 / 10 + Y ** 2 / 3 < 1
            return NIGHT[5 if hypot(X + 1, Y - 1) > 12.6 or sea else 4]
        if lit < 1 + 2.6 * side:
            return WARM[1] if lit < .5 + 1.3 * side else WARM[2]
        return WARM[4] if limb < 3.4 * side - 1.2 else WARM[3]

    cv.ellipse(MOON_X, MOON_Y, MOON_R, MOON_R, face)
    for x, y, n in ((267, 28, 2), (268, 29, 2), (273, 34, 3), (274, 35, 3), (282, 37, 3)):
        cv.rect(x, y, n, 1, WARM[2])


# ---------------------------------------------------------------- 바다
def sea():
    sway = streaks(4, 8, 22, .32)
    for y in range(HORIZON, 160):
        for x in range(320):
            level[y][x] = max(1, int(6.7 - 5 * ((y - HORIZON) / 64) ** .62 + sway[y][x]))
    cv.shade(0, HORIZON, 320, 160, lambda x, y, c: NIGHT[level[y][x]])
    cv.rect(0, HORIZON, 320, 1, NIGHT[7])


def waves():
    """먼 물결: 수평선에서 잘고 촘촘하고 앞으로 올수록 길고 드물다. 너울 무리에 드는 곳만 모이고 사이는 잔잔하다"""
    q, row, step = random.Random(5), HORIZON + 2.0, 1.0
    while row < 120:
        t, y = row - HORIZON, int(row)
        size, reach = 1 + t * .09, 34 + t * 2.1
        at = -q.uniform(0, 12) * size
        while at < 320:
            swell = sin((at - 200) / reach * 2 * pi + 5 * log(t + 5))
            n, x = max(3, round(q.uniform(3, 5) * size * (1 + .45 * swell))), int(at)
            shine = max(0, 1 - abs(x + n / 2 - MOON_X) / (34 + t))          # 달 아래 물마루가 더 밝다
            base = level[y][max(0, min(319, x + n // 2))]
            crest = base + (2 if swell > .5 and q.random() < .6 else 1) + round(shine * min(2, t / 4))
            if NIGHT[crest] in (cv.get(max(0, x), y - 1), cv.get(min(319, x + n - 1), y - 1)):
                crest = base + 1                                            # 바로 윗줄 물마루와 뭉치지 않게
            cv.rect(x, y, n, 1, NIGHT[crest])
            if size > 2.2:
                cv.rect(x + n // 3, y + 1, n, 1, NIGHT[base - 1])
            at += n + q.uniform(3, 7) * size * (1.35 - .75 * swell)
        row += step
        step += .32


# 가까운 너울: (x, y, 너비, 물마루 밝기). 두셋씩 어긋나게 겹쳐 한 무리가 된다
SWELLS = ((144, 121, 16, 1), (164, 119, 22, 2), (240, 121, 18, 1), (252, 118, 16, 2), (300, 120, 20, 2),
          (176, 125, 20, 2), (231, 125, 18, 1), (246, 127, 22, 2), (296, 126, 26, 2),
          (172, 130, 20, 1), (238, 132, 26, 2), (304, 131, 24, 1),
          (180, 136, 14, 1), (236, 138, 22, 1), (298, 137, 32, 2),
          (190, 144, 30, 1), (222, 141, 34, 2), (292, 143, 26, 1),
          (204, 149, 42, 2), (250, 150, 30, 1), (296, 149, 40, 2),
          (-12, 157, 40, 1), (52, 157, 44, 2), (112, 155, 40, 1), (160, 154, 36, 2), (186, 157, 46, 1), (238, 156, 42, 2), (290, 156, 46, 1))


def swells():
    for x, y, n, up in SWELLS:
        a, base = n // 6, level[y][max(0, min(319, x + n // 2))]
        cv.rect(x + a, y + 1, n - a, 1, NIGHT[base - 1])                    # 앞쪽 골
        cv.rect(x + 2 * a, y + 2, n - 3 * a, 1, NIGHT[base - 1])
        for i, dy, v in ((0, 1, 1), (a, 0, up)):                            # 양 끝으로 처지는 어깨
            cv.rect(x + i, y + dy, a + 2, 1, NIGHT[base + v])
            cv.rect(x + n - i - a - 2, y + dy, a + 2, 1, NIGHT[base + v])
        cv.rect(x + 2 * a + 1, y, n - 4 * a - 2, 1, NIGHT[base + 1])
        cv.rect(x + 2 * a + 1, y - 1, n - 4 * a - 2, 1, NIGHT[base + up + 1])


# 달빛 길: (y, x, 길이, 뜨거움). 아래로 갈수록 넓어지고 식는다. 5는 가운데의 가장 밝은 심
PATH = ((97, 277, 5, 4), (98, 274, 7, 4), (99, 277, 6, 4), (101, 275, 7, 4), (101, 283, 5, 3), (102, 277, 8, 4), (102, 270, 5, 3), (102, 288, 3, 2),
        (104, 275, 7, 4), (104, 284, 5, 3), (106, 275, 11, 4), (106, 271, 3, 3), (108, 273, 12, 4), (108, 287, 5, 3), (110, 276, 9, 4), (110, 269, 6, 3),
        (110, 287, 4, 2), (112, 273, 14, 4), (112, 266, 4, 3), (115, 272, 8, 4), (115, 283, 5, 3), (117, 271, 10, 4), (117, 283, 5, 3), (120, 273, 10, 4),
        (121, 286, 5, 3), (120, 265, 4, 2), (122, 276, 12, 4), (123, 278, 7, 3), (123, 267, 8, 2), (125, 277, 10, 4), (126, 279, 5, 3), (126, 269, 5, 2),
        (128, 270, 14, 4), (129, 272, 9, 3), (129, 287, 7, 2), (131, 271, 16, 4), (132, 273, 11, 3), (132, 260, 8, 2), (131, 291, 5, 1), (134, 271, 20, 4),
        (135, 273, 15, 3), (135, 262, 6, 2), (134, 295, 5, 1), (137, 270, 17, 4), (138, 272, 12, 3), (138, 290, 7, 2), (137, 260, 6, 1), (141, 276, 14, 3),
        (142, 278, 9, 2), (142, 263, 10, 2), (141, 294, 6, 1), (144, 265, 18, 3), (145, 267, 13, 2), (143, 270, 9, 3), (144, 271, 6, 5), (145, 288, 6, 2),
        (148, 268, 24, 3), (149, 270, 19, 2), (147, 273, 15, 3), (148, 276, 8, 5), (149, 253, 11, 2), (152, 275, 15, 2), (153, 278, 8, 1), (151, 279, 7, 2),
        (152, 279, 6, 4), (153, 265, 9, 2), (152, 293, 6, 1), (155, 270, 14, 2), (156, 273, 8, 1), (155, 274, 5, 4), (156, 287, 6, 1), (158, 279, 7, 1))


def moon_path():
    for y, x, n, heat in PATH:
        if heat == 5:
            cv.rect(x, y, n, 1, WARM[4])
            continue
        for i in range(n):
            cv.dot(x + i, y, WARM[max(1, heat - (min(i, n - 1 - i) < 1 + n // 9))])


# ---------------------------------------------------------------- 건너편 마을
TOWN = ["..................r..........................",
        ".................rrr.....rr..................",
        ".....rrr..rrrr...hhh.rrr.rrrr.rr....rrr......",
        "rrr..hhhh.hhhhrr.hyh.hhhrhhhh.hhrrr.hhhh..rrr",
        "hyh..hyhh.hyhyhh.hhh.hyhhhyhy.hhhyh.hhyh..hyh"]


def town():
    cv.art(TOWN_X, HORIZON - 5, TOWN, {'r': NIGHT[6], 'h': NIGHT[4], 'y': WARM[3]})
    for x, y in ((156, 85), (163, 82), (170, 85), (179, 87)):
        cv.dot(x, y, WARM[2])


def town_glow():
    for i, ch in enumerate(TOWN[4]):
        if ch == 'y':
            cv.rect(TOWN_X + i, HORIZON + 1, 1, 1 + i % 2, WARM[1])
            if i % 3:
                cv.rect(TOWN_X + i - 1, HORIZON + 4, 2, 1, WARM[0])


# ---------------------------------------------------------------- 바위: 평평한 면으로 깎은 덩이를 달빛으로 칠한다
MOONLIGHT = (.62, .62, .48)
depth_at = [[0.0] * 320 for _ in range(160)]
stone = [[None] * 320 for _ in range(160)]          # 칸마다 (면의 밝기, 면 번호)


def rock(cx, cy, w, h, depth, seed, foot=165, turn=None):
    q = random.Random(seed)
    j = lambda a: q.uniform(-a, a)
    spin = q.uniform(-.55, .25)
    turn = spin if turn is None else turn
    faces = []
    for nx, ny, nz in ((j(.15), 1, .5), (.65 + j(.2), .7 + j(.2), .55), (-.65 + j(.2), .7 + j(.2), .55), (1, j(.2), .4), (-1, j(.2), .4),
                       (.1 + j(.2), .12 + j(.1), 1), (.65 + j(.15), -.12 + j(.15), .85), (-.6 + j(.15), -.1 + j(.15), .85)):
        if ny < .5:
            nx, nz = nx * cos(turn) - nz * sin(turn), max(.12, nx * sin(turn) + nz * cos(turn))
        n = sqrt(nx * nx + ny * ny + nz * nz)
        nx, ny, nz = nx / n, ny / n, nz / n
        reach = (abs(nx) * w / 2 + abs(ny) * h / 2) * q.uniform(.72, .9) + nz * depth
        faces.append((nx, ny, nz, reach, sum(a * b for a, b in zip((nx, ny, nz), MOONLIGHT))))
    for y in range(max(0, int(cy - h)), min(160, int(cy + h), foot + 1)):
        for x in range(max(0, int(cx - w)), min(320, int(cx + w))):
            X, Y = x + .5 - cx, cy - y - .5
            z, k = min((((d - nx * X - ny * Y) / nz), i) for i, (nx, ny, nz, d, s) in enumerate(faces))
            if z > depth_at[y][x]:
                depth_at[y][x] = z
                stone[y][x] = (faces[k][4], seed * 10 + k)


def rock_color(x, y):
    s, k = stone[y][x]
    v = 1 if s < .46 else 2 if s < .7 else 3 if s < .88 else 4
    up = stone[y - 1][x]
    if v >= 2 and (up is None or up[1] != k and depth_at[y - 1][x] < depth_at[y][x] - .1 and up[0] < s):
        v += 1                                      # 달빛 받은 윗모서리
    for i in (-1, 1, 2):
        side = stone[y][x + i] if 0 <= x + i < 320 else None
        if v < 3 and side and side[1] // 10 != k // 10 and depth_at[y][x + i] > depth_at[y][x] + 1.2:
            v = 0                                   # 앞 덩이 뒤의 틈
    if v == 1 and x > 154:                          # 물 가운데 바위는 그늘에도 물빛이 되비쳐 물과 갈린다
        v = 3 if y < 136 and stone[y][x - 1] is None else 2
    return ROCK[min(5, v)]


def headland():
    waterline = [(0, 151), (22, 152), (50, 152), (78, 151), (100, 150), (124, 148), (146, 144), (156, 141)]
    for block in ((3, 127, 22, 34, 16, 11), (22, 128, 30, 42, 14, 12), (41, 135, 15, 26, 20, 53), (60, 130, 28, 40, 17, 14), (80, 128, 22, 36, 18, 16),
                  (99, 132, 24, 38, 15, 19), (88, 137, 16, 16, 24, 43), (10, 146, 20, 22, 22, 15), (32, 148, 20, 18, 24, 17), (52, 144, 18, 25, 25, 18),
                  (72, 147, 20, 20, 25, 20), (90, 146, 18, 22, 24, 27), (0, 152, 14, 14, 28, 26), (42, 153, 13, 10, 30, 34), (64, 154, 12, 9, 32, 35),
                  (115, 138, 20, 30, 12, 36), (106, 149, 15, 13, 24, 37), (126, 141, 17, 22, 11, 21), (118, 149, 13, 9, 22, 38), (138, 140, 15, 17, 9, 23),
                  (130, 146, 11, 8, 18, 24), (149, 141, 12, 11, 7, 25)):
        rock(*block)
    for x in range(160):
        for y in range(int(profile(waterline, x) + .5) + 1, 160):
            stone[y][x] = None
    rock(170, 141, 18, 16, 8, 23, foot=146, turn=-.35)
    rock(184, 146, 10, 7, 6, 32, foot=148)
    for y in range(106, 160):                      # 풀밭 위로는 내밀지 않는다
        for x in range(200):
            if stone[y][x]:
                cv.dot(x, y, rock_color(x, y))


def cracks():
    """금은 어두운 칸 옆에 밝은 칸: a는 한 단계 어둡게, b는 한 단계 밝게"""
    for x, y, rows in ((11, 121, ("a..", "ab.", ".ab", ".ab", "..a")), (22, 121, (".a", ".ab", "ab.", "a..")), (50, 122, ("a.", "ab", ".a", ".ab", "..a")),
                       (66, 124, ("..a", ".ab", ".ab", "ab.", "a..")), (87, 119, ("a..", "ab.", ".ab", "..a", "..ab", "...a")), (54, 143, ("a.", "ab", ".a")),
                       (15, 143, (".a", "ab", "a.", "a.")), (79, 144, ("a..", "ab.", ".ab")), (100, 121, (".a", "ab", "a.", "ab")), (126, 139, (".a", "ab", "a."))):
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                k = cv.get(x + i, y + j)
                if ch != '.' and k in ROCK:
                    cv.dot(x + i, y + j, ROCK[max(0, min(5, ROCK.index(k) + (1 if ch == 'b' else -1)))])


# 바위 발치의 물거품: (x, 길이, 흰 속이 시작하는 곳, 흰 속의 길이)
SURF = ((0, 9, 2, 5), (12, 4, 0, 0), (19, 15, 4, 7), (36, 5, 0, 0), (43, 10, 5, 3), (55, 3, 0, 0), (60, 4, 0, 0), (66, 11, 3, 5), (79, 5, 0, 0),
        (86, 10, 4, 4), (98, 4, 0, 0), (104, 11, 3, 5), (117, 6, 0, 0), (125, 8, 2, 4), (136, 6, 0, 0), (144, 8, 2, 3), (158, 11, 2, 5), (171, 3, 0, 0), (176, 10, 3, 4))


def surf():
    for x, n, core, bright in SURF:
        for i in range(x, x + n):
            y = max(y for y in range(100, 160) if stone[y][i]) + 1
            cv.dot(i, y - 1, ROCK[0])
            cv.dot(i, y, FOAM if core <= i - x < core + bright else MINT)
        if n > 6:                                   # 그 앞에 옅은 잔물결
            cv.rect(x + n // 3, y + 2, n * 2 // 3 + 1, 1, NIGHT[7])


# ---------------------------------------------------------------- 풀밭과 집
# 풀밭 아래 가장자리가 바위로 늘어진 길이, 왼쪽부터 한 칸씩
FRINGE = '1100112233210011100012234432110001121100000122332211000111000122111000011234433210001100011222100011110001223321'


def lawn():
    top = [(0, 102), (40, 101), (78, 102), (96, 105), (104, 108), (108, 111)]
    hem = [(0, 113), (24, 112), (50, 111), (84, 112), (108, 112)]
    for x in range(109):
        a, b = round(profile(top, x)), round(profile(hem, x)) + int(FRINGE[x])
        for y in range(a, b + 1):
            cv.dot(x, y, GRASS[3] if y < a + 2 else GRASS[2] if y < b - 2 else GRASS[1])
        cv.dot(x, a, GRASS[4])
        under = cv.get(x, b + 1)
        cv.dot(x, b + 1, ROCK[max(0, ROCK.index(under) - 1)] if under in ROCK else None)       # 늘어진 풀의 그늘
    for x, y in ((36, 103), (99, 107)):
        cv.art(x, y, [".l..", ".l.l", "ddll"], {'l': GRASS[4], 'd': GRASS[1]})
    for x, y, n in ((4, 109, 6), (22, 110, 7), (36, 108, 5), (46, 110, 8), (66, 110, 7), (82, 110, 8), (96, 109, 5)):
        cv.rect(x, y, n, 1, GRASS[3])
    for x, y, n, c in ((7, 107, 8, 1), (16, 107, 7, 0), (23, 107, 8, 1), (5, 108, 29, 0), (10, 109, 20, 0),      # 창과 문에서 새는 빛
                       (53, 108, 9, 1), (51, 109, 14, 0), (54, 110, 8, 0)):
        cv.rect(x, y, n, 1, LAWN[c])


def cottage():
    s = Canvas(40, 40, None)
    s.rect(5, 22, 21, 15, ROCK[2])
    s.rect(26, 22, 7, 15, WHITE[1])
    for x, y in ((6, 33), (12, 25), (21, 24), (28, 34), (29, 28), (20, 34)):
        s.rect(x, y, 3, 1, WHITE[1 if x < 25 else 2])
    for y in range(11):                             # 기와: 세 줄마다 처마 그늘, 줄마다 어긋난 이음
        for x in range(6 - y // 3, 30 + y * 6 // 10):
            v = 1 if x < 14 else 2
            if y % 3 == 2 or (x + y // 3 * 3) % 6 == 0:
                v -= 1
            if x > 27 + y * 2 // 10:
                v = 2 if y % 3 == 2 else 3
            s.dot(x, y + 11, RED[v])
    s.rect(6, 11, 24, 1, RED[3])
    s.rect(3, 22, 33, 1, INK)
    s.rect(8, 4, 5, 9, ROCK[2]); s.rect(11, 4, 2, 9, ROCK[4])                   # 굴뚝
    s.rect(7, 4, 7, 1, ROCK[4]); s.rect(8, 3, 5, 1, ROCK[1])
    for x in (8, 23):
        s.rect(x - 1, 25, 8, 8, INK)
        s.rect(x, 26, 6, 4, WARM[3]); s.rect(x, 30, 6, 2, WARM[2]); s.rect(x + 1, 26, 2, 2, WARM[4])
        s.rect(x + 3, 26, 1, 6, RED[1]); s.rect(x, 28, 6, 1, RED[1])
        s.rect(x - 1, 32, 8, 1, WHITE[2])
    s.rect(16, 26, 6, 11, INK)
    s.rect(17, 27, 4, 10, RED[1]); s.rect(17, 27, 1, 10, RED[2]); s.dot(20, 32, WARM[3])
    s.outline(INK)
    s.rect(25, 0, 1, 11, ROCK[4]); s.rect(21, 1, 9, 1, ROCK[4]); s.rect(22, 4, 7, 1, ROCK[4])      # 지붕 안테나
    for x in (21, 25, 29):
        s.dot(x, 0, ROCK[4])
    cv.paste(0, 69, s)


def smoke():
    cv.art(8, 51, ["............oooo...",
                   ".........oooooooo..",
                   ".......ooooooooooo.",
                   "......ooooooooooo..",
                   ".....oooooooooo....",
                   "...uuuoooooo.......",
                   "..uuuuuooo.........",
                   ".uuuuuuu...........",
                   ".uuuuuuu...........",
                   ".uuuuuu............",
                   ".uuuuuu............",
                   "..uuuuu............",
                   "..uuuuuu...........",
                   "...uuuuu...........",
                   "...uuuuu...........",
                   "..uuuuu............",
                   "..uuuuu............",
                   "..uuuu.............",
                   "..uuu..............",
                   "..uuu.............."], {'u': NIGHT[6], 'o': NIGHT[5]})


# ---------------------------------------------------------------- 등대
def round_light(u, dark, light, fall):
    """기둥의 밝기: u는 -1..1, 가장 밝은 곳은 달 쪽 .45"""
    return dark + (light - dark) * (1 - abs(u - .45) / 1.45 if u < .45 else 1 - (u - .45) * fall)


def tower():
    top, base = 45, 106
    s = Canvas(320, 160, None)

    def wall(x, y, c):
        u = (x + .5 - AXIS) / (9 + 5 * ((y - top) / (base - top)) ** 1.15)
        if abs(u) > 1:
            return None
        bow = (1 - sqrt(1 - u * u)) * 4.2 * (HORIZON - y) / (HORIZON - top)     # 눈높이 위의 띠는 가장자리가 처진다
        paint = RED if max(0, int((y - bow - top) // 12.2)) % 2 else WHITE
        shadow = .22 if y - bow * .5 < top + 2 else 0                           # 난간 그늘
        return pick(paint, max(0, min(.99, round_light(u, 0, 1, .5) - shadow)))

    s.shade(AXIS - 16, top, AXIS + 16, base, wall)
    for y in range(base - 5, base + 1):                                         # 돌 받침
        half = 15 + (y > base - 5)
        for x in range(AXIS - half, AXIS + half):
            u = (x + .5 - AXIS) / half
            if y <= base - 1.6 + 1.6 * sqrt(1 - u * u):
                s.dot(x, y, ROCK[min(5, int(round_light(u, 0, 1, .5) * 4) + (2 if y == base - 5 else 1))])
    for x, y, sill in ((AXIS + 2, 62, 4), (AXIS - 5, 85, 2)):
        s.rect(x - 1, y, 5, 6, INK); s.rect(x, y - 1, 3, 1, INK)
        s.rect(x, y, 3, 5, WARM[3]); s.rect(x, y, 1, 5, WARM[2]); s.rect(x + 1, y + 1, 1, 3, WARM[4])
        s.rect(x - 1, y + 5, 5, 1, WHITE[sill])
    s.outline(INK)
    cv.paste(0, 0, s)


def lantern():
    s, c = Canvas(35, 33, None), 17

    def across(y, half, colors, dark, light):
        for x in range(c - half, c + half + 1):
            s.dot(x, y, pick(colors, max(0, min(.99, round_light((x - c) / half, dark, light, .4)))))

    s.art(c - 1, 4, ["dgl", "ogg"], {'d': WARM[1], 'g': WARM[3], 'l': WARM[4], 'o': WARM[0]})
    for y, half in ((6, 2), (7, 4), (8, 5), (9, 6), (10, 7), (11, 8)):
        across(y, half, RED, -.05, 1)
    across(12, 9, RED, -.3, .75)
    s.rect(c - 7, 13, 15, 1, WARM[0])
    s.rect(c - 7, 14, 15, 9, WARM[2]); s.rect(c - 5, 14, 11, 9, WARM[3])        # 등불
    s.ellipse(c + .5, 18, 4.2, 4, WARM[4]); s.ellipse(c + .5, 17.5, 2.6, 2.6, CREAM)
    for x in (c - 7, c - 4, c + 4, c + 7):
        s.rect(x, 13, 1, 10, RED[0])
    for y in (23, 24, 25):
        across(y, 7, RED, -.1, .7)
    s.rect(c - 14, 21, 29, 1, ROCK[4]); s.rect(c - 14, 23, 29, 1, ROCK[3]); s.rect(c + 5, 21, 10, 1, ROCK[5])       # 난간
    for x in range(c - 14, c + 15, 4):
        s.rect(x, 21, 1, 5, ROCK[5] if x > c + 3 else ROCK[3])
    s.rect(c - 6, 21, 13, 1, ROCK[1])
    across(26, 15, WHITE, .2, 1)
    across(27, 15, WHITE, 0, .5)
    for y, half in ((28, 13), (29, 11), (30, 10)):
        across(y, half, ROCK, 0, .6)
    for x, n in ((c - 11, 1), (c - 7, 2), (c - 1, 3), (c + 6, 2), (c + 11, 1)):
        s.rect(x, 28, n, 2, WHITE[1 if x < c else 2])
    s.outline(INK)
    s.rect(c, 0, 1, 4, ROCK[5]); s.rect(c - 4, 1, 4, 1, ROCK[5]); s.rect(c - 4, 0, 1, 3, ROCK[4])                          # 풍향계
    s.rect(c + 1, 1, 4, 1, WHITE[3]); s.rect(c + 3, 0, 1, 3, WHITE[3])
    cv.paste(AXIS - c, 14, s)


def tower_door():
    s = Canvas(9, 12, None)
    s.rect(1, 2, 7, 10, INK); s.rect(2, 1, 5, 1, INK)
    s.rect(2, 3, 5, 9, RED[1]); s.rect(5, 5, 2, 7, RED[2])
    s.rect(3, 2, 3, 1, WARM[3]); s.rect(2, 3, 5, 2, WARM[3])
    s.rect(4, 2, 1, 10, INK); s.dot(5, 8, WARM[3])
    cv.paste(AXIS - 5, 95, s)


# ---------------------------------------------------------------- 등대지기, 개, 라디오
def keeper():
    cv.rect(84, 111, 17, 1, LAWN[0])
    cv.rect(90, 110, 9, 1, LAWN[1])
    s = Canvas(34, 19, None)
    s.art(10, 1, ["....yyl....",
                  "...yyyyl...",
                  "...yyyyl...",
                  "..oyyyyyl..",
                  ".ooyyyyyll.",
                  "..wsssff...",
                  "..wffkfff..",
                  "..wwfwww...",
                  "...wwwww...",
                  "..oowwwyl..",
                  ".ooyyyyyll.",
                  ".ooyyyyyll.",
                  ".ooyyyyyfwC",
                  ".ooyyssffwC",
                  ".oyyyyyl...",
                  "..kk.kkk...",
                  "..kk.kkk..."], {'y': WARM[3], 'l': WARM[4], 'o': WARM[2], 's': WARM[1], 'f': WARM[2], 'w': WHITE[4], 'C': CREAM, 'k': ROCK[2]})
    s.art(22, 9, ["....bww..",
                  "...bbwww.",
                  "...bbwkw.",
                  "...bbwwwwk",
                  "....rrwww",
                  "...vwrr..",
                  "v..vwww..",
                  "vv.vwwww.",
                  ".vvvwwwww"], {'w': WHITE[4], 'v': WHITE[2], 'b': WARM[0], 'r': RED[3], 'k': INK})
    s.outline(INK)
    cv.paste(74, 93, s)


def radio():
    s = Canvas(9, 7, None)
    s.art(1, 1, ["hhhhhhh",
                 "bddbmmm",
                 "bddbbbb",
                 "bbbbgbg",
                 "bbbbbbb"], {'h': WARM[1], 'b': WARM[0], 'd': RED[0], 'm': MINT, 'g': WARM[3]})
    s.outline(INK)
    cv.paste(74, 104, s)
    cv.art(77, 97, ["w....", "a....", ".a...", ".a...", "..a..", "..a..", "...a.", "...a."], {'a': WHITE[3], 'w': CREAM})


# ---------------------------------------------------------------- 돛단배와 갈매기
def boat():
    s, m = Canvas(44, 44, None), 21                 # m은 돛대 자리
    s.poly([(m + 2, 3), (m + 2, 26), (m + 13, 26), (m + 12, 20), (m + 8, 11)], lambda x, y: WHITE[5 if x > m + 3 + (y - 3) * .28 else 4])
    for y, n in ((10, 3), (15, 4), (20, 5)):
        s.rect(max(i for i in range(44) if s.get(i, y)) - n + 1, y, n, 1, WHITE[3])
    s.art(m + 10, 23, ["..l", ".ll", "lll"], {'l': WARM[4]})
    for y in range(5, 28):                          # 앞돛: 두 줄에 한 칸씩 넓어진다
        x = m - 1 - (y - 5) // 2
        s.rect(x, y, m - x, 1, WHITE[3]); s.rect(x, y, (y - 5) // 4, 1, WHITE[2])
    s.rect(m, 1, 1, 32, WARM[0]); s.rect(m + 1, 1, 1, 32, WARM[1]); s.rect(m + 2, 27, 12, 1, WARM[1])
    s.art(m + 2, 0, ["RRRR.", "RRRRR", "RRR.."], {'R': RED[4]})
    s.rect(11, 30, 8, 4, WHITE[2]); s.rect(10, 29, 10, 1, WHITE[4]); s.rect(12, 31, 2, 2, WARM[3]); s.rect(16, 31, 2, 2, WARM[3])
    s.art(36, 25, [".RR.",
                   "RRRR",
                   ".ff.",
                   "mMM.",
                   "mMMM",
                   "mMM.",
                   "mMM."], {'R': RED[3], 'f': WARM[2], 'm': NIGHT[7], 'M': NIGHT[9]})
    s.rect(41, 22, 1, 10, WARM[0])                  # 고물의 등
    s.rect(40, 19, 3, 6, WARM[1]); s.rect(40, 20, 3, 4, WARM[4]); s.rect(41, 21, 1, 2, CREAM)
    s.art(4, 31, ["oo....................................",
                  "Roooo.............................oooo",
                  ".rRRRoooooooooooooooooooooooooooooRRRR",
                  ".rrRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRTTT.",
                  "..rrrrRRRRRRRRRRRRRRRRRRRRRRRRRRRTTTT.",
                  "...rrrrrrrrrrrrrrrrrrrrrrrrRRRRRRRRR..",
                  "....wwwwwwwwwwwwwwwwwwwwwwwwwwwWWWWW..",
                  ".....kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk..."], {'o': WARM[1], 'r': RED[1], 'R': RED[2], 'T': RED[3], 'w': WHITE[2], 'W': WHITE[4], 'k': ROCK[1]})
    s.outline(INK)
    left, water = 192, 132
    cv.paste(left, 93, s)
    for x, y, n, c in ((3, 0, 6, FOAM), (11, 0, 12, MINT), (26, 0, 9, FOAM), (37, 0, 6, MINT), (0, 1, 4, MINT),
                       (8, 2, 7, WHITE[1]), (19, 2, 13, WHITE[3]), (36, 2, 6, WARM[3]), (12, 4, 6, WHITE[1]), (22, 4, 9, WHITE[2]), (37, 4, 4, WARM[2]),
                       (17, 6, 10, WHITE[1]), (30, 6, 3, WHITE[1]), (36, 6, 6, WARM[1]), (22, 9, 7, WHITE[1]), (38, 9, 3, WARM[0])):
        cv.rect(left + x, water + y, n, 1, c)


def gull():
    cv.art(165, 125, ["....ww.",
                      "....wko",
                      "..wwww.",
                      "vvvwww.",
                      "..vvv..",
                      "...o.o."], {'w': CREAM, 'v': WHITE[3], 'o': WARM[2], 'k': INK})


# ---------------------------------------------------------------- 뒤에서 앞으로
sky()
clouds()
hills()
cv.shade(0, 0, 320, HORIZON, lambda x, y, c: NIGHT[max(0, min(13, int(level[y][x])))])
tidy(0, 0, 320, HORIZON)
stars()
moon()
sea()
waves()
swells()
moon_path()
town()
headland()
cracks()
tidy(0, 98, 200, 159)
town_glow()
surf()
lawn()
cottage()
smoke()
tower()
lantern()
tower_door()
keeper()
radio()
boat()
gull()
save('night', cv)
