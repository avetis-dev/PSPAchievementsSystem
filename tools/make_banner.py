#!/usr/bin/env python3
"""
Draws docs/banner.png: the README banner, pixel text on navy, in the
colours of the xeRAbora family (blue R, gold A, gold rule at the bottom).

    python3 tools/make_banner.py docs/banner.png
"""
import random
import sys
from PIL import Image, ImageDraw, ImageFont

W, H = 1440, 400
BG = (10, 16, 32)
INK = (232, 236, 245)
SOFT = (174, 184, 208)
MUTE = (124, 136, 166)
BLUE = (61, 139, 255)
GOLD = (224, 165, 38)
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"

GLYPHS = {
    "P": ["#####.", "##..##", "##..##", "#####.", "##....", "##....", "##...."],
    "S": [".####.", "##..##", "##....", ".####.", "....##", "##..##", ".####."],
    "f": ["..###.", ".##...", ".##...", "#####.", ".##...", ".##...", ".##..."],
    "o": ["......", "......", ".####.", "##..##", "##..##", "##..##", ".####."],
    "r": ["......", "......", "##.##.", "###...", "##....", "##....", "##...."],
    "x": ["......", "......", "##..##", ".####.", "..##..", ".####.", "##..##"],
    "e": ["......", "......", ".####.", "##..##", "######", "##....", ".####."],
    "R": ["#####.", "##..##", "##..##", "#####.", "##.##.", "##..##", "##..##"],
    "A": ["..##..", ".####.", "##..##", "##..##", "######", "##..##", "##..##"],
    "b": ["##....", "##....", "#####.", "##..##", "##..##", "##..##", "#####."],
    "a": ["......", "......", ".####.", "....##", ".#####", "##..##", ".#####"],
}


def pixel_text(text, size, scale):
    """Text drawn without anti-aliasing at a small size, then blown up:
    every font pixel becomes a scale x scale block."""
    font = ImageFont.truetype(FONT, size)
    l, t, r, b = font.getbbox(text)
    img = Image.new("L", (r - l + 2, b - t + 2), 0)
    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    d.text((1 - l, 1 - t), text, font=font, fill=255)
    return img.resize((img.width * scale, img.height * scale), Image.NEAREST)


def main(out):
    img = Image.new("RGB", (W, H), BG)

    # the title in a chunky pixel face drawn here, R and A in the family
    # colours, "for" quieter
    words = [("PSP", [INK] * 3), ("for", [MUTE] * 3), ("xeRAbora", [INK, INK, BLUE, GOLD] + [INK] * 4)]
    unit, gap, space = 9, 1, 4
    width = sum(len(w) * (6 + gap) - gap for w, _ in words) + space * (len(words) - 1)
    x = (W - width * unit) // 2 - 60
    top = 195 - 7 * unit
    d0 = ImageDraw.Draw(img)
    for w, cols in words:
        for ch, c in zip(w, cols):
            for row, bits in enumerate(GLYPHS[ch]):
                for col, bit in enumerate(bits):
                    if bit == "#":
                        px, py = x + col * unit, top + row * unit
                        d0.rectangle([px, py, px + unit - 1, py + unit - 1], fill=c)
            x += (6 + gap) * unit
        x += (space - gap) * unit
    title_end = x - (space - gap) * unit

    sub = pixel_text("RetroAchievements on a real PSP", 10, 3)
    img.paste(SOFT, ((W - sub.width) // 2 - 60, 240), sub)

    # a drift of pixels off the end of the title
    rnd = random.Random(359)
    d = ImageDraw.Draw(img)
    for _ in range(110):
        dx = rnd.random() ** 1.6
        px = title_end + 20 + int(dx * (W - title_end - 30))
        py = int(H * 0.45 + rnd.gauss(0, 70 * (0.4 + dx)))
        if not 10 < py < H - 30:
            continue
        s = rnd.choice([3, 3, 4, 5, 6, 8, 10]) if dx < 0.5 else rnd.choice([2, 3, 4, 5])
        c = rnd.choice([INK, SOFT, MUTE, MUTE, BLUE, GOLD])
        f = 0.35 + 0.65 * (1 - dx)
        c = tuple(int(BG[i] + (c[i] - BG[i]) * f) for i in range(3))
        d.rectangle([px, py, px + s - 1, py + s - 1], fill=c)

    d.rectangle([0, H - 8, W, H], fill=GOLD)
    img.save(out)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "docs/banner.png")
