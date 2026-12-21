"""Notas y gates colgados: interrumpir una nota con otro botón, slide 303 sin nota siguiente...

    python3 -u scripts/test_stuck_notes.py [casos]

Necesita el firmware con TEST_SYSEX (lectura NOTES). Crea un proyecto nuevo en RAM (sustituye al actual).
Track 1 con KICK_DRUM. El clock lo dan los pulsos simulados, uno por step.
"""

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ark_test as a  # noqa: E402
import ark_ui as u  # noqa: E402

results = []


def check(name, got, want):
    ok = got == want
    results.append((name, ok))
    print(f"  {'OK  ' if ok else 'FALLO'} {name}: obtenido {got}, esperado {want}", flush=True)


class T:
    def __init__(self, ark):
        self.ark = ark
        self.ui = u.UI(ark, verbose=False)

    def tap(self, name, ms=80):
        self.ark.tap(name, ms)
        self.ark.wait_idle()

    def n(self, t=0):
        return self.ark.notes()[t]

    def pattern(self, n):
        self.tap("BUTT_PATTERN")
        self.tap(f"BUTT_GRID_{n}")
        self.tap("BUTT_STEP")

    def start(self):
        self.ark.pulses(1)
        if not self.ark.state()["play"]:
            self.tap("BUTT_PLAY")
            self.ark.pulses(1)

    def stop(self):
        if self.ark.state()["play"]:
            self.tap("BUTT_PLAY")
        time.sleep(0.2)

    def step_on(self, s, t=0):
        return bool(self.ark.track(t)["on"] >> (s - 1) & 1)

    def set_step(self, s, on):
        """Step s (1..16) del track 1 encendido o apagado, con toques cortos en STEP."""
        for _ in range(2):
            if self.step_on(s) == on:
                return
            self.ark.tap(f"BUTT_GRID_{s}", 60)
            self.ark.wait_idle()
        raise a.ArkError(f"no consigo poner el step {s} a {on}")

    def clear_steps(self):
        """Apaga todos los steps del banco A del track 1 (en STEP)."""
        self.tap("BUTT_STEP")
        for s in range(1, 17):
            if self.step_on(s):
                self.ark.tap(f"BUTT_GRID_{s}", 60)
                self.ark.wait_idle()


def setup(t):
    t.ark.reset()
    t.ui.new_project()
    t.ui.add_device("KICK_DRUM")
    t.pattern(1)
    t.tap("BUTT_STEP")
    print("Setup: proyecto nuevo, KICK_DRUM en el track 1, patrón 1 vacío", flush=True)


def preview_then_play(t):
    print("Caso 4: parado, mantener un step (suena), PLAY antes de soltarlo", flush=True)
    t.stop()
    t.ark.press("BUTT_GRID_1")
    t.ark.wait_idle()
    check("al pulsar suena: gate alto", t.n()["gate"], 1)
    t.start()
    t.ark.release("BUTT_GRID_1")
    t.ark.wait_idle()
    t.ark.pulses(20)
    s = t.n()
    check("tras soltar y 20 steps con la pista vacía: gate bajo", s["gate"], 0)
    t.stop()
    check("tras STOP: gate bajo", t.n()["gate"], 0)


def preview_then_mode(t, mode):
    print(f"Caso 5: parado, mantener un step (suena), {mode} antes de soltarlo", flush=True)
    t.stop()
    t.tap("BUTT_STEP")
    t.ark.press("BUTT_GRID_1")
    t.ark.wait_idle()
    check("al pulsar suena: gate alto", t.n()["gate"], 1)
    t.tap(mode)
    t.ark.release("BUTT_GRID_1")
    t.ark.wait_idle()
    time.sleep(0.3)
    check(f"tras {mode} y soltar: gate bajo", t.n()["gate"], 0)
    t.tap("BUTT_STEP")
    # limpieza: un toque corto en el step deja la nota apagada si se ha quedado
    if t.n()["gate"]:
        t.ark.tap("BUTT_GRID_1", 60)
        t.ark.wait_idle()
        if t.n()["gate"]:
            t.ark.tap("BUTT_GRID_1", 60)
            t.ark.wait_idle()


