"""Mide el coste de CPU de cada device y FX por SysEx (firmware con TEST_SYSEX).

Parte de un proyecto con notas en el track 1 y salida asignada. Con el secuenciador en play
cambia el device del track 1 por la UI, deja asentar y mide la CPU. Para los FX deja un device base
y va cambiando el FX. Escribe un CSV (--csv) y una tabla por pantalla.

    python -u scripts/measure_cost.py --baseline            # solo proyecto vacío
    python -u scripts/measure_cost.py --devices [--only A,B]
    python -u scripts/measure_cost.py --fx --base NOISE_SYNTH
"""

import argparse
import csv
import re
import sys
import time

from ark_test import SRC, Ark, ArkError, DEVICES, strip_comments
from ark_ui import UI, device_list

SKIP_DEVICES = {"NO_DEVICE", "META_DEVICE"}


def fx_list():
    text = strip_comments((SRC / "audioElements.h").read_text(encoding="utf-8", errors="replace"))
    body = re.search(r"devFxList\[\]\s*=\s*\{(.*?)\};", text, re.S).group(1)
    return [x.strip() for x in body.split(",") if x.strip()]


class Meter:
    def __init__(self, ark, settle, secs):
        self.ark, self.ui, self.settle, self.secs = ark, UI(ark, verbose=False), settle, secs

    def open_settings(self):
        ark, ui = self.ark, self.ui
        ark.press("BUTT_GLOBAL")
        time.sleep(0.08)
        ark.tap("BUTT_DEVICE", 80)
        ark.wait_idle()
        ark.release("BUTT_GLOBAL")
        ark.wait_idle()

    def goto_item(self, name):
        ui = self.ui
        for direction in (1, -1):
            for _ in range(8):
                if ui.menu() == name:
                    return
                ui.turn("ENC_SELECT", direction)
        raise ArkError(f"no encuentro {name}; estoy en {ui.menu()}")

    def pick(self, item, index):
        """Abre los ajustes del device, entra en item y elige la fila index."""
        ui, ark = self.ui, self.ark
        if ui.menu() not in ("DEVICE_ADD", "DEVICE_FX_ADD", "TRACK_GAIN"):
            self.open_settings()
        self.goto_item(item)
        ui.tap("ENC_SELECT")
        delta = index - ark.state()["sel"]
        if delta:
            ui.turn("ENC_SELECT", delta)
        if ark.state()["sel"] != index:
            raise ArkError(f"lista: esperaba fila {index}, estoy en {ark.state()['sel']}")
        ui.tap("ENC_SELECT")
        time.sleep(0.4)

    def set_device(self, name):
        self.pick("DEVICE_ADD", device_list().index(name))
        dev = self.ark.devices()[0]["device"]
        if dev != DEVICES[name]:
            raise ArkError(f"device: esperaba {name}, hay {dev}")

    def set_fx(self, index):
        self.pick("DEVICE_FX_ADD", index)

    def max_quality(self):
        """RESONATOR: QUALITY (parámetro 7, página 2, encoder 3) al tope."""
        ui = self.ui
        ui.expect_menu("DEVICE_MENU", "device menu")
        ui.tap("BUTT_DEVICE")  # página 2
        for _ in range(4):
            ui.turn("ENC_CORE_3", 60, interval=100)

    def measure(self):
        ark = self.ark
        time.sleep(self.settle)
        ark.sys(reset_max=True)
        cpu, mem, heap = [], [], []
        end = time.time() + self.secs
        mx = 0.0
        while time.time() < end:
            s = ark.sys()
            cpu.append(s["cpu"])
            mem.append(s["mem"])
            heap.append(s["heap"])
            mx = max(mx, s["cpumax"])
            time.sleep(0.25)
        return {"cpu_avg": round(sum(cpu) / len(cpu), 2), "cpu_peak": mx, "mem": max(mem), "heap": min(heap),
                "temp": ark.sys()["temp"]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", action="store_true")
    ap.add_argument("--devices", action="store_true")
    ap.add_argument("--fx", action="store_true")
    ap.add_argument("--base", default="NOISE_SYNTH", help="device base para medir FX")
    ap.add_argument("--only", help="lista separada por comas")
    ap.add_argument("--create", help="solo crea este device en el track 1 y sale (para cargarle un sample a mano)")
    ap.add_argument("--measure-only", action="store_true", help="mide el device que haya, sin recrearlo")
    ap.add_argument("--settle", type=float, default=2.0)
    ap.add_argument("--secs", type=float, default=8.0)
    ap.add_argument("--csv", default="measure_cost.csv")
    a = ap.parse_args()

    rows = []
    with Ark() as ark:
        m = Meter(ark, a.settle, a.secs)
        if ark.state()["play"] == 0:
            m.ui.tap("BUTT_PLAY")
        if a.create:
            m.set_device(a.create)
            print(f"{a.create} creado; menú {m.ui.menu()}", flush=True)
            return
        if a.measure_only:
            r = m.measure()
            print("MEDIDA", ark.devices()[0], r, flush=True)
            return
        if a.baseline or a.devices:
            m.set_device("NO_DEVICE") if ark.devices()[0]["device"] != 0 else None
            r = m.measure()
            print("BASE (sin device)", r, flush=True)
            rows.append({"kind": "base", "name": "NO_DEVICE", **r})
        if a.devices:
            names = a.only.split(",") if a.only else [d for d in device_list() if d not in SKIP_DEVICES]
            for name in names:
                try:
                    m.set_device(name)
                    if name == "RESONATOR":
                        m.max_quality()
                    if m.ui.menu() not in ("DEVICE_MENU",):
                        print(f"{name}: abrió {m.ui.menu()}, midiendo igualmente", flush=True)
                    r = m.measure()
                except ArkError as e:
                    print(f"{name}: ERROR {e}", flush=True)
                    continue
                print(name, r, flush=True)
                rows.append({"kind": "device", "name": name, **r})
        if a.fx:
            m.set_device(a.base)
            if a.base == "RESONATOR":
                m.max_quality()
            base = m.measure()
            print("BASE FX:", a.base, base, flush=True)
            rows.append({"kind": "device", "name": a.base, **base})
            fx = fx_list()
            names = a.only.split(",") if a.only else fx
            for name in names:
                if name in ("NO_FX", "META_DEVICE_FX"):
                    continue
                try:
                    m.set_fx(fx.index(name))
                    r = m.measure()
                except ArkError as e:
                    print(f"{name}: ERROR {e}", flush=True)
                    continue
                print(name, r, flush=True)
                rows.append({"kind": "fx", "name": name, **r})
            m.set_fx(0)
    if rows:
        with open(a.csv, "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
            w.writeheader()
            w.writerows(rows)


if __name__ == "__main__":
    sys.exit(main())
