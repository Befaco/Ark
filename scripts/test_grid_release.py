"""Issue #248: el release de una tecla del grid deshace lo que hizo su pulsación, en cualquier menú.

    python -u scripts/test_grid_release.py

Necesita el firmware con TEST_SYSEX (STATE con steps, ksr y a2a). Con el secuenciador parado.
Los tracks y steps van desde 0: GRID_5 es el step 4 del banco 0 o el track 4.
"""

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402

M = a.load_enum("mainMenuID")
HOLD = 0.6   # segundos: más que LONG_PRESS (200 ms)
results = []


def check(name, got, want):
    ok = got == want
    results.append(ok)
    print(f"  {'OK  ' if ok else 'FALLO'} {name}: obtenido {got}, esperado {want}", flush=True)


class T:
    def __init__(self, ark):
        self.ark = ark

    def st(self):
        self.ark.wait_idle()
        return self.ark.state()

    def press(self, name):
        self.ark.press(name)
        self.ark.wait_idle()

    def release(self, name):
        self.ark.release(name)
        self.ark.wait_idle()

    def tap(self, name):
        self.ark.tap(name)
        self.ark.wait_idle()

    def muted(self, t):
        return bool(self.ark.track(t)["mute"] & (1 << t))

    def fill(self, t):
        return self.ark.track(t)["fill"]

    def to_step(self):
        for _ in range(3):
            if self.st()["ctl"] == M["STEP_ON"]:
                return
            self.tap("BUTT_STEP")
        raise a.ArkError(f"no llego a STEP; ctl={self.st()['ctl']}")

    def clear(self):
        """Suelta todo, quita la selección (SHIFT+SELECT) y vuelve a STEP."""
        self.ark.reset()
        self.ark.wait_idle()
        self.press("BUTT_SHIFT")
        self.tap("BUTT_SELECT")
        self.release("BUTT_SHIFT")
        self.to_step()

    def unmute(self, t):
        if self.muted(t):
            self.tap("BUTT_MUTE")
            self.tap(f"BUTT_GRID_{t + 1}")
            self.to_step()


def issue(t):
    print("Issue: en STEP mantener un step, ir a MUTE y soltar", flush=True)
    t.clear()
    t.unmute(4)
    t.press("BUTT_GRID_5")
    s = t.st()
    check("step pulsado: ksr", s["ksr"], 1 << 4)
    check("step pulsado: seleccionado", bool(s["steps"] & (1 << 4)), True)
    t.tap("BUTT_MUTE")
    check("en MUTE", t.st()["ctl"], M["MUTE_MENU"])
    time.sleep(HOLD)
    t.release("BUTT_GRID_5")
    s = t.st()
    check("al soltar: ksr", s["ksr"], 0)
    check("al soltar: step deseleccionado", bool(s["steps"] & (1 << 4)), False)
    check("al soltar: el track 5 no se mutea", t.muted(4), False)
    before = s["track"]
    t.tap("BUTT_NEXT")
    check("NEXT cambia de track (no micro-timing)", t.st()["track"], (before + 1) % 16)
    t.tap("BUTT_PREV")


def case1(t):
    print("Caso 1: mantener un step y SHIFT, soltar el step y luego SHIFT", flush=True)
    t.clear()
    t.press("BUTT_GRID_3")
    t.press("BUTT_SHIFT")
    t.release("BUTT_GRID_3")
    t.release("BUTT_SHIFT")
    s = t.st()
    check("ksr", s["ksr"], 0)
    check("step deseleccionado", bool(s["steps"] & (1 << 2)), False)


def case2(t):
    print("Caso 2: mantener TRACK y una tecla, soltar TRACK primero", flush=True)
    t.clear()
    t.press("BUTT_TRACK_SELECT")
    t.press("BUTT_GRID_2")
    check("apply2All con la tecla pulsada", t.st()["a2a"], 1)
    time.sleep(HOLD)
    t.release("BUTT_TRACK_SELECT")
    check("vuelve a STEP al soltar TRACK", t.st()["ctl"], M["STEP_ON"])
    t.release("BUTT_GRID_2")
    check("apply2All vuelve a 0", t.st()["a2a"], 0)
    t.press("BUTT_TRACK_SELECT")      # volver al track 1
    t.tap("BUTT_GRID_1")
    time.sleep(HOLD)
    t.release("BUTT_TRACK_SELECT")


def case3(t):
    print("Caso 3: mute temporal, soltar MUTE primero", flush=True)
    t.clear()
    t.unmute(6)
    t.press("BUTT_MUTE")
    t.press("BUTT_GRID_7")
    check("mute puesto al pulsar", t.muted(6), True)
    time.sleep(HOLD)
    t.release("BUTT_MUTE")
    t.release("BUTT_GRID_7")
    check("mute quitado al soltar la tecla", t.muted(6), False)
    t.unmute(6)


def fill(t):
    print("FILL: mantener un fill, pasar a MUTE y soltar", flush=True)
    t.clear()
    t.unmute(8)
    t.press("BUTT_FILL")
    t.press("BUTT_GRID_9")
    check("fill puesto", t.fill(8), 1)
    time.sleep(HOLD)
    t.release("BUTT_FILL")
    t.tap("BUTT_MUTE")
    check("en MUTE", t.st()["ctl"], M["MUTE_MENU"])
    t.release("BUTT_GRID_9")
    check("fill quitado al soltar", t.fill(8), 0)
    check("el track 9 no se mutea", t.muted(8), False)
    t.unmute(8)


def short_step(t):
    print("STEP normal: un toque enciende el step y lo deja deseleccionado", flush=True)
    t.clear()
    t.tap("BUTT_GRID_12")
    s = t.st()
    check("ksr", s["ksr"], 0)
    check("step deseleccionado", bool(s["steps"] & (1 << 11)), False)
    t.tap("BUTT_GRID_12")   # lo apaga otra vez


def main():
    with a.Ark() as ark:
        t = T(ark)
        if t.st()["play"]:
            print("Para el secuenciador antes de lanzar el test")
            return 1
        for test in (issue, case1, case2, case3, fill, short_step):
            try:
                test(t)
            except a.ArkError as e:
                results.append(False)
                print(f"  FALLO {test.__name__}: {e}", flush=True)
        t.clear()
    print(f"\n{sum(results)} de {len(results)} comprobaciones OK")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
