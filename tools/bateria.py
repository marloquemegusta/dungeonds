#!/usr/bin/env python
"""Bateria de escenarios por ROM de variante.

run-scenarios.ps1 de la skill corre TODOS los escenarios sobre una sola ROM (la por defecto) y solo usa el "elf" del
escenario para resolver simbolos: un escenario de una variante (arpg-todo, levantar-prueba-perf, mini-...) corre entonces
contra la ROM equivocada y sus direcciones no cuadran. Este script elige para cada escenario la ROM que le corresponde
(<raiz>/<stem del elf>.nds) y lo lanza con run-scenario.ps1 -RomPath. Los "suite": false se saltan.

    python tools/bateria.py [--filter patron[,patron...]] [--jobs 3] [--out carpeta]

Si falta la ROM de la variante, el escenario sale como ERROR (infra) con el nombre de la ROM que hay que compilar
(build-project.ps1 -Variant <variante>; los mini-* con tools/minirom.py minirom/<nombre>.json --solo-compilar).
"""
import argparse, concurrent.futures, fnmatch, json, os, re, subprocess, sys, time
from pathlib import Path

SKILL = Path(r"C:\codexlocal\skills\agentic-ds-dev\scripts\run-scenario.ps1")
ROOT = Path(__file__).resolve().parent.parent


def rom_for(scn):
    if scn.get("rom"):   # explicit ROM (file name in the repo root): a variant whose symbols also exist in the default ROM (stress, cathedral-sandbox)
        return ROOT / Path(scn["rom"]).name
    st = scn.get("state") or {}
    elf = st.get("elf")
    if not elf:   # no explicit ELF: the symbols decide (g_sandbox only exists in the sandbox ROM)
        sandbox = "g_sandbox" in (st.get("symbols") or {}).values()
        return ROOT / ("dungeonds-sandbox.nds" if sandbox else "dungeonds.nds")
    return ROOT / (Path(elf).stem + ".nds")


def elf_conflict(scn, rom):
    """run-scenario.ps1 resuelve los simbolos asi: state.elf del escenario si existe; si no, el mapa del buildinfo de la ROM.
    Un state.elf que no es el de la ROM elegida (p.ej. con "rom") daria direcciones de otra variante: se avisa como ERROR."""
    elf = (scn.get("state") or {}).get("elf")
    if elf and Path(elf).stem != rom.stem:
        return "state.elf (%s) no es el ELF de la ROM %s" % (Path(elf).name, rom.name)
    return None


def run_one(path, scn, out):
    name = scn.get("name") or path.stem
    rom = rom_for(scn)
    if not rom.exists():
        return name, "ERROR", "falta la ROM de la variante: " + rom.name
    bad = elf_conflict(scn, rom)
    if bad:
        return name, "ERROR", bad
    od = out / name
    mapa = None
    if not (scn.get("state") or {}).get("elf"):   # sin state.elf: los simbolos salen del .map de ESA ROM, pasado explicito (sin el, el runner puede caer al mapa por defecto)
        mapa = ROOT / ".ds-game-dev" / "build" / "out" / (rom.stem + ".map")
        if not mapa.exists():
            return name, "ERROR", "falta el mapa de la ROM: " + mapa.name
    cmd = ["powershell", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", str(SKILL),
           "-ScenarioPath", str(path), "-ProjectPath", str(ROOT), "-RomPath", str(rom), "-OutputPath", str(od)]
    if mapa:
        cmd += ["-MapPath", str(mapa)]
    p = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    txt = p.stdout + p.stderr
    m = re.search(r"DSM_SCENARIO_RESULT=(\w+)(.*)", txt)
    if not m:
        return name, "ERROR", "sin resultado: " + txt.strip()[-200:].replace("\n", " ")
    detail = m.group(2).strip()
    m2 = re.search(r"DSM_SCENARIO_ERROR=(.*)", txt)
    if m2 and m.group(1) == "ERROR":
        detail = m2.group(1).strip()[:200]
    return name, m.group(1), detail[:300]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--filter", default="*")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--out", default=None)
    a = ap.parse_args()
    out = Path(a.out) if a.out else ROOT / "artifacts" / "bateria" / time.strftime("%Y%m%d-%H%M%S")
    out.mkdir(parents=True, exist_ok=True)
    items = []
    bad_json = []
    matched = 0
    for f in sorted((ROOT / "scenarios").glob("*.json")):
        if f.name.endswith(".template.json") or not any(fnmatch.fnmatch(f.stem, g) for g in a.filter.split(",")):
            continue
        matched += 1
        try:
            scn = json.loads(f.read_text(encoding="utf-8-sig"))
        except ValueError as e:   # a malformed scenario is an ERROR with its name, never silently skipped
            bad_json.append((f.stem, "ERROR", "JSON malformado: %s" % str(e)[:120]))
            continue
        if scn.get("suite", True) is False:
            continue
        items.append((f, scn))
    if not matched:
        print("ERROR: --filter %r no casa ningun escenario" % a.filter, file=sys.stderr)
        sys.exit(2)
    res = list(bad_json)
    for r in bad_json:
        print("%-6s %s %s" % (r[1], r[0], r[2]), flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as ex:
        futs = [ex.submit(run_one, f, s, out) for f, s in items]
        for fu in concurrent.futures.as_completed(futs):
            r = fu.result()
            res.append(r)
            print("%-6s %s %s" % (r[1], r[0], r[2] if r[1] != "PASS" else ""), flush=True)
    cnt = {}
    for r in res:
        cnt[r[1]] = cnt.get(r[1], 0) + 1
    print("BATERIA", " ".join("%s=%d" % kv for kv in sorted(cnt.items())), "total=%d" % len(res), "out=%s" % out)
    (out / "bateria.json").write_text(json.dumps(sorted(res), indent=1), encoding="utf-8")
    if not res:   # nothing ran (e.g. the filter only matched "suite": false scenarios): never a green run
        print("ERROR: ningun escenario de suite se ha ejecutado", file=sys.stderr)
        sys.exit(2)
    sys.exit(0 if set(cnt) <= {"PASS"} else 1)


if __name__ == "__main__":
    main()
