"""Matriz de ruteo a prueba: casos raros (mono, estéreo, CV, buses encadenados, salidas pisadas, cambios de
device) y una tanda de clics al azar, comprobando tras cada paso que los datos son coherentes y que las
conexiones de audio reales (comando WIRING) siguen a los datos.

    python3 -u scripts/test_routing_stress.py            # escenarios dirigidos + 150 clics al azar
    python3 -u scripts/test_routing_stress.py --fuzz 400 --seed 7

Necesita el firmware con TEST_SYSEX. Crea un proyecto nuevo en RAM (sustituye al cargado, sin guardar nada).
Todo se hace por la UI simulada; por SysEx solo se lee.
No comprueba: el sonido real (solo qué está conectado y con qué ganancia), ni guardar/cargar.
"""

import argparse
import random
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
import ark_ui as u  # noqa: E402
from test_routing import (T, AN, ROW_AUX1, ROW_AUX2, ROW_SUB, ROW_MIX, COL_S, COL_M,  # noqa: E402
                          ROUTE_NEW, SUB_TO_MIX, AUX1_TO_MIX, AUX1_TO_SUB, AUX2_TO_MIX, AUX2_TO_SUB,
                          MIX_L, MIX_R, SUB_L, SUB_R, AUX1_L, AUX1_R, AUX2_L, AUX2_R, NONE, SRC_CLK, SRC_RST)

BUS_MIX, BUS_SUB, BUS_AUX1, BUS_AUX2 = range(4)
BUS_NAME = ["MIX", "SUB", "AUX1", "AUX2"]
BUS_MIXER_OUT = [0, 6, 2, 4]           # salidas del masterMixer de cada bus (connectMasterMixer)
FLAG_MIX = [0, SUB_TO_MIX, AUX1_TO_MIX, AUX2_TO_MIX]
FLAG_SUB = [0, 0, AUX1_TO_SUB, AUX2_TO_SUB]
ROW_BUS = {ROW_AUX1: BUS_AUX1, ROW_AUX2: BUS_AUX2, ROW_SUB: BUS_SUB, ROW_MIX: BUS_MIX}

results = []
problems = []  # (etiqueta, texto) de cada incoherencia, para el resumen


def check(name, got, want):
    ok = got == want
    results.append(ok)
    print(f"  {'OK  ' if ok else 'FALLO'} {name}: obtenido {got}, esperado {want}", flush=True)
    if not ok:
        problems.append((name, f"obtenido {got}, esperado {want}"))
    return ok


def note(text):
    print(f"  NOTA {text}", flush=True)


# ---------- modelo: qué debería haber según los datos ----------
def bus_code(bus, right):
    return 33 + bus * 2 + right


def bus_out(r, bus, right=False):
    code = bus_code(bus, right)
    return next((o for o, c in enumerate(r["outs"]) if c == code), -1)


def bus_on(r, bus):
    if bus_out(r, bus) >= 0:
        return True
    if r["route"] & FLAG_MIX[bus]:
        return bus_on(r, BUS_MIX)
    if r["route"] & FLAG_SUB[bus]:
        return bus_on(r, BUS_SUB)
    return False


def bits(m):
    return m & 1, m >> 1 & 1, m >> 2 & 1, m >> 3 & 1


