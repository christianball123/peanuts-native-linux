#!/usr/bin/env python3
"""Draws Pocket Armada's logo, two screens under a sail, and writes it as the
engine takes it (Pocket Native's own logos are not free to use in a fork):

    logo.png      256x256, the icon
    colour.rgba   u16 width, u16 height, then RGBA, 128 high
    mono.alpha    u16 width, u16 height, then alpha bytes, 112 high

    pocket/logo/make_logo.py
"""
import struct
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
S = 4            # drawn this many times bigger
NIGHT, SEA, SAIL, LIGHT = (19, 32, 56, 255), (38, 166, 154, 255), (255, 179, 71, 255), (238, 244, 250, 255)


def box(draw, area, radius, fill):
    draw.rounded_rectangle([side * S for side in area], radius * S, fill=fill)


def shape(draw, points, fill):
    draw.polygon([(x * S, y * S) for x, y in points], fill=fill)


def picture(mono):
    image = Image.new("RGBA", (256 * S, 256 * S))
    draw = ImageDraw.Draw(image)
    clear = (0, 0, 0, 0)
    body, top, bottom, sail, mast = (LIGHT, clear, clear, LIGHT, LIGHT) if mono else (NIGHT, SEA, LIGHT, SAIL, LIGHT)
    box(draw, (8, 8, 248, 248), 44, body)
    # the wide screen, with a sail on it, and the smaller one under it
    box(draw, (30, 30, 226, 142), 12, top)
    shape(draw, [(122, 44), (122, 112), (72, 112)], sail)
    shape(draw, [(132, 56), (132, 112), (176, 112)], sail if mono else LIGHT)
    shape(draw, [(64, 119), (192, 119), (176, 133), (80, 133)], mast if mono else NIGHT)
    box(draw, (72, 156, 184, 228), 10, bottom)
    # the d-pad and the buttons beside it
    ink = clear if mono else LIGHT
    box(draw, (32, 186, 62, 196), 3, ink)
    box(draw, (42, 176, 52, 206), 3, ink)
    for x, y in ((209, 177), (209, 205), (195, 191), (223, 191)):
        draw.ellipse([(x - 6) * S, (y - 6) * S, (x + 6) * S, (y + 6) * S], fill=ink)
    return image


def main():
    colour, mono = picture(False), picture(True)
    colour.resize((256, 256), Image.LANCZOS).save(HERE / "logo.png", optimize=True)
    small = colour.resize((128, 128), Image.LANCZOS)
    (HERE / "colour.rgba").write_bytes(struct.pack("<HH", *small.size) + small.tobytes())
    small = mono.resize((112, 112), Image.LANCZOS)
    (HERE / "mono.alpha").write_bytes(struct.pack("<HH", *small.size) + small.getchannel("A").tobytes())


main()
