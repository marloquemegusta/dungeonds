#!/usr/bin/env python3
"""Scenario of the Levantar chain round (DESIGN-ARPG.md 13): one raised ally, chained to the hero.

UNUSED since the fire chain (C) was chosen: only variant cadena-c remains, so no A | B | C round is possible.
Writes scenarios/abc_cadenas.json. The same scenario runs on the three ROMs (build-project.ps1 -Variant cadena-a /
cadena-b / cadena-c); tools/cadenas_gif.py --run does it all and composes the A | B | C GIF.
The hero is invulnerable, nothing hostile exists; the ally (an Exvoto, AI frozen) only moves when the chain drags it.
Route (open floor of the south hall, x 176..340, y 1680..1840): starts 25 px east of the ally with the chain heaped on
the floor, walks east (chain rises, tightens, ally is dragged), stops (slack, the chain falls), walks back and circles it.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from abc_scenes import FIELDS  # noqa: E402

EXVOTO = 3
HERO = (215, 1760)
ALLY = (190, 1760)
EVERY = 4

FIELDS = {k: v for k, v in FIELDS.items() if "symbol" not in v}
FIELDS["lev_x"] = {"symbol": "en", "offset": 0, "type": "s32"}
FIELDS["lev_y"] = {"symbol": "en", "offset": 4, "type": "s32"}

# (name, key, frames)
ROUTE = [("2away", "RIGHT", 130), ("3stop", None, 70), ("4back", "LEFT", 25), ("5up", "UP", 30),
         ("6west", "LEFT", 50), ("7down", "DOWN", 60), ("8east", "RIGHT", 10)]


def pokes(**kw):
    return [{"field": k, "value": v} for k, v in kw.items()]


def build():
    q = pokes(player_x=HERO[0], player_y=HERO[1], weapon=1, style=0, flags=5, enemy_count=1,
              e0_type=EXVOTO, e0_flags=0, e0_x=ALLY[0], e0_y=ALLY[1], seq=1)
    steps = [{"frames": 30}, {"poke": q, "frames": 1},
             {"wait_until": {"field": "ack", "equals": 1, "timeout_frames": 30}}, {"frames": 4},
             {"frames": 40, "capture_sequence": "c1start", "capture_every": EVERY, "state_capture": "start"}]
    for name, key, n in ROUTE:
        if key:
            steps.append({"button_down": key, "frames": n, "capture_sequence": f"c{name}", "capture_every": EVERY})
            steps.append({"button_up": key, "frames": 1, "state_capture": f"end_{name}"})
        else:
            steps.append({"frames": n, "capture_sequence": f"c{name}", "capture_every": EVERY, "state_capture": f"end_{name}"})
    return {"name": "abc_cadenas", "suite": False, "evidence_only": True,
            "description": "Levantar chain A/B/C: one chained ally dragged along (see tools/cadenas_scene.py).",
            "state": {"symbols": {"sb": "g_sandbox", "en": "g_enemies"}, "default_symbol": "sb", "fields": FIELDS},
            "steps": steps}


def build_occlusion():
    """The chain behind and in front of the hero's body. Hero at (300, 1760) stands still. Stage 1: the ally is 38 px
    north (76 ground px, chain taut), so the whole chain runs up the screen behind the hero's torso (link depth < hero
    depth: the hero covers it). Stage 2: the ally 38 px south, the chain comes down in front of the hero."""
    def stage(n, ally_y):
        q = pokes(player_x=300, player_y=1760, weapon=1, style=0, flags=5, enemy_count=1,
                  e0_type=EXVOTO, e0_flags=0, e0_x=300, e0_y=ally_y, seq=n)
        return [{"poke": q, "frames": 1}, {"wait_until": {"field": "ack", "equals": n, "timeout_frames": 30}}, {"frames": 4}]
    steps = [{"frames": 30}] + stage(1, 1722) + [{"frames": 32, "capture_sequence": "o1norte", "capture_every": 4}]
    steps += stage(2, 1798) + [{"frames": 32, "capture_sequence": "o2sur", "capture_every": 4}]
    return {"name": "abc_oclusion", "suite": False, "evidence_only": True,
            "description": "Levantar chain behind / in front of the hero body (see tools/cadenas_scene.py).",
            "state": {"symbols": {"sb": "g_sandbox", "en": "g_enemies"}, "default_symbol": "sb", "fields": FIELDS},
            "steps": steps}


if __name__ == "__main__":
    out = ROOT / "scenarios" / "abc_cadenas.json"
    out.write_text(json.dumps(build(), indent=1) + "\n", encoding="utf-8", newline="")
    print("wrote", out)
    out = ROOT / "scenarios" / "abc_oclusion.json"
    out.write_text(json.dumps(build_occlusion(), indent=1) + "\n", encoding="utf-8", newline="")
    print("wrote", out)