def incoherencias(r, w, played=()):
    """Lista de textos con lo que no cuadra. played: tracks que han tocado nota desde su último cambio."""
    errs = []
    outs, dev = r["outs"], r["dev"]
    st, cv, dv = w["st"], w["cv"], w["dv"]
    stereo = lambda t: st >> t & 1
    iscv = lambda t: cv >> t & 1
    hasdev = lambda t: dv >> t & 1

    # códigos repetidos
    used = [c for c in outs if c]
    if len(used) != len(set(used)):
        errs.append(f"salidas con el mismo código: {outs}")
    for o, c in enumerate(outs):
        if c == 0 or c > 40:
            if c > 40:
                errs.append(f"salida {o + 1}: código {c} imposible")
            continue
        if c >= 33:  # bus
            bus, right = (c - 33) // 2, (c - 33) & 1
            if right and (o == 0 or outs[o - 1] != bus_code(bus, False)):
                errs.append(f"salida {o + 1}: R de {BUS_NAME[bus]} sin su L en la {o}")
            continue
        t, right = (c - 1) % 16, c > 16
        if not right and dev[t] != o + 1:
            errs.append(f"salida {o + 1}: es de T{t + 1:02d} pero su deviceOut es {dev[t]}")
        if right:
            if dev[t] != o:
                errs.append(f"salida {o + 1}: R de T{t + 1:02d} pero su deviceOut es {dev[t]}")
            if not stereo(t):
                errs.append(f"salida {o + 1}: R de T{t + 1:02d}, que ahora es mono")
        if not hasdev(t):
            errs.append(f"salida {o + 1}: ocupada por T{t + 1:02d}, que no tiene device de audio/CV")
    for t, d in enumerate(dev):
        if 1 <= d <= 8 and outs[d - 1] != t + 1:
            errs.append(f"T{t + 1:02d}: deviceOut {d} pero la salida {d} tiene el código {outs[d - 1]}")
        if d > 9:
            errs.append(f"T{t + 1:02d}: deviceOut {d} imposible")
        if iscv(t) and d == 9:
            errs.append(f"T{t + 1:02d}: CV en SUB")

    # rutas internas: un destino por bus, MIX sin flags propios
    route = r["route"]
    if not route & ROUTE_NEW:
        errs.append(f"route sin ROUTE_NEW: {route}")
    for bus in range(4):
        n = (bus_out(r, bus) >= 0) + bool(route & FLAG_MIX[bus]) + bool(route & FLAG_SUB[bus])
        if n > 1:
            errs.append(f"{BUS_NAME[bus]} con {n} destinos a la vez")
    on = sum(bus_on(r, b) << b for b in range(4))
    if r["on"] != on:
        errs.append(f"buses encendidos {r['on']:04b}, según las rutas {on:04b}")

    # conexiones reales de las salidas físicas
    for o, c in enumerate(outs):
        if c == 0:
            want = "-"
        elif c >= 33:
            want = f"B{BUS_MIXER_OUT[(c - 33) // 2] + ((c - 33) & 1)}"
        else:
            t, right = (c - 1) % 16, c > 16
            if not hasdev(t):
                want = "-"
            elif iscv(t):
                want = f"C{t + 1}" if not right else "-"
            else:
                want = f"T{t + 1}{'R' if right else 'L'}" if (not right or stereo(t)) else "-"
        if w["w"][o] != want:
            errs.append(f"salida {o + 1}: conectada a {w['w'][o]}, según los datos {want}")

    # ganancias de los tracks hacia MIX y SUB
    sub_to_mix = bool(route & SUB_TO_MIX)
    for t in range(16):
        if not hasdev(t) or iscv(t):
            continue
        lm, ls, rm, rs = bits(w["g"][t])
        d = dev[t]
        tag = f"T{t + 1:02d} (deviceOut {d})"
        if 1 <= d <= 8 and (lm or ls or rm or rs):
            errs.append(f"{tag}: sale por su salida y también suena en el mixer (g={w['g'][t]:04b})")
        if not stereo(t) and (rm or rs):
            errs.append(f"{tag}: mono con ganancia en el canal R (g={w['g'][t]:04b})")
        if d == 0 and (ls or rs):
            errs.append(f"{tag}: al MIX pero con ganancia al SUB (g={w['g'][t]:04b})")
        # en SUB siempre entra al bus SUB, también si SUB va al MIX: el mixer suma el bus al master
        # después del compresor (s2m)
        if d == 9 and (lm or rm):
            errs.append(f"{tag}: en SUB pero con ganancia al MIX (g={w['g'][t]:04b})")
        if t in played:
            want_mix = d == 0
            want_sub = d == 9
            if (want_mix and not lm) or (want_sub and not ls):
                errs.append(f"{tag}: tras tocar notas no tiene ganancia hacia su destino (g={w['g'][t]:04b})")

    # efectos internos y retornos
    rev_in = bus_out(r, BUS_AUX1) < 0 and bus_on(r, BUS_AUX1)
    del_in = bus_out(r, BUS_AUX2) < 0 and bus_on(r, BUS_AUX2)
    if w["fx"] != [int(rev_in), int(del_in)]:
        errs.append(f"reverb/delay internos conectados {w['fx']}, según las rutas {[int(rev_in), int(del_in)]}")
    ret = bool(route & AUX1_TO_MIX) | bool(route & AUX1_TO_SUB) << 1 | bool(route & AUX2_TO_MIX) << 2 \
        | bool(route & AUX2_TO_SUB) << 3
    if w["ret"] != ret:
        errs.append(f"retornos {w['ret']:04b}, según las rutas {ret:04b}")
    if w.get("s2m") != int(sub_to_mix):
        errs.append(f"suma de SUB al master {w.get('s2m')}, según las rutas {int(sub_to_mix)}")

    # gates
    trig, m = r["trig"], r["map"]
    for t, g in enumerate(trig):
        if g and m[g - 1] != t:
            errs.append(f"G{t + 1:02d}: trigOut {g} pero esa salida es de {m[g - 1]}")
    for o, src in enumerate(m):
        if src < 16 and trig[src] != o + 1:
            errs.append(f"salida de gate {o + 1}: de G{src + 1:02d}, cuyo trigOut es {trig[src]}")
    return errs


