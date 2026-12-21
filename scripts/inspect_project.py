"""Qué hay en un proyecto: devices, FX, salidas y lanes de p-lock de cada pista, y del master.
Necesita el firmware con TEST_SYSEX.

    python -u scripts/inspect_project.py              # el proyecto cargado ahora
    python -u scripts/inspect_project.py 49 59        # carga cada uno (por la interfaz) y lo lee

Los lanes son los del patrón que suena en cada pista.
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
from stress_projects import Stress  # noqa: E402

DEV_NAMES = {v: k for k, v in a.DEVICES.items()}
FX_NAMES = {v: k for k, v in a.FX_DEVICES.items()}
PARAM_NAMES = {v: k for k, v in a.PARAMS.items()}
LANE_MODES = {1: "pattern", 2: "steps"}  # el resto, por número
REVERBS = {0: "Sc", 1: "Plate", 2: "Off"}


def show(ark):
    pr = ark.project()
    print(f"\n=== P{pr['proj']:02d}  {pr['name']}  {pr['tempo']} BPM  patrón {pr['patt'] + 1}  part {pr['part']}")
    print(f"    fv={pr['fv']:08b}  mezclador={pr['mix']}  reverb={REVERBS.get(pr['rev'], pr['rev'])}")
    for d in ark.devices():
        if d["device"] == 0 and d["fx"] == 0:
            continue
        t = d["track"]
        lanes = ark.lanes(t)
        lane_txt = ", ".join(f"{PARAM_NAMES.get(l['param'], l['param'])}"
                             f"({LANE_MODES.get(l['mode'], l['mode'])})" for l in lanes.values())
        print(f"  T{t + 1:02d}  {DEV_NAMES.get(d['device'], d['device']):<24} "
              f"FX {FX_NAMES.get(d['fx'], d['fx']):<14} out {d['out']:<2}"
              + (f"  lanes: {lane_txt}" if lane_txt else ""))
    ml = ark.master_lanes()
    if ml:
        print("  MST  lanes: " + ", ".join(f"{PARAM_NAMES.get(l['param'], l['param'])}"
                                         f"({LANE_MODES.get(l['mode'], l['mode'])})" for l in ml.values()))


def main(argv):
    with a.Ark() as ark:
        ark.reset()
        if not argv:
            show(ark)
            return
        stress = Stress(ark, 0)
        for p in (int(x) for x in argv):
            result = stress.load(p)
            if result != "ok":
                print(f"\nP{p:02d}: {result}")
                continue
            show(ark)


if __name__ == "__main__":
    main(sys.argv[1:])
