"""Draws the preset backgrounds and writes main/scenes.h: python3 tools/mkscenes.py (needs numpy, Pillow).

Each scene is one small grey JPEG. The reader colours it for the preset, so six themes share four scenes."""
import io
import os
import random

import numpy as np
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "main", "scenes.h")
K = 4                                   # drawn four times larger, then shrunk
W, H = 240 * K, 135 * K
QUALITY = 75
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)


def sky(top, bottom):
    return top + (bottom - top) * (yy / H)


def glow(a, x, y, r, strength):
    return a + strength * np.exp(-((xx - x * K) ** 2 + (yy - y * K) ** 2) / (r * K) ** 2)


def mask(draw):
    m = Image.new("L", (W, H))
    draw(ImageDraw.Draw(m))
    return np.asarray(m, np.float32) / 255


def paint(a, draw, value):
    m = mask(draw)
    return a * (1 - m) + value * m


def poly(points):
    return lambda d: d.polygon([(x * K, y * K) for x, y in points], fill=255)


def rect(x, y, w, h, r=0):
    return lambda d: d.rounded_rectangle((x * K, y * K, (x + w) * K - 1, (y + h) * K - 1), r * K, fill=255)


def disc(x, y, r, ry=None):
    return lambda d: d.ellipse(((x - r) * K, (y - (ry or r)) * K, (x + r) * K, (y + (ry or r)) * K), fill=255)


def ridge(rnd, base, amp, rough):
    heights = [base + rnd.uniform(-amp, amp) for _ in range(2)]
    for _ in range(7):
        finer = []
        for a, b in zip(heights, heights[1:]):
            finer += [a, (a + b) / 2 + rnd.uniform(-amp, amp)]
        heights = finer + [heights[-1]]
        amp *= rough
    return [(i * 240 / (len(heights) - 1), h) for i, h in enumerate(heights)]


def stars(a, rnd, count, lowest, moon):
    for _ in range(count):
        x, y = rnd.uniform(0, 240), rnd.uniform(0, lowest)
        if (x - moon[0]) ** 2 + (y - moon[1]) ** 2 > moon[2] ** 2:
            a = paint(a, disc(x, y, rnd.choice([.4, .5, .6, .9])), rnd.uniform(.5, .95))
    return a


def full_moon(a, x, y, r):
    a = paint(glow(a, x, y, r * 2.6, .22), disc(x, y, r), .92)
    for dx, dy, s in ((-.35, -.2, .22), (.25, .3, .28), (.3, -.4, .13), (-.2, .5, .12)):
        a = paint(a, disc(x + dx * r, y + dy * r, s * r), .80)
    return a


def crescent(a, x, y, r):
    a = glow(a, x, y, r * 2.6, .22)
    m = mask(disc(x + r * .5, y - r * .22, r * .92))
    return paint(a, disc(x, y, r), .92) * (1 - m) + a * m


def pine(x, y, h):
    right = []
    for i in range(1, 5):
        right += [(x + h * .09 * i, y - h + h * .23 * i), (x + h * .04 * i, y - h + h * .23 * i)]
    left = [(2 * x - a, b) for a, b in right][::-1]
    return [(x, y - h)] + right + [(x + h * .05, y + 2), (x - h * .05, y + 2)] + left


def night_hills():
    rnd = random.Random(5)
    a = full_moon(stars(sky(.10, .46), rnd, 70, 75, (186, 34, 24)), 186, 34, 15)
    for base, amp, value in ((84, 13, .36), (100, 10, .24), (116, 7, .12)):
        a = paint(a, poly(ridge(rnd, base, amp, .5) + [(240, 136), (0, 136)]), value)
    for _ in range(26):
        x = rnd.uniform(0, 240)
        if not 80 < x < 150:
            a = paint(a, poly(pine(x, rnd.uniform(124, 137), rnd.uniform(18, 38))), .03)
    return a


def moon_lake():
    rnd = random.Random(11)
    a = crescent(stars(sky(.08, .52), rnd, 60, 60, (70, 30, 20)), 70, 30, 11)
    for base, amp, value in ((62, 24, .40), (74, 13, .26), (84, 4, .14)):
        a = paint(a, poly(ridge(rnd, base, amp, .52) + [(240, 90), (0, 90)]), value)
    shore = 90 * K
    rows = np.arange(H - shore)
    mirrored = a[np.clip((shore - 1 - rows * 1.7).astype(int), 0, shore - 1)]
    a = a.copy()
    for i in rows:
        a[shore + i] = np.roll(mirrored[i], int(np.sin(i * i / 900 + i / 5) * (1 + i / 22))) * .72 + .03
    for i in range(16):
        w = rnd.uniform(3, 11) + i * .5
        a = paint(a, rect(70 - w / 2 + rnd.uniform(-4, 4), 92 + i * 2.6, w, .8, .4), .75 - i * .02)
    for i in range(24):
        x = rnd.uniform(0, 60) if i % 2 else rnd.uniform(205, 240)
        a = paint(a, poly([(x, 137), (x + rnd.uniform(-4, 4), 137 - rnd.uniform(10, 30)), (x + 1.4, 137)]), .02)
    return a


