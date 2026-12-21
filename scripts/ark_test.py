"""Test de la UI del Ark por SysEx (firmware compilado con #define TEST_SYSEX).

Sin dependencias en Windows (usa la API MIDI del sistema). En otros sistemas:
    pip install mido python-rtmidi

Uso desde la línea de comandos:
    python scripts/ark_test.py ping
    python scripts/ark_test.py state
    python scripts/ark_test.py tap BUTT_PLAY
    python scripts/ark_test.py tap BUTT_PATTERN 800        # long press de 800 ms
    python scripts/ark_test.py press BUTT_SHIFT / release BUTT_SHIFT
    python scripts/ark_test.py enc ENC_VALUE 5              # 5 pasos +, -5 para -
    python scripts/ark_test.py reset                        # suelta todo lo simulado
    python scripts/ark_test.py clock 16 125                 # 16 pulsos, uno cada 125 ms (0 para)
    python scripts/ark_test.py resetin pulse 10             # o high / low
    python scripts/ark_test.py screen                       # función que pinta la pantalla
    python scripts/ark_test.py ports

O como librería para escribir pruebas:
    from ark_test import Ark
    with Ark() as ark:
        ark.tap("BUTT_DEVICE")
        ark.wait_idle()
        assert ark.state()["menu"] == ...

Los nombres de botones y encoders salen de 'enum controls' en src/tukraEnums.h.
Ojo: en Windows un puerto MIDI solo lo puede abrir un programa a la vez
(cerrar las webs del Ark, el DAW, etc.).
"""

import re
import sys
import time
from pathlib import Path

HEADER = [0x7D, ord("A"), ord("R"), ord("K"), ord("T")]
CMD_PING, CMD_BUTTON, CMD_ENC, CMD_STATE, CMD_RESET, CMD_CLOCK, CMD_RESETIN = 1, 2, 3, 4, 5, 6, 7
CMD_TRACK, CMD_LANES, CMD_SYS, CMD_CRASH = 8, 9, 10, 11
CMD_DEVICES, CMD_PROJECT, CMD_MLANES, CMD_ROUTING, CMD_WIRING = 12, 13, 14, 15, 16
CMD_NOTES, CMD_TIMES = 17, 18
SRC = Path(__file__).resolve().parent.parent / "src"
ENUMS_FILE = SRC / "tukraEnums.h"
TFT_FILE = SRC / "tft.h"


def strip_comments(text):
    text = re.sub(r"//[^\n]*", "", text)
    return re.sub(r"/\*.*?\*/", "", text, flags=re.S)


def load_enum(name, path=ENUMS_FILE):
    """Nombre -> valor de un enum de tukraEnums.h. Para en el primer valor que no sea un número."""
    text = strip_comments(path.read_text(encoding="utf-8", errors="replace"))
    m = re.search(r"enum\s+" + name + r"\s*\{(.*?)\};", text, re.S)
    if not m:
        return {}
    values, i = {}, 0
    for item in (x.strip() for x in m.group(1).split(",")):
        if not item:
            continue
        key, _, val = (x.strip() for x in item.partition("="))
        if val:
            expr = re.fullmatch(r"(\w+)\s*\+\s*(\d+)", val)  # OTRO_VALOR + n
            if expr and expr.group(1) in values:
                i = values[expr.group(1)] + int(expr.group(2))
            else:
                try:
                    i = int(val, 0)
                except ValueError:  # otra expresión: lo que venga detrás no hace falta
                    break
        values[key] = i
        i += 1
    return values


CONTROLS = load_enum("controls")
if CONTROLS.get("BUTT_PREV") != 47:
    raise ValueError("enum controls ha cambiado: revisar ark_test.py y testSysex.h")
MENUS = {v: k for k, v in load_enum("mainMenuID").items()}
CLOCK_SOURCES = {v: k for k, v in load_enum("clockSources").items()}
PARAMS = load_enum("parameters")
DEVICES = load_enum("devices", SRC / "audioElements.h")
FX_DEVICES = load_enum("devEffects", SRC / "audioElements.h")


