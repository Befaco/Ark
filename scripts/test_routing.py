"""Matriz de ruteo (PROJECT CONFIG > Routing): valores por defecto, gates, CLK y RST, buses y diálogos.

    python3 -u scripts/test_routing.py              # escenarios sobre un proyecto nuevo en RAM
    python3 -u scripts/test_routing.py --legacy 1-20  # además: carga esos proyectos y comprueba la
                                                      # conversión del Mixer Mode antiguo

Necesita el firmware con TEST_SYSEX. Crea un proyecto nuevo en RAM (sustituye al cargado, sin guardar nada).
Todo se hace por la UI simulada; por SysEx solo se lee (comando ROUTING).
No comprueba: cómo se ve la matriz, el sonido, ni el guardado/carga de rutas nuevas (habría que guardar).
"""

import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
import ark_ui as u  # noqa: E402

# constantes del firmware (tukraEnums.h, hardware.h, routingMatrix.h)
AN = 20  # filas de CV/AUDIO: CH01-16, AUX1, AUX2, SUB, MIX
ROW_AUX1, ROW_AUX2, ROW_SUB, ROW_MIX = 16, 17, 18, 19
ROW_CLK, ROW_RST = 16, 17  # en GATE
COL_S, COL_M, COL_R, COL_C = 8, 9, 8, 9
NONE, SRC_CLK, SRC_RST = 16, 17, 18
DEST_NONE = 15
JACK_R, JACK_C = 16, 17  # salidas de triggMap de los jacks R y C (trigOut 17 y 18)
ROUTE_NEW, SUB_TO_MIX, AUX1_TO_MIX, AUX1_TO_SUB, AUX2_TO_MIX, AUX2_TO_SUB = 0x40, 1, 2, 4, 8, 0x10
MIX_L, MIX_R, SUB_L, SUB_R, AUX1_L, AUX1_R, AUX2_L, AUX2_R = range(33, 41)
ON_MIX, ON_SUB, ON_AUX1, ON_AUX2 = 1, 2, 4, 8
ASK_NONE, ASK_STEREO, ASK_PAIR78, ASK_OVERWRITE, ASK_GATE, ASK_SUB, ASK_MIX, ASK_NODEV = range(8)
BUS_CODES = set(range(33, 41))

results = []


def check(name, got, want):
    ok = got == want
    results.append(ok)
    print(f"  {'OK  ' if ok else 'FALLO'} {name}: obtenido {got}, esperado {want}", flush=True)
    return ok


