# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
#
# Usage: python3 tools/mkicon.py metadata
# Draws the app icon: a dented steel barrel leaking glowing green slime, on a
# dark red tile. Original art: not id Software's Doom logo or sprites.
import sys
from PIL import Image, ImageDraw, ImageFilter

S = 512
out = sys.argv[1]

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
