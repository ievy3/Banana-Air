"""검정과 흰색 테마 전용 그림. python3 tools/modern_art.py로 만든다. NumPy와 Pillow가 필요하다."""
from pathlib import Path
import math

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1] / "assets"
W, H = 1024, 512


def black():
    # 위상이 다른 곡선을 깊이 순으로 겹쳐서 빛을 받은 파형을 만든다.
    scale = 3
    im = Image.new("L", (W * scale, H * scale))
    draw = ImageDraw.Draw(im)
    x = np.linspace(0, 1, 960)
    for t in np.linspace(0, 1, 87):
        a = np.exp(-((x - .37 - .24 * t) / .26) ** 2)
        y = .50 + .08 * np.sin(8 * x + 5 * t) + a * (
            .29 * np.sin(11 * x - 4.9 * t + .4) + .085 * np.cos(22 * x + 2 * t))
        level = 40 + 205 * (.5 + .5 * math.cos(10 * t - 1.1)) ** 1.4
        draw.line(list(zip(x * W * scale, y * H * scale)), int(level), 4)
    fade = np.sin(np.linspace(.05, math.pi - .05, W)) ** .6
    pixels = np.asarray(im.resize((W, H), Image.Resampling.LANCZOS)) * fade
    return Image.fromarray(pixels.astype("uint8"))


def white():
    # 서로 다른 속도로 굽는 능선과 물결, 물에 비친 해
    rng = np.random.default_rng(27)
    x = np.arange(W)[None, :] / W
    y = np.arange(H)[:, None] / H
    sky = 240 - 42 * y + 15 * np.cos(x * 2 - 1)
    sun = (x - .64) ** 2 * 4 + (y - .355) ** 2
    sky = np.where(sun < .155 ** 2, 255, sky - 23 * np.exp(-sun * 6))
    for i, (base, amp, color, phase) in enumerate([
        (.46, .045, 192, 2), (.51, .07, 164, .5), (.58, .12, 126, 4),
        (.65, .14, 81, 1.8), (.71, .20, 43, 4.4)
    ]):
        ridge = base + amp * (np.sin(x * 6 + phase) + .32 * np.cos(15 * x + phase * 3))
        for n in [20, 64, 180, 480]:
            ridge += np.interp(x, np.linspace(0, 1, n), rng.normal(size=n)) * .052 / n ** .45
        sky = np.where(y > ridge, color + (y - ridge) * 158, sky)
    water = 220 + 30 * np.sin((y - .74) * 5) - 50 * np.abs(x - .64)
    shimmer = rng.normal(size=(H, 1))
    water += 59 * np.exp(-((x - .64 - .024 * shimmer) / .075) ** 2)
    water += 6 * np.sin(x * 35 + 15 * shimmer) + 4 * shimmer
    sky = np.where(y > .74, water, sky) + rng.normal(0, 2.4, (H, W))
    sky = sky * np.minimum(1, y * 12) + 255 * np.maximum(0, 1 - y * 12)
    sky += (255 - sky) * np.clip((y - .84) / .16, 0, 1)
    im = Image.fromarray(sky.clip(0, 255).astype("uint8"))
    draw = ImageDraw.Draw(im)
    for x0, y0, s in [(252, 124, 10), (301, 144, 7), (219, 160, 6)]:
        draw.line([(x0-s, y0-3), (x0-3, y0-1), (x0, y0+2), (x0+3, y0-2), (x0+s, y0-5)], 61, 2)
    return im


def symbols():
    # 40칸 정사각형의 가운데를 원점으로 삼는다. 순서는 Canvas::pixels와 같다.
    k = 8
    im = Image.new("L", (20 * 40 * k, 40 * k))
    d = ImageDraw.Draw(im)

    def pts(i, pairs):
        return [(round((i * 40 + x + 20) * k), round((y + 20) * k)) for x, y in pairs]

    def line(i, pairs, w=2):
        d.line(pts(i, pairs), 255, int(w*k), joint="curve")
        for x, y in (pairs[0], pairs[-1]):
            d.ellipse(pts(i, [(x-w/2, y-w/2), (x+w/2, y+w/2)]), 255)

    for i, sign in enumerate([1, -1]):
        d.polygon(pts(i, [(-5*sign, -7.5), (7*sign, 0), (-5*sign, 7.5)]), 255)
    d.rounded_rectangle(pts(2, [(-6,-6), (6,6)]), 2*k, 255)
    for y in [-6, 0, 6]:
        line(3, [(-8,y), (8,y)])
    for i, sign in enumerate([1, -1]):
        line(4+i, [(-6,-3*sign), (0,3*sign), (6,-3*sign)])
    star = [(r*math.sin(i*math.pi/5), -r*math.cos(i*math.pi/5)) for i in range(11) for r in [5.6 if i%2 else 11]]
    d.polygon(pts(6, star), 255)
    line(7, star, 1.8)
    for i, sign in enumerate([-1, 1]):
        line(8+i, [(-8,0), (8,0)])
        line(8+i, [(2*sign,-6), (8*sign,0), (2*sign,6)])
    line(10, [(-7,0), (-2,5), (7,-5)])
    line(11, [(-12,0), (-5,-8), (11,-8), (11,8), (-5,8), (-12,0)])
    line(11, [(0,-3), (6,3)])
    line(11, [(0,3), (6,-3)])
    d.ellipse(pts(12, [(-9,-9), (9,9)]), 255)
    d.ellipse(pts(12, [(-4,-13), (12,3)]), 0)
    d.ellipse(pts(13, [(-4,-4), (4,4)]), 255)
    for i, w in enumerate([12, 8]):
        line(14+i, [(x, 1.5*(x/w)**2*2.5-2) for x in range(-w,w+1)], 2.5)
    d.ellipse(pts(16, [(-2.5,-2.5), (2.5,2.5)]), 255)
    d.rounded_rectangle(pts(17, [(-18,-8), (14,8)]), 4*k, outline=255, width=2*k)
    line(17, [(17,-2), (17,2)], 2.5)
    d.polygon(pts(18, [(3,-9), (-6,1), (0,1), (-3,9), (6,-2), (1,-2)]), 255)
    d.ellipse((19*40*k, 0, 20*40*k-1, 40*k-1), 255)
    mask = im.resize((20*80, 80), Image.Resampling.LANCZOS)
    sheet = Image.new("RGBA", mask.size, "white")
    sheet.putalpha(mask)
    sheet.save(ROOT / "modern.png")


if __name__ == "__main__":
    black().save(ROOT / "radio/black.png")
    white().save(ROOT / "radio/white.png")
    symbols()