def load_draw_map(path=TFT_FILE):
    """Lee el switch de displayUI() en tft.h: nombre de menú -> función que pinta.

    Devuelve (mapa, función por defecto). Así no hay que tocar el firmware y el
    mapa sigue al código aunque cambie el switch.
    """
    text = path.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
    m = re.search(r"void\s+displayUI\s*\([^)]*\)\s*\{", text)  # la definición, no un prototipo
    if not m:
        return {}, "?"
    i = m.start()
    body = strip_comments(text[i:text.find("\nvoid ", i + 10)])
    body = body[: body.find("else\n")]  # solo la rama specialUi
    draw, labels, default = {}, [], "?"
    skip = {"if", "switch", "sprintf", "snprintf", "for", "while", "printCirclePage"}
    for line in body.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        for lab in re.findall(r"case\s+(\w+)\s*:", line):
            labels.append(lab)
        if line.startswith("default"):
            labels.append("__default__")
        if line.startswith("break"):
            labels = []
            continue
        if labels:
            for fn in re.findall(r"([A-Za-z_][\w:]*)\s*\(", line):
                if fn not in skip and not line.startswith("case"):
                    for lab in labels:
                        if lab == "__default__":
                            default = fn
                        else:
                            draw.setdefault(lab, fn)
                    labels = []
                    break
    return draw, default


DRAW, DRAW_DEFAULT = load_draw_map()


def draw_function(st):
    """Función de displayUI() que pinta la pantalla con este estado."""
    if st.get("special"):
        return DRAW.get(MENUS.get(st["menu"], ""), DRAW_DEFAULT)
    return "displayJonMode" if MENUS.get(st.get("cur")) == "STEP_MENU_JON" else "displayMenu"


class ArkError(Exception):
    pass


# --------------------------------------------------------------------------
#  Transporte MIDI: winmm (Windows, sin dependencias) o mido
# --------------------------------------------------------------------------

