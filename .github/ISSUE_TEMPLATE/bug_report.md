---
name: Bug report
about: Something on the panel is not working
title: ""
labels: bug
assignees: ""
---

**Read the board-revision section of the README first.** A V1.0 board with this config
lights the screen and serves a web page but never connects to Wi-Fi, which looks like a
dead radio rather than a wiring fault. Most "broken Wi-Fi" reports are that.

## Board revision

**Required.** Printed on the back of the PCB.

- Hardware revision: <!-- V1.0 / V1.1 / V1.2 / V1.3 / V2.0 -->
- Chip revision: <!-- the "ESP32-P4 (revision vX.X)" line from the first lines of the USB log -->

If you do not know these, the panel will not help you. Run
`esphome logs crowpanel-101.yaml --device <ip>` or read the silkscreen.

## What you expected

<!-- What you did, and what should have happened -->

## What happened

<!-- What actually happened -->

## Logs

Paste the output of:

```bash
~/.esphome-venv/bin/esphome logs crowpanel-101.yaml --device <panel-ip>
```

**Do not post your Wi-Fi password, API key, OTA password or AP password.** Redact them.
This repository's config reads them from `secrets.yaml`, but a log can still echo enough
to be a problem.

## Environment

- ESPHome version: <!-- `esphome version` -->
- Home Assistant version: <!-- Settings > About -->
- How you flashed it: <!-- first flash over USB, or OTA -->
- Which VLAN/network it is on, and whether mDNS discovery was expected to work
  <!-- it will not cross a VLAN boundary; the panel must be added by IP -->
