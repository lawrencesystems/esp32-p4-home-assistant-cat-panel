#!/usr/bin/env python3
"""Render docs/img/cat-knock.gif: the cat batting an icon off a tile.

This reproduces the real sequence from house/cat_engine.h rather than just
looping the bat sprite, so the GIF shows the same thing the device does:

  1. she crouches beside the tile, 74px to its right, facing left
  2. first bat  -> the icon wobbles but stays put
  3. second bat -> the icon leaves
  4. the icon flies with gravity 900 px/s^2, vy0 = -170, spinning
  5. it bounces once (vy *= -0.38, vx *= 0.6, va *= 0.5) when it lands fast
  6. it settles lying on a side

The wobble is sin(wob*18) * wob * 0.35 rad with wob decaying at 1.8/s, and the
settled angle snaps to the nearest half-turn plus a quarter turn.

Usage:
    ~/.esphome-venv/bin/python tools/make_knock_gif.py
Needs: sim-shots/bg_clean.png  (tools/make_bg.py, cat switched off)
"""
import json
import math
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SPR, SHOTS, OUT = ROOT / "sprites", ROOT / "sim-shots", ROOT / "docs" / "img"
OUT.mkdir(parents=True, exist_ok=True)

# --- panel geometry, mirroring cat_engine.h -----------------------------------
SCR_W, SCR_H = 1024, 600
FLOOR_Y = 596
SHELF = [104, 266, 428, FLOOR_Y]
ICON_BOX = 64
TILE_W, TILE_H, TILE_X0, TILE_Y0 = 252, 162, 20, 104