class S(T):
    def __init__(self, ark):
        super().__init__(ark)
        self.played = set()

    def w(self):
        return self.ark.wiring()

    def verify(self, tag, played=()):
        r, w = self.r(), self.w()
        errs = incoherencias(r, w, played)
        results.append(not errs)
        if errs:
            print(f"  FALLO {tag}:", flush=True)
            for e in errs:
                print(f"        - {e}", flush=True)
                problems.append((tag, e))
            print(f"        outs={r['outs']} dev={r['dev']} route={r['route']:#x} w={w['w']} g={w['g']}",
                  flush=True)
        else:
            print(f"  OK   {tag}", flush=True)
        return r, w

    def play(self, tracks, steps=(1, 5, 9, 13)):
        """Pone notas en esos tracks y avanza el secuenciador con el clock, para que apliquen su mixer."""
        for t in tracks:
            self.select(t)
            self.leave()
            self.ui.toggle_steps(steps)
        self.ark.pulses(1)
        self.ark.pulses(17)
        self.played = set(tracks)

    def replay(self):
        self.ark.pulses(17)

    def click_answer(self, gates, row, col, answers):
        """Clic en la celda y responde a las preguntas en orden (True YES, False NO). Devuelve las preguntas."""
        self.click(gates, row, col)
        asked = []
        for ans in answers:
            k = self.r()["ask"]
            if k == 0:
                break
            asked.append(k)
            self.answer(ans)
        k = self.r()["ask"]
        if k:
            asked.append(k)
            raise a.ArkError(f"queda una pregunta abierta ({k}) tras {asked}")
        return asked


# ---------- escenarios dirigidos ----------
def setup(s):
    print("\nA. Proyecto nuevo con devices: T1 mono, T2 estéreo, T3 CV, T4 mono, T5 estéreo", flush=True)
    s.ui.new_project()
    time.sleep(0.5)
    s.open_matrix()
    s.set_device(0, "KICK_DRUM")
    s.set_device(1, "STEREO_SUPER_SAW")
    menu = s.set_device(2, "VOCT")
    check("un CV abre la matriz al crearse", menu, "ROUTING_MATRIX")
    r = s.r()
    check("…en su fila, en la primera salida libre (1)", r["cur"], [0, 2, 0])
    s.tap("ENC_SELECT")  # elegir la salida 1
    r = s.r()
    check("CV en la salida 1", (r["outs"][0], r["dev"][2]), (3, 1))
    s.set_device(3, "HIHAT")
    s.set_device(4, "PAD")
    w = s.w()
    print(f"    st={w['st']:016b} cv={w['cv']:016b} dv={w['dv']:016b}", flush=True)
    check("T2 y T5 estéreo, T1 y T4 mono", (w["st"] >> 1 & 1, w["st"] >> 4 & 1, w["st"] & 1, w["st"] >> 3 & 1),
          (1, 1, 0, 0))
    s.play([0, 1, 3, 4])
    s.verify("estado inicial con notas", s.played)


