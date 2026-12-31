# ESP32-P4 Home Assistant wall panel, with a cat

An [$86 Elecrow CrowPanel](https://www.elecrow.com/crowpanel-advanced-10-1inch-esp32-p4-hmi-ai-display-1024x600-ips-touch-screen-wifi-6.html)
running [ESPHome](https://esphome.io) as a local Home Assistant wall panel. Nine light
tiles, a garage door that needs a deliberate hold to operate, a colour page, and a cat
that knocks the icons over.

No cloud. No polling from a third party. Every value on the screen comes from your own
Home Assistant over an encrypted connection.

<p align="center">
  <img src="docs/img/house.png" alt="The House page: nine light tiles, the garage card, a clock, and the cat" width="720">
</p>

**[Watch the build video](https://youtu.be/Il_YIzSqAjM)** (6:41) &middot;
**[Read the write-up](https://forums.lawrencesystems.com/t/crowpanel-advanced-10-1-esp32-p4-as-an-esphome-home-assistant-wall-panel/27358)**

## The cat

She is pre-rendered sprite animation, not a game engine. Fourteen poses, 104 frames,
drawn once and played back, which is why she costs almost nothing to run.

<p align="center">
  <img src="docs/img/cat.gif" alt="The cat swiping at an icon, knocking it over, climbing, perching, playing with yarn, and napping" width="640">
</p>

| She | When |
|---|---|
| Knocks icons over, climbs the tiles, plays with yarn, does zoomies | On a timer, at random |
| Runs over to look | When the garage starts to move |
| Sits and stares | At an open garage, during quiet hours |
| Yawns and curls up, eyes only | When the last light goes off |
| Bats the last clock digit off | At the top of the hour; it climbs back by itself |

Touch her and she is petted. In front of a tile, a tap belongs to the tile and a
half-second hold belongs to her, so she never eats your input.

She can be turned off entirely from the Home Assistant device page, and every behaviour
is a switch or a number there. To force one animation:

```yaml
action: esphome.crowpanel_101_cat_play
data:
  what: zoomies     # knock climb yarn nap perch swipe zoomies garage lights_out clock guest
  tile: 4           # 0-8
```

She only plays an animation. Nothing in your house is switched.

## What it does

| Page | |
|---|---|
| **House** | Nine light tiles in a 3x3 grid, the garage door, a clock, and a count of lights on |
| **Colours** | Pick one of three colour-capable lights, then drag for a colour, use a preset, or drag brightness |

Tiles show what Home Assistant reports and never a guess. Without HA they read "No
response" rather than pretending.

The garage needs a **one-second hold** to open or close, and a single tap while the door
is moving stops it. That is deliberate: a wall panel in a hallway should not open your
garage because someone brushed it.

<p align="center">
  <img src="docs/img/garage.png" alt="The garage card mid-open, with hold-to-open and stop controls" width="720">
</p>

## Check your board revision first

**This is the one that will waste your afternoon if you skip it.**

The ESP32-P4 has no radio. Wi-Fi is carried by an ESP32-C6 beside it over a 4-bit SDIO
bus, and **Elecrow wired that bus in the opposite direction on board revision V1.0**
compared to V1.1 and later.

| Board revision | SDIO D0-D3 |
|---|---|
| V1.1 / V1.2 | GPIO **17, 16, 15, 14** |
| V1.0 | GPIO 14, 15, 16, 17 |

This repository is configured for **V1.1 / V1.2**. The revision is printed on the back
of the board.

If you have a V1.0 board and use this config unchanged, you get the worst possible
symptom: **the screen lights up, the web server comes up, and Wi-Fi never connects at
all.** It looks like a dead radio, not a wiring fault. Swap the four `d0_pin` to `d3_pin`
values in `crowpanel-101.yaml` if your board says V1.0.

Separately, this unit's silicon is **pre-revision 3.0**, which needs
`engineering_sample: true` and `cpu_frequency: 360MHZ`. The first lines of the USB log
print the chip revision; if yours says v3.0 or later, those two settings are wrong for
you.

## Hardware

| | |
|---|---|
| Panel | Elecrow CrowPanel Advanced 10.1", SKU **DHE04310D** |
| SoC | ESP32-P4NRW32, dual RISC-V, 16 MB flash, 32 MB PSRAM |
| Radio | ESP32-C6 over 4-bit SDIO (the P4 has none) |
| Display | 1024x600 IPS over MIPI-DSI, EK79007 |
| Touch | GT911 capacitive, I2C |
| Audio | PDM microphone and a 3 W speaker, both present but **not enabled** |
| Power | 8-10 W with the screen on. Use the UART3 5 V input or the battery header, **not** a USB port |

## Getting started

### 1. Build tools

```bash
apt-get install -y python3-venv          # Debian; ensurepip does not work here
python3 -m venv ~/.esphome-venv
~/.esphome-venv/bin/pip install esphome==2026.11.2
```

Stay on **2026.11.2**. The screen code uses LVGL directly and that changes between
ESPHome versions.

### 2. Fonts

Two third-party webfonts are required by the asset generator and are **not committed**.
See [Fetching the fonts](BUILD.md#fetching-the-fonts) for the exact sources.

### 3. Secrets

```bash
cp secrets.yaml.example secrets.yaml
```

Fill in your Wi-Fi and generate the three keys. `secrets.yaml` is gitignored and must
never be committed.

### 4. Build and flash

```bash
~/.esphome-venv/bin/esphome config  crowpanel-101.yaml   # always validate first
taskset -c 0-3 ~/.esphome-venv/bin/esphome compile crowpanel-101.yaml
~/.esphome-venv/bin/esphome upload  crowpanel-101.yaml --device <panel-ip>
```

Build on 4 cores if your machine is small; the ESP32-P4 build peaks near 3 GB.

### 5. Add it to Home Assistant

**It will never auto-discover.** mDNS does not cross VLAN boundaries, and if you put this
on its own network as recommended, discovery cannot work at all. Add it by IP in the
ESPHome integration.

Then set **`allow_service_calls`** to true on the device. Without it every button renders,
presses, and silently does nothing.

### 6. Test without the panel

`sim-panel.yaml` builds the same screen as a native desktop binary, and
`tools/sim_test.py` drives it under a virtual display with a fake Home Assistant,
tapping with `xdotool`. It never touches your real panel or your house.

```bash
apt-get install -y build-essential pkg-config xvfb xdotool imagemagick libsdl2-dev libsodium-dev
~/.esphome-venv/bin/esphome compile sim-panel.yaml
~/.esphome-venv/bin/python tools/sim_test.py
```

Every screenshot in this README came from that harness, which is why the images are
genuine rather than mockups.

## Layout

```
crowpanel-101.yaml    hardware only, plus the list of packages
house/                everything on the screen
  lights.yaml         the nine entities, in tile order
  ui.yaml             pages and layout
  house_panel.h       what a touch means; tiles, garage, clock
  cat_engine.h        the cat: animation only, never calls Home Assistant
  ha.yaml             states from HA, garage commands, the cat settings
  colours.yaml        the colour page
  dim.yaml sleep.yaml dimming and full sleep
  diagnostics.yaml    frame rate, memory, reset reason
sprites/              cat frames (CC-BY-4.0)
tools/                asset generation, art pipeline, simulator tests
sim-panel.yaml        the same screen on a desktop
```

`crowpanel-101.yaml` is deliberately hardware-only. Everything visual lives in `house/`.

## Known limits

- **The speaker and microphone are wired but unused.** The PDM microphone works and was
  verified, but nothing on the panel uses it, and the speaker was never enabled.
- **No camera page.** HA's `camera_proxy` has no resize parameter and the snapshots are
  full resolution; ESPHome's `online_image` has no hardware-JPEG path on the P4, so a
  software decode per refresh was too expensive.
- **The SD card slot is unusable.** ESPHome has no SD component. The LoRa socket likewise
  has no ESPHome support.
- **Flash headroom is thin.** The current build uses 72.3% of the 8 MB app partition, so
  new cat poses are fine but another full animation set is not.
- **The web server was removed on purpose.** It was the panel's only unauthenticated port.
  See the note in `README.md` before adding one back.

## Related boards and configs

- **[homeassistant_espscreen](https://github.com/MaxGramser/homeassistant_espscreen/blob/main/docs/CROWPANEL101.md)** by
  MaxGramser, a community board file for the **same panel** (SKU DHE04310D) under a
  different toolchain. Its documentation independently reaches the same two conclusions
  as this repo, from a different board: V1.1 and later reverse the Wi-Fi SDIO data lines,
  and the board needs pre-revision-3 ESP32-P4 silicon. Worth reading if you are deciding
  which approach to use.

## Licence

| | |
|---|---|
| Code | [Apache-2.0](LICENSE) |
| Cat artwork | [CC-BY-4.0](LICENSE-ART) |
| Fonts | Third-party, not committed. See [`fonts/LICENSES.md`](fonts/LICENSES.md) |

## Links

- [Build video](https://youtu.be/Il_YIzSqAjM), 6:41, by [Lawrence Systems](https://www.youtube.com/@LAWRENCESYSTEMS)
- [Forum write-up](https://forums.lawrencesystems.com/t/crowpanel-advanced-10-1-esp32-p4-as-an-esphome-home-assistant-wall-panel/27358)
- [Elecrow wiki for this board](https://www.elecrow.com/wiki/CrowPanel_Advanced_10.1inch_ESP32-P4_HMI_AI_Display_1024x600_IPS.html)
- [Garage door build](https://youtu.be/jsO_e11mXGA)
