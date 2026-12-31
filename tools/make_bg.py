#!/usr/bin/env python3
"""Capture a clean panel background (cat off) for the README GIF.

Reuses the simulator harness exactly as sim_test.py does: same Xvfb display, same
fake Home Assistant, same tap/shot plumbing. The only difference is that it turns
the Cat switch off before shooting, so the frame contains no cat at all.

Usage:
    ~/.esphome-venv/bin/python tools/make_bg.py
Writes: sim-shots/bg_clean.png
"""
import asyncio
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sim_test as S  # noqa: E402


async def main():
    async with S.Sim() as s:
        # Cat off -> no cat anywhere on the panel
        s.c.switch_command(s.keys["Cat"], False)
        await asyncio.sleep(1.5)
        await s.shot("bg_clean")
        print("wrote sim-shots/bg_clean.png")


if __name__ == "__main__":
    asyncio.run(main())
