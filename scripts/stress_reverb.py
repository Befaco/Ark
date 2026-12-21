"""Estrés de la reverb del mixer (docs/desarrollo/testing-sysex.md). Necesita el firmware con TEST_SYSEX.

Con el secuenciador en marcha, cambia sin parar el tipo de reverb en MIXER CONFIG > Reverb
(Hall/Sc <-> Plate <-> Off): cada cambio destruye la reverb y crea otra mientras suena el audio.
Con --mixer, de vez en cuando cambia también el modo del mixer (que vuelve a montar la reverb).
Si el Ark se cuelga, lee su informe de crash y dice la función y la línea.

    python -u scripts/stress_reverb.py                      # 500 cambios, con el proyecto que haya
    python -u scripts/stress_reverb.py --project 42         # carga antes el proyecto 42
    python -u scripts/stress_reverb.py --changes 2000 --min-ms 20 --max-ms 200 --mixer
    python -u scripts/stress_reverb.py --seed 5             # otra secuencia de pausas, repetible

No toques el Ark mientras corre. Ctrl+C para parar: imprime el resumen igualmente.
"""

import argparse
import random
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
import ark_ui as u  # noqa: E402
from stress_projects import Stress, reconnect, report_crash  # noqa: E402

# Tipos de reverb (reverbType_ en eepromManager.h): REVERB_SC, REVERB_PLATE, REVERB_OFF.
# El encoder sube y baja de uno en uno: SC -> PLATE -> OFF -> PLATE -> SC... pasa por la plate
# en cada cambio de ida y vuelta, que es la del crash.
CYCLE = [+1, +1, -1, -1]


def open_mixer_config(ui, ark):
    """MIXER CONFIG: MIXER pulsado + GLOBAL."""
    ark.press("BUTT_MIXER")
    time.sleep(0.15)
    ui.tap("BUTT_GLOBAL")
    ark.release("BUTT_MIXER")
    ark.wait_idle()
    ui.expect_menu("ENABLE_MIXER", "abrir MIXER CONFIG")  # la primera línea de la lista


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--project", type=int, help="carga antes este proyecto (si no, el que haya)")
    ap.add_argument("--changes", type=int, default=500)
    ap.add_argument("--min-ms", type=int, default=50, help="pausa mínima entre cambios")
    ap.add_argument("--max-ms", type=int, default=400, help="pausa máxima entre cambios")
    ap.add_argument("--mixer", action="store_true", help="cambiar también el modo del mixer de vez en cuando")
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()
    rng = random.Random(args.seed)

    with a.Ark() as ark:
        ark.reset()
        ui = u.UI(ark, verbose=False)
        print(f"Ark: {ark.ping()}   {args.changes} cambios de reverb, pausas {args.min_ms}-{args.max_ms} ms"
              + ("   + modo del mixer" if args.mixer else ""), flush=True)
        if report_crash(ark):
            print("  (crash de antes de este test)", flush=True)

        if args.project:
            result = Stress(ark, 0).load(args.project)
            print(f"Proyecto {args.project}: {result}", flush=True)
            if result != "ok":
                return
        if ark.state()["play"] == 0:
            ui.tap("BUTT_PLAY")

        open_mixer_config(ui, ark)
        # modo del mixer con reverb: al máximo (SEND2); OFF y SEND1 la dejan apagada
        ui.turn("ENC_VALUE", 5)
        ui.go_item("REVERB_MODE")
        ark.sys(reset_max=True)

        done = 0
        worst_cpu = 0.0
        heap_min = None
        t0 = time.time()
        try:
            while done < args.changes:
                if args.mixer and done and done % 25 == 0:
                    # GROUP <-> SEND2 (los dos con reverb): connectMasterMixer vuelve a montarla
                    ui.turn("ENC_SELECT", -10, interval=100)  # arriba del todo: Mixer Mode
                    ui.expect_menu("ENABLE_MIXER", "volver a Mixer Mode")
                    ark.enc("ENC_VALUE", -1, 100)
                    time.sleep(rng.uniform(args.min_ms, args.max_ms) / 1000)
                    ark.enc("ENC_VALUE", +1, 100)
                    ark.wait_idle()
                    ui.go_item("REVERB_MODE")
                ark.enc("ENC_VALUE", CYCLE[done % len(CYCLE)], 100)
                time.sleep(rng.uniform(args.min_ms, args.max_ms) / 1000)
                done += 1
                if done % 25 == 0:
                    st = ark.state()
                    s = ark.sys(reset_max=True)
                    worst_cpu = max(worst_cpu, s["cpumax"])
                    heap_min = s["heap"] if heap_min is None else min(heap_min, s["heap"])
                    print(f"{done:5d} cambios  {time.time() - t0:6.1f} s  CPU máx {s['cpumax']:5.1f} %  "
                          f"mem {s['memmax']:3d}/{s['memtotal']}  {s['temp']:4.1f} ºC  heap {s['heap'] // 1024} KB"
                          + ("" if st["play"] else "  ¡parado!"), flush=True)
        except KeyboardInterrupt:
            print("\nParado a mano.")
        except a.ArkError as e:
            print(f"\nEl Ark no contesta ({e}): espero a que vuelva para leer el crash...", flush=True)
            ark.close()   # tras un reinicio el puerto viejo ya no sirve
            new = reconnect()
            if new is not None:
                if not report_crash(new):
                    print("  Volvió sin informe de crash (¿cuelgue o apagado?).", flush=True)
                new.close()
            else:
                print("  No vuelve.", flush=True)

        print("\n=== Resumen ===")
        print(f"Cambios de reverb: {done} en {time.time() - t0:.0f} s")
        if heap_min is not None:
            print(f"CPU máx: {worst_cpu} %   heap mínimo: {heap_min // 1024} KB")


if __name__ == "__main__":
    main()
