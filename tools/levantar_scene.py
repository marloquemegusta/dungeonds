#!/usr/bin/env python3
"""Scenario of Levantar (DESIGN-ARPG.md 13), base playable: writes scenarios/levantar_base.json.

ROM: build-project.ps1 -Variant levantar-prueba (the remate room: three Exvotos that reel with one punch, two sparring Bebes).
Run: python tools/levantar_scene.py [--explore] ; run-scenario.ps1 -ScenarioPath scenarios/levantar_base.json -Look.
Coordinates come from the first run (tools/levantar_scene.py --explore prints nothing: read the state samples of the exploring run).
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ELF = "../.ds-game-dev/build/out/dungeonds-levantar-prueba.elf"
ENEMY_SZ = 124      # sizeof(Enemy)
MELT_SZ = 36        # sizeof(ExvotoMelt)


SLOTS = [0, 1, 2, 3, 4, 20, 21, 22, 23]     # slots read (the allies take the top of the pool)


def fields(n_melt=6):
    f = {
        "px": {"symbol": "pl", "offset": 0, "type": "s32"},
        "py": {"symbol": "pl", "offset": 4, "type": "s32"},
        "hp": {"symbol": "gps", "offset": 0, "type": "s32"},
        "maxhp": {"symbol": "gps", "offset": 4, "type": "s32"},
        "god": {"symbol": "gps", "offset": 20, "type": "s32"},
        "mana": {"symbol": "gps", "offset": 24, "type": "s32"},
        "spell": {"symbol": "arpg", "offset": 18, "type": "u16"},
        "dbg_god": {"symbol": "dbg", "offset": 2, "type": "u8"},
        "dbg_restart": {"symbol": "dbg", "offset": 12, "type": "u8"},
        "dbg_start_room": {"symbol": "dbg", "offset": 20, "type": "u8"},
    }
    for i in SLOTS:
        b = i * ENEMY_SZ
        f[f"e{i}_x"] = {"symbol": "en", "offset": b, "type": "s32"}
        f[f"e{i}_y"] = {"symbol": "en", "offset": b + 4, "type": "s32"}
        f[f"e{i}_act"] = {"symbol": "en", "offset": b + 24, "type": "s32"}
        f[f"e{i}_hp"] = {"symbol": "en", "offset": b + 28, "type": "s32"}
        f[f"e{i}_ty"] = {"symbol": "en", "offset": b + 40, "type": "u8"}
        f[f"e{i}_st"] = {"symbol": "en", "offset": b + 41, "type": "u8"}
        f[f"e{i}_stt"] = {"symbol": "en", "offset": b + 44, "type": "s32"}
        f[f"e{i}_char"] = {"symbol": "en", "offset": b + 20, "type": "s32"}
        f[f"al{i}"] = {"symbol": "ally", "offset": i, "type": "u8"}
        f[f"alt{i}"] = {"symbol": "alt", "offset": i * 2, "type": "u16"}
    for k in range(n_melt):
        f[f"c{k}_age"] = {"symbol": "melt", "offset": k * MELT_SZ + 8, "type": "s32"}
        f[f"c{k}_life"] = {"symbol": "melt", "offset": k * MELT_SZ + 28, "type": "s16"}
        f[f"c{k}_corpse"] = {"symbol": "melt", "offset": k * MELT_SZ + 32, "type": "u8"}
    return f


STATE = {"elf": ELF,
         "symbols": {"dbg": "g_enc_debug", "pl": "s_player", "gps": "g_player_state", "arpg": "g_arpg", "en": "g_enemies",
                     "ally": "g_enemy_ally", "alt": "g_ally_timer", "melt": "s_melt"},
         "default_symbol": "pl"}


# Title -> camp -> the run (same as arpg_monja_punos): the room of the test variant is empty until test code fills it.
ENTER = [{"frames": 60}, {"tap": {"x": 128, "y": 66}, "frames": 6}, {"release": True, "frames": 40},
         {"button_down": "START", "frames": 4}, {"button_up": "START", "frames": 90},
         {"poke": [{"field": "px", "value": 32768}, {"field": "py", "value": 78336}], "frames": 20},
         {"button_down": "A", "frames": 4}, {"button_up": "A", "frames": 60},
         {"poke": [{"field": "px", "value": 32768}, {"field": "py", "value": 29696}], "frames": 20},
         {"button_down": "A", "frames": 4},
         {"poke": [{"field": "dbg_god", "value": 1}, {"field": "dbg_start_room", "value": 1}, {"field": "dbg_restart", "value": 1}],
          "frames": 120},
         {"button_up": "A", "frames": 1}]


def pk(**kw):
    return [{"field": k, "value": v} for k, v in kw.items()]


HX, HY = 256, 1496                      # hero feet at the start of the room (world px); on screen he stands at (128, 155)
SPOT = {0: (244, 1484), 1: (282, 1468), 2: (214, 1498)}   # where the three rematable Exvotos are put to reel
WOBBLE = 18
TOP = [23, 22, 21, 20]                  # slots the raised allies take, in order


def screen_of(wx, wy):
    """Touch point on the body of something standing at world (wx, wy) while the hero stands at (HX, HY): 6 px above its feet."""
    return {"x": 128 + wx - HX, "y": 155 + wy - HY - 6}


def wobble(i):
    x, y = SPOT[i]
    return pk(**{f"e{i}_x": x * 256, f"e{i}_y": y * 256, f"e{i}_hp": 50, f"e{i}_st": WOBBLE, f"e{i}_stt": 3000})


def wobble_all():
    out = []
    for i in SPOT:
        out += wobble(i)
    return out


def home():
    return pk(px=HX * 256, py=HY * 256)


def remate(i, tag, mana=200, wait=False, corpse_slot=None):
    """Reel enemy i, finish it with L, wait for the cell to end, put the hero back where the screen coordinates are known."""
    pre = [{"wait_until": {"field": f"e{i}_act", "equals": 1, "timeout_frames": 500}}] if wait else []
    return pre + [{"poke": wobble(i) + pk(mana=mana, hp=200), "frames": 2},
            {"button_down": "L", "frames": 3}, {"button_up": "L", "frames": 98, "state_capture": f"{tag}_cell"}] +            ([{"wait_until": {"field": f"c{corpse_slot}_corpse", "equals": 1, "timeout_frames": 300}}] if corpse_slot is not None else []) + [
            {"poke": home(), "frames": 30, "capture": f"{tag}_corpse", "state_capture": f"{tag}_corpse"}]


def cast(i, tag, frames=40, seq=None, at=None):
    x, y = at if at else SPOT[i]
    up = {"release": True, "frames": frames, "state_capture": f"{tag}_up"}
    if seq:
        up.update({"capture_sequence": seq, "capture_every": 3})
    return [{"tap": screen_of(x, y), "frames": 3, "state_capture": f"{tag}_tap"}, up]


ASSERTS = [
    {"at": "picked", "field": "spell", "equals": 2},
    {"at": "lying", "field": "c0_corpse", "equals": 1},
    {"at": "gone", "field": "c0_corpse", "equals": 0},
    {"from": "empty_tap", "to": "empty_up", "field": "mana", "min_delta": 0, "max_delta": 3},
    {"from": "empty_up", "to": "k0_tap", "field": "mana", "min_delta": -16, "max_delta": -14},
    {"at": "k0_tap", "field": "al23", "equals": 1},
    {"at": "k1_tap", "field": "al22", "equals": 1},
    {"at": "k2_tap", "field": "al21", "equals": 1},
    {"at": "k3_tap", "field": "al20", "equals": 1},
    {"at": "melting", "field": "alt23", "max_value": 125},
    {"at": "away", "field": "c0_corpse", "equals": 1},
    {"at": "away", "field": "al23", "equals": 0},
    {"at": "k4_tap", "field": "al23", "equals": 1},
]

def build_base():
    steps = list(ENTER) + [{"frames": 30, "state_capture": "start"}]
    # 1. the radial: hold L, tap Levantar (second entry of the ring: Glifo is first), let go
    steps += [{"poke": pk(god=1, mana=200, hp=200), "frames": 1},
              {"button_down": "L", "frames": 14, "capture": "a1_radial", "state_capture": "radial"},
              {"tap": {"x": 170, "y": 166}, "frames": 4}, {"release": True, "frames": 2},
              {"button_up": "L", "frames": 10, "capture": "a2_picked", "state_capture": "picked"}]
    # 2. a finished Exvoto leaves its corpse: it blinks the last second and is gone at 4 s
    steps += [{"poke": wobble_all(), "frames": 2}]
    steps += remate(0, "r0")
    steps += [{"frames": 90, "capture_sequence": "b_lying", "capture_every": 6, "state_capture": "lying"},
              {"frames": 80, "capture_sequence": "b_blink", "capture_every": 3, "state_capture": "blinking"},
              {"frames": 60, "capture": "b_gone", "state_capture": "gone"}]
    # 3. nothing happens on empty floor (no mana spent); a tap on the corpse spends 15 and raises it
    steps += remate(0, "r1", mana=100)
    steps += [{"tap": {"x": 40, "y": 60}, "frames": 4, "state_capture": "empty_tap"}, {"release": True, "frames": 6, "state_capture": "empty_up"}]
    steps += cast(0, "k0", frames=50, seq="c_raise0")
    # 4. three allies: Monja de cera (raised above), Monaguillo, Bebe
    steps += remate(2, "r2", corpse_slot=0) + cast(2, "k1", frames=24)
    steps += remate(1, "r3", corpse_slot=0) + cast(1, "k2", frames=24)
    steps += [{"poke": pk(hp=200), "frames": 150, "capture_sequence": "d_fight", "capture_every": 3, "state_capture": "fight"},
              {"frames": 60, "state_capture": "fight2"}]
    # 5. a fourth: the oldest melts
    steps += remate(0, "r4", wait=True, corpse_slot=0) + cast(0, "k3", frames=10)
    steps += [{"frames": 150, "capture_sequence": "e_melt", "capture_every": 3, "state_capture": "melting"}]
    # 6. walk away: the chains tighten and the allies follow leaning; stop: they go back to their roles
    steps += [{"button_down": "LEFT", "frames": 90, "capture_sequence": "f_away", "capture_every": 3, "state_capture": "away"},
              {"button_up": "LEFT", "frames": 70, "capture_sequence": "f_stop", "capture_every": 3, "state_capture": "stopped"}]
    # 7. one melts away (its time is up, forced here with a poke) next to the hero: its corpse stays, and it is raised again
    steps += [{"poke": home() + pk(alt22=3, e22_x=SPOT[0][0] * 256, e22_y=SPOT[0][1] * 256), "frames": 20, "capture": "g1_corpse", "state_capture": "died"}]
    steps += cast(0, "k4", frames=60, seq="g_reraise")
    steps += [{"frames": 30, "state_capture": "final"}]
    return {"name": "levantar_base", "suite": False, "description": "Levantar base: radial, corpse, raise, army of 3, melt, chains, re-raise.",
            "state": dict(STATE, fields=fields()), "steps": steps, "assertions": {"state_changes": ASSERTS}}


def explore():
    steps = ENTER + [{"frames": 120, "capture": "01_start", "state_capture": "ready"}]
    return {"name": "levantar_explora", "suite": False, "evidence_only": True,
            "description": "exploring run of levantar_base", "state": dict(STATE, fields=fields()), "steps": steps}


if __name__ == "__main__":
    out = ROOT / "scenarios" / ("levantar_explora.json" if "--explore" in sys.argv else "levantar_base.json")
    sc = explore() if "--explore" in sys.argv else build_base()
    out.write_text(json.dumps(sc, indent=1), encoding="utf-8")
    print(out)
