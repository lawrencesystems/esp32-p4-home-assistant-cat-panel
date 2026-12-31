#!/usr/bin/env python3
"""Extract sample frames from the finished GIF for review.

Usage: python3 tools/gif_frames.py <gif> <outdir>
"""
import sys
from pathlib import Path

from PIL import Image

src, outdir = sys.argv[1], Path(sys.argv[2])
outdir.mkdir(parents=True, exist_ok=True)

im = Image.open(src)
n = im.n_frames
print(f"frames={n} size={im.size}")

# Sample evenly: start, early, middle, late, end
picks = sorted({0, n // 4, n // 2, (3 * n) // 4, n - 1})
for idx in picks:
    im.seek(idx)
    p = outdir / f"frame_{idx:02d}.png"
    im.convert("RGB").save(p)
    print(f"  saved {p}")
