"""Estrés de carga de proyectos (docs/desarrollo/testing-sysex.md). Necesita el firmware con TEST_SYSEX.

Carga los proyectos uno tras otro por la interfaz simulada (PROJECT > LOAD, clic, YES), los deja
sonar unos segundos con el clock interno y anota la salud del Ark: CPU y memoria de audio máximas
mientras suena, temperatura y heap libre. Como el test de proyectos del DEVICE_TEST: si una carga
falla, vuelve al primero (una carpeta que no existe, "missing", solo se salta). Si el Ark se cuelga y
se reinicia, lee su informe de crash y dice la función y la línea (con el firmware.elf de esa misma
compilación).

    python -u scripts/stress_projects.py                       # 1..79, una vuelta, 4 s cada uno
    python -u scripts/stress_projects.py --last 20 --rounds 3
    python -u scripts/stress_projects.py --random --seed 7 --loads 200
    python -u scripts/stress_projects.py --play 10 --csv salud.csv
    python -u scripts/stress_projects.py --sequence 49,59 --rounds 50     # alterna esos proyectos

No toques el Ark mientras corre. Ctrl+C para parar: imprime el resumen igualmente.
"""

import argparse
import csv
import random
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
import ark_ui as u  # noqa: E402

YES_NO_MESSAGE = 3  # enum messageOn (seqData.h)
ROOT = Path(__file__).resolve().parent.parent
ELF = ROOT / ".pio" / "build" / "teensy41" / "firmware.elf"


def addr2line(addr):
    """Función y línea de una dirección del firmware (necesita el firmware.elf de esa misma compilación)."""
    tool = shutil.which("arm-none-eabi-addr2line") or str(
        Path.home() / ".platformio" / "packages" / "toolchain-gccarmnoneeabi-teensy" / "bin" / "arm-none-eabi-addr2line.exe")
    if not ELF.exists():
        return "(sin firmware.elf)"
    try:
        out = subprocess.run([tool, "-f", "-C", "-e", str(ELF), hex(addr)], capture_output=True, text=True, timeout=10)
        return " ".join(out.stdout.split()) or "(?)"
    except (OSError, subprocess.SubprocessError):
        return "(sin addr2line)"


def reconnect(timeout=60.0):
    """Tras un reinicio del Ark Windows crea su puerto MIDI de nuevo: el viejo ya no sirve.
    Abre el nuevo en cuanto aparece y contesta. Devuelve el Ark o None."""
    end = time.time() + timeout
    while time.time() < end:
        try:
            ark = a.Ark()
            try:
                ark.ping()
                return ark
            except a.ArkError:
                ark.close()
        except a.ArkError:
            pass
        time.sleep(1.0)
    return None


def report_crash(ark, clear=True):
    """Muestra (y borra) el último crash guardado por el Teensy. Devuelve el texto o None."""
    c = ark.crash(clear=clear)
    if not c:
        return None
    text = (f"CRASH en 0x{c['addr']:08x} -> {addr2line(c['addr'])}   "
            f"(cfsr {c['cfsr']:08x} hfsr {c['hfsr']:08x} bfar {c['bfar']:08x} mmfar {c['mmfar']:08x})")
    print("  " + text, flush=True)
    return text


def wait_alive(ark, timeout=30.0):
    """Tras una carga el loop está parado un rato: espera a que vuelva a contestar."""
    end = time.time() + timeout
    while time.time() < end:
        try:
            ark.ping()
            return True
        except a.ArkError:
            time.sleep(0.3)
    return False


