#!/usr/bin/env python3
"""Assemble docs/img/cat-knock.gif from frames captured by make_knock_frames.py.

Every frame here is a REAL screenshot of the simulator running the panel's own
knock animation. Nothing is composited or re-implemented: the cat's walk, the
crouch, both bats, the wobble, the icon leaving, its arc, the bounce and the
settle are all what the device renders.

Usage:
    ~/.esphome-venv/bin/python tools/assemble_knock_gif.py
Reads:  knock-frames/knock_*.png
Writes: docs/img/cat-knock.gif
"""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
FRAMES = ROOT / "knock-frames"
OUT = ROOT / "docs" / "img"

# (frame suffix, milliseconds to hold)
#
# Timings are chosen so the sequence reads: she arrives, crouches, bats twice,
# the icon wobbles then leaves, falls, bounces, and settles. The walk frames are
# kept short because the interesting part is the knock, not the approach.
# Real captured frames, in the order they happened. The 9.5s burst is the one
# that caught the icon actually leaving: t9.5_02 shows it mid-fall and
# t9.5_06/07/08 show it lying on the floor with the tile empty. Verified by eye.
SEQUENCE = [
    ("t9.5_00", 300),   # she is at the tile, icon still in place
    ("t9.5_01", 200),
    ("t9.5_02", 140),   # icon in mid-air
    ("t9.5_03", 140),
    ("t9.5_04", 160),
    ("t9.5_05", 160),
    ("t9.5_06", 220),   # landed, tile empty
    ("t9.5_07", 320),   # hold so the result reads
    ("t9.5_08", 320),
    ("t9.5_09", 700),   # settle
]

WIDTH = 640


def main():
    missing = [n for n, _ in SEQUENCE if not (FRAMES / f"knock_{n}.png").exists()]
    if missing:
        raise SystemExit(f"missing frames, run make_knock_frames.py first: {missing}")

    frames, durs = [], []
    for name, ms in SEQUENCE:
        im = Image.open(FRAMES / f"knock_{name}.png").convert("RGB")
        h = int(im.height * WIDTH / im.width)
        im = im.resize((WIDTH, h), Image.LANCZOS)
        frames.append(im.quantize(colors=160, method=Image.MEDIANCUT))
        durs.append(ms)

    out = OUT / "cat-knock.gif"
    frames[0].save(out, save_all=True, append_images=frames[1:],
                   duration=durs, loop=0, optimize=True, disposal=2)
    total = sum(durs) / 1000
    print(f"  cat-knock.gif: {len(frames)} frames, {total:.1f}s long, "
          f"{out.stat().st_size/1024:.0f} kB")


if __name__ == "__main__":
    main()