class T:
    def __init__(self, ark):
        self.ark = ark
        self.ui = u.UI(ark, verbose=False)

    def r(self, clear=False):
        return self.ark.routing(clear)

    def tap(self, name, ms=80):
        self.ark.tap(name, ms)
        self.ark.wait_idle()

    # --- matriz ---
    def open_matrix(self):
        """Mantener PROJECT y pulsar GLOBAL: PROJECT CONFIG; Routing es la primera línea."""
        self.ark.press("BUTT_PROJECT")
        time.sleep(0.08)
        self.ark.tap("BUTT_GLOBAL", 80)
        self.ark.wait_idle()
        self.ark.release("BUTT_PROJECT")
        self.ark.wait_idle()
        self.ui.expect_menu("ROUTING_MATRIX", "PROJECT CONFIG: la primera línea debería ser Routing")
        self.tap("ENC_SELECT")
        st = self.ark.state()
        if not st["special"] or a.MENUS.get(st["menu"]) != "ROUTING_MATRIX":
            raise a.ArkError(f"Routing no ha abierto la matriz: {st}")

    @staticmethod
    def lin(gates, row):
        return AN + row if gates else row

    def goto(self, gates, row, col):
        """Mueve el cursor con los encoders (SELECT filas, VALUE columnas) y comprueba que llega."""
        want = self.lin(gates, row)
        for _ in range(4):
            g, r, c = self.r()["cur"]
            d = want - self.lin(g, r)
            if d:
                self.ui.turn("ENC_SELECT", d, interval=100)
            g, r, c = self.r()["cur"]
            if col != c:
                self.ui.turn("ENC_VALUE", col - c, interval=100)
            if self.r()["cur"] == [int(gates), row, col]:
                return
        raise a.ArkError(f"el cursor no llega a {[int(gates), row, col]}: está en {self.r()['cur']}")

    def click(self, gates, row, col):
        self.goto(gates, row, col)
        self.tap("ENC_SELECT")

    def in_matrix(self):
        st = self.ark.state()
        return st["special"] and a.MENUS.get(st["menu"]) == "ROUTING_MATRIX"

    def ensure_matrix(self):
        if not self.in_matrix():
            self.open_matrix()

    def select(self, t):
        """Track t (0-15) seleccionado: su fila T en la matriz (el track sigue a la fila)."""
        self.ensure_matrix()
        self.goto(False, t, self.r()["cur"][2])
        r = self.r()
        if r["mst"] or r["trk"] != t:
            raise a.ArkError(f"no se ha seleccionado T{t + 1}: {r['mst']=} {r['trk']=}")

    def leave(self):
        self.tap("BUTT_STEP")

    def set_device(self, t, name):
        """Device en el track t por la UI (DEVICE > lista). Si es de CV/RAW la matriz se abre sola: se sale."""
        self.select(t)
        self.leave()
        if self.ark.devices()[t]["device"] == 0:
            self.tap("BUTT_DEVICE")  # pista sin device: un clic abre la lista
            self.tap("ENC_SELECT")
        else:
            # con device: DEVICE CONFIG (mantener DEVICE y pulsar GLOBAL) > Select Device
            self.ark.press("BUTT_DEVICE")
            time.sleep(0.08)
            self.ark.tap("BUTT_GLOBAL", 80)
            self.ark.wait_idle()
            self.ark.release("BUTT_DEVICE")
            self.ark.wait_idle()
            self.ui.expect_menu("DEVICE_ADD", "DEVICE CONFIG: la primera línea debería ser Select Device")
            self.tap("ENC_SELECT")
        st = self.ark.state()
        if a.MENUS.get(st["menu"]) != "DEVICE_ADD" or not st["special"]:
            raise a.ArkError(f"no se ha abierto la lista de devices: {st}")
        index = u.device_list().index(name)
        delta = index - self.ark.state()["sel"]
        if delta:
            self.ui.turn("ENC_SELECT", delta, interval=100)
        if self.ark.state()["sel"] != index:
            raise a.ArkError(f"lista de devices: no llego a {name}")
        self.tap("ENC_SELECT")
        time.sleep(0.4)
        self.ark.wait_idle()
        menu = a.MENUS.get(self.ark.state()["menu"])
        got = self.ark.devices()[t]["device"]
        if got != a.DEVICES[name]:
            raise a.ArkError(f"T{t + 1}: esperaba {name}, hay device {got}")
        print(f"    T{t + 1:02d} <- {name} (menú {menu})", flush=True)
        return menu

    def answer(self, yes):
        """YES con el encoder de la derecha (VALUE), NO con el de la izquierda (SELECT)."""
        self.tap("ENC_VALUE" if yes else "ENC_SELECT")

    def asking(self):
        return self.r()["ask"], self.ark.state()["msg"] != 0

    # --- clock ---
    def run_clock(self, n=8):
        """n pulsos de clock con el secuenciador en marcha; devuelve las salidas de gate activadas."""
        self.r(clear=True)
        self.ark.pulses(n)
        return self.r(clear=True)["seen"]


def bits(mask):
    return [i for i in range(10) if mask >> i & 1]