class Stress:
    def __init__(self, ark, play_s):
        self.ark = ark
        self.ui = u.UI(ark, verbose=False)
        self.play_s = play_s
        self.rows = []

    def open_load_list(self):
        """PROJECT dos veces: el primer clic abre el menú PROJECT y el segundo, LOAD."""
        for _ in range(3):
            if self.ui.menu() == "LOAD_PROJECT":
                break
            self.ui.tap("BUTT_PROJECT")
        self.ui.expect_menu("LOAD_PROJECT", "abrir LOAD")
        # con un botón todavía pulsado para la UI, el encoder hace otra cosa (la primera carga
        # tras arrancar se quedaba en 1): espera a que no quede nada pulsado
        end = time.time() + 2.0
        while self.ark.held() and time.time() < end:
            time.sleep(0.05)
        time.sleep(0.2)

    def load(self, p):
        """Carga el proyecto p (desde 1). Devuelve 'ok', 'missing', 'error' o 'dead'."""
        self.open_load_list()
        sel = self.ark.state()["sel"]
        if sel != p - 1:
            # pasos de 100 ms: por debajo de 70 ms el encoder acelera y el cursor se pasa
            self.ui.turn("ENC_SELECT", (p - 1) - sel, interval=100)
        sel = self.ark.state()["sel"]
        if sel != p - 1:
            print(f"     (el cursor se ha quedado en {sel + 1}: la lista no llega a {p})", flush=True)
            return "missing"  # la lista no llega: no existe
        self.ui.tap("ENC_SELECT")
        if self.ark.state()["msg"] != YES_NO_MESSAGE:
            return "missing"  # sin carpeta no pregunta
        self.ark.tap("ENC_VALUE")  # YES: a partir de aquí el loop se para mientras carga
        time.sleep(0.3)
        if not wait_alive(self.ark):
            return "dead"
        return "ok" if self.ark.sys()["proj"] == p else "error"

    def play(self):
        if self.ark.state()["play"] == 0:
            self.ui.tap("BUTT_PLAY")
        self.ark.sys(reset_max=True)  # los máximos cuentan desde aquí
        time.sleep(self.play_s)
        return self.ark.sys(), self.ark.state()["play"]

    def run(self, order):
        i = 0
        while i < len(order):
            p = order[i]
            t0 = time.time()
            result = self.load(p)
            load_s = time.time() - t0
            row = {"n": len(self.rows) + 1, "project": p, "result": result, "load_s": round(load_s, 1)}
            if result == "ok":
                health, playing = self.play()
                row.update(cpumax=health["cpumax"], memmax=health["memmax"], memtotal=health["memtotal"],
                           temp=health["temp"], heap=health["heap"], playing=playing)
            self.rows.append(row)
            print(self.format(row), flush=True)
            if result == "dead":
                # se ha reiniciado (o colgado): si vuelve, el Teensy dice dónde falló
                print("  El Ark no contesta: espero a que vuelva para leer el crash...", flush=True)
                try:
                    self.ark.close()
                except Exception:
                    pass
                ark = reconnect()
                if ark is None:
                    print("  No vuelve (¿colgado o desconectado?).", flush=True)
                else:
                    self.ark = ark
                    self.ui = u.UI(ark, verbose=False)
                    row["crash"] = report_crash(ark) or "sin informe de crash"
                    if row["crash"].startswith("sin"):
                        print("  Volvió sin informe de crash (¿cuelgue o apagado?).", flush=True)
                print("  Paro.", flush=True)
                return
            if result == "error" and i > 0:
                # como el test del DEVICE_TEST: tras un fallo, vuelve al primero
                order = order[:i + 1] + [order[0]] + order[i + 1:]
            i += 1

    @staticmethod
    def format(r):
        head = f"{r['n']:4d}  P{r['project']:02d}  {r['result']:7s} {r['load_s']:5.1f} s"
        if r["result"] != "ok":
            return head
        flag = "" if r["playing"] else "  ¡parado!"
        return (f"{head}  CPU máx {r['cpumax']:5.1f} %  mem {r['memmax']:3d}/{r['memtotal']}"
                f"  {r['temp']:4.1f} ºC  heap {r['heap'] // 1024} KB{flag}")

    def summary(self):
        ok = [r for r in self.rows if r["result"] == "ok"]
        bad = [r for r in self.rows if r["result"] != "ok"]
        print("\n=== Resumen ===")
        print(f"Cargas: {len(self.rows)}   correctas: {len(ok)}   fallidas: {len(bad)}")
        for r in bad:
            print(f"  P{r['project']:02d}: {r['result']}")
        if ok:
            worst_cpu = max(ok, key=lambda r: r["cpumax"])
            worst_mem = max(ok, key=lambda r: r["memmax"])
            print(f"CPU máx: {worst_cpu['cpumax']} % (P{worst_cpu['project']:02d})   "
                  f"mem máx: {worst_mem['memmax']}/{worst_mem['memtotal']} (P{worst_mem['project']:02d})")
            print(f"Temperatura: {min(r['temp'] for r in ok)} - {max(r['temp'] for r in ok)} ºC   "
                  f"heap: {min(r['heap'] for r in ok) // 1024} - {max(r['heap'] for r in ok) // 1024} KB")
            stopped = [r["project"] for r in ok if not r["playing"]]
            if stopped:
                print(f"Se pararon al sonar: {', '.join(f'P{p:02d}' for p in stopped)}")
            # el heap libre debería volver al mismo valor con el mismo proyecto: si baja, hay fuga
            first = {}
            for r in ok:
                if r["project"] in first and r["heap"] < first[r["project"]] - 1024:
                    print(f"  ¡Heap más bajo que la primera vez en P{r['project']:02d}! "
                          f"({first[r['project']] // 1024} -> {r['heap'] // 1024} KB)")
                first.setdefault(r["project"], r["heap"])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--first", type=int, default=1)
    ap.add_argument("--last", type=int, default=79)
    ap.add_argument("--rounds", type=int, default=1, help="vueltas en orden")
    ap.add_argument("--random", action="store_true", help="orden al azar (con --loads cargas)")
    ap.add_argument("--loads", type=int, default=100, help="cargas en modo --random")
    ap.add_argument("--seed", type=int, default=1, help="semilla de --random, para repetir la misma secuencia")
    ap.add_argument("--play", type=float, default=4.0, help="segundos sonando cada proyecto")
    ap.add_argument("--csv", help="guarda cada carga en un CSV")
    ap.add_argument("--sequence", help="lista de proyectos en este orden, p. ej. 49,59 (se repite --rounds veces)")
    args = ap.parse_args()

    projects = list(range(args.first, args.last + 1))
    if args.sequence:
        order = [int(x) for x in args.sequence.replace(" ", "").split(",") if x] * args.rounds
    elif args.random:
        rng = random.Random(args.seed)
        order = [rng.choice(projects) for _ in range(args.loads)]
    else:
        order = projects * args.rounds

    ark = a.Ark()
    stress = None
    try:
        ark.reset()
        print(f"Ark: {ark.ping()}   {len(order)} cargas, {args.play} s sonando cada una", flush=True)
        if report_crash(ark):
            print("  (crash de antes de este test)", flush=True)
        print(flush=True)
        stress = Stress(ark, args.play)
        try:
            stress.run(order)
        except KeyboardInterrupt:
            print("\nParado a mano.")
        except a.ArkError as e:
            print(f"\nError: {e}")
        finally:
            stress.summary()
            if args.csv and stress.rows:
                keys = list(dict.fromkeys(k for r in stress.rows for k in r))
                with open(args.csv, "w", newline="", encoding="utf-8") as f:
                    w = csv.DictWriter(f, fieldnames=keys)
                    w.writeheader()
                    w.writerows(stress.rows)
                print(f"CSV: {args.csv}")
    finally:
        # tras un reinicio el Stress puede tener otro Ark (el puerto nuevo)
        for x in (ark, getattr(stress, "ark", None)):   # close() se puede llamar dos veces
            if x is not None:
                try:
                    x.close()
                except Exception:
                    pass


if __name__ == "__main__":
    main()