def scenarios(s):
    print("\nB. T2 (estéreo) a 3-4", flush=True)
    s.ensure_matrix()
    asked = s.click_answer(False, 1, 2, [True])
    check("pregunta por R en la 4", asked, [1])
    r, _ = s.verify("T2 en 3-4")
    check("salidas 3-4", r["outs"][2:4], [2, 18])

    print("\nC. T1 (mono) a la 4, la R de T2: T2 se queda mono en la 3", flush=True)
    asked = s.click_answer(False, 0, 3, [True])
    check("pregunta OVERWRITE", asked, [3])
    r, _ = s.verify("T1 en la 4, T2 mono en la 3")
    check("salidas 3-4 y deviceOut", (r["outs"][2:4], r["dev"][0], r["dev"][1]), ([2, 1], 4, 3))

    print("\nD. T2 a la 4 (la L de T1): T1 vuelve al mixer entero", flush=True)
    s.click_answer(False, 1, 3, [False, True])  # ASSIGN R a la 5? NO; OVERWRITE? YES
    r, _ = s.verify("T2 mono en la 4, T1 al MIX")
    check("deviceOut T1, T2", (r["dev"][0], r["dev"][1]), (0, 4))

    print("\nE. Clic en la L de una pareja y en la R", flush=True)
    s.click_answer(False, 4, 4, [True])  # T5 estéreo a 5-6
    r, _ = s.verify("T5 en 5-6")
    check("T5 en 5-6", r["outs"][4:6], [5, 21])
    s.click_answer(False, 4, 4, [])      # clic en la L: queda mono por la 6
    r, _ = s.verify("clic en la L de 5-6")
    check("T5 mono por la 6 (deviceOut 6)", (r["outs"][4:6], r["dev"][4]), ([0, 5], 6))
    s.click_answer(False, 4, 5, [])      # clic en la única: al mixer
    r, _ = s.verify("clic en la mono: T5 al MIX")
    check("T5 al MIX", r["dev"][4], 0)

    print("\nF. Estéreo en la 8: '¿7-8 como pareja?' con el MIX en 7-8", flush=True)
    asked = s.click_answer(False, 4, 7, [False, True])  # NO pareja -> mono en 8 -> OVERWRITE (MIX) YES
    r, w = s.verify("T5 mono en la 8 encima del MIX")
    check("preguntas", asked, [2, 3])
    check("T5 en la 8", (r["outs"][7], r["dev"][4]), (5, 8))
    check("el MIX sigue en mono por la 7, encendido", (r["outs"][6], r["on"] & 1), (MIX_L, 1))
    s.replay()
    s.verify("tras tocar (T5 en la 8: applyMixerParams con deviceOut 8)", s.played)

    print("\nG. Volver a encender el MIX desde un track: MIXER IS OFF -> 7-8 (pisa a T5)", flush=True)
    s.click_answer(False, ROW_MIX, 6, [])  # el MIX, mono por la 7: clic lo deja sin salida
    r = s.r()
    check("MIX sin salida, todo apagado", r["on"], 0)
    if not r["on"] & 1:
        asked = s.click_answer(False, 3, COL_M, [True, True])
        r, _ = s.verify("MIX encendido de nuevo desde T4")
        check("preguntas MIXER IS OFF y OVERWRITE", asked, [6, 3])
        check("MIX en 7-8, T5 al MIX", (r["outs"][6:], r["dev"][4]), ([MIX_L, MIX_R], 0))
    else:
        note("el MIX sigue encendido: no hace falta")

    print("\nH. MIX en mono por la 7 (clic en la R) y otra vez pareja", flush=True)
    s.click_answer(False, ROW_MIX, 7, [])
    r, _ = s.verify("MIX mono por la 7")
    check("MIX mono en la 7", r["outs"][6:], [MIX_L, 0])
    s.click_answer(False, ROW_MIX, 6, [])  # clic en la mono: MIX sin salida
    r, _ = s.verify("MIX sin salida")
    check("todo apagado", r["on"], 0)
    s.click_answer(False, ROW_MIX, 6, [True])
    r, _ = s.verify("MIX de nuevo en 7-8")
    check("MIX en 7-8", r["outs"][6:], [MIX_L, MIX_R])

    print("\nI. Cadena AUX2 -> SUB -> salidas 1-2 (pisa al CV), tracks en S", flush=True)
    asked = s.click_answer(False, ROW_SUB, 0, [True, True])  # R en la 2? YES; OVERWRITE (T3 CV) YES
    r, _ = s.verify("SUB en 1-2")
    check("SUB en 1-2, CV sin salida", (r["outs"][:2], r["dev"][2]), ([SUB_L, SUB_R], 0))
    s.click_answer(False, ROW_AUX2, COL_S, [])
    s.click_answer(False, 0, COL_S, [])
    s.click_answer(False, 1, COL_S, [])
    s.replay()
    r, w = s.verify("AUX2 y T1, T2 al SUB (SUB fuera por 1-2)", {0, 1})
    check("delay interno sigue sonando (AUX2 -> SUB encendido)", w["fx"][1], 1)

    print("\nJ. SUB al MIX: los tracks en S entran directos al MIX", flush=True)
    s.click_answer(False, ROW_SUB, COL_M, [])
    s.replay()
    r, w = s.verify("SUB -> MIX", {0, 1})
    check("SUB sin salidas, al MIX", (r["outs"][:2], bool(r["route"] & SUB_TO_MIX)), ([0, 0], True))

    print("\nK. AUX1 fuera por 3-4: la reverb interna se apaga", flush=True)
    s.click_answer(False, ROW_AUX1, 2, [True, True])
    r, w = s.verify("AUX1 en 3-4")
    check("reverb interna desconectada", w["fx"][0], 0)
    s.click_answer(False, ROW_AUX1, COL_M, [])
    r, w = s.verify("AUX1 de vuelta al MIX")
    check("reverb interna conectada", w["fx"][0], 1)

    print("\nL. AUX1 a S con el SUB sin ruta: SUBMIX IS NOT ROUTED", flush=True)
    s.click_answer(False, ROW_SUB, COL_M, [])  # quitar la ruta del SUB
    r = s.r()
    check("SUB sin ruta", bool(r["on"] & 2), False)
    asked = s.click_answer(False, ROW_AUX1, COL_S, [True])
    r, _ = s.verify("AUX1 al SUB tras encenderlo")
    check("pregunta SUB", asked, [5])
    check("AUX1 al SUB, SUB al MIX", (bool(r["route"] & AUX1_TO_SUB), bool(r["route"] & SUB_TO_MIX)), (True, True))

    print("\nM. Cambio de device: estéreo en 3-4 pasa a mono", flush=True)
    s.click_answer(False, 4, 2, [True, True])  # T5 a 3-4 (pisa lo que haya)
    r, _ = s.verify("T5 en 3-4")
    s.set_device(4, "KICK_DRUM")
    s.ensure_matrix()
    r, w = s.verify("T5 ahora mono (KICK) con la pareja 3-4")
    check("T5 sigue en la 3, la 4 queda libre", (r["outs"][2:4], r["dev"][4], w["w"][3]), ([5, 0], 3, "-"))

    print("\nN. Quitar el device de un track con salida propia", flush=True)
    s.click_answer(False, 3, 5, [True])  # T4 a la 6
    r, _ = s.verify("T4 en la 6")
    s.set_device(3, "NO_DEVICE")
    s.ensure_matrix()
    r, w = s.verify("T4 sin device")
    check("T4 sin salida, la 6 libre y desconectada", (r["dev"][3], r["outs"][5], w["w"][5]), (0, 0, "-"))
    before = s.r()
    asked = s.click_answer(False, 3, 0, [False])
    asked += s.click_answer(False, 3, COL_M, [False])
    asked += s.click_answer(False, 3, COL_S, [False])
    after = s.r()
    check("un track sin device pregunta SELECT DEVICE?; con NO no cambia nada",
          (asked, after["outs"], after["dev"], after["route"]), ([7, 7, 7], before["outs"], before["dev"], before["route"]))

    print("\nO. Un CV nuevo en un track que tenía salida de audio", flush=True)
    s.click_answer(False, 0, 6, [True])  # T1 a la 7 (pisa el MIX)
    r, _ = s.verify("T1 en la 7")
    menu = s.set_device(0, "VOCT")
    if menu == "ROUTING_MATRIX":
        s.leave()
    s.ensure_matrix()
    r, w = s.verify("T1 ahora CV")
    check("el CV sigue en la 7, directo", (r["dev"][0], r["outs"][6], w["w"][6]), (7, 1, "C1"))

    print("\nP. CV: S y M no existen; clic en su salida la quita", flush=True)
    before = s.r()
    s.click_answer(False, 0, COL_S, [])
    s.click_answer(False, 0, COL_M, [])
    check("S y M no hacen nada en un CV", s.r()["dev"][0], before["dev"][0])
    if before["dev"][0]:
        s.click_answer(False, 0, before["dev"][0] - 1, [])
        r, w = s.verify("CV sin salida")
        check("CV sin salida (deviceOut 0)", r["dev"][0], 0)