def scenarios(t):
    ark = t.ark
    print("\n0. Proyecto nuevo: ruteo por defecto (el de Mixer Mode ON)", flush=True)
    t.r(clear=True)
    t.ui.new_project()
    time.sleep(0.5)
    r = t.r()
    check("Mixer Mode antiguo convertido", r["legacy"], 1)
    check("salidas 1-8", r["outs"], [0, 0, 0, 0, 0, 0, MIX_L, MIX_R])
    check("rutas internas", r["route"], ROUTE_NEW | AUX1_TO_MIX | AUX2_TO_MIX)
    check("buses encendidos", r["on"], ON_MIX | ON_AUX1 | ON_AUX2)
    check("tracks al mixer", r["dev"], [0] * 16)
    check("G01-G08 en las gates 1-8 (como antes)", r["trig"], list(range(1, 9)) + [0] * 8)
    check("CLK y RST en sus jacks", (r["clk"], r["rst"], r["map"][JACK_R], r["map"][JACK_C]), (0, 0, SRC_RST, SRC_CLK))
    check("gates 1-8 -> tracks 1-8", r["map"][:8], list(range(8)))

    print("\n1. Abrir la matriz desde PROJECT CONFIG", flush=True)
    t.open_matrix()
    check("cursor en CH01, columna M", t.r()["cur"], [0, 0, COL_M])

    print("\n2. G01 a la gate 3 (la usa G03): NO y luego YES", flush=True)
    t.click(True, 0, 2)
    check("pregunta OVERWRITE GATE OUT", t.asking(), (ASK_GATE, True))
    t.answer(False)
    r = t.r()
    check("con NO no cambia", (r["trig"][0], r["trig"][2], r["map"][2]), (1, 3, 2))
    check("diálogo cerrado", ark.state()["msg"], 0)
    t.click(True, 0, 2)
    t.answer(True)
    r = t.r()
    check("con YES: G01 en la 3, G03 sin gate, gate 1 libre", (r["trig"][0], r["trig"][2], r["map"][2], r["map"][0]),
          (3, 0, 0, NONE))

    print("\n3. Clic en la celda encendida: G01 sin salida", flush=True)
    t.click(True, 0, 2)
    r = t.r()
    check("G01 sin gate, gate 3 libre", (r["trig"][0], r["map"][2]), (0, NONE))

    print("\n4. G02 a la gate 3 (libre): sin pregunta", flush=True)
    t.click(True, 1, 2)
    r = t.r()
    check("sin diálogo", ark.state()["msg"], 0)
    check("G02 en la 3, gate 2 libre", (r["trig"][1], r["map"][2], r["map"][1]), (3, 1, NONE))

    print("\n5. CLK a la gate 8 (la usa G08): YES", flush=True)
    t.click(True, ROW_CLK, 7)
    check("pregunta OVERWRITE GATE OUT", t.asking(), (ASK_GATE, True))
    t.answer(True)
    r = t.r()
    check("destino del clock", r["clk"], 8)
    check("G08 sin gate", r["trig"][7], 0)
    check("gate 8 -> CLK, jack C libre", (r["map"][7], r["map"][JACK_C]), (SRC_CLK, NONE))
    print("\n6. Con clock: sale por la gate 8 y no por el jack C", flush=True)
    ark.pulses(1)  # el primer pulso arranca el secuenciador con clock externo
    seen = t.run_clock(8)
    check("gate 8 activada", 7 in bits(seen), True)
    check("jack C sin actividad", JACK_C in bits(seen), False)

    print("\n7. G03 al jack C", flush=True)
    t.click(True, 2, COL_C)
    r = t.r()
    check("trigOut G03 = 18 (jack C)", (r["trig"][2], r["map"][JACK_C]), (18, 2))

    print("\n8. CLK al jack C (lo usa G03): YES", flush=True)
    t.click(True, ROW_CLK, COL_C)
    check("pregunta OVERWRITE CLOCK OUT", t.asking(), (ASK_GATE, True))
    t.answer(True)
    r = t.r()
    check("CLK en su jack, G03 sin gate, gate 8 libre", (r["clk"], r["trig"][2], r["map"][JACK_C], r["map"][7]),
          (0, 0, SRC_CLK, NONE))
    seen = t.run_clock(8)
    check("con clock: jack C activado", JACK_C in bits(seen), True)
    check("gate 8 sin actividad", 7 in bits(seen), False)

    print("\n9. CLK sin salida", flush=True)
    t.click(True, ROW_CLK, COL_C)
    r = t.r()
    check("destino ninguno, jack C libre", (r["clk"], r["map"][JACK_C]), (DEST_NONE, NONE))
    seen = t.run_clock(8)
    check("con clock: ni jack C ni gates", [b for b in bits(seen) if b != JACK_R], [])
    t.click(True, ROW_CLK, COL_C)
    check("CLK vuelve a su jack", t.r()["clk"], 0)

    print("\n10. RST a la gate 1 y de vuelta al jack R", flush=True)
    t.click(True, ROW_RST, 0)
    r = t.r()
    check("RST en gate 1, jack R libre", (r["rst"], r["map"][0], r["map"][JACK_R]), (1, SRC_RST, NONE))
    t.click(True, ROW_RST, COL_R)
    r = t.r()
    check("RST en su jack", (r["rst"], r["map"][0], r["map"][JACK_R]), (0, NONE, SRC_RST))

    print("\n10b. Devices en T1-T3 (un track sin device pregunta SELECT DEVICE?; con NO no cambia nada)", flush=True)
    before = t.r()
    t.click(False, 0, 0)
    check("T01 sin device: pregunta NO DEVICE", t.asking(), (ASK_NODEV, True))
    t.answer(False)
    check("con NO no cambia nada", (t.r()["ask"], t.r()["outs"], t.r()["dev"]), (0, before["outs"], before["dev"]))
    for trk in range(3):
        t.set_device(trk, "KICK_DRUM")
    t.ensure_matrix()

    print("\n11. CH01 a S con el SUB apagado: SUBMIX IS NOT ROUTED -> YES", flush=True)
    t.click(False, 0, COL_S)
    check("pregunta ASK_SUB", t.asking(), (ASK_SUB, True))
    t.answer(True)
    r = t.r()
    check("SUB al MIX y encendido", (bool(r["route"] & SUB_TO_MIX), bool(r["on"] & ON_SUB)), (True, True))
    check("CH01 al SUB", r["dev"][0], 9)
    t.click(False, 0, COL_M)
    check("CH01 vuelve al MIX", t.r()["dev"][0], 0)

    print("\n12. CH01 a la salida 1 (mono) y CH02 encima: YES", flush=True)
    t.click(False, 0, 0)
    if t.r()["ask"] == ASK_STEREO:  # sin device puede contar como estéreo: mono con NO
        t.answer(False)
    r = t.r()
    check("CH01 en la salida 1", (r["dev"][0], r["outs"][0]), (1, 1))
    t.click(False, 1, 0)
    if t.r()["ask"] == ASK_STEREO:
        t.answer(False)
    check("pregunta OVERWRITE OUTPUT", t.asking(), (ASK_OVERWRITE, True))
    t.answer(True)
    r = t.r()
    check("CH02 en la salida 1, CH01 al mixer", (r["outs"][0], r["dev"][1], r["dev"][0]), (2, 1, 0))
    t.click(False, 1, 0)  # mono encendido: se quita y vuelve al mixer
    r = t.r()
    check("salida 1 libre, CH02 al mixer", (r["outs"][0], r["dev"][1]), (0, 0))

    print("\n13. Apagar el MIX y volver a encenderlo desde un canal", flush=True)
    t.click(False, ROW_MIX, 6)  # pareja 7-8: quitar la 7 la deja en mono en la 8
    r = t.r()
    check("MIX en mono por la 8", r["outs"][6:], [0, MIX_L])
    t.click(False, ROW_MIX, 7)  # mono: se queda sin salida
    r = t.r()
    check("sin MIX en las salidas", [o for o in r["outs"] if o in BUS_CODES], [])
    check("todo apagado en cascada (SUB y AUX van al MIX)", r["on"], 0)
    t.click(False, 2, COL_M)
    check("pregunta MIXER IS OFF", t.asking(), (ASK_MIX, True))
    t.answer(True)
    r = t.r()
    check("MIX en 7-8 y encendido", (r["outs"][6:], bool(r["on"] & ON_MIX)), ([MIX_L, MIX_R], True))
    check("CH03 al MIX", r["dev"][2], 0)

    print("\n14. PREV/NEXT y el encoder recorren la matriz entera; el track sigue a la fila", flush=True)
    where = lambda: (lambda r: (r["cur"][0], r["cur"][1], r["mst"], r["trk"] if not r["mst"] else -1))(t.r())
    t.goto(False, 15, 3)
    check("T16: track 16", where(), (0, 15, 0, 15))
    t.tap("BUTT_NEXT")
    check("NEXT: AUX1, master", where(), (0, ROW_AUX1, 1, -1))
    for _ in range(3):
        t.tap("BUTT_NEXT")
    check("NEXT x3: MIX, master", where(), (0, ROW_MIX, 1, -1))
    t.tap("BUTT_NEXT")
    check("NEXT: G01, track 1", where(), (1, 0, 0, 0))
    check("la columna se mantiene", t.r()["cur"][2], 3)
    t.tap("BUTT_PREV")
    check("PREV: MIX, master", where(), (0, ROW_MIX, 1, -1))
    t.goto(True, ROW_RST, 3)
    check("RST con el encoder: master", where(), (1, ROW_RST, 1, -1))
    t.ui.turn("ENC_SELECT", 1, interval=100)
    check("el encoder se para en RST", where(), (1, ROW_RST, 1, -1))
    t.tap("BUTT_NEXT")
    check("NEXT da la vuelta: T01, track 1", where(), (0, 0, 0, 0))
    t.ui.turn("ENC_SELECT", -1, interval=100)
    check("el encoder se para en T01", where(), (0, 0, 0, 0))
    t.tap("BUTT_PREV")
    check("PREV da la vuelta: RST, master", where(), (1, ROW_RST, 1, -1))

    print("\n15. Entrar desde fuera: en la T del track o, desde el master, en MIX", flush=True)
    t.goto(True, 4, 3)  # G05: track 5
    t.tap("BUTT_STEP")
    t.open_matrix()
    check("desde el track 5: T05", where(), (0, 4, 0, 4))
    t.goto(False, ROW_MIX, 0)  # MIX: master
    t.tap("BUTT_STEP")
    t.open_matrix()
    r = t.r()
    check("desde el master: MIX, en su primera salida", (r["cur"], r["mst"]), ([0, ROW_MIX, 6], 1))


