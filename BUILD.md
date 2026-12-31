# Build notes and runbook — CrowPanel 10.1" (Elecrow DHE04310D)

> The [README](README.md) is the public front page: what this is, the board-revision
> warning, and the quick start. **This file is the internal runbook** — the full build
> and flash procedure, the security posture, the touch rules that must survive any change,
> and the gotchas table. Read this before changing firmware.



ESP32-**P4** touch panel running **ESPHome**, adopted into Home Assistant over the
native API. Nine light tiles, the garage door, a colour page, and a cat who lives on it.
It is a display + control surface: no household automations live on it.

> **This directory on pakled (172.16.16.140) is the source of truth.**
> Everything needed to rebuild or re-flash the panel is kept here.
> Rewritten 2026-12-25 with the cat panel. The config before that is in `backup-2026-12-25-pre-cat/`.

---

## Files in this directory

| File | Purpose |
|------|---------|
| `crowpanel-101.yaml` | The hardware, and the list of packages from `house/`. Canonical; build this one |
| `secrets.yaml` | `wifi_ssid` / `wifi_password` / `api_key` / `ota_password` / `ap_password` (mode 600) |
| `firmware.factory.bin` | Last known-good factory image (bootloader+partitions+app). Re-flash without building. **Contains the WiFi and API secrets**: do not share it |
| `house/lights.yaml` | The nine light entities, in tile order |
| `house/ui.yaml` | Pages and layout. Uses `tile`, `zone`, `garage_button`, `garage_zone`, `garage_eye`, `light_state` `.yaml` as templates |
| `house/house_panel.h` | What a touch means; tiles, garage and clock drawing |
| `house/cat_engine.h` | The cat. Animation only: it never calls Home Assistant |
| `house/colours.yaml`, `colour_page.h` | The Colours page: layout-side calls, and behaviour |
| `house/ha.yaml` | States from HA, garage commands, cat settings, the `cat_play` action |
| `house/dim.yaml`, `sleep.yaml` | Dim when idle; optional full sleep |
| `house/diagnostics.yaml` | Frame rate, memory, last reset reason, restart button |
| `house/assets.yaml`, `house/icons/` | **Generated** by `tools/gen_assets.py`. Do not hand-edit |
| `sprites/` | Cat frames + `manifest.json` |
| `fonts/` | **Not committed.** Two third-party webfonts that `tools/gen_assets.py` requires — see [Fetching the fonts](#fetching-the-fonts) below |
| `sim-panel.yaml`, `tools/sim_test.py` | The same screen on a PC, and its tests |
| `tools/gen_assets.py` | Bakes icons and images |
| `tools/art/` | Source drawing of the cat (`cat_source.js`) and the script that renders new poses |

`firmware.factory.bin` sha256 `b9d8355d3ceb01a7e847d4eb30c58e91416c5bb06c1c0c1beaff19bbdd3606a5`
is the build flashed on 2026-12-29 from these files. It is the first image **without** the web
server (see the security note below).

---

## Hardware

| | |
|---|---|
| SoC | ESP32-P4NRW32 — dual RISC-V, **16 MB flash, 32 MB PSRAM** |
| Radio | **The P4 has none.** An onboard **ESP32-C6** carries WiFi over 4-bit SDIO (`esp32_hosted`) |
| Panel | 1024×600 IPS over **MIPI-DSI** (EK79007), model `WAVESHARE-ESP32-P4-WIFI6-TOUCH-LCD-7B` |
| Touch | GT911 capacitive, I²C |
| Audio | Single PDM mic + **NS4168** amp / 3 W speaker (not currently enabled) |
| Power | **8–10 W** with the screen on — use the UART3 5 V input or battery header, not a USB port |

### Pin map

| Function | GPIO |
|----------|------|
| MIPI-DSI reset | 41 |
| Touch I²C SDA / SCL | 45 / 46 (board has its own pull-ups) |
| Touch reset / interrupt | 40 / 42 |
| Backlight PWM | 31 |
| Panel power (keep ON) | 29 |
| Speaker I²S LRCLK / BCLK / data | 21 / 22 / 23 |
| Speaker amp enable (**active low**) | 30 |
| Mic PDM clk / data | 24 / 26 |
| **Mic R/L routing switch** | **20** — undocumented by Elecrow; the mic needs it driven |
| C6 SDIO reset / cmd / clk | 32 / 19 / 18 |
| C6 SDIO D0–D3 | **17, 16, 15, 14** (V1.1+; V1.0 is reversed — see gotchas) |

---

## Build, flash, update

Builds run **here, on the Hermes VM (pakled)**, in this directory. The Framework laptop is
**no longer used**: its copy is the old pre-cat config, so never build or flash from it.

### One-time setup of the build tools

Check first, and install only what is missing:

```bash
~/.esphome-venv/bin/esphome version          # want: Version: 2026.11.2
dpkg -s python3-venv >/dev/null && echo ok
```

**Installed on this VM 2026-12-25** (Debian 13, Python 3.13): `python3-venv`, a venv at
`~/.esphome-venv`, and `esphome==2026.11.2` inside it — verified with `esphome version` and a
passing `esphome config crowpanel-101.yaml`. To reproduce on a fresh machine:

```bash
apt-get install -y python3-venv
python3 -m venv ~/.esphome-venv
~/.esphome-venv/bin/pip install esphome==2026.11.2     # brings esptool and pillow with it
```

Nothing else is needed for firmware. The first compile downloads the ESP32-P4 compiler, cmake
and ninja by itself, into `~/.cache/esphome`. Tested from an empty home folder on Debian 13:

| | |
|---|---|
| Disk | **Measured on this VM 2026-12-25:** 3.0 GB in `~/.cache/esphome` plus 1.5 GB in `.esphome/` (926 MB firmware build, 171 MB simulator build). Both are disposable and rebuilt; keep them out of backups |
| Memory | ~3 GB peak on 10 cores, **under 2 GB on 4 cores**. This VM has 5 GB with about 3 GB free, so build on 4 cores as below |
| Time | First build ~3 minutes on 10 cores, a little longer on 4. After a small edit, well under a minute |
| Internet | pypi.org, github.com, Espressif's component registry, Google Fonts (first build) |
| Panel | TCP 3232 (update) and 6053 (logs) on 10.24.24.98. Both were reachable from this VM |

Stay on ESPHome 2026.11.2 unless there is a reason to move. After an upgrade, run the tests
below before flashing: the screen code uses LVGL directly, and that changes between versions.

### Build and flash

```bash
cd /root/crowpanel-esphome
~/.esphome-venv/bin/esphome config  crowpanel-101.yaml     # ALWAYS validate first
taskset -c 0-3 ~/.esphome-venv/bin/esphome compile crowpanel-101.yaml
~/.esphome-venv/bin/esphome upload  crowpanel-101.yaml --device 10.24.24.98
~/.esphome-venv/bin/esphome logs    crowpanel-101.yaml --device 10.24.24.98
```

The update takes about a minute. Wait for `Boot seems successful` in the log (~60 s after
boot). If the panel resets before that, it returns to the previous firmware by itself.
Once it is good, keep the new factory image and update its sha256 at the top of this file:

```bash
install -m 600 .esphome/build/crowpanel-101/build/firmware.factory.bin firmware.factory.bin
sha256sum firmware.factory.bin
```

A **blank board needs `firmware.factory.bin` at 0x0**, not the app image:

```bash
# needs root (CH343 port is root:uucp) and a serial device on that machine
~/.esphome-venv/bin/esptool --chip esp32p4 --port /dev/ttyUSB0 write-flash --erase-all 0x0 firmware.factory.bin
```

### Test before flashing

The simulator runs the same screen on this machine with a pretend Home Assistant. It never
touches the real panel or house. It needs a few more packages (the last four were missing here):

```bash
apt-get install -y build-essential pkg-config xvfb xdotool imagemagick libsdl2-dev libsodium-dev
```

```bash
taskset -c 0-3 ~/.esphome-venv/bin/esphome compile sim-panel.yaml
T="$HOME/.esphome-venv/bin/python tools/sim_test.py"
$T layout tidy_taps first_tap touch_trace garage garage_chaos reconnect wake pages colours
$T settings stays_on dimming garage_visit lights_out lights_dropout petting petting_messy petting_swipe zoomies
$T messy_taps messy_taps messy_taps idle_timer dim_then_sleep garage_stare clock gallery
```

Each test is its own simulator and they all run at once, so on 10 cores run them in these groups
(each up to ~2 minutes), not all together: an overloaded machine drops touches and fails tests
that are fine. Pictures land in `sim-shots/`.

### Common changes

| To change | Edit |
|---|---|
| Which light a tile controls | `house/lights.yaml` |
| A tile's name or icon | `house/ui.yaml` (icon list: `tools/gen_assets.py`, then run it) |
| The lights on the Colours page | `house/colours.yaml` (tiles 2, 5 and 9 of `lights.yaml`) |
| The garage entity, or the sleep time | `substitutions:` in `crowpanel-101.yaml` |
| A cat pose | `tools/art/cat_source.js`, `npm i @napi-rs/canvas` and `node bake.js <pose>` there, then `gen_assets.py`. A new pose also goes in `enum class Pose` in `cat_engine.h` |

---

## Fetching the fonts

`tools/gen_assets.py` loads both webfonts **by path** and fails without them, but
neither is committed: they are third-party work, licensed to us rather than by
this project. Get them once, into `fonts/`:

```bash
mkdir -p fonts

# Material Design Icons 7.4.47 (Apache-2.0, Google LLC)
curl -L -o fonts/materialdesignicons-webfont.ttf \
  "https://cdn.jsdelivr.net/npm/@mdi/font@7.4.47/fonts/materialdesignicons-webfont.ttf"

# Nunito Black (SIL Open Font License 1.1, Vernon Adams et al.)
# Download from https://fonts.google.com/specimen/Nunito and save the
# Black weight as fonts/Nunito-Black.ttf
```

Then generate the assets:

```bash
pip install pillow
python3 tools/gen_assets.py
```

Both are freely redistributable under their licences; see
[`fonts/LICENSES.md`](fonts/LICENSES.md) for the terms and the exact sources.
Excluding them keeps the repository free of third-party binaries and avoids
relicensing anyone else's work.

The MDI webfont has **no ASCII coverage**, so the `glyphs:` list in
`house/assets.yaml` must name every icon actually used. A bare `file:` reference
without that list will not build.

---

## Security posture (2026-12-29)

The `web_server:` component was **removed** — it was the panel's only unauthenticated port.

| Port | State | Auth |
|---|---|---|
| 80 | **Closed** in normal operation | n/a |
| 3232 OTA | Open | `ota_password` required |
| 6053 API | Open | Encrypted, `api_key` required |

Why it mattered: `/events` streamed live home state with `Access-Control-Allow-Origin: *`, so any
web page visited in a browser on the network could read it. No credentials were exposed, which is
why it is easy to miss.

Nothing was lost. The diagnostics are HA entities (`Free Internal Memory`, `Free PSRAM`,
`Drawing Load`, `Cat Frame Rate`, `Last Reset Reason`), `esphome logs` reads over 6053, and
`esphome upload` replaces the browser Install button.

**Do not "restore" it.** `captive_portal:` above still auto-loads `web_server_base` for the
AP-mode recovery page, so a reader scanning for a web server may think one is missing. It is not:
that page only serves when the panel has lost WiFi and is broadcasting its own access point.
Removing the component also cut the image from 72.6% to **72.3%** of flash.

## Home Assistant side

- Device at **10.24.24.98** on the **`protect`** VLAN. mDNS does **not** cross the
  VLAN boundary, so it will *never* auto-discover — add it by IP.
- Config entry **`CrowPanel 10.1`** (`01M9VGG3G4TQN97HCMJ84FSPBT`).
- **`allow_service_calls` must be true** or every button silently does nothing.
  Set headlessly via the REST options flow (HA 2026.11+ moved flows off WebSocket):
  `POST /api/config/config_entries/options/flow {"handler":"<entry_id>"}` then
  submit `{"allow_service_calls": true}`.
- **HA-side helper script `script.crowpanel_set_light_color`** takes
  `(entity, red, green, blue)` and does the `light.turn_on` with an `rgb_color`
  array. It exists because `homeassistant.action` sends only strings, so a colour
  list cannot cross the wire. Whites, brightness and on/off use `light.turn_on` / `turn_off` directly.
- Garage: `cover.garage_garage_door_door` (open, close, stop, position).
- `light.crowpanel_10_1_backlight` is the backlight. `sensor.kitchen_crowpanel_10_1_mic_peak` / `_mic_rms`
  are the mic level; nothing on the panel uses them.

### Settings on the device page

| Setting | Default | What |
|---|---|---|
| Cat | on | The cat, at all |
| Cat Appears After | 60 s | Quiet time before she wanders in |
| Cat Quiet Hours Start / End | 22:00 / 07:00 | She only naps (or watches an open garage) |
| Screen Dimming | on | Dim when idle; any touch restores it, and that touch also works |
| Dim After / Dim Brightness | 120 s / 30 % | |
| Screen Sleep | **off** | Backlight fully off after `idle_timeout` (90 s). The touch that wakes it presses nothing |

---

## Pages on the panel

**House** (boot): nine light tiles, the garage, clock, and lights-on count. Tiles show what HA
reports, never a guess; without HA they say "No response".

**Colours** (button at top right, or swipe left): pick one of three lights, then drag for a colour,
tap one of ten presets, or drag the brightness bar. "House" or a right swipe goes back.

### Touch rules: keep these when changing anything

- Garage Open and Close need a **one second hold**. While the door moves, one tap on either button stops it.
  Both work on the first touch, whatever the cat has done to the screen.
- When the cat has made a mess, the first touch **only tidies** and switches nothing.
- Touch areas never move, even when the tile or icon on top of them does.
- Touching the cat pets her. In front of a tile, a tap is still for the tile and a half second hold is for the cat.

### What the cat does

Knocks icons off, climbs tiles, plays with yarn, naps, grooms, zoomies. Also:

| When | She |
|---|---|
| Garage starts to open | Runs over to look |
| Garage still open in quiet hours | Sits by it and stares until it is closed |
| Last light goes off | Yawns, curls up, only her eyes glow; the first light on wakes her |
| Top of the hour | Bats the last digit off the clock; it climbs back |
| Garage more than 45 % open | Eyes inside, and sometimes a second, green pair |

To see one now, call the HA action `esphome.crowpanel_101_cat_play` with `what` =
`knock climb yarn nap perch swipe zoomies garage lights_out clock guest`, and `tile` = 0–8.
It only plays the animation; nothing in the house is switched.

---

## Gotchas (all hit on this actual board)

| Symptom | Cause | Fix |
|---|---|---|
| Screen lights, web server up, **no WiFi ever** | C6 SDIO data lines are wired **reversed** between board revisions | V1.1/V1.2: `D0..D3 = 17,16,15,14`. V1.0: `14,15,16,17`. Revision is on the PCB silkscreen |
| Image doesn't boot at all | `engineering_sample` / `cpu_frequency` don't match the silicon | Probe prints `ESP32-P4 (revision v1.3)`; pre-rev3.0 wants `engineering_sample: true`, `cpu_frequency: 360MHZ` |
| ~100 ms ping latency | WiFi power-save parks the radio between DTIM beacons | `wifi: power_save_mode: none` — measured **116 ms → 5 ms** |
| `lvgl.widget.disable` with a list fails | It takes a **single** id | Use `lvgl.widget.update` with an id list + `state: {disabled: true}` |
| `binary_sensor: platform: touchscreen` won't validate | It's a **region** sensor | Needs `x_min`/`x_max`/`y_min`/`y_max` |
| Mic reads flat 0 | GPIO20 not driven | Add the `mic_r_l` switch, `restore_mode: ALWAYS_ON` |
| Panel won't re-flash over USB | CH343 port is `root:uucp` and `tom` isn't in `uucp` | Flash needs root — write a script, run it as root |
| Panel crashes during some boots, then rolls back | An `interval:` or time trigger touched a screen object before `on_boot` had wired it up | Anything on a timer must check `house.started()` first |
| New firmware "did not take" after OTA | It reset within ~60 s of booting, so the bootloader went back to the previous build | Read the log of the *first* client to connect: the crash record is printed once |
| `${var}` in `{flow: style}` YAML fails to parse | The braces | Quote it: `"${var}"` |
| Two taps are seen as one swipe | Finger lifted for under ~25 ms, faster than the touch poll | Harmless in normal use. The garage buttons and Colours controls have `gesture_bubble: false` so they never turn the page |
| **Never** surfaced | SD card slot | ESPHome has **no SD component** — the slot is unusable here |
| **Never** surfaced | LoRa / nRF24 socket | No ESPHome support |

`active_high:` on `esp32_hosted` is deprecated and ignored as of 2026.11 (removed
2027.5). `publish_initial_state` is renamed `trigger_on_initial_state`.

---

## Tom's choices

Settled on 2026-12-25; do not reintroduce without asking:

- No sound or noise features using the mic, and no seasonal cat changes.
- No password on the panel's web page: it is on a locked-down network. **Superseded 2026-12-29 —
  the web server is gone entirely**, so this no longer applies. See the security note above.
- The screen dims rather than going blank.
- Only the House and Colours pages. The old Status page was for testing and was removed.

## Open items

- Memory and frame rate were steady over short runs; a full 24 h reading has not been taken.
  Check "Free Internal Memory" and "Free PSRAM" in HA history after a few days.
- HA named the mic sensors `kitchen_crowpanel_10_1_*` while the older entities are
  `crowpanel_10_1_*` — inconsistent, cosmetic.
- Speaker, voice assistant, and camera pages were all considered and
  deliberately **not** built. See the wiki page for why.