def from_empty(s):
    """Celda de un track sin device: NO DEVICE / SELECT DEVICE? -> lista -> vuelta a la celda con el clic."""
    print("\nQ. Pinchar en un track sin device", flush=True)
    ASK_NODEV = 7

    def pick(t, col, name, answers):
        """Clic en la celda, YES, elegir el device y responder a lo que pregunte al volver."""
        s.ensure_matrix()
        s.click(False, t, col)
        check(f"T{t + 1:02d}: pregunta NO DEVICE", s.r()["ask"], ASK_NODEV)
        s.answer(True)
        st = s.ark.state()
        check("con YES abre la lista de devices del track",
              (a.MENUS.get(st["menu"]), st["special"], s.r()["trk"]), ("DEVICE_ADD", 1, t))
        index = u.device_list().index(name)
        if index - st["sel"]:
            s.ui.turn("ENC_SELECT", index - st["sel"], interval=100)
        s.tap("ENC_SELECT")
        time.sleep(0.4)
        s.ark.wait_idle()
        st = s.ark.state()
        r = s.r()
        check(f"tras elegir {name}: de vuelta en la matriz, en la celda", (a.MENUS.get(st["menu"]), r["cur"][:2]),
              ("ROUTING_MATRIX", [0, t]))
        r = s.r()
        if r["ask"]:
            # el diálogo debe quedar visible: abierto y sin un repintado pendiente que lo tape
            check("la pregunta queda en pantalla (diálogo abierto, sin repintar encima)",
                  (s.ark.state()["msg"] != 0, r["dnu"]), (True, 0))
        asked = []
        for ans in answers:
            k = s.r()["ask"]
            if not k:
                break
            asked.append(k)
            s.answer(ans)
        return asked

    s.ensure_matrix()
    r = s.r()
    free = [o for o in range(6) if r["outs"][o] == 0 and r["outs"][o + 1] == 0]
    o = free[0] if free else 0
    asked = pick(5, o, "PAD", [True, True, True])
    r, _ = s.verify("T6: PAD elegido desde la celda (estéreo: pregunta R)")
    check("pregunta por R (y OVERWRITE si hacía falta)", asked[:1], [1])
    check("T6 en la pareja", (r["dev"][5], r["outs"][o:o + 2]), (o + 1, [6, 22]))

    r = s.r()
    used = next(o for o in range(7) if r["outs"][o] and r["outs"][o] < 33)
    asked = pick(10, used, "STEREO_SUPER_SAW", [True, True])
    r, _ = s.verify("T11: estéreo elegido en una salida ocupada")
    check("pregunta R y luego OVERWRITE", asked, [1, 3])
    check("T11 en la pareja", (r["dev"][10], r["outs"][used:used + 2]), (used + 1, [11, 27]))

    asked = pick(6, COL_M, "KICK_DRUM", [True])
    r, _ = s.verify("T7: KICK desde la columna M")
    check("T7 al MIX (si estaba apagado, MIXER IS OFF y se enciende)",
          (asked in ([], [6]), r["dev"][6], r["on"] & 1), (True, 0, 1))

    asked = pick(7, COL_S, "VOCT", [True])
    r, _ = s.verify("T8: V/OCT desde la columna S (un CV no va a S)")
    check("CV sin salida, cursor en la primera salida libre", (r["dev"][7], r["cur"][2] < 8), (0, True))

    asked = pick(8, 1, "NO_DEVICE", [True])
    r, _ = s.verify("T9: NO DEVICE elegido")
    check("sigue sin salida ni preguntas", (asked, r["dev"][8]), ([], 0))

    print("    YES y salir de la lista sin elegir: un device añadido después no vuelve a la matriz", flush=True)
    s.click(False, 9, 0)
    s.answer(True)
    s.tap("BUTT_STEP")
    menu = s.set_device(9, "KICK_DRUM")
    check("tras añadirlo por el camino normal, menú de device", menu, "DEVICE_MENU")
    s.ensure_matrix()
    s.verify("T10 con KICK, al MIX")


