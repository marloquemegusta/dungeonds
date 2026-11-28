#!/usr/bin/env python3
"""Scenario of the 'levantado look' round (DESIGN-ARPG.md 13): how a raised ally is told apart from a live enemy.

Writes scenarios/abc_levantado.json. Runs on the ROMs of build-project.ps1 -Variant levantado-a (LEVANTAR_SCENE=2:
slots 2 and 3 are the raised allies, slots 0 and 1 stay hostile and frozen). Slot 4 is a raised Bebe (retyped by poke). Open floor of the south hall (x 176..340,
y 1680..1840). North row: live Exvoto and live Monaguillo. South row: the raised Exvoto and Monaguillo, chained to the hero
who stands between them. The hero walks south (chains tighten, allies lean), stops, goes back north and south again.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from abc_scenes import FIELDS  # noqa: E402

EXVOTO, MONAGUILLO = 3, 5
HERO = (215, 1756)
LIVE = [(EXVOTO, 175, 1696), (MONAGUILLO, 255, 1696)]
RAISED = [(EXVOTO, 175, 1756), (MONAGUILLO, 255, 1756), (EXVOTO, 215, 1800)]     # the last one is retyped to a Bebe (no mailbox code)
BEBE, CHAR_BEBE = 6, 10
EVERY = 4
FIELDS = {k: v for k, v in FIELDS.items() if "symbol" not in v}
FIELDS["en4_type"] = {"symbol": "en", "offset": 4 * 124 + 40, "type": "u8"}      # Enemy.type of slot 4 (sizeof(Enemy) 124)
FIELDS["en4_char"] = {"symbol": "en", "offset": 4 * 124 + 20, "type": "u32"}
ROUTE = [("2sur", "DOWN", 36), ("3stop", None, 45), ("4norte", "UP", 36), ("5stop", None, 35), ("6sur", "DOWN", 24), ("7stop", None, 24)]


def pokes(**kw):
    return [{"field": k, "value": v} for k, v in kw.items()]


def build():
    kw = dict(player_x=HERO[0], player_y=HERO[1], weapon=1, style=0, flags=5, enemy_count=5, seq=1)
    for i, (t, x, y) in enumerate(LIVE + RAISED):
        kw.update({f"e{i}_type": t, f"e{i}_flags": 0, f"e{i}_x": x, f"e{i}_y": y})
    steps = [{"frames": 30}, {"poke": pokes(**kw), "frames": 1},
             {"wait_until": {"field": "ack", "equals": 1, "timeout_frames": 30}}, {"frames": 4},
             {"poke": pokes(en4_type=BEBE, en4_char=CHAR_BEBE), "frames": 1},
             {"frames": 40, "capture_sequence": "c1start", "capture_every": EVERY, "state_capture": "start"}]
    for name, key, n in ROUTE:
        if key:
            steps.append({"button_down": key, "frames": n, "capture_sequence": f"c{name}", "capture_every": EVERY})
            steps.append({"button_up": key, "frames": 1, "state_capture": f"end_{name}"})
        else:
            steps.append({"frames": n, "capture_sequence": f"c{name}", "capture_every": EVERY, "state_capture": f"end_{name}"})
    return {"name": "abc_levantado", "suite": False, "evidence_only": True,
            "description": "Levantado look A/B/C: 2 live enemies vs 2 raised allies of the same types (tools/levantado_scene.py).",
            "state": {"symbols": {"sb": "g_sandbox", "en": "g_enemies"}, "default_symbol": "sb", "fields": FIELDS},
            "steps": steps}


if __name__ == "__main__":
    out = ROOT / "scenarios" / "abc_levantado.json"
    out.write_text(json.dumps(build(), indent=1) + "\n", encoding="utf-8", newline="")
    print("wrote", out)
