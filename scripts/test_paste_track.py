"""Issue #247: pegar un track con p-locks (patrón que suena y patrón en cola).

    python -u scripts/test_paste_track.py

Necesita el firmware con TEST_SYSEX. El clock lo dan los pulsos simulados, uno por step
(con el clock externo ya definido, tras una pausa, arranca con PLAY). Crea un proyecto nuevo en RAM (sustituye al actual).
Patrón 1: steps + p-lock en el step 5 con ENC_SELECT. Patrón 2: igual con ENC_VALUE (otro parámetro).
Patrón 3: vacío.
"""

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
import ark_ui as u  # noqa: E402

TRACK = 0
DEV_1 = a.load_enum("parameters").get("DEV_1_PARAM", 0)
results = []


def check(name, got, want):
    ok = got == want
    results.append(ok)
    print(f"  {'OK  ' if ok else 'FALLO'} {name}: obtenido {got}, esperado {want}", flush=True)


class T:
    def __init__(self, ark):
        self.ark = ark
        self.ui = u.UI(ark, verbose=False)

    def tap(self, name, ms=80):
        self.ark.tap(name, ms)
        self.ark.wait_idle()

    def lane0(self):
        return self.ark.lanes(TRACK).get(0, {"param": -1, "flag": -1, "mode": -1, "val": -1})

    def patt(self):
        return self.ark.track(TRACK)["patt"]

    def laned(self, param):
        return bool(self.ark.track(TRACK)["laned"] & (1 << (param - DEV_1)))

    def pattern(self, n):
        """Elige el patrón n (1..16) en PATTERN y vuelve a STEP."""
        self.tap("BUTT_PATTERN")
        self.tap(f"BUTT_GRID_{n}")
        self.tap("BUTT_STEP")

    def track_key(self, bank_button):
        """En TRACK: mantiene la tecla del track y pulsa BANK_A (copiar) o BANK_B (pegar)."""
        self.tap("BUTT_TRACK_SELECT")
        self.ark.press(f"BUTT_GRID_{TRACK + 1}")
        self.ark.wait_idle()
        self.tap(bank_button)
        self.ark.release(f"BUTT_GRID_{TRACK + 1}")
        self.ark.wait_idle()
        self.tap("BUTT_STEP")

    def pulses(self, n):
        self.ark.pulses(n)

    def start(self):
        """Arranca con un pulso; con el clock externo ya definido (tras una pausa) hace falta PLAY."""
        self.pulses(1)
        if not self.ark.state()["play"]:
            self.tap("BUTT_PLAY")
            self.pulses(1)

    def pause(self):
        if self.ark.state()["play"]:
            self.tap("BUTT_PLAY")


def setup(t):
    ui = t.ui
    t.ark.reset()
    ui.new_project()
    ui.add_device("KICK_DRUM")
    t.pattern(1)        # New Project no vuelve al patrón 1
    t.tap("BUTT_DEVICE")    # los encoders del core, en los parámetros del device
    ui.toggle_steps(range(1, 17))
    ui.plock(5, "ENC_SELECT", 10)
    ui.deselect_steps()
    p1 = t.lane0()["param"]
    t.pattern(2)
    ui.toggle_steps(range(1, 17))
    ui.plock(5, "ENC_VALUE", 12)
    ui.deselect_steps()
    p2 = t.lane0()["param"]
    print(f"Setup: patrón 1 lane 0 = param {p1}, patrón 2 lane 0 = param {p2}", flush=True)
    check("los dos patrones tienen p-locks de parámetros distintos", p1 != p2 and p1 >= 0 and p2 >= 0, True)
    return p1, p2


def queued(t, p1, p2):
    print("Bug 2: pegar con otro patrón en cola va al de la cola", flush=True)
    t.pattern(2)
    t.track_key("BUTT_BANK_A")          # copia el track del patrón 2 (p-lock en p2)
    t.pattern(1)
    t.start()                            # arranca en el patrón 1
    check("suena el patrón 1", (t.ark.state()["play"], t.patt()), (1, 0))
    t.tap("BUTT_PATTERN")
    t.tap("BUTT_GRID_3")                 # el 3 queda en cola
    t.tap("BUTT_STEP")
    t.track_key("BUTT_BANK_B")           # pegar
    check("sigue sonando el 1", t.patt(), 0)
    check("el patrón 1 no ha cambiado", t.lane0()["param"], p1)
    t.pulses(16)
    check("ya suena el 3", t.patt(), 2)
    check("el 3 tiene el track pegado", t.lane0()["param"], p2)
    t.pause()


def playing(t, p1, p2):
    print("Bug 1: pegar en el patrón que suena carga sus p-locks", flush=True)
    t.pattern(1)
    t.track_key("BUTT_BANK_A")           # copia el track del patrón 1 (p-lock en p1)
    t.pattern(2)
    t.start()
    for _ in range(20):                  # hasta pasar por el step 5: p-lock de p2 aplicado
        t.pulses(1)
        if t.laned(p2):
            break
    check("suena el patrón 2", (t.ark.state()["play"], t.patt()), (1, 1))
    check("antes de pegar: p2 con p-lock aplicado", t.laned(p2), True)
    t.track_key("BUTT_BANK_B")           # pegar en el patrón que suena
    l0 = t.lane0()
    check("lane 0 del patrón: p1", l0["param"], p1)
    check("lane 0 cargado en el secuenciador (laneFlags): p1", l0["flag"], p1)
    check("p2 ya no se queda con el p-lock viejo", t.laned(p2), False)
    t.pause()


def main():
    with a.Ark() as ark:
        t = T(ark)
        try:
            p1, p2 = setup(t)
            queued(t, p1, p2)
            playing(t, p1, p2)
        except a.ArkError as e:
            results.append(False)
            print(f"  FALLO: {e}", flush=True)
        ark.reset()
    print(f"\n{sum(results)} de {len(results)} comprobaciones OK")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