def ext_clock_pause(t):
    print("Caso 7: clock externo, nota larga sonando, PLAY (pausa) a mitad de la nota", flush=True)
    t.stop()
    t.tap("BUTT_STEP")
    t.set_step(1, True)
    t.ui.plock(1, "ENC_VELOCITY", 40)       # nota larga en el step 1 (este encoder edita LENGTH)
    t.ui.deselect_steps()
    t.set_step(1, True)
    print(f"    step 1: on, leng {t.ark.track(0)['leng1']}", flush=True)
    # con CLOCK_UNDEF el primer pulso arranca con clock externo; si ya era externo (pausado), PLAY continúa
    if a.CLOCK_SOURCES.get(t.ark.state()["src"]) == "CLOCK_EXTERNAL":
        t.tap("BUTT_PLAY")
    t.ark.pulses(1)
    check("arranca con clock externo", a.CLOCK_SOURCES.get(t.ark.state()["src"]), "CLOCK_EXTERNAL")
    s = t.n()
    print(f"    tras arrancar: {s}", flush=True)
    check("suena: gate alto y nota con duración", (s["gate"], s["len"] > 0), (1, True))
    t.tap("BUTT_PLAY")                       # con clock externo: pausa
    time.sleep(0.3)
    check("estado: parado", t.ark.state()["play"], 0)
    check("tras la pausa: gate bajo", t.n()["gate"], 0)
    t.set_step(1, False)


def slide_303(t):
    print("Caso 1: slide en modo 303 en el step 1 y el resto de la pista vacía", flush=True)
    t.stop()
    check("modo de slide 303 (fv bit 0)", t.ark.project()["fv"] & 1, 1)
    t.tap("BUTT_STEP")
    t.set_step(1, True)
    t.ui.go_item("SLIDE_CHANCE")             # el controller pasa a SLIDE_ON: el grid pone slides
    t.ark.tap("BUTT_GRID_1", 60)
    t.ark.wait_idle()
    t.tap("BUTT_STEP")
    for _ in range(20):                      # de vuelta arriba en el menú STEP (controller en STEP_ON)
        if a.MENUS.get(t.ark.state()["ctl"]) == "STEP_ON":
            break
        t.ui.turn("ENC_SELECT", -1)
    if t.ark.state()["src"] != 0:
        t.tap("BUTT_PLAY")
    t.start()
    s = t.n()
    print(f"    step 1: {s}", flush=True)
    check("suena con el slide: len 32767", s["len"] >= 32000, True)
    t.ark.pulses(15)                         # hasta el final del patrón, todo vacío
    check("al acabar el patrón (16 steps), sin nota siguiente: gate bajo", t.n()["gate"], 0)
    t.ark.pulses(16)
    check("una vuelta más: gate bajo", t.n()["gate"], 0)
    t.tap("BUTT_PLAY")
    t.ui.go_item("SLIDE_CHANCE")
    t.ark.tap("BUTT_GRID_1", 60)             # quitar el slide
    t.ark.wait_idle()
    for _ in range(20):
        if a.MENUS.get(t.ark.state()["ctl"]) == "STEP_ON":
            break
        t.ui.turn("ENC_SELECT", -1)
    t.set_step(1, False)


def midi_notes(t, clear=False):
    """Notas que ha mandado el Ark por USB: [(tipo, nota, canal 1..16)] (note_on con vel 0 = off)."""
    t.ark._send(a.CMD_PING)                  # vacía la entrada MIDI en la captura
    out = []
    for m in t.ark.midi.captured:
        if m.type == "note_on" and m.velocity > 0:
            out.append(("on", m.note, m.channel + 1))
        elif m.type in ("note_on", "note_off"):
            out.append(("off", m.note, m.channel + 1))
    if clear:
        t.ark.midi.captured.clear()
    return out


def go_midi_out(t):
    t.tap("BUTT_GLOBAL")
    t.ui.go_item("TRACK_CONFIG_MENU")
    t.tap("ENC_SELECT")
    t.ui.go_item("CONNECT_TO_MIDI")


def set_midi_channel(t, ch):
    go_midi_out(t)
    t.ui.turn("ENC_VALUE", ch - t.ark.track(0)["mch"])
    t.tap("BUTT_STEP")


def long_note_ext_clock(t):
    """Step 1 con nota larga y arranca con clock externo: la nota queda sonando."""
    t.stop()
    t.tap("BUTT_STEP")
    t.set_step(1, True)
    t.ui.plock(1, "ENC_VELOCITY", 40)
    t.ui.deselect_steps()
    t.set_step(1, True)
    if a.CLOCK_SOURCES.get(t.ark.state()["src"]) == "CLOCK_EXTERNAL":
        t.tap("BUTT_PLAY")
    midi_notes(t, clear=True)
    t.ark.pulses(1)


