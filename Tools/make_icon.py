"""Draws the Better Blueprinters icon: a Blueprint Designer floor seen from above, walls standing on its edge, a
smaller blueprint loaded in one corner and the dashed buffer zone around it.

  python Tools/make_icon.py

Writes Docs/Images/icon-1080.png, Docs/Images/icon-512.png and Resources/Icon128.png (see D:/SFMod/Tools/Icons/iconkit.py).
"""
import sys

sys.path.insert(0, r"D:\SFMod\Tools\Icons")
import iconkit
from iconkit import s, box

BACKGROUND_TOP = (30, 40, 58)
BACKGROUND_BOTTOM = (14, 18, 28)
FLOOR = (36, 92, 170)
FLOOR_LINE = (92, 150, 225)
FRAME = (210, 222, 238)
ORANGE = (250, 149, 73)
ORANGE_DARK = (190, 100, 38)
LOADED = (120, 190, 255)
BUFFER = (250, 200, 120)

FLOOR_MIN, FLOOR_MAX = 136, 376  # Designer floor, 5 tiles.
TILE = (FLOOR_MAX - FLOOR_MIN) / 5
BUFFER_MIN, BUFFER_MAX = 84, 428
WALL_HALF = 9

image, draw = iconkit.canvas(BACKGROUND_TOP, BACKGROUND_BOTTOM)

# Dashed buffer zone around the designer.
dash, gap = 22, 14
for edge in range(4):
    pos = BUFFER_MIN
    while pos < BUFFER_MAX:
        end = min(pos + dash, BUFFER_MAX)
        if edge == 0:
            segment = (pos, BUFFER_MIN, end, BUFFER_MIN)
        elif edge == 1:
            segment = (pos, BUFFER_MAX, end, BUFFER_MAX)
        elif edge == 2:
            segment = (BUFFER_MIN, pos, BUFFER_MIN, end)
        else:
            segment = (BUFFER_MAX, pos, BUFFER_MAX, end)
        draw.line(box(*segment), fill=BUFFER, width=int(s(6)))
        pos += dash + gap

# Designer floor with its tile grid.
draw.rectangle(box(FLOOR_MIN, FLOOR_MIN, FLOOR_MAX, FLOOR_MAX), fill=FLOOR)
for i in range(1, 5):
    p = FLOOR_MIN + i * TILE
    draw.line(box(p, FLOOR_MIN, p, FLOOR_MAX), fill=FLOOR_LINE, width=int(s(3)))
    draw.line(box(FLOOR_MIN, p, FLOOR_MAX, p), fill=FLOOR_LINE, width=int(s(3)))

# A smaller blueprint loaded into the bottom-right tiles.
loaded = (FLOOR_MIN + 2 * TILE + 8, FLOOR_MIN + 2 * TILE + 8, FLOOR_MAX - 8, FLOOR_MAX - 8)
draw.rounded_rectangle(box(*loaded), radius=s(10), outline=LOADED, width=int(s(7)))

# Designer frame.
draw.rectangle(box(FLOOR_MIN, FLOOR_MIN, FLOOR_MAX, FLOOR_MAX), outline=FRAME, width=int(s(6)))

# Walls centered on the top and left edges, half outside the frame.
for x0, y0, x1, y1 in (
    (FLOOR_MIN - WALL_HALF, FLOOR_MIN - WALL_HALF, FLOOR_MIN + 2 * TILE, FLOOR_MIN + WALL_HALF),
    (FLOOR_MIN - WALL_HALF, FLOOR_MIN - WALL_HALF, FLOOR_MIN + WALL_HALF, FLOOR_MIN + 2 * TILE),
):
    draw.rectangle(box(x0, y0, x1, y1), fill=ORANGE, outline=ORANGE_DARK, width=int(s(3)))

iconkit.save(image, __file__)
