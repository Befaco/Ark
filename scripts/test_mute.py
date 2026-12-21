"""Escenarios de mute y p-locks (docs/desarrollo/testing-sysex.md). Solo botones, encoders y clock simulados.

    python -u scripts/test_mute.py --setup    # crea el proyecto de prueba en RAM (sustituye al actual)
    python -u scripts/test_mute.py            # con el proyecto ya montado y en marcha o parado

`pos` empieza en 0: el step 5 del panel es pos 4.
"""

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
import ark_ui as u  # noqa: E402

A, B = 0, 1  # lanes: A THIS_PATTERN, B THIS_STEPS
TRACK = 0
results = []


def check(name, got, want):
    ok = got == want
    results.append(ok)
    print(f"  {'OK  ' if ok else 'FALLO'} {name}: obtenido {got}, esperado {want}", flush=True)


class Run:
    def __init__(self, ark):
        self.ark = ark
        self.ui = u.UI(ark, verbose=False)

    def pos(self):
        return self.ark.track(TRACK)["pos"]

    def vals(self):
        lanes = self.ark.lanes(TRACK)
        return lanes[A]["val"], lanes[B]["val"]

    def a(self):
        return self.vals()[0]

    def b(self):
        return self.vals()[1]

    def muted(self):
        return bool(self.ark.track(TRACK)["mute"] & (1 << TRACK))

    def pulse(self, n=1):
        for _ in range(n):
            self.ark.pulses(1)

    def goto(self, pos):
        """Avanza hasta pos (da la vuelta si hace falta), con el secuenciador en marcha."""
        for _ in range(40):
            if self.ark.state()["play"] and self.pos() == pos:
                return
            self.pulse()
        raise a.ArkError(f"no llego a pos {pos}")

    def set_mute(self, on):
        if self.muted() != on:
            self.ui.mute_now(TRACK + 1)
        check(f"mute {'puesto' if on else 'quitado'} al instante", self.muted(), on)


def setup(ark):
    ui = u.UI(ark)
    ark.reset()
    ui.new_project()
    ui.add_device("KICK_DRUM")
    ui.toggle_steps(range(1, 17))
    ui.plock(5, "ENC_SELECT", 10)
    ui.plock(5, "ENC_VALUE", 12)
    ui.plock(9, "ENC_SELECT", 20)
    ui.plock(13, "ENC_SELECT", 30)
    ui.deselect_steps()
    ui.set_lane_this_pattern(A)
    ui.tap("BUTT_DEVICE")