class WinMidi:
    """SysEx por la API winmm de Windows, con ctypes."""

    def __init__(self, in_name, out_name):
        import ctypes
        from ctypes import wintypes as wt

        self.ct = ct = ctypes
        self.mm = mm = ctypes.WinDLL("winmm")

        class MIDIHDR(ct.Structure):
            _fields_ = [("lpData", ct.c_void_p), ("dwBufferLength", wt.DWORD),
                        ("dwBytesRecorded", wt.DWORD), ("dwUser", ct.c_size_t),
                        ("dwFlags", wt.DWORD), ("lpNext", ct.c_void_p),
                        ("reserved", ct.c_size_t), ("dwOffset", wt.DWORD),
                        ("dwReserved", ct.c_size_t * 8)]
        self.MIDIHDR = MIDIHDR
        self.hin = ct.c_void_p()
        self.hout = ct.c_void_p()
        self.bufs, self.hdrs = [], []
        ins, outs = self.list_ports()
        self._check(mm.midiInOpen(ct.byref(self.hin), ins.index(in_name), 0, 0, 0), "midiInOpen")
        self._check(mm.midiOutOpen(ct.byref(self.hout), outs.index(out_name), 0, 0, 0), "midiOutOpen")
        # buffers de entrada para SysEx
        for _ in range(8):
            buf = ct.create_string_buffer(512)
            hdr = MIDIHDR()
            hdr.lpData = ct.cast(buf, ct.c_void_p)
            hdr.dwBufferLength = 512
            self._check(mm.midiInPrepareHeader(self.hin, ct.byref(hdr), ct.sizeof(hdr)), "prepare")
            self._check(mm.midiInAddBuffer(self.hin, ct.byref(hdr), ct.sizeof(hdr)), "addBuffer")
            self.bufs.append(buf)
            self.hdrs.append(hdr)
        self.next = 0
        self.partial = b""
        self._check(mm.midiInStart(self.hin), "midiInStart")

    @staticmethod
    def _check(res, what):
        if res != 0:
            raise ArkError(f"{what} falló (MMRESULT {res}); ¿puerto abierto por otro programa?")

    @staticmethod
    def list_ports():
        import ctypes as ct
        from ctypes import wintypes as wt
        mm = ct.WinDLL("winmm")

        class INCAPS(ct.Structure):
            _fields_ = [("wMid", wt.WORD), ("wPid", wt.WORD), ("vDriverVersion", wt.UINT),
                        ("szPname", wt.WCHAR * 32), ("dwSupport", wt.DWORD)]

        class OUTCAPS(ct.Structure):
            _fields_ = [("wMid", wt.WORD), ("wPid", wt.WORD), ("vDriverVersion", wt.UINT),
                        ("szPname", wt.WCHAR * 32), ("wTechnology", wt.WORD), ("wVoices", wt.WORD),
                        ("wNotes", wt.WORD), ("wChannelMask", wt.WORD), ("dwSupport", wt.DWORD)]

        ins, outs = [], []
        for i in range(mm.midiInGetNumDevs()):
            c = INCAPS()
            mm.midiInGetDevCapsW(i, ct.byref(c), ct.sizeof(c))
            ins.append(c.szPname)
        for i in range(mm.midiOutGetNumDevs()):
            c = OUTCAPS()
            mm.midiOutGetDevCapsW(i, ct.byref(c), ct.sizeof(c))
            outs.append(c.szPname)
        return ins, outs

    def send(self, data):
        ct, mm = self.ct, self.mm
        msg = bytes([0xF0] + list(data) + [0xF7])
        buf = ct.create_string_buffer(msg, len(msg))
        hdr = self.MIDIHDR()
        hdr.lpData = ct.cast(buf, ct.c_void_p)
        hdr.dwBufferLength = len(msg)
        self._check(mm.midiOutPrepareHeader(self.hout, ct.byref(hdr), ct.sizeof(hdr)), "outPrepare")
        self._check(mm.midiOutLongMsg(self.hout, ct.byref(hdr), ct.sizeof(hdr)), "midiOutLongMsg")
        end = time.time() + 1.0
        while not (hdr.dwFlags & 1) and time.time() < end:  # MHDR_DONE
            time.sleep(0.001)
        done = bool(hdr.dwFlags & 1)
        if not done:  # el Ark no recoge: cancelar antes de liberar el buffer
            mm.midiOutReset(self.hout)
        mm.midiOutUnprepareHeader(self.hout, ct.byref(hdr), ct.sizeof(hdr))
        if not done:
            raise ArkError("el Ark no recoge los mensajes MIDI (¿colgado?)")

    def receive(self):
        """SysEx recibidos desde la última llamada (sin F0/F7)."""
        ct, mm = self.ct, self.mm
        out = []
        while True:
            hdr = self.hdrs[self.next]
            if not (hdr.dwFlags & 1):  # MHDR_DONE
                break
            data = self.bufs[self.next].raw[:hdr.dwBytesRecorded]
            hdr.dwFlags &= ~1
            mm.midiInAddBuffer(self.hin, ct.byref(hdr), ct.sizeof(hdr))
            self.next = (self.next + 1) % len(self.hdrs)
            self.partial += data
            if self.partial.endswith(b"\xf7"):
                m = self.partial
                self.partial = b""
                if m.startswith(b"\xf0"):
                    out.append(list(m[1:-1]))
        return out

    def close(self):
        """Idempotente. Windows debe soltar los buffers antes de que Python los libere."""
        ct, mm = self.ct, self.mm
        if self.hin:
            mm.midiInStop(self.hin)
            mm.midiInReset(self.hin)
            for hdr in self.hdrs:
                mm.midiInUnprepareHeader(self.hin, ct.byref(hdr), ct.sizeof(hdr))
            mm.midiInClose(self.hin)
            self.hin = ct.c_void_p()
        if self.hout:
            mm.midiOutReset(self.hout)
            mm.midiOutClose(self.hout)
            self.hout = ct.c_void_p()

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass


class MidoMidi:
    def __init__(self, in_name, out_name):
        import mido
        self.mido = mido
        self.inp = mido.open_input(in_name)
        self.out = mido.open_output(out_name)
        self.captured = []   # note_on / note_off / control_change que manda el Ark por USB

    @staticmethod
    def list_ports():
        import mido
        return mido.get_input_names(), mido.get_output_names()

    def send(self, data):
        self.out.send(self.mido.Message("sysex", data=list(data)))

    def receive(self):
        out = []
        for m in self.inp.iter_pending():
            if m.type == "sysex":
                out.append(list(m.data))
            elif m.type in ("note_on", "note_off", "control_change"):
                self.captured.append(m)
        return out

    def close(self):
        self.inp.close()
        self.out.close()


def backend():
    try:
        import mido  # noqa: F401
        import rtmidi  # noqa: F401
        return MidoMidi
    except ImportError:
        if sys.platform == "win32":
            return WinMidi
        raise ArkError("instala mido y python-rtmidi")