TILE = 4                                  # the tile she knocks
TX = TILE_X0 + TILE_W * (TILE % 3) + 119  # tile centre x
TY = TILE_Y0 + TILE_H * (TILE // 3) + 74  # tile centre y

GRAV = 900.0
BOUNCE_VY = 140.0
# The engine targets FLOOR_Y - 24 = 572, which on a 600px panel is the very
# bottom edge: the icon lands on bare background and reads as invisible. Land
# it on the tile row below instead, where it is clearly "on the floor" against
# a tile surface and still inside the frame.
FALL_TO = TILE_Y0 + TILE_H * 2 + 74 + 40

man = json.load(open(SPR / "manifest.json"))
poses = {p["pose"]: p for p in man["poses"]}

BG = Image.open(SHOTS / "bg_clean.png").convert("RGB").resize(
    (SCR_W, SCR_H), Image.LANCZOS).convert("RGBA")


def sprite(pose, idx):
    """Load a sprite frame, mirrored when the engine faces left."""
    im = Image.open(SPR / f"{pose}_{idx}.png").convert("RGBA")
    return im.transpose(Image.FLIP_LEFT_RIGHT)


def paste(canvas, im, x, y, anchor, rot=0.0):
    """Composite with the sprite's anchor at (x, y), optionally rotated."""
    if rot:
        im = im.rotate(-math.degrees(rot), expand=True, resample=Image.BICUBIC)
        ax = anchor[0] + (im.width - Image.open(SPR / "_").width if False else 0)
    canvas.alpha_composite(im, (int(x - anchor[0]), int(y - anchor[1])))


def icon_image(src_png):
    return Image.open(src_png).convert("RGBA")


# --- the tile's own icon, taken from the clean background ---------------------
# bg_clean.png has every icon in place, so crop the one we are going to knock.
tile_icon = BG.crop((TX - ICON_BOX // 2, TY - ICON_BOX // 2,
                     TX + ICON_BOX // 2, TY + ICON_BOX // 2))


def frame(cat_pose, cat_idx, icon_state, wobble=0.0, cat_x=None):
    """One composited frame: cat in a pose, icon in a state."""
    c = BG.copy()

    # --- the icon ---------------------------------------------------------
    # The clean background has every icon in place, so once this tile's icon
    # leaves it must be erased from the copy or it appears in two places. Erase
    # by copying this tile's own blank surround: sample a ring of the tile that
    # is away from the icon, and fill the icon box with it.
    if icon_state != "home":
        # Tile surface colour, sampled well clear of the icon and the label.
        surf = BG.getpixel((TX, TY - 58))
        draw = ImageDraw.Draw(c)
        draw.rectangle([TX - ICON_BOX // 2 - 2, TY - ICON_BOX // 2 - 2,
                        TX + ICON_BOX // 2 + 2, TY + ICON_BOX // 2 + 2],
                       fill=surf)

    if icon_state == "home":
        if wobble:
            rot = math.sin(wobble * 18) * wobble * 0.35
            im = tile_icon.rotate(-math.degrees(rot), expand=True,
                                  resample=Image.BICUBIC)
            c.alpha_composite(im, (TX - im.width // 2, TY - im.height // 2))
        # else: the icon is already in the background, nothing to draw
    else:
        ix, iy, ang = icon_state
        im = tile_icon.rotate(-math.degrees(ang), expand=True,
                              resample=Image.BICUBIC)
        c.alpha_composite(im, (int(ix - im.width / 2), int(iy - im.height / 2)))

    # --- the cat ----------------------------------------------------------
    p = poses[cat_pose]
    im = sprite(cat_pose, cat_idx)
    ax = im.width - int(p["anchor_x"] * (SCR_W / 640))  # mirrored anchor
    ay = int(p["anchor_y"] * (SCR_W / 640))
    cx = cat_x if cat_x is not None else TX + 74
    c.alpha_composite(im, (int(cx - ax), int(TY + 30 - ay)))
    return c


def simulate():
    """Run the engine's icon physics and return a list of (x, y, angle)."""
    x, y = float(TX), float(TY)
    vx = -60.0          # rnd_(30,90) with the middle column's sign
    vy = -170.0
    va = -6.5           # rnd_(5,8)
    ang = 0.0
    gy = float(FALL_TO)
    dt = 1 / 30.0
    out = []
    for _ in range(60):
        vy += GRAV * dt
        x = max(34.0, min(730.0, x + vx * dt))
        y += vy * dt
        ang += va * dt
        if y > gy:
            y = gy
            if vy > BOUNCE_VY:
                vy *= -0.38
                vx *= 0.6
                va *= 0.5
            else:
                # settle lying on a side
                ra = round((ang - math.pi / 2) / math.pi) * math.pi + math.pi / 2
                out.append((x, y, ra))
                break
        out.append((x, y, ang))
    return out


def main():
    W, H = 640, 375
    scale = W / SCR_W
    frames, durs = [], []

    # 1. crouch, preparing
    for _ in range(3):
        frames.append(frame("crouch", 1, "home", wobble=0.0))
        durs.append(140)

    # 2. first bat: wobble, icon stays
    wob = 1.0
    for i in (0, 1, 2):
        frames.append(frame("bat", i, "home", wobble=wob))
        durs.append(90)
        wob = max(0.0, wob - 0.22)

    # 3. second bat: the icon leaves
    for i in (3, 4, 5):
        frames.append(frame("bat", i, "home", wobble=wob))
        durs.append(90)

    # 4-6. flight, bounce, settle
    path = simulate()
    for (ix, iy, ang) in path:
        frames.append(frame("bat", 5, (ix, iy, ang), wobble=0.0))
        durs.append(45)

    # 7. hold on the fallen icon so the result reads
    last = path[-1]
    for _ in range(6):
        frames.append(frame("look", 2, last, wobble=0.0))
        durs.append(160)

    # downscale and quantise
    small = [f.resize((W, H), Image.LANCZOS).convert("RGB")
             .quantize(colors=160, method=Image.MEDIANCUT) for f in frames]

    out = OUT / "cat-knock.gif"
    small[0].save(out, save_all=True, append_images=small[1:],
                  duration=durs, loop=0, optimize=True, disposal=2)
    print(f"  cat-knock.gif: {len(small)} frames, {out.stat().st_size/1024:.0f} kB")
    small[0].convert("RGB").save("/tmp/knock_a.png")
    small[len(small) // 2].convert("RGB").save("/tmp/knock_b.png")
    small[-1].convert("RGB").save("/tmp/knock_c.png")
    print("  saved /tmp/knock_a.png, _b.png, _c.png for review")


if __name__ == "__main__":
    main()
