"""CPU del device ACID (SYNTH303) por SysEx, con cada valor del parámetro LP.BP.HP. Firmware con TEST_SYSEX.

    python -u scripts/measure_acid.py --values 0,64,127
    python -u scripts/measure_acid.py --root <otro repo cuyo firmware está flasheado> --values 0,1,2

Mismo método que scripts/measure_cost.py: proyecto con notas en el track 1, play a 120 BPM, 2 s para
asentarse y media de la CPU de audio durante 8 s. El parámetro LP.BP.HP (página 1, cuarto encoder) se
lleva a cada valor, con un paso cada --step-ms. Imprime la base sin device y la Δ de cada medida.
"""
import argparse
import sys
from pathlib import Path

ap = argparse.ArgumentParser()
ap.add_argument("--root", default=str(Path(__file__).resolve().parents[1]))
ap.add_argument("--values", default="0,64,127")
ap.add_argument("--device", default="SYNTH303")
ap.add_argument("--secs", type=float, default=8.0)
ap.add_argument("--step-ms", type=int, default=80)  # por debajo de 70 ms el encoder acelera
a = ap.parse_args()
sys.path.insert(0, str(Path(a.root) / "scripts"))
from ark_test import Ark  # noqa: E402
from ark_ui import UI  # noqa: E402
from measure_cost import Meter  # noqa: E402

with Ark() as ark:
    ui = UI(ark, verbose=False)
    m = Meter(ark, 2.0, a.secs)
    ark.reset()
    if ark.state()["play"]:
        ui.tap("BUTT_PLAY")
    ui.new_project()
    ui.toggle_steps([1, 3, 5, 7, 9, 11, 13, 15])
    ui.tap("BUTT_PLAY")
    base = m.measure()
    print("BASE sin device:", base, flush=True)
    m.set_device(a.device)
    ui.expect_menu("DEVICE_MENU", "device menu")
    cur = 0
    for t in [int(x) for x in a.values.split(",")]:
        if t != cur:
            ark.enc("ENC_CORE_4", t - cur, a.step_ms)
            ark.wait_idle(timeout=120)
            cur = t
        r = m.measure()
        print(f"{a.device} valor={t}: cpu {r['cpu_avg']} % (Δ {r['cpu_avg'] - base['cpu_avg']:+.2f})  "
              f"pico {r['cpu_peak']}  mem {r['mem']}  heap {r['heap']}", flush=True)
    ui.tap("BUTT_PLAY")
