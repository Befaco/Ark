"""Mide el tiempo del pintado de la pantalla y la duración del loop por SysEx (firmware con TEST_SYSEX).

Lee TIMES: cuánto tarda cada pintado (printHeader + displayUI + arranque del envío a la TFT) y
cuánto dura cada vuelta del loop, con el número de vueltas de más de 1400 µs. Los tiempos van con
las interrupciones de audio dentro: es lo que espera el resto del loop (entradas, continuousMod...).

    python -u scripts/measure_tft.py                       # vigila: navega a mano, una línea por periodo
    python -u scripts/measure_tft.py --devices [--only A,B] # crea cada device en el track 1 y mide su pantalla

En modo vigilar, cada línea dice qué función pinta la pantalla en ese momento. Mejor con el
secuenciador en play, para medir con el audio sonando.
"""

import argparse
import csv
import sys
import time

from ark_test import Ark, ArkError, DEVICES
from ark_ui import device_list
from measure_cost import Meter, SKIP_DEVICES

DEVICE_NAMES = {v: k for k, v in DEVICES.items()}


def fmt(t):
    return (f"pintado avg {t['paintavg']:5d} max {t['paintmax']:5d} µs ({t['paints']:4d})  "
            f"loop avg {t['loopavg']:4d} max {t['loopmax']:5d} µs  >1400: {t['over']}")


def watch(ark, period):
    ark.times(reset=True)
    print("Ctrl+C para salir", flush=True)
    while True:
        time.sleep(period)
        t = ark.times(reset=True)
        dev = DEVICE_NAMES.get(ark.state()["dev"], "?")
        print(f"{ark.screen():24s} {dev:22s} {fmt(t)}", flush=True)


def measure(ark, settle, secs):
    time.sleep(settle)
    ark.times(reset=True)
    time.sleep(secs)
    return ark.times(reset=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--devices", action="store_true")
    ap.add_argument("--only", help="lista separada por comas")
    ap.add_argument("--period", type=float, default=2.0, help="segundos por línea al vigilar")
    ap.add_argument("--settle", type=float, default=2.0)
    ap.add_argument("--secs", type=float, default=5.0)
    ap.add_argument("--no-play", action="store_true", help="no arrancar el secuenciador")
    ap.add_argument("--csv", default="measure_tft.csv")
    a = ap.parse_args()

    with Ark() as ark:
        if not a.devices:
            try:
                watch(ark, a.period)
            except KeyboardInterrupt:
                pass
            return 0

        m = Meter(ark, a.settle, a.secs)
        if not a.no_play and ark.state()["play"] == 0:
            m.ui.tap("BUTT_PLAY")
        rows = []
        names = a.only.split(",") if a.only else [d for d in device_list() if d not in SKIP_DEVICES]
        for name in names:
            try:
                m.set_device(name)
                screen = ark.screen()
                t = measure(ark, a.settle, a.secs)
            except ArkError as e:
                print(f"{name}: ERROR {e}", flush=True)
                continue
            print(f"{name:22s} {screen:20s} {fmt(t)}", flush=True)
            rows.append({"device": name, "screen": screen, **t})
    if rows:
        with open(a.csv, "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
            w.writeheader()
            w.writerows(rows)
    return 0


if __name__ == "__main__":
    sys.exit(main())
