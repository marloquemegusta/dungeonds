#!/usr/bin/env python3
"""Collar sheet (DESIGN-ARPG.md 13): 8 raised allies of one type in a row, slot i facing direction i, chained to the hero.

Writes scenarios/collar_<tipo>.json; runs on the ROMs of build-project.ps1 -Variant levantado-b (LEVANTAR_SCENE=3).
Phase 1: the hero stands south of the row (chains hang slack). Phase 2: he walks south, chains tighten, allies lean and follow.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from abc_scenes import FIELDS  # noqa: E402

TYPES = {"monja": 3, "monaguillo": 5, "bebe": 3, "parroco": 6}     # sandbox mailbox codes; the Bebe has none: spawned as Exvoto, retyped by poke
RETYPE = {"bebe": 6}                                               # ENEMY_TYPE_BEBE
FIELDS = {k: v for k, v in FIELDS.items() if "symbol" not in v}
FIELDS["cdir"] = {"symbol": "cd", "offset": 0, "type": "u32"}
FIELDS["px"] = {"symbol": "pl", "offset": 0, "type": "s32"}
FIELDS["py"] = {"symbol": "pl", "offset": 4, "type": "s32"}
for i in range(8):
    FIELDS[f"a{i}_x"] = {"symbol": "en", "offset": i * 124, "type": "s32"}
    FIELDS[f"a{i}_y"] = {"symbol": "en", "offset": i * 124 + 4, "type": "s32"}
    FIELDS[f"en{i}_type"] = {"symbol": "en", "offset": i * 124 + 40, "type": "u8"}     # Enemy.type (sizeof(Enemy) 124 on the ARM build)


def pokes(**kw):
    return [{"field": k, "value": v} for k, v in kw.items()]


def build(name):
    t = TYPES[name]
    kw = dict(player_x=186, player_y=1770, weapon=1, style=0, flags=5, enemy_count=1, seq=1)
    kw.update({"e0_type": t, "e0_flags": 0, "e0_x": 186, "e0_y": 1706})
    steps = [{"frames": 30}, {"poke": pokes(**kw), "frames": 1},
             {"wait_until": {"field": "ack", "equals": 1, "timeout_frames": 30}}, {"frames": 4}]
    if name in RETYPE:
        steps.append({"poke": pokes(en0_type=RETYPE[name]), "frames": 1})
    steps.append({"frames": 30})
    for d in range(8):                       # slack: the ally stands, one facing per shot
        steps.append({"poke": pokes(cdir=d), "frames": 3, "capture": f"f{d}", "state_capture": f"f{d}"})
    steps.append({"button_down": "DOWN", "frames": 30})
    for d in range(8):                       # taut: the hero keeps walking south, the ally follows leaning
        steps.append({"poke": pokes(cdir=d), "frames": 3, "capture": f"t{d}", "state_capture": f"t{d}"})
    steps.append({"button_up": "DOWN", "frames": 1})
    return {"name": f"collar_{name}", "suite": False, "evidence_only": True,
            "description": f"Collar sheet, {name}: one raised ally facing the 8 directions, slack and taut (tools/collar_scene.py).",
            "state": {"symbols": {"sb": "g_sandbox", "en": "g_enemies", "pl": "s_player", "cd": "g_collar_dir"},
                      "default_symbol": "sb", "fields": FIELDS},
            "steps": steps}


if __name__ == "__main__":
    for n in TYPES:
        out = ROOT / "scenarios" / f"collar_{n}.json"
        out.write_text(json.dumps(build(n), indent=1) + chr(10), encoding="utf-8", newline="")
        print("wrote", out)