def unclosed(notes):
    """Notas (nota, canal) con note on y sin su note off."""
    open_ = {}
    for kind, n, ch in notes:               # en orden de llegada: vale el último mensaje de cada nota
        open_[(n, ch)] = kind == "on"
    return sorted(k for k, v in open_.items() if v)


def midi_channel_change(t):
    print("Caso 8: nota sonando por USB MIDI y cambio el canal de MIDI Out antes de que acabe", flush=True)
    set_midi_channel(t, 33)                  # USB device, canal 1
    long_note_ext_clock(t)
    s = t.n()
    check("suena con nota MIDI abierta", (s["gate"], s["midi"]), (1, 1))
    print(f"    MIDI al arrancar: {midi_notes(t)}", flush=True)
    go_midi_out(t)
    t.ui.turn("ENC_VALUE", 1)                # canal 2
    t.tap("BUTT_STEP")
    print(f"    MIDI tras cambiar el canal: {midi_notes(t)}", flush=True)
    t.ark.pulses(6)                          # la nota acaba
    notes = midi_notes(t)
    print(f"    MIDI: {notes}", flush=True)
    check("notas MIDI sin note off", unclosed(notes), [])
    t.tap("BUTT_PLAY")                       # pausa
    t.set_step(1, False)
    set_midi_channel(t, 1)


def chord_device_change(t, first, second):
    print(f"Caso 9: nota sonando por USB MIDI con {first} y cambio el device a {second}", flush=True)
    set_midi_channel(t, 33)
    replace_device(t, first)
    long_note_ext_clock(t)
    t.ark.pulses(1)
    s = t.n()
    check("suena con nota MIDI abierta", (s["gate"], s["midi"] or bool(midi_notes(t))), (1, True))
    replace_device(t, second)
    t.tap("BUTT_STEP")
    t.ark.pulses(6)
    notes = midi_notes(t)
    print(f"    MIDI: {notes}", flush=True)
    check("notas MIDI sin note off", unclosed(notes), [])
    t.tap("BUTT_PLAY")
    t.set_step(1, False)
    set_midi_channel(t, 1)


def replace_device(t, name):
    """Cambia el device del track 1 por otro desde la lista de DEVICE."""
    t.tap("BUTT_GLOBAL")                     # con device puesto, Select Device está en DEVICE CONFIG
    t.ui.go_item("DEVICE_SETTINGS")
    t.tap("ENC_SELECT")
    t.ui.go_item("DEVICE_ADD")
    t.tap("ENC_SELECT")
    index = u.device_list().index(name)
    t.ui.turn("ENC_SELECT", index - t.ark.state()["sel"])
    t.tap("ENC_SELECT")
    time.sleep(0.4)
    t.ark.wait_idle()
    if t.ark.state()["msg"]:                 # confirmación de cambio de device
        t.tap("ENC_VALUE")
        time.sleep(0.4)
        t.ark.wait_idle()
    got = t.ark.state()["dev"]
    print(f"    device: {name} pedido, dev={got} (esperado {a.DEVICES[name]})", flush=True)


def main():
    cases = sys.argv[1:] or ["1", "4", "5", "7"]
    with a.Ark() as ark:
        for _ in range(5):   # recién flasheado, el primer mensaje se puede perder
            try:
                ark.ping() if hasattr(ark, "ping") else ark._send(a.CMD_PING)
                break
            except a.ArkError:
                time.sleep(1)
        t = T(ark)
        setup(t)
        if "5" in cases:
            for mode in ("BUTT_MUTE", "BUTT_TRACK_SELECT", "BUTT_PATTERN"):
                preview_then_mode(t, mode)
        if "4" in cases:
            preview_then_play(t)
        if "1" in cases:
            slide_303(t)
        if "7" in cases:
            ext_clock_pause(t)
        if "8" in cases:
            midi_channel_change(t)
        if "9" in cases:
            chord_device_change(t, "KICK_DRUM", "CHORD_MIDI")
            chord_device_change(t, "CHORD_MIDI", "KICK_DRUM")
        print(f"\n{sum(ok for _, ok in results)} de {len(results)} correctas", flush=True)
        print("notes track 1:", t.n(), flush=True)


if __name__ == "__main__":
    main()
