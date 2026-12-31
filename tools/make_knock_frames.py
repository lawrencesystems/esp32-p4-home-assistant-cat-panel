#!/usr/bin/env python3
"""Capture the real knock animation from the simulator, frame by frame.

This does NOT re-implement the animation. It triggers the panel's own
`esphome.crowpanel_101_cat_play` action with what=knock and photographs the
screen at short intervals while the icon is in flight, so every frame is
exactly what the device renders: the cat's position, the wobble, the icon
leaving, the arc, the bounce and the settle.

The engine's timing (house/cat_engine.h, knock_):
    crouch 0.7s -> bat, pause 0.2 -> wobble -> bat, pause 0.3 -> icon FLY
    then gravity 900, one bounce, settle lying on a side, then LOOK 1.6s

So the interesting window is roughly 0.9s to 2.6s after the call.

Usage:
    ~/.esphome-venv/bin/python tools/make_knock_frames.py
Writes: knock-frames/knock_NN.png
"""
import asyncio
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sim_test as S  # noqa: E402

OUT = Path(__file__).resolve().parent.parent / "knock-frames"
TILE = 4

# (label, seconds after the cat_play call)
#
# The walk dominates and is easy to miss: she travels at 95 px/s (go_ default),
# so from a corner she needs several seconds to reach the tile before she ever
# crouches. Sample the approach as well as the action, and pick the frames that
# actually show each moment when building the GIF.
#
# The icon leaves and comes BACK: the engine has a BACK state that flies it home
# over 0.45s, so a coarse sample straddles the whole event and never catches it
# away. Sample the 4.2-6.6s window densely instead. Confirmed by eye that the
# tile is empty at ~5.0s, so that is the region to saturate.
#
# These three timings come from the gallery test, which was written against the
# real engine and passes: t_gallery captures cat_knock at 6, 8 and 9.5 seconds.
# Invented timings did not work, because the cat walks at 95 px/s and the icon
# only leaves for a narrow window, so use the proven ones.
#
# Sample densely around each of them: the icon is away for well under a second,
# so a coarse sample straddles the event.
MOMENTS = []
for base in (6.0, 8.0, 9.5):
    for k in range(12):
        t = base - 0.6 + k * 0.1
        MOMENTS.append((f"t{base:g}_{k:02d}", round(t, 2)))
MOMENTS.sort(key=lambda m: m[1])


async def main():
    OUT.mkdir(exist_ok=True)
    async with S.Sim() as s:
        # Keep quiet hours out of the way so the cat is free to perform.
        s.c.time_command(s.keys["Cat Quiet Hours Start"], 3, 0, 0)
        s.c.time_command(s.keys["Cat Quiet Hours End"], 3, 0, 0)
        await asyncio.sleep(1.1)

        await s.play("knock", TILE)
        t0 = time.time()
        for label, t in MOMENTS:
            await asyncio.sleep(max(0, t - (time.time() - t0)))
            path = await s.shot(f"knock_{label}")
            print(f"  {t:5.2f}s  {label:7} -> {path.name}")

        print(f"\nwrote {len(MOMENTS)} frames to {OUT.relative_to(OUT.parent.parent) or '.'}")


if __name__ == "__main__":
    asyncio.run(main())
