"""Acciones de usuario sobre el Ark: cada una usa solo botones y encoders simulados
y comprueba después que ha llegado a donde debía (ver docs/desarrollo/testing-sysex.md)."""

import re
import time

from ark_test import SRC, MENUS, DEVICES, Ark, ArkError, strip_comments

LONG_PRESS_MS = 260  # algo más que LONG_PRESS (200 ms) en UI.h


def device_list():
    """Orden de la lista de 'Select Device' (deviceList en audioElements.h)."""
    text = strip_comments((SRC / "audioElements.h").read_text(encoding="utf-8", errors="replace"))
    body = re.search(r"deviceList\[\]\s*=\s*\{(.*?)\};", text, re.S).group(1)
    body = "\n".join(l for l in body.splitlines() if not l.strip().startswith("#"))
    return [x.strip() for x in body.split(",") if x.strip()]


class UI:
    def __init__(self, ark: Ark, verbose=True):
        self.ark = ark
        self.verbose = verbose

    def log(self, text):
        if self.verbose:
            print("   ", text, flush=True)

    # --- comprobaciones ---
    def st(self):
        return self.ark.state()

    def menu(self):
        return MENUS.get(self.st()["menu"])

    def expect_menu(self, name, what=""):
        got = self.menu()
        if got != name:
            raise ArkError(f"{what or 'navegación'}: esperaba menú {name} y estoy en {got}")

    # --- gestos ---
    def tap(self, name, ms=100):
        self.ark.tap(name, ms)
        self.ark.wait_idle()

    def turn(self, name, steps, interval=150):
        self.ark.enc(name, steps, interval)
        self.ark.wait_idle()

    def go_item(self, name, encoder="ENC_SELECT", limit=30):
        """Recorre el menú actual con el encoder hasta el item pedido."""
        for _ in range(limit):
            if self.menu() == name:
                return
            self.turn(encoder, 1)
        raise ArkError(f"no encuentro el item {name}; estoy en {self.menu()}")

    # --- acciones ---
    def new_project(self):
        self.tap("BUTT_PROJECT")
        # si ya estábamos en PROJECT, el botón abre la lista de proyectos: otro toque vuelve al menú
        if self.st()["special"]:
            self.tap("BUTT_PROJECT")
        self.expect_menu("LOAD_PROJECT", "abrir PROJECT")
        self.go_item("CLEAR_PROJECT")
        self.tap("ENC_SELECT")
        if self.st()["msg"] == 0:
            raise ArkError("New Project no ha pedido confirmación")
        self.tap("ENC_VALUE")  # YES
        time.sleep(0.5)
        self.ark.wait_idle()
        st = self.st()
        if st["msg"] != 0 and st["dev"] != 0:
            raise ArkError(f"New Project no se ha aplicado: {st}")
        self.log("proyecto nuevo")

    def add_device(self, name):
        """Device en el track seleccionado, desde una pista sin device."""
        self.tap("BUTT_DEVICE")
        self.expect_menu("DEVICE_MENU", "abrir DEVICE")
        self.tap("ENC_SELECT")
        self.expect_menu("DEVICE_ADD", "abrir la lista de devices")
        index = device_list().index(name)
        # la lista se abre en la fila que quedara seleccionada de antes
        delta = index - self.st()["sel"]
        if delta:
            self.turn("ENC_SELECT", delta)
        if self.st()["sel"] != index:
            raise ArkError(f"lista de devices: esperaba fila {index}, estoy en {self.st()['sel']}")
        self.tap("ENC_SELECT")
        time.sleep(0.3)
        st = self.st()
        if st["dev"] != DEVICES[name]:
            raise ArkError(f"device: esperaba {name}={DEVICES[name]}, hay {st['dev']}")
        # los devices ASSIGN_OUTPUT (CV) abren el menú de salida física al crearse
        if self.menu() not in ("DEVICE_MENU", "DEVICE_OUT"):
            raise ArkError(f"tras crear el device estoy en {self.menu()}")
        self.log(f"device {name}")

    def toggle_steps(self, steps):
        """Enciende/apaga steps (1..16) con el grid, en STEP_ON."""
        if MENUS.get(self.st()["ctl"]) != "STEP_ON":
            self.tap("BUTT_STEP")
        for s in steps:
            self.ark.tap(f"BUTT_GRID_{s}", 60)
            self.ark.wait_idle()
        self.log(f"steps {list(steps)}")

    def plock(self, step, encoder, detents):
        """Mantiene un step (1..16) y gira un encoder: crea o edita su p-lock.
        El tiempo pulsado supera LONG_PRESS para que soltar no apague el step."""
        grid = f"BUTT_GRID_{step}"
        t0 = time.time()
        self.ark.press(grid)
        time.sleep(0.05)
        self.turn(encoder, detents)
        time.sleep(max(0, LONG_PRESS_MS / 1000 - (time.time() - t0)))
        self.ark.release(grid)
        self.ark.wait_idle()
        self.log(f"p-lock step {step}: {encoder} {detents:+d}")

    def deselect_steps(self):
        self.ark.press("BUTT_SHIFT")
        time.sleep(0.05)
        self.ark.tap("BUTT_SELECT", 60)
        self.ark.wait_idle()
        self.ark.release("BUTT_SHIFT")
        self.ark.wait_idle()

    def set_lane_this_pattern(self, lane):
        """Lista de p-locks (GLOBAL + MOD) -> lane -> Lane mode -> THIS_PATTERN."""
        self.ark.press("BUTT_GLOBAL")
        time.sleep(0.08)
        self.ark.tap("BUTT_MOD", 80)
        self.ark.wait_idle()
        self.ark.release("BUTT_GLOBAL")
        self.ark.wait_idle()
        self.expect_menu("MOD_LANE_LIST", "abrir la lista de p-locks")
        # la lista se abre en la fila que quedara seleccionada de antes
        delta = lane - self.st()["sel"]
        if delta:
            self.turn("ENC_SELECT", delta)
        if self.st()["sel"] != lane:
            raise ArkError(f"lista de p-locks: esperaba fila {lane}, estoy en {self.st()['sel']}")
        self.tap("ENC_SELECT")
        self.expect_menu("MOD_LANE_NUMBER", "entrar en el lane")
        self.go_item("MOD_LANE_TYPE")
        t = self.st()["track"]
        if self.ark.lanes(t)[lane]["mode"] != 1:
            self.turn("ENC_VALUE", 1)
        if self.ark.lanes(t)[lane]["mode"] != 1:
            raise ArkError(f"el lane {lane} no ha pasado a THIS_PATTERN: {self.ark.lanes(t)}")
        self.log(f"lane {lane} THIS_PATTERN")

    # mute: mantener MUTE y pulsar la pista (inmediato aunque synchMutes esté activo)
    def mute_now(self, track_1based):
        self.ark.press("BUTT_MUTE")
        time.sleep(0.08)
        self.ark.tap(f"BUTT_GRID_{track_1based}", 60)
        self.ark.wait_idle()
        self.ark.release("BUTT_MUTE")
        self.ark.wait_idle()
