#!/usr/bin/env python3
"""Generate a compact anti-aliased ASCII glyph atlas for the native SDL2 renderer."""
import glob
import os
import sys
from PIL import Image, ImageDraw, ImageFont

if len(sys.argv) != 2:
    raise SystemExit("usage: generate_font_atlas.py output_dir")

output_dir = sys.argv[1]
os.makedirs(output_dir, exist_ok=True)
candidates = (
    glob.glob("/usr/share/fonts/**/*NotoSans-SemiBold.ttf", recursive=True)
    + glob.glob("/usr/share/fonts/**/*NotoSans-Medium.ttf", recursive=True)
    + glob.glob("/usr/share/fonts/**/*NotoSans-Regular.ttf", recursive=True)
    + glob.glob("/usr/share/fonts/**/*DejaVuSans.ttf", recursive=True)
)
if not candidates:
    raise SystemExit("No readable sans-serif font found; install fonts-noto-core")

font = ImageFont.truetype(candidates[0], 24)
cell_w, cell_h = 24, 32
columns = 16
glyph_count = 95
rows = (glyph_count + columns - 1) // columns
atlas = Image.new("RGB", (columns * cell_w, rows * cell_h), (0, 0, 0))
draw = ImageDraw.Draw(atlas)

for index, codepoint in enumerate(range(32, 127)):
    character = chr(codepoint)
    col, row = index % columns, index // columns
    box = draw.textbbox((0, 0), character, font=font)
    width, height = box[2] - box[0], box[3] - box[1]
    x = col * cell_w + (cell_w - width) // 2 - box[0]
    y = row * cell_h + (cell_h - height) // 2 - box[1]
    draw.text((x, y), character, font=font, fill=(255, 255, 255))

atlas.save(os.path.join(output_dir, "font_atlas.bmp"), format="BMP")
print("Generated antialiased font atlas:", atlas.size, "using", candidates[0])