LEGACY = {
    0: ("OFF", {}, 0),
    1: ("ON", {6: MIX_L, 7: MIX_R}, AUX1_TO_MIX | AUX2_TO_MIX),
    2: ("GROUP", {4: SUB_L, 5: SUB_R, 6: MIX_L, 7: MIX_R}, AUX1_TO_MIX | AUX2_TO_MIX),
    3: ("SEND1", {4: AUX1_L, 5: AUX1_R, 6: MIX_L, 7: MIX_R}, AUX2_TO_MIX),
    4: ("SEND2", {4: AUX2_L, 5: AUX2_R, 6: MIX_L, 7: MIX_R}, AUX1_TO_MIX),
}


def load_project(ark, p):
    """PROJECT > LOAD, fila p (desde 1), clic y YES. Devuelve 'ok', 'missing' o 'error'."""
    ui = u.UI(ark, verbose=False)
    for _ in range(4):
        st = ark.state()
        if a.MENUS.get(st["menu"]) == "LOAD_PROJECT" and st["special"]:
            break  # lista de proyectos abierta
        ui.tap("BUTT_PROJECT")
    else:
        raise a.ArkError("no consigo abrir la lista de LOAD")
    time.sleep(0.2)
    sel = ark.state()["sel"]
    if sel != p - 1:
        ui.turn("ENC_SELECT", (p - 1) - sel, interval=100)
    if ark.state()["sel"] != p - 1:
        return "missing"
    ui.tap("ENC_SELECT")
    if ark.state()["msg"] == 0:
        return "missing"  # sin carpeta no pregunta
    ark.tap("ENC_VALUE")  # YES
    time.sleep(1.0)
    end = time.time() + 30
    while time.time() < end:
        try:
            ark.ping()
            break
        except a.ArkError:
            time.sleep(0.3)
    ark.wait_idle()
    return "ok" if ark.sys()["proj"] == p else "error"


