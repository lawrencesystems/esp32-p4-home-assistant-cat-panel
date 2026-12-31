#!/usr/bin/env python3
"""Acceptance tests: run the simulator, play finger and Home Assistant, check every rule.

    ~/.esphome-venv/bin/esphome compile sim-panel.yaml
    ~/.esphome-venv/bin/python tools/sim_test.py [test ...]

Each test gets its own simulator, X display and network namespace, so they run at once.
Needs: xvfb xdotool imagemagick libsdl2-dev, and permission for `unshare -rn`.
Screenshots land in $SIM_SHOTS (default ./sim-shots).
"""
import asyncio, os, random, re, subprocess, sys, tempfile, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SHOTS = Path(os.environ.get("SIM_SHOTS", ROOT / "sim-shots"))
GARAGE = "cover.sim_garage"
text = (ROOT / "house/lights.yaml").read_text()
LIGHTS = [f"{d}.{e}" for d, e in zip(re.findall(r"_domain: (\S+)", text), re.findall(r"_entity: (\S+)", text))]
TILE = [(20 + 252 * (i % 3) + 119, 104 + 162 * (i // 3) + 74) for i in range(9)]
OPEN, CLOSE, COLOURS, EMPTY = (839, 524), (941, 524), (942, 54), (600, 50)


class Sim:
    """One running panel plus a pretend Home Assistant connected to it."""

    def __init__(self):
        self.states = {e: "off" for e in LIGHTS}
        self.states |= {LIGHTS[2]: "on", LIGHTS[6]: "on", "climate.home|current_temperature": "66.3",
                        GARAGE: "closed", f"{GARAGE}|current_position": "0", f"{GARAGE}|supported_features": "15"}
        self.calls, self.probe, self.keys, self.moving, self.answer = [], {}, {}, None, True
        self.stalls, self.data, self.history = [], [], []
        for e in LIGHTS:
            self.states |= {f"{e}|brightness": "204", f"{e}|rgb_color": "(255, 122, 0)"}

    async def __aenter__(self):
        self.home = tempfile.mkdtemp(prefix="simhome")
        env = {**os.environ, "HOME": self.home, "DISPLAY": ":7", "SDL_VIDEODRIVER": "x11"}
        self.env = env
        for attempt in range(5):   # a display that answers, or no test at all
            xlog = open(f"{self.home}/xlog", "w")
            self.x = subprocess.Popen(["Xvfb", ":7", "-screen", "0", "1024x600x24", "-nolisten", "tcp", "-noreset"], stderr=xlog)
            for _ in range(40):
                await asyncio.sleep(.1)
                if self.x.poll() is not None or subprocess.run(["xdotool", "getmouselocation"], env=env, capture_output=True).returncode == 0:
                    break
            if self.x.poll() is None:
                break
            print("Xvfb died, retrying:", Path(f"{self.home}/xlog").read_text()[-300:])
        else:
            raise RuntimeError("HARNESS: no X display")
        prog = next(p for p in [ROOT / ".esphome/build/sim-panel/build/sim-panel", *(ROOT / ".esphome/build/sim-panel").rglob("*")]
                    if p.is_file() and os.access(p, os.X_OK) and p.read_bytes()[:4] == b"\x7fELF" and p.suffix == "")
        self.log = open(f"{self.home}/log", "w")
        self.p = subprocess.Popen(["stdbuf", "-oL", str(prog)], env=env, stdout=self.log, stderr=subprocess.STDOUT)
        await asyncio.sleep(1.5)
        await self.connect()
        await asyncio.sleep(1.6)
        return self

    async def __aexit__(self, *exc):
        crashed = self.p.poll()
        await self.disconnect()
        for p in (self.p, self.x):
            p.terminate()
            p.wait()
        assert crashed is None, f"simulator crashed ({crashed}): " + Path(f"{self.home}/log").read_text()[-600:]

    # ---- Home Assistant
    async def connect(self):
        from aioesphomeapi import APIClient
        self.c = APIClient("127.0.0.1", 6053, None)
        await self.c.connect(login=True)
        ents, self.svcs = await self.c.list_entities_services()
        self.keys = {e.name: e.key for e in ents}
        names = {e.key: e.name for e in ents}
        def on_state(s):
            name = names.get(s.key)
            self.probe[name] = getattr(s, "state", None)
            if name == "Backlight":
                self.bright = round(s.brightness * 100) if s.state else 0
            if name == "Stall":
                self.stalls.append((time.time(), s.state))
        self.c.subscribe_states(on_state)
        self.c.subscribe_home_assistant_states_and_services(
            on_state=lambda s: None, on_service_call=self.on_call, on_state_sub=self.push, on_state_request=self.push)

    async def disconnect(self):
        try:
            await self.c.disconnect(force=True)
        except Exception:
            pass

    def push(self, entity, attribute=None):
        key = f"{entity}|{attribute}" if attribute else entity
        if key in self.states:
            self.c.send_home_assistant_state(entity, attribute or None, self.states[key])

    def set(self, key, value):
        self.states[key] = str(value)
        if key.startswith(GARAGE):
            self.history.append((round(time.time() % 100, 2), key.split("|")[-1][-16:], str(value)))
        self.push(*key.split("|"))

    def on_call(self, call):
        entity = call.data.get("entity_id") or call.data.get("entity")
        self.calls.append((call.service, entity))
        self.data.append(dict(call.data))
        if not self.answer:
            return
        if call.service.endswith(".toggle"):
            asyncio.get_running_loop().call_later(.05, self.set, entity, "off" if self.states[entity] == "on" else "on")
        elif call.service == "light.turn_off":
            self.set(entity, "off")
        elif call.service == "light.turn_on" or call.service == "script.crowpanel_set_light_color":
            self.set(entity, "on")
            if "brightness_pct" in call.data:
                self.set(f"{entity}|brightness", round(int(call.data["brightness_pct"]) * 2.55))
            if "red" in call.data:
                self.set(f"{entity}|rgb_color", f"({call.data['red']}, {call.data['green']}, {call.data['blue']})")
            if "color_temp_kelvin" in call.data:
                self.set(f"{entity}|rgb_color", "(255, 217, 160)")
        elif call.service.startswith("cover."):
            if self.moving:
                self.moving.cancel()
            verb = call.service.split(".")[1]
            if verb == "stop_cover":
                self.set(GARAGE, "open")
            else:
                self.moving = asyncio.create_task(self.move(1 if verb == "open_cover" else -1))

    async def move(self, d):
        self.set(GARAGE, "opening" if d > 0 else "closing")
        pos = int(self.states[f"{GARAGE}|current_position"])
        while 0 <= pos + d * 5 <= 100:
            await asyncio.sleep(.2)
            pos += d * 5
            self.set(f"{GARAGE}|current_position", pos)
        self.set(GARAGE, "open" if d > 0 else "closed")

    async def play(self, what, tile=0):
        await self.c.execute_service(next(s for s in self.svcs if s.name == "cat_play"), {"what": what, "tile": tile})

    # ---- finger
    async def xdo(self, *a):
        p = await asyncio.create_subprocess_exec("xdotool", *map(str, a), env=self.env, stderr=asyncio.subprocess.PIPE)
        err = (await p.communicate())[1].decode().strip()
        assert p.returncode == 0, f"HARNESS: xdotool failed ({p.returncode}): {err}; Xvfb exit={self.x.poll()}"

    async def down(self, at):
        await self.xdo("mousemove", *at, "mousedown", 1)

    async def up(self):
        await self.xdo("mouseup", 1)

    async def tap(self, at, hold=.08):
        await self.down(at)
        await asyncio.sleep(hold)
        await self.up()
        await asyncio.sleep(.12)

    async def drag(self, a, b):
        await self.down(a)
        for k in range(1, 9):
            await self.xdo("mousemove", int(a[0] + (b[0] - a[0]) * k / 8), int(a[1] + (b[1] - a[1]) * k / 8))
            await asyncio.sleep(.02)
        await asyncio.sleep(.08)   # a finger comes to rest before it lifts
        await self.up()

    # ---- looking
    async def until(self, name, value, timeout):
        end = time.time() + timeout
        while self.probe.get(name) != value:
            assert time.time() < end, f"{name} never became {value} (is {self.probe.get(name)})"
            await asyncio.sleep(.02)

    async def shot(self, name):
        SHOTS.mkdir(exist_ok=True)
        path = SHOTS / f"{name}.png"
        await (await asyncio.create_subprocess_shell(f"import -window root '{path}'", env=self.env)).wait()
        return path

    async def pixel(self, x, y):
        path = await self.shot(f"_px{os.getpid()}")
        from PIL import Image
        px = Image.open(path).convert("RGB").getpixel((x, y))
        path.unlink()
        return px

    async def tile_colour(self, i):  # top edge of the tile, clear of text and cat
        r, g, b = await self.pixel(TILE[i][0] - 60, TILE[i][1] - 70)
        return "on" if r > 200 else "off" if g > 65 else "none"


# ------------------------------------------------------------------------ tests
async def t_layout(s):
    """Tiles show HA's state; the count is right."""
    await s.shot("layout")
    assert await s.tile_colour(2) == "on" and await s.tile_colour(0) == "off"
    s.set(LIGHTS[0], "unavailable")
    await asyncio.sleep(.3)
    assert await s.tile_colour(0) == "none"
    await s.tap(TILE[0])
    assert not s.calls, "tapping an unavailable light called HA"
    s.set(LIGHTS[0], "on")
    await asyncio.sleep(.3)
    assert await s.tile_colour(0) == "on"


async def t_tidy_taps(s):
    """50 taps on a tidy screen each switch the right light once."""
    for n in range(50):
        i, before = random.randrange(9), len(s.calls)
        assert not s.probe["Messy"], "screen got messy during quick tapping"
        await s.tap(TILE[i])
        await asyncio.sleep(.1)
        got = s.calls[before:]
        want = [(LIGHTS[i].split(".")[0] + ".toggle", LIGHTS[i])]
        assert got == want, f"tap {n} on tile {i}: {got}"


async def messy_round(s, trick, i):
    await s.play(trick, i)
    await s.until("Messy", True, 25)
    before = len(s.calls)
    await asyncio.sleep(random.uniform(0, .25))
    if not s.probe["Messy"]:
        return False
    await s.tap(random.choice(TILE + [COLOURS]))
    await asyncio.sleep(.15)
    assert len(s.calls) == before, f"a messy tap called {s.calls[before:]}"
    assert s.probe["Page"] == 0, "a messy tap changed the page"
    await s.until("Messy", False, .5)
    j = random.randrange(9)          # the very next touch must work, animation or not
    await s.tap(TILE[j])
    await asyncio.sleep(.15)
    assert s.calls[before:] == [(LIGHTS[j].split(".")[0] + ".toggle", LIGHTS[j])], f"next touch: {s.calls[before:]}"
    return True


async def t_first_tap(s):
    """The first tap after a quiet spell works, again and again."""
    for n in range(8):
        i, before = random.randrange(9), len(s.calls)
        await s.tap(TILE[i])
        await asyncio.sleep(.1)
        assert len(s.calls) == before + 1, f"tap {n} on tile {i} at {time.strftime('%H:%M:%S')} ignored"
        await asyncio.sleep(random.uniform(1.5, 3))


async def t_touch_trace(s):
    """Every finger press reaches the panel (diagnostic: late or lost?)."""
    late = lost = 0
    for n in range(60):
        i, before = random.randrange(9), len(s.calls)
        t0 = time.time()
        await s.tap(TILE[i])
        t1 = time.time()
        while len(s.calls) == before and time.time() < t1 + 1.5:
            await asyncio.sleep(.01)
        wait = time.time() - t1
        late += .1 < wait < 1.5
        if wait >= 1.5:
            lost += 1
            print(f"lost: tap {n} tile {i} took {t1 - t0:.2f}s messy={s.probe['Messy']} cat={s.probe['Cat Visible']} page={s.probe['Page']} light={s.probe['Backlight']} state={s.states[LIGHTS[i]]}")
    assert not (late or lost), f"late {late} lost {lost}"


async def t_messy_taps(s):
    """Taps on a messy screen switch nothing; the next touch works. Run as 6 parallel shards of 9."""
    done = 0
    while done < 9:
        done += await messy_round(s, random.choice(["knock", "climb", "yarn"]), random.randrange(9))


async def t_garage(s):
    """Hold rules, stop, and no response."""
    await s.tap(OPEN, .5)
    assert not s.calls, "half a second was enough"
    await s.down(OPEN); await asyncio.sleep(.6); await s.shot("garage_hold")
    assert not s.calls
    await asyncio.sleep(.7); await s.up()
    assert s.calls == [("cover.open_cover", GARAGE)], s.calls
    await asyncio.sleep(1.2); await s.shot("garage_opening")
    await s.tap(CLOSE)  # single tap: either button stops
    assert s.calls[1:] == [("cover.stop_cover", GARAGE)], s.calls
    await asyncio.sleep(.4); await s.shot("garage_part_open")
    s.states[f"{GARAGE}|supported_features"] = "3"; s.push(GARAGE, "supported_features")
    await s.down(CLOSE); await asyncio.sleep(1.3); await s.up()
    assert s.calls[2:] == [("cover.close_cover", GARAGE)], s.calls
    await s.tap(OPEN); await s.tap(CLOSE)
    assert len(s.calls) == 3, "stop was sent to a door that cannot stop"
    await asyncio.sleep(.3); assert s.probe["Page"] == 0, "a quick Close-then-Open turned the page"
    await asyncio.sleep(5)
    await s.down(CLOSE); await asyncio.sleep(1.3); await s.up()
    assert len(s.calls) == 3, f"close was sent to a closed door: {s.calls[3:]}, HA says {s.states[GARAGE]} {s.states[GARAGE + '|current_position']}, history {s.history[-6:]}"
    for bad in ("unknown", "unavailable"):
        s.set(GARAGE, bad)
        await asyncio.sleep(.2)
        for b in (OPEN, CLOSE):
            await s.down(b); await asyncio.sleep(1.2); await s.up()
        assert len(s.calls) == 3, f"garage acted while {bad}"
    s.set(GARAGE, "closed"); await asyncio.sleep(.2)
    await s.down(OPEN); await asyncio.sleep(.4); await s.xdo("mousemove", 600, 300); await asyncio.sleep(1); await s.up()
    assert len(s.calls) == 3, "sliding off did not cancel the hold"
    await s.down(OPEN); await asyncio.sleep(.5)
    s.set(GARAGE, "open"); s.set(f"{GARAGE}|current_position", 100)
    await asyncio.sleep(1); await s.up()
    assert len(s.calls) == 3, "hold survived the door changing under it"
    await s.drag(CLOSE, (500, 523)); await asyncio.sleep(.6)
    assert s.probe["Page"] == 0 and len(s.calls) == 3, "sliding off a garage button turned the page"


async def t_garage_chaos(s):
    """The garage works on the first hold while the screen is messy, and that hold tidies."""
    for trick in ("yarn", "climb", "knock"):
        s.set(GARAGE, "closed"); s.set(f"{GARAGE}|current_position", 0)
        await s.play(trick, 4)
        await s.until("Messy", True, 25)
        n = len(s.calls)
        await s.down(OPEN); await asyncio.sleep(1.3); await s.up()
        assert s.calls[n:] == [("cover.open_cover", GARAGE)], (trick, s.calls[n:])
        await s.until("Messy", False, .5)
        s.moving.cancel()


async def t_reconnect(s):
    """HA restart: No response, then recovery with fresh states. HA changes show while the cat moves."""
    await s.play("yarn")
    s.set(LIGHTS[8], "on"); await asyncio.sleep(.3)
    assert await s.tile_colour(8) == "on"
    await s.disconnect(); await asyncio.sleep(2.5)
    await s.shot("no_response")
    assert [await s.tile_colour(i) for i in (2, 4, 8)] == ["none"] * 3
    s.states[LIGHTS[4]] = "on"; s.states[LIGHTS[2]] = "off"
    await s.connect(); await asyncio.sleep(2)
    await s.shot("recovered")
    assert [await s.tile_colour(i) for i in (2, 4, 8)] == ["off", "on", "on"]


async def t_wake(s):
    """The touch that wakes the screen presses nothing, on any page, even held for a while."""
    for hold in (.08, 1.6):
        s.c.light_command(s.keys["Backlight"], state=False)
        await asyncio.sleep(1.5)
        await s.tap(TILE[4], hold)
        assert not s.calls, "waking switched a light"
        await asyncio.sleep(.7)
        n = len(s.calls); await s.tap(TILE[4]); await asyncio.sleep(.1)
        assert len(s.calls) == n + 1, "first touch after waking did nothing"
        s.calls.clear()


async def t_idle_timer(s):
    """With Screen Sleep on: sleeps after 90 s, everything tidied; the cat had arrived before that."""
    s.c.switch_command(s.keys["Screen Sleep"], True)
    s.c.number_command(s.keys["Cat Appears After"], 5)
    await s.tap(EMPTY)
    await s.until("Cat Visible", True, 25)
    await s.until("Backlight", False, 95)
    await asyncio.sleep(1)
    assert not s.probe["Cat Visible"] and not s.probe["Messy"], "the cat kept going in the dark"


LOOK, SLEEP, PURR = 3, 10, 14


async def t_garage_visit(s):
    """Garage opens: she runs over to look and does not cover the buttons. Closing does not call her."""
    assert not s.probe["Cat Visible"]
    s.set(GARAGE, "opening")
    await s.until("Cat Visible", True, 2)
    await s.until("Cat Pose", LOOK, 8)
    await asyncio.sleep(.35)   # Cat X is only reported every 250 ms
    assert abs(s.probe["Cat X"] - 700) < 40 and s.probe["Cat Y"] == 596, (s.probe["Cat X"], s.probe["Cat Y"])
    for pos in (30, 60, 100):
        s.set(f"{GARAGE}|current_position", pos); await asyncio.sleep(.4)
    await s.play("guest"); await s.play("garage"); await asyncio.sleep(1.5); await s.shot("new_garage_visit")
    n = len(s.calls); await s.tap(CLOSE); assert len(s.calls) == n + 1 and s.calls[-1][0] == "cover.stop_cover"
    s.set(GARAGE, "open"); s.set(GARAGE, "unavailable"); s.set(GARAGE, "open")


async def t_garage_stare(s):
    """Quiet hours with the garage open: she sits by it. Once it is closed she goes to bed."""
    s.set(GARAGE, "open"); s.set(f"{GARAGE}|current_position", 100)
    s.c.time_command(s.keys["Cat Quiet Hours Start"], 0, 0, 0); s.c.time_command(s.keys["Cat Quiet Hours End"], 23, 59, 59)
    s.c.number_command(s.keys["Cat Appears After"], 5)
    await s.until("Cat Visible", True, 12); await asyncio.sleep(22)
    for _ in range(8):
        assert abs(s.probe["Cat X"] - 700) < 2 and s.probe["Cat Pose"] != SLEEP, (s.probe["Cat X"], s.probe["Cat Pose"])
        await asyncio.sleep(.5)
    s.set(GARAGE, "closed")
    await s.until("Cat Pose", SLEEP, 45)
    assert s.probe["Cat Y"] == 104


async def t_lights_out(s):
    """Last light off: she beds down and only her eyes show. First light on wakes her. HA dropping out does neither."""
    s.set(LIGHTS[2], "off"); await asyncio.sleep(1)
    assert not s.probe["Cat Visible"], "one light is still on"
    s.set(LIGHTS[6], "off")
    await s.until("Cat Visible", True, 1); await s.until("Cat Dark", True, 40)
    await asyncio.sleep(1.2); await s.shot("new_lights_out")
    await s.tap(EMPTY); assert s.probe["Cat Dark"], "a touch elsewhere woke her"
    await s.tap(TILE[4]); await s.until("Cat Dark", False, 1)
    assert s.calls == [("light.toggle", LIGHTS[4])]
    await asyncio.sleep(.6); await s.shot("new_good_morning")


async def t_lights_dropout(s):
    """Losing Home Assistant is not the lights going out."""
    await s.disconnect(); await asyncio.sleep(2.5); await s.connect(); await asyncio.sleep(3)
    for e in LIGHTS:
        s.set(e, "unavailable")
    await asyncio.sleep(1.5)
    assert not s.probe["Cat Dark"] and not s.probe["Cat Visible"]


async def t_petting(s):
    """Stroking her in the header purrs; over a tile a tap still switches and a hold purrs; nothing is switched by petting."""
    await s.play("perch", 1); await asyncio.sleep(1)
    await s.down((448, 60)); await asyncio.sleep(1.2); await s.shot("new_petting")
    assert s.probe["Cat Pose"] == PURR; await s.up()
    await asyncio.sleep(1); assert s.probe["Cat Pose"] == PURR, "stopped purring at once"
    for hold in (.08, 1.0):
        await s.play("perch", 4); await asyncio.sleep(2)
        s.calls.clear(); await s.tap((448, 225), hold); await asyncio.sleep(.1)
        if hold < .5:
            assert s.calls == [("light.toggle", LIGHTS[1])], f"tap through the cat: {s.calls}"
        else:
            assert not s.calls and s.probe["Cat Pose"] == PURR, (s.calls, s.probe["Cat Pose"])
    s.calls.clear()


async def t_petting_messy(s):
    """On a messy screen a hold on her purrs and keeps the mess; a tap on her only tidies."""
    for hold in (1.0, .08):
        await s.play("climb", 4); await s.until("Messy", True, 25); await s.until("Cat Y", 266, 8); await asyncio.sleep(1.2)
        await s.tap((448, 225), hold); await asyncio.sleep(.1)
        assert not s.calls, s.calls
        if hold > .5:
            assert s.probe["Messy"] and s.probe["Cat Pose"] == PURR
        else:
            await s.until("Messy", False, .5)
        await s.tap(EMPTY) if s.probe["Messy"] else None


async def t_petting_swipe(s):
    """A swipe that starts on her turns the page, and switches and pets nothing."""
    await s.play("perch", 4); await asyncio.sleep(1.5)
    await s.drag((448, 225), (150, 225)); await asyncio.sleep(.7)
    assert s.probe["Page"] == 1 and not s.calls and s.probe["Cat Pose"] != PURR


async def t_clock(s):
    """The digit falls, the time stays readable, and it climbs home by itself; a tidying touch also brings it back."""
    s.c.number_command(s.keys["Cat Appears After"], 600)
    await s.play("clock"); await s.until("Digit Away", True, 25)
    await asyncio.sleep(2.2); await s.shot("new_clock_down")
    assert not s.probe["Messy"], "the clock is not a control"
    await asyncio.sleep(3.3); await s.shot("new_clock_climbing")
    await s.until("Digit Away", False, 6); await asyncio.sleep(.2); await s.shot("new_clock_back")


async def t_zoomies(s):
    """Across every level and a skid to a stop. Tapping mid-zoom still switches."""
    await s.play("zoomies"); seen = set()
    for _ in range(60):
        await asyncio.sleep(.1); seen.add(round(s.probe["Cat Y"]))
        if len(seen & {104, 266, 428, 596}) == 4: break
    assert {104, 266, 428, 596} <= seen, seen
    await s.play("zoomies"); await asyncio.sleep(1.2); await s.shot("new_zoomies")
    await s.tap(TILE[0]); await asyncio.sleep(.1); assert s.calls == [("switch.toggle", LIGHTS[0])]


async def t_colours(s):
    """Colours page: every control calls HA with the right values, drags end where the finger did, and never turn the page."""
    k, lr, pool = LIGHTS[4], LIGHTS[1], LIGHTS[8]
    await s.tap(COLOURS); await asyncio.sleep(.8); await s.shot("col_off")
    await s.tap((922, 140)); assert s.calls == [("light.turn_on", k)]; await asyncio.sleep(.3)
    await s.shot("col_on")
    await s.drag((320, 185), (980, 190)); await asyncio.sleep(.4)
    assert s.probe["Page"] == 1, "dragging colour turned the page"
    d = s.data[-1]; assert s.calls[-1] == ("script.crowpanel_set_light_color", k) and int(d["red"]) > 240 and int(d["green"]) < 40, d
    n = len(s.calls); assert n < 12, f"{n} calls for one drag"
    await s.drag((900, 520), (638, 522)); await asyncio.sleep(.4)
    assert s.data[-1].get("brightness_pct") == "50" and s.probe["Page"] == 1, s.data[-1]
    await s.tap((292 + 70 + 33, 410)); assert s.data[-1].get("color_temp_kelvin") == "2700", s.data[-1]
    await s.tap((292 + 7 * 70 + 30, 410)); assert (s.data[-1]["red"], s.data[-1]["green"], s.data[-1]["blue"]) == ("30", "80", "255"), s.data[-1]
    await asyncio.sleep(.2); await s.shot("col_blue")
    await s.tap((139, 180)); n = len(s.calls); await s.tap((292 + 4 * 70 + 30, 410))
    assert s.calls[n:] == [("script.crowpanel_set_light_color", lr)], s.calls[n:]
    await s.tap((139, 500)); s.set(pool, "unavailable"); await asyncio.sleep(.2); n = len(s.calls)
    for at in ((922, 140), (600, 250), (600, 520), (330, 410)): await s.tap(at)
    assert len(s.calls) == n, "controls worked on a light that is not responding"
    await s.shot("col_unavailable")
    await s.tap((82, 54)); await asyncio.sleep(.6); assert s.probe["Page"] == 0


async def t_dimming(s):
    """Dims after the set time; a touch brightens AND works; HA changes, off, sleep and wake behave."""
    s.c.number_command(s.keys["Dim After"], 5)
    s.c.light_command(s.keys["Backlight"], state=True, brightness=.8)
    await asyncio.sleep(4); assert s.bright == 80, f"dimmed early: {s.bright}"
    await asyncio.sleep(3); assert s.bright == 30, f"did not dim: {s.bright}"
    await s.tap(TILE[1]); await asyncio.sleep(.2)
    assert s.bright == 80 and len(s.calls) == 1, f"touch: {s.bright}%, {s.calls}"
    await asyncio.sleep(7); assert s.bright == 30
    s.c.light_command(s.keys["Backlight"], state=True, brightness=.6); await asyncio.sleep(.3)
    await s.tap(EMPTY); await asyncio.sleep(.2)
    assert s.bright == 60, f"HA's brightness was overridden: {s.bright}"
    await asyncio.sleep(7); assert s.bright == 30
    s.c.light_command(s.keys["Backlight"], state=False); await asyncio.sleep(1.5)
    await s.tap(TILE[1]); await asyncio.sleep(.8)
    assert s.bright > 30 and len(s.calls) == 1, f"wake after dim: {s.bright}%, {s.calls}"
    s.c.switch_command(s.keys["Screen Dimming"], False)
    before = s.bright; await asyncio.sleep(7); assert s.bright == before, "dimmed while switched off"


async def t_dim_then_sleep(s):
    """Dim at 10 s, blank at 90 s, and wake at the normal level, not the dim one."""
    s.c.number_command(s.keys["Dim After"], 10); s.c.switch_command(s.keys["Screen Sleep"], True)
    s.c.light_command(s.keys["Backlight"], state=True, brightness=.8)
    await s.tap(EMPTY); await asyncio.sleep(12); assert s.bright == 30
    await s.until("Backlight", False, 90); await asyncio.sleep(.5)
    await s.tap(EMPTY); await asyncio.sleep(.5); assert s.bright == 80, f"woke at {s.bright}%"


async def t_stays_on(s):
    """With Screen Sleep off (the default) the screen is still lit after the timeout."""
    assert s.probe["Screen Sleep"] is False
    await s.tap(EMPTY)
    await asyncio.sleep(94)
    assert s.probe["Backlight"] is True, "the screen went to sleep"


async def t_pages(s):
    """Swipes change page and never switch the light they start on. Colours button works."""
    for _ in range(5):
        await s.drag(TILE[5], TILE[3]); await asyncio.sleep(.6)
        assert s.probe["Page"] == 1, "swipe left did not open colours"
        await s.drag((60, 560), (500, 560)); await asyncio.sleep(.6)
        assert s.probe["Page"] == 0, "swipe right did not come back"
    await s.tap(COLOURS); await asyncio.sleep(.8)
    assert s.probe["Page"] == 1
    await s.shot("colours")
    await s.drag((500, 560), (60, 560)); await asyncio.sleep(.8)
    assert s.probe["Page"] == 1, "there is no page after colours"
    assert not s.calls, s.calls


async def t_settings(s):
    """Cat switch off means no cat; quiet hours means tapping does not fetch her."""
    s.c.switch_command(s.keys["Cat"], False); await asyncio.sleep(1.3)
    await s.tap(TILE[1]); await asyncio.sleep(1)
    assert not s.probe["Cat Visible"] and len(s.calls) == 1
    s.c.switch_command(s.keys["Cat"], True)
    s.c.time_command(s.keys["Cat Quiet Hours Start"], 0, 0, 0); s.c.time_command(s.keys["Cat Quiet Hours End"], 23, 59, 59)
    await asyncio.sleep(1.5)
    await s.tap(TILE[1]); await asyncio.sleep(1)
    assert not s.probe["Cat Visible"] and len(s.calls) == 2


async def t_gallery(s):
    """Pictures of each trick, for looking at."""
    for i, (what, tile, times) in enumerate([("perch", 1, (1.5, 5)), ("swipe", 3, (.7, 1.0)), ("knock", 4, (6, 8, 9.5)),
                                             ("yarn", 0, (3, 6)), ("climb", 4, (7,)), ("nap", 0, (9, 13))]):
        await s.play(what, tile)
        t0 = time.time()
        for t in times:
            await asyncio.sleep(max(0, t - (time.time() - t0)))
            await s.shot(f"cat_{what}_{t}")
        await s.tap(EMPTY); await asyncio.sleep(1)


TESTS = {k[2:]: v for k, v in globals().items() if k.startswith("t_")}


async def one(name):
    random.seed()
    async with Sim() as s:
        s.c.time_command(s.keys["Cat Quiet Hours Start"], 3, 0, 0)  # keep quiet hours out of the way
        s.c.time_command(s.keys["Cat Quiet Hours End"], 3, 0, 0)
        await asyncio.sleep(1.1)
        s.stalls.clear()
        try:
            await TESTS[name](s)
        except AssertionError as e:
            # A simulator frozen for longer than a tap cannot see the tap: say so, so load is not mistaken for a bug.
            await asyncio.sleep(.5)
            worst = max((v for t, v in s.stalls if t > time.time() - 3), default=0)
            log = [l for l in Path(f"{s.home}/log").read_text(errors="replace").splitlines() if "touch" in l or "zone" in l or "finger" in l]
            log.insert(0, f"touch: {len(log)} touch log lines; pointer " + subprocess.run(["xdotool", "getmouselocation"], env=s.env, capture_output=True, text=True).stdout.strip())
            n = len(s.calls); await s.tap(TILE[1]); await asyncio.sleep(.3)
            log.append(f"touch: a second tap made {len(s.calls) - n} call(s)")
            print("\n".join(log[-14:]), "\n", s.calls[-3:])
            raise AssertionError(f"{e}   [longest simulator stall in the last 3 s: {worst:.0f} ms]") from None


if __name__ == "__main__":
    if sys.argv[1:2] == ["--child"]:
        subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
        asyncio.run(one(sys.argv[2]))
        sys.exit()
    names = sys.argv[1:] or [n for n in TESTS for _ in range(6 if n == "messy_taps" else 1)]
    # own network + own /tmp, so ports and X displays cannot collide
    cmd = "mount -t tmpfs t /tmp && mkdir -m 1777 /tmp/.X11-unix && exec {} -W ignore {} --child {}"
    procs = [(n, subprocess.Popen(["unshare", "-rnm", "sh", "-c", cmd.format(sys.executable, os.path.abspath(__file__), n)],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for n in names]
    bad = 0
    for n, p in procs:
        out = p.communicate()[0]
        bad += p.returncode != 0
        print(f"{'ok  ' if p.returncode == 0 else 'FAIL'} {n:14} {TESTS[n].__doc__.splitlines()[0]}")
        if p.returncode:
            print("     " + "\n     ".join(([l for l in out.splitlines() if "touch" in l] + out.strip().splitlines()[-2:])[-18:]))
    sys.exit(bad > 0)
