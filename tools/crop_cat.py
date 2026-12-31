#!/usr/bin/env python3
"""Crop and upscale the cat from a composited frame, so the paw direction can be
checked by eye. Usage: python3 tools/crop_cat.py <in.png> <out.png>
"""
import sys
from PIL import Image

src, dst = sys.argv[1], sys.argv[2]
im = Image.open(src).convert("RGB")
W, H = im.size
px = im.load()

xs, ys = [], []
for y in range(H):
    for x in range(W):
        r, g, b = px[x, y]
        if r > 150 and 70 < g < 160 and b < 120 and r - b > 60:
            xs.append(x)
            ys.append(y)

if not xs:
    print("no cat found")
    sys.exit(1)

print(f"cat bbox: x={min(xs)}..{max(xs)} y={min(ys)}..{max(ys)}")
x0, y0 = max(0, min(xs) - 30), max(0, min(ys) - 30)
x1, y1 = min(W, max(xs) + 30), min(H, max(ys) + 30)
im.crop((x0, y0, x1, y1)).resize(((x1 - x0) * 3, (y1 - y0) * 3), Image.LANCZOS).save(dst)
print(f"saved {dst}")