def legacy(ark, projects):
    """Carga proyectos guardados con Mixer Mode y comprueba la conversión. No guarda nada."""
    covered = set()
    for p in projects:
        ark.routing(clear=True)
        res = load_project(ark, p)
        if res != "ok":
            print(f"\n  P{p}: {res}", flush=True)
            continue
        time.sleep(0.5)
        r = ark.routing()
        mode = r["legacy"]
        if mode not in LEGACY:
            print(f"\n  P{p}: sin Mixer Mode antiguo (legacy={mode})", flush=True)
            continue
        name, outs, route = LEGACY[mode]
        covered.add(name)
        print(f"\n  P{p}: Mixer Mode {name}", flush=True)
        check(f"P{p} buses en las salidas", {o: c for o, c in enumerate(r["outs"]) if c in BUS_CODES}, outs)
        check(f"P{p} rutas internas", r["route"], ROUTE_NEW | route)
        busy = {o + 1 for o in outs}
        check(f"P{p} ningún track en las salidas de los buses", [t + 1 for t, d in enumerate(r["dev"]) if d in busy], [])
    print(f"\n  Modos cubiertos: {sorted(covered) or 'ninguno'}", flush=True)


def parse_range(text):
    out = []
    for part in text.split(","):
        lo, _, hi = part.partition("-")
        out += list(range(int(lo), int(hi or lo) + 1))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--legacy", help="proyectos a cargar, p. ej. 1-20 o 3,7,12")
    args = ap.parse_args()
    with a.Ark() as ark:
        ark.reset()
        print("ping:", ark.ping(), flush=True)
        t = T(ark)
        try:
            scenarios(t)
            if args.legacy:
                print("\nConversión de Mixer Mode al cargar", flush=True)
                legacy(ark, parse_range(args.legacy))
        except a.ArkError as e:
            results.append(False)
            print(f"\n  PARADO: {e}", flush=True)
        finally:
            ark.reset()
    print(f"\n{sum(results)} de {len(results)} comprobaciones correctas", flush=True)
    return 0 if results and all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