def cat_window():
    rnd = random.Random(8)
    a = full_moon(stars(sky(.14, .50), rnd, 55, 85, (150, 38, 24)), 150, 38, 14)
    a = paint(a, poly(ridge(rnd, 100, 7, .5) + [(240, 136), (0, 136)]), .20)
    wall = .075
    for shape in (rect(0, 0, 52, 135), rect(212, 0, 28, 135), rect(0, 0, 240, 7)):
        a = paint(a, shape, wall)
    for shape in (rect(52, 7, 3, 106), rect(209, 7, 3, 106), rect(52, 7, 160, 3), rect(130.5, 7, 3, 106), rect(52, 58, 160, 3)):
        a = paint(a, shape, .03)
    a = paint(a, rect(40, 112, 184, 5, 1), .34)
    a = paint(a, rect(40, 112, 184, 1.2), .62)
    a = paint(a, rect(0, 117, 240, 20), wall)
    for x, y, w, h, value in ((62, 106, 34, 6, .42), (65, 100, 29, 6, .58), (63, 95, 31, 5, .36)):   # books
        a = paint(a, rect(x, y, w, h, 1), value)
        a = paint(a, rect(x + 3, y + 1.5, 1.5, h - 3), .8)
        a = paint(a, rect(x + w - 2, y + 1.2, 2, h - 2.4), .85)
    tail = [(188, 109), (197, 110), (202, 114), (203, 121), (200, 127), (196, 127)]
    for shape in (disc(180, 99, 11, 14), rect(169, 99, 22, 13, 3), disc(177, 81, 8, 7),
                  poly([(170, 80), (170.5, 69), (176, 75)]), poly([(178.5, 75), (184, 69), (184.5, 80)]),
                  lambda d: d.line([(x * K, y * K) for x, y in tail], fill=255, width=4 * K, joint="curve"),
                  disc(196, 127, 2)):
        a = paint(a, shape, 0)
    return a


def bookshelf():
    rnd = random.Random(3)
    a = np.full((H, W), .10, np.float32)
    for bottom in (40, 88, 136):
        x = 2
        while x < 240:
            kind = rnd.random()
            if kind < .07:                                  # a gap
                x += rnd.uniform(4, 9)
                continue
            w, h, value = rnd.uniform(5, 12), rnd.uniform(26, 38), rnd.uniform(.18, .62)
            if x + w > 238:
                break
            top = bottom - h
            if kind > .93:                                  # a book that leans
                lean = h * .28
                a = paint(a, poly([(x + lean, top), (x + lean + w, top + 2), (x + w, bottom), (x, bottom)]), value)
                x += w + lean + 1
                continue
            a = paint(a, rect(x, top, w, h, .8), value)
            a = paint(a, rect(x, top, 1, h), value * .65)
            spine, light = rnd.randrange(4), min(.92, value + .27)
            if spine == 0:
                for y in (4, 6.5, h - 6):
                    a = paint(a, rect(x + 1, top + y, w - 1.5, 1), light)
            elif spine == 1:
                a = paint(a, rect(x + w * .3, top + 7, w * .45, h * .42), light)
            elif spine == 2:
                a = paint(a, disc(x + w / 2 + .3, top + 8, w * .22), light)
                a = paint(a, rect(x + 1, bottom - 5, w - 1.5, 1), light)
            x += w + .7
        for y, thick, value in ((0, 5, .34), (0, 1, .5), (5, 2, .04)):
            a = paint(a, rect(0, bottom + y, 240, thick), value)
    lamp = np.exp(-(((xx - 120 * K) / (150 * K)) ** 2 + ((yy - 50 * K) / (95 * K)) ** 2))
    return a * (.42 + .75 * lamp)


def jpeg(a):
    image = Image.fromarray(np.clip(a * 255, 0, 255).astype(np.uint8)).resize((240, 135), Image.LANCZOS)
    out = io.BytesIO()
    image.save(out, "JPEG", quality=QUALITY, optimize=True)
    return out.getvalue()


def main():
    text = "#pragma once\n// Generated by tools/mkscenes.py: grey 240 x 135 JPEGs, coloured by theme_tint().\n#include <stdint.h>\n"
    for scene in (night_hills, moon_lake, cat_window, bookshelf):
        data = jpeg(scene())
        print(scene.__name__, len(data), "bytes")
        text += f"\nstatic const uint8_t scene_{scene.__name__}[] = {{\n"
        text += "".join("    " + "".join(f"{b}," for b in data[i:i + 28]) + "\n" for i in range(0, len(data), 28)) + "};\n"
    with open(OUT, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