# ---------- clics al azar ----------

# ---------- clics al azar ----------
def fuzz(s, n, seed, with_device=False):
    """with_device: en CV/AUDIO solo filas de tracks con device (T1-T5) y buses."""
    rng = random.Random(seed)
    audio_rows = [0, 1, 2, 3, 4, ROW_AUX1, ROW_AUX2, ROW_SUB, ROW_MIX] if with_device else list(range(AN))
    print(f"\nZ. {n} clics al azar (semilla {seed}), con respuestas al azar", flush=True)
    s.ensure_matrix()
    for i in range(n):
        if rng.random() < 0.8:
            gates, row, col = False, rng.choice(audio_rows), rng.randrange(10)
        else:
            gates, row, col = True, rng.randrange(18), rng.randrange(10)
        answers = []
        s.click(gates, row, col)
        for _ in range(4):
            k = s.r()["ask"]
            if k == 0:
                break
            ans = rng.random() < 0.7 and k != 7  # SELECT DEVICE?: siempre NO, para seguir en la matriz
            answers.append(ans)
            s.answer(ans)
        label = ("G" if gates else "") + f"fila {row} col {col} resp {answers}"
        if s.r()["ask"]:
            check(f"{i}: {label}: queda pregunta abierta", s.r()["ask"], 0)
        played = ()
        if i % 25 == 24:
            s.replay()
            played = s.played
        s.verify(f"{i}: {label}", played)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fuzz", type=int, default=150)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--only-fuzz", action="store_true")
    ap.add_argument("--with-device", action="store_true", help="clics solo en tracks con device y buses")
    args = ap.parse_args()
    with a.Ark() as ark:
        ark.reset()
        print("ping:", ark.ping(), flush=True)
        s = S(ark)
        try:
            setup(s)
            if not args.only_fuzz:
                scenarios(s)
                from_empty(s)
                if args.fuzz:
                    setup(s)  # los clics al azar parten de un proyecto limpio
            if args.fuzz:
                fuzz(s, args.fuzz, args.seed, args.with_device)
        except a.ArkError as e:
            results.append(False)
            print(f"\n  PARADO: {e}", flush=True)
        finally:
            ark.reset()
        crash = ark.crash()
        if crash:
            print(f"\n  CRASH guardado: {crash}", flush=True)
    print(f"\n{sum(results)} de {len(results)} comprobaciones correctas", flush=True)
    if problems:
        print("\nIncoherencias distintas:", flush=True)
        seen = set()
        for tag, e in problems:
            key = e.split(":")[0] + e.split(",")[0][-30:]
            if e in seen:
                continue
            seen.add(e)
            print(f"  - [{tag}] {e}", flush=True)
    return 0 if results and all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