# --------------------------------------------------------------------------
#  Ark
# --------------------------------------------------------------------------

MIN_GAP_S = 0.03  # tiempo mínimo entre mensajes al Ark


class Ark:
    def __init__(self, port_hint="ARK", timeout=1.0):
        self.timeout = timeout
        self.last_send = 0.0
        cls = backend()
        ins, outs = cls.list_ports()
        self.midi = cls(self._find(ins, port_hint), self._find(outs, port_hint))
        self.midi.receive()

    @staticmethod
    def _find(names, hint):
        for n in names:
            if hint.lower() in n.lower():
                return n
        for n in names:  # sin nombre propio el Ark sale como Teensy MIDI
            if "teensy" in n.lower():
                return n
        raise ArkError(f"no encuentro el Ark entre {names}")

    def close(self):
        self.midi.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def _send(self, cmd, data=(), timeout=None):
        wait = self.last_send + MIN_GAP_S - time.time()
        if wait > 0:
            time.sleep(wait)
        self.last_send = time.time()
        self.midi.receive()  # descarta respuestas viejas
        self.midi.send(HEADER + [cmd] + list(data))
        end = time.time() + (timeout or self.timeout)
        while time.time() < end:
            for d in self.midi.receive():
                if d[: len(HEADER)] == HEADER and len(d) > len(HEADER) + 1 and d[len(HEADER)] == (cmd | 0x40):
                    status = d[len(HEADER) + 1]
                    text = bytes(d[len(HEADER) + 2:]).decode("ascii", "replace")
                    if status != 0:
                        raise ArkError(text or f"error en comando {cmd}")
                    return text
            time.sleep(0.002)
        raise ArkError(f"sin respuesta al comando {cmd} (¿firmware sin TEST_SYSEX?)")

    @staticmethod
    def _id(name):
        if isinstance(name, int):
            return name
        if name not in CONTROLS:
            raise ArkError(f"control desconocido: {name}")
        return CONTROLS[name]

    @staticmethod
    def _ms(ms):
        ms = max(0, min(int(ms), 0x3FFF))
        return [ms & 0x7F, ms >> 7]

    # --- comandos ---
    def ping(self):
        return self._send(CMD_PING)

    def press(self, name):
        self._send(CMD_BUTTON, [self._id(name), 1])

    def release(self, name):
        self._send(CMD_BUTTON, [self._id(name), 0])

    def tap(self, name, ms=100):
        """Pulsa y suelta tras ms (en el firmware, sin jitter del USB)."""
        self._send(CMD_BUTTON, [self._id(name), 2] + self._ms(ms))

    def enc(self, name, steps, interval_ms=150):
        """steps > 0 gira en +, < 0 en -. Un paso cada interval_ms (< 70 ms acelera)."""
        n = min(abs(int(steps)), 127)
        self._send(CMD_ENC, [self._id(name), 1 if steps > 0 else 0, n] + self._ms(interval_ms))

    def reset(self):
        """Suelta todo lo simulado (botones, encoders, clock, reset)."""
        self._send(CMD_RESET)

    def clock(self, pulses, interval_ms, width_ms=5):
        """Pulsos en la entrada de clock eurorack. pulses=0 para."""
        p = max(0, min(int(pulses), 0x3FFF))
        self._send(CMD_CLOCK, [p & 0x7F, p >> 7] + self._ms(interval_ms) + [max(1, min(int(width_ms), 127))])

    def clock_bpm(self, bpm, beats, ppqn=1, width_ms=5):
        """Clock a un tempo: beats negras con ppqn pulsos por negra."""
        self.clock(beats * ppqn, round(60000 / (bpm * ppqn)), width_ms)

    def reset_in(self, action, ms=10):
        """Entrada de reset: 'low' (vuelve el pin real), 'high' o 'pulse' de ms."""
        a = {"low": 0, "high": 1, "pulse": 2}[action]
        self._send(CMD_RESETIN, [a] + self._ms(ms))

    # --- lecturas ---
    def track(self, t):
        st = {}
        for kv in self._send(CMD_TRACK, [t]).split():
            k, _, v = kv.partition("=")
            st[k] = int(v, 16) if k in ("mute", "solo", "mem", "upd", "laned", "on", "dinfo") else int(v)
        return st

    def lanes(self, t):
        """{lane: {"param", "mode", "val"}} del patrón activo; val = valor actual en trkScn."""
        # flag = parámetro cargado en el secuenciador (laneFlags); -1 con firmware antiguo
        out = {}
        for item in self._send(CMD_LANES, [t]).split():
            f = [int(x) for x in item.split(":")]
            out[f[0]] = {"param": f[1], "mode": f[2], "val": f[3], "flag": f[4] if len(f) > 4 else -1}
        return out

    def sys(self, reset_max=False):
        """Salud del sistema: cpu y cpumax en %, mem/memmax/memtotal en bloques de audio, temp en
        grados, proj (lastProject, 0 si la última carga falló), heap libre en bytes.
        reset_max: tras leer, pone a cero los máximos de CPU y memoria."""
        st = {}
        for kv in self._send(CMD_SYS, [1 if reset_max else 0]).split():
            k, _, v = kv.partition("=")
            st[k] = int(v)
        for k in ("cpu", "cpumax", "temp"):
            st[k] = st[k] / 10.0
        return st

    def times(self, reset=False):
        """Tiempos en µs: loops, loopavg, loopmax, over (vueltas de más de 1400 µs), paints, paintavg,
        paintmax (pintado de la TFT en el loop). reset: tras leer, pone todo a cero."""
        st = {}
        for kv in self._send(CMD_TIMES, [1 if reset else 0]).split():
            k, _, v = kv.partition("=")
            st[k] = int(v)
        return st

    def crash(self, clear=False):
        """Último fallo grave guardado por el Teensy: None si no hay, o {"addr", "cfsr", "hfsr",
        "bfar", "mmfar"} (enteros). clear: lo borra tras leerlo."""
        text = self._send(CMD_CRASH, [1 if clear else 0])
        st = dict(kv.partition("=")[::2] for kv in text.split())
        if st.get("crash") != "1":
            return None
        return {k: int(v, 16) for k, v in st.items() if k != "crash"}

    def devices(self):
        """[{"track", "device", "fx", "out"}] de las 16 pistas (ids de los enums devices / devEffects)."""
        out = []
        for item in self._send(CMD_DEVICES).split():
            t, dev, fx, o = (int(x) for x in item.split(":"))
            out.append({"track": t, "device": dev, "fx": fx, "out": o})
        return out

    def project(self):
        """proj, name, tempo (BPM), fv, mix, rev, patt, part del proyecto cargado."""
        st = {}
        for kv in self._send(CMD_PROJECT).split():
            k, _, v = kv.partition("=")
            st[k] = v.replace("_", " ") if k == "name" else int(v)
        st["tempo"] = st["tempo"] / 100.0
        return st

    def master_lanes(self):
        """{lane: {"param", "mode"}} del master track del patrón que suena."""
        out = {}
        for item in self._send(CMD_MLANES).split():
            lane, param, mode = (int(x) for x in item.split(":"))
            out[lane] = {"param": param, "mode": mode}
        return out

    def routing(self, clear=False):
        """Matriz de ruteo (el firmware traduce ext.mixOuts y ext.CROuts al formato de antes de EXTRA.DAT):
        outs (8 códigos: tracks como prj.trackOuts, buses 33-40), route (0x40 | rutas internas), on (buses
        encendidos, bit 0 MIX, 1 SUB, 2 AUX1, 3 AUX2), dev y trig (16 pistas), clk y rst (destino guardado:
        0 su jack, 1-8 gate, 9 el otro jack, 15 ninguno), map (fuente de las salidas de gate 0-17, 16 jack R y 17 jack C: track,
        16 nada, 17 CLK, 18 RST), seen (bits de las salidas activadas), legacy (-1 o Mixer Mode antiguo
        convertido), cur (gates, fila, columna), ask. clear: tras leer, pone seen a 0 y legacy a -1."""
        st = {}
        for kv in self._send(CMD_ROUTING, [1 if clear else 0]).split():
            k, _, v = kv.partition("=")
            if k in ("outs", "dev", "trig", "map", "cur"):
                st[k] = [int(x) for x in v.split(",")]
            else:
                st[k] = int(v, 16) if k == "seen" else int(v)
        return st

    def notes(self):
        """[{"track", "len", "gate", "midi", "note", "act"}] de las 16 pistas: len = lengControl (micro steps que
        le quedan a la nota), gate = bit de triggOut, midi = nota MIDI abierta (lastGateMidiIn), act = trackActivity,
        nslide = slide 303 pendiente (nextSlide), pos = step actual."""
        out = []
        for item in self._send(CMD_NOTES).split():
            v = [int(x) for x in item.split(":")]
            d = dict(zip(("track", "len", "gate", "midi", "note", "act", "nslide", "pos"), v))
            out.append(d)
        return out

    def wiring(self):
        """Conexiones de audio reales: w (8 fuentes de las salidas físicas: '-', 'B<n>' salida n del
        masterMixer, 'T<t>L'/'T<t>R' track por su vca, 'C<t>' CV directo), g (16 máscaras: bit 0 L al MIX,
        1 L al SUB, 2 R al MIX, 3 R al SUB), fx ([reverb, delay] internos conectados), ret (retornos con
        ganancia: bit 0 rev al MIX, 1 rev al SUB, 2 del al MIX, 3 del al SUB), st, cv, dv (máscaras), s2m (1 si
        el mixer suma el bus SUB al master tras el compresor)."""
        st = {}
        for kv in self._send(CMD_WIRING).split():
            k, _, v = kv.partition("=")
            if k == "w":
                st[k] = v.split(",")
            elif k == "g":
                st[k] = [int(x, 16) for x in v]
            elif k == "fx":
                st[k] = [int(x) for x in v.split(",")]
            else:
                st[k] = int(v, 16)
        return st

    def pulses(self, n=1, interval_ms=150):
        """n pulsos de clock y espera a que el Ark los haya procesado."""
        self.clock(n, interval_ms)
        self.wait_idle(timeout=n * interval_ms / 1000 + 5)

    def screen(self):
        """Función de displayUI() que pinta ahora la pantalla (sin los pop-ups)."""
        return draw_function(self.state())

    def state(self):
        text = self._send(CMD_STATE)
        st = {}
        for kv in text.split():
            k, _, v = kv.partition("=")
            st[k] = int(v, 16) if k in ("held", "steps", "ksr") else int(v)
        return st

    def wait_idle(self, timeout=10.0, settle=0.1):
        """Espera a que el Ark haya ejecutado todo lo pendiente (sueltas, pasos, cola)."""
        end = time.time() + timeout
        while time.time() < end:
            if self.state()["busy"] == 0:
                time.sleep(settle)  # deja que la UI procese el último evento
                return
            time.sleep(0.02)
        raise ArkError("el Ark sigue ocupado")

    def held(self):
        """Nombres de los controles que la UI cree pulsados."""
        mask = self.state()["held"]
        return [n for n, i in CONTROLS.items() if i < 48 and mask >> i & 1]


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    cmd, args = argv[0], argv[1:]
    if cmd == "ports":
        ins, outs = backend().list_ports()
        print("in: ", ins)
        print("out:", outs)
        return 0
    with Ark() as ark:
        if cmd == "ping":
            print(ark.ping())
        elif cmd == "state":
            st = ark.state()
            print(" ".join(f"{k}={v:x}" if k == "held" else f"{k}={v}" for k, v in st.items()))
            print("menu:", MENUS.get(st["menu"], "?"), " ctl:", MENUS.get(st["ctl"], "?"),
                  " cur:", MENUS.get(st["cur"], "?"))
            print("pinta:", draw_function(st), " clock:", CLOCK_SOURCES.get(st["src"], "?"),
                  f" tempo: {st['tempo'] / 100:g}")
            print("held:", ark.held())
        elif cmd == "press":
            ark.press(args[0])
        elif cmd == "release":
            ark.release(args[0])
        elif cmd == "tap":
            ark.tap(args[0], int(args[1]) if len(args) > 1 else 100)
        elif cmd == "enc":
            ark.enc(args[0], int(args[1]), int(args[2]) if len(args) > 2 else 150)
        elif cmd == "reset":
            ark.reset()
        elif cmd == "clock":
            ark.clock(int(args[0]), int(args[1]), int(args[2]) if len(args) > 2 else 5)
        elif cmd == "resetin":
            ark.reset_in(args[0], int(args[1]) if len(args) > 1 else 10)
        elif cmd == "screen":
            print(ark.screen())
        elif cmd == "times":
            print(ark.times(reset=bool(args) and args[0] == "reset"))
        else:
            print(f"comando desconocido: {cmd}")
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
