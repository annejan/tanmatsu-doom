# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
#
# Usage: python3 tools/mkicon.py <folder> [doom|heretic|hexen]
# Draws an app icon. Original art, not the games' logos or sprites:
# doom: a steel barrel leaking glowing green slime, on a dark red tile;
# heretic: a closed spell book with a green rune, on a dark green tile;
# hexen: a blue mana crystal over a wooden staff, on a dark blue tile.
import sys
from PIL import Image, ImageDraw, ImageFilter

S = 512
out = sys.argv[1]
game = sys.argv[2] if len(sys.argv) > 2 else "doom"


def tile(fill, edge):
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((8, 8, S - 8, S - 8), radius=72, fill=fill)
    d.rounded_rectangle((8, 8, S - 8, S - 8), radius=72, outline=edge, width=14)
    return img


def glow(img, box, colour, blur):
    layer = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(layer).ellipse(box, fill=colour)
    img.alpha_composite(layer.filter(ImageFilter.GaussianBlur(blur)))


def heretic():
    img = tile((14, 44, 22, 255), (4, 18, 8, 255))
    glow(img, (110, 110, 402, 402), (90, 255, 90, 120), 40)
    d = ImageDraw.Draw(img)
    # the book: pages, cover, spine, clasp
    d.rounded_rectangle((132, 112, 392, 412), radius=18, fill=(226, 214, 176, 255))
    d.rounded_rectangle((116, 98, 376, 398), radius=18, fill=(92, 40, 24, 255))
    d.rectangle((116, 98, 152, 398), fill=(62, 24, 14, 255))
    d.rounded_rectangle((346, 220, 396, 276), radius=10, fill=(200, 170, 70, 255))
    # corner fittings
    for x, y in ((152, 98), (340, 98), (152, 362), (340, 362)):
        d.rectangle((x, y, x + 36, y + 36), fill=(200, 170, 70, 255))
    # the rune: a ring with a triangle in it
    d.ellipse((186, 160, 330, 304), outline=(120, 255, 100, 255), width=14)
    d.polygon(((258, 178), (318, 280), (198, 280)), outline=(120, 255, 100, 255), width=12)
    return img


def hexen():
    img = tile((14, 22, 60, 255), (4, 8, 26, 255))
    d = ImageDraw.Draw(img)
    # the staff, leaning
    d.line(((150, 440), (300, 180)), fill=(110, 70, 36, 255), width=34)
    d.line(((158, 430), (300, 186)), fill=(150, 100, 52, 255), width=10)
    glow(img, (180, 40, 420, 280), (80, 160, 255, 150), 34)
    d = ImageDraw.Draw(img)
    # the crystal: a long diamond in two shades, with a highlight
    top, mid, bot, left, right = (300, 56), (300, 160), (300, 268), (236, 160), (364, 160)
    d.polygon((top, right, bot, left), fill=(70, 140, 240, 255))
    d.polygon((top, mid, bot, left), fill=(130, 200, 255, 255))
    d.line((top, (270, 120)), fill=(230, 245, 255, 255), width=8)
    # small motes of mana
    for x, y, r in ((200, 120, 10), (390, 230, 8), (360, 70, 7), (220, 260, 6)):
        d.ellipse((x - r, y - r, x + r, y + r), fill=(170, 220, 255, 255))
    return img


if game != "doom":
    img = {"heretic": heretic, "hexen": hexen}[game]()
    for size in (16, 32, 64):
        img.resize((size, size), Image.LANCZOS).save(f"{out}/icon{size}.png")
    sys.exit(0)

img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
d.rounded_rectangle((8, 8, S - 8, S - 8), radius=72, fill=(70, 12, 8, 255))
d.rounded_rectangle((8, 8, S - 8, S - 8), radius=72, outline=(30, 4, 2, 255), width=14)

# slime pool under the barrel, with a glow
glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
g = ImageDraw.Draw(glow)
g.ellipse((96, 360, 416, 460), fill=(120, 255, 60, 170))
glow = glow.filter(ImageFilter.GaussianBlur(22))
img.alpha_composite(glow)
d = ImageDraw.Draw(img)
d.ellipse((120, 378, 392, 444), fill=(110, 220, 50, 255))
d.ellipse((150, 388, 330, 420), fill=(190, 255, 120, 255))

# the barrel: body, shadow side, light edge, two bands
x0, x1, y0, y1 = 166, 346, 120, 410
d.rounded_rectangle((x0, y0, x1, y1), radius=26, fill=(120, 128, 134, 255))
d.rounded_rectangle((x0 + 112, y0, x1, y1), radius=26, fill=(78, 84, 90, 255))
d.rectangle((x0 + 18, y0 + 10, x0 + 34, y1 - 10), fill=(186, 192, 196, 255))
for y in (y0 + 60, y1 - 70):
    d.rectangle((x0 - 6, y, x1 + 6, y + 22), fill=(52, 56, 60, 255))
# the lid, with slime running over the edge
d.ellipse((x0, y0 - 26, x1, y0 + 26), fill=(96, 102, 108, 255))
d.ellipse((x0 + 18, y0 - 16, x1 - 18, y0 + 16), fill=(110, 220, 50, 255))
for x, h in ((x0 + 40, 70), (x0 + 96, 120), (x0 + 140, 50)):
    d.rounded_rectangle((x, y0, x + 22, y0 + h), radius=11, fill=(110, 220, 50, 255))
    d.ellipse((x - 2, y0 + h - 14, x + 24, y0 + h + 10), fill=(110, 220, 50, 255))

for size in (16, 32, 64):
    img.resize((size, size), Image.LANCZOS).save(f"{out}/icon{size}.png")