def scenarios(ark):
    r = Run(ark)

    print("0. Sin mute, valores de referencia", flush=True)
    r.set_mute(False)
    r.goto(4)
    v5, b5 = r.vals()
    r.goto(5)
    b_rest = r.b()
    r.goto(8)
    v9 = r.a()
    r.goto(12)
    v13 = r.a()
    print(f"  A: step5={v5} step9={v9} step13={v13}; B: step5={b5} resto={b_rest}", flush=True)
    check("los tres valores de A son distintos", len({v5, v9, v13}), 3)
    check("B vuelve tras su step", b_rest != b5, True)

    print("1. Mute antes del step 5, llegar al 7", flush=True)
    r.goto(2)
    check("A parte del step 13", r.a(), v13)
    r.set_mute(True)
    r.goto(4)
    check("en el step 5 A no cambia", r.a(), v13)
    check("en el step 5 B no cambia", r.b(), b_rest)
    r.goto(6)
    check("en el step 7 A sigue igual", r.a(), v13)

    print("2. Quitar el mute en el 7 (MUTE + pista), un pulso más", flush=True)
    r.set_mute(False)
    check("al desmutear A todavía no cambia", r.a(), v13)
    r.pulse()
    check("está en el step 8", r.pos(), 7)
    check("A toma el valor guardado del step 5", r.a(), v5)

    print("5. Lane THIS_STEPS", flush=True)
    check("B no se recupera al desmutear", r.b(), b_rest)

    print("4. Desmutear justo antes del 13: gana su p-lock propio", flush=True)
    r.set_mute(True)      # step 8, con A = step 5
    r.goto(11)            # pasa por el step 9, que queda guardado
    check("en mute A sigue igual", r.a(), v5)
    r.set_mute(False)
    r.pulse()
    check("está en el step 13", r.pos(), 12)
    check("A toma el del 13, no el guardado del 9", r.a(), v13)

    print("3. En mute pasando por 5 y 9, desmutear en el 11", flush=True)
    r.goto(2)
    r.set_mute(True)
    r.goto(10)
    check("en mute A sigue igual", r.a(), v13)
    r.set_mute(False)
    r.pulse()
    check("está en el step 12", r.pos(), 11)
    check("gana el del 9, el último guardado", r.a(), v9)

    print("8. Fill con el track en mute", flush=True)
    r.goto(2)
    r.set_mute(True)
    r.goto(3)
    ark.press("BUTT_FILL")
    ark.wait_idle()
    ark.press("BUTT_GRID_1")
    ark.wait_idle()
    check("fill activo", ark.track(TRACK)["fill"], 1)
    r.pulse()
    check("está en el step 5", r.pos(), 4)
    check("con fill A aplica el p-lock", r.a(), v5)
    check("con fill B aplica el p-lock", r.b(), b5)
    ark.release("BUTT_GRID_1")
    ark.wait_idle()
    ark.release("BUTT_FILL")
    ark.wait_idle()
    check("fill suelto", ark.track(TRACK)["fill"], 0)
    check("sigue en mute", r.muted(), True)

    print("9. Quitar el mute sin mantener MUTE (sync)", flush=True)
    sync = ark.track(TRACK)["sync"]
    print(f"  synchMutes = {sync}", flush=True)
    if not sync:
        print("  se omite: requiere synchMutes activo", flush=True)
    else:
        ark.tap("BUTT_MUTE", 80)      # tap corto: el grid se queda en MUTE
        ark.wait_idle()
        ark.tap("BUTT_GRID_1", 60)
        ark.wait_idle()
        t = ark.track(TRACK)
        check("queda pendiente", bool(t["upd"] & 1), True)
        check("todavía en mute", r.muted(), True)
        r.goto(15)            # pasa por 9 y 13 en mute
        check("hasta el final, en mute", r.muted(), True)
        check("A sin cambiar", r.a(), v5)
        r.pulse()
        print(f"  tras el fin de patrón: pos {r.pos()}, mute {r.muted()}, A {r.a()}", flush=True)
        check("mute quitado al acabar el patrón", r.muted(), False)
        r.pulse()
        print(f"  un step más: pos {r.pos()}, A {r.a()}", flush=True)
        check("A aplica el último guardado (13)", r.a(), v13)
        ark.tap("BUTT_STEP", 80)
        ark.wait_idle()

    print("6. Cambiar de patrón en mute: los guardados se descartan", flush=True)
    r.goto(2)
    r.set_mute(True)
    r.goto(4)             # step 5: queda guardado
    change_pattern(ark, 2)
    r.goto(15)
    r.pulse()
    check("ha cambiado al patrón 2", ark.track(TRACK)["patt"], 1)
    check("sigue en mute", r.muted(), True)
    change_pattern(ark, 1)
    r.goto(15)
    r.pulse()
    check("ha vuelto al patrón 1", ark.track(TRACK)["patt"], 0)
    check("está en el step 1", r.pos(), 0)
    a0 = r.a()
    print(f"  A al volver: {a0}", flush=True)
    check("A no es el valor guardado", a0 != v5, True)
    r.set_mute(False)
    r.pulse()
    check("está en el step 2", r.pos(), 1)
    check("al desmutear no aplica lo guardado", r.a(), a0)


def change_pattern(ark, number):
    """Tap en PATTERN y en el grid: se cambia al acabar el patrón."""
    ark.tap("BUTT_PATTERN", 80)
    ark.wait_idle()
    ark.tap(f"BUTT_GRID_{number}", 60)
    ark.wait_idle()
    ark.tap("BUTT_STEP", 80)
    ark.wait_idle()


def scenario_stop(ark):
    """Necesita clock sin definir (recién arrancado): con clock externo PLAY solo pausa."""
    r = Run(ark)
    print("7. Stop y play desde el inicio en mute", flush=True)
    st = ark.state()
    check("clock sin definir", a.CLOCK_SOURCES[st["src"]], "CLOCK_UNDEF")
    a0 = r.a()
    r.set_mute(True)
    ark.tap("BUTT_PLAY")
    ark.wait_idle()
    check("en marcha con reloj interno", a.CLOCK_SOURCES[ark.state()["src"]], "CLOCK_INTERNAL")
    time.sleep(1.0)       # a 125 BPM pasa de sobra por el step 5
    p = r.pos()
    print(f"  antes de parar: pos {p}", flush=True)
    check("ha pasado por el step 5", p >= 4, True)
    ark.tap("BUTT_PLAY")
    ark.wait_idle()
    check("parado", ark.state()["play"], 0)
    check("en mute A no ha cambiado", r.a(), a0)
    r.pulse()             # el primer pulso arranca desde el inicio: play()
    check("arranca", ark.state()["play"], 1)
    check("desde el step 1", r.pos(), 0)
    r.set_mute(False)
    r.pulse()
    check("está en el step 2", r.pos(), 1)
    check("al desmutear no aplica lo guardado", r.a(), a0)


def main():
    a.MIN_GAP_S = 0.03
    with a.Ark() as ark:
        try:
            if "--setup" in sys.argv:
                setup(ark)
                scenario_stop(ark)
            scenarios(ark)
        except a.ArkError as e:
            results.append(False)
            print("ERROR:", str(e).encode("ascii", "replace").decode(), flush=True)
    print(f"\n{sum(results)} de {len(results)} comprobaciones correctas", flush=True)
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
