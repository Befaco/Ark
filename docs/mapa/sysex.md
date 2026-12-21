# Mapa: SysEx

En el Ark hay **cuatro** usos de SysEx distintos. Tres comparten la cabecera `F0 7D 'A' 'R' 'K' <servicio>` por USB MIDI (0x7D = id no comercial); el cuarto habla con otro aparato. Se cita por **nombre** de fichero y función, no por línea. Si cambias algo de esta zona, actualiza este fichero.

## Los cuatro sistemas

| Sistema | Servicio | Estado | Firmware | Documentación y cliente |
|---|---|---|---|---|
| Test por SysEx | `'T'` | activo con `TEST_SYSEX` (en master está apagado como `_TEST_SYSEX`) | `src/testSysex.h` (`tsx::sxHandler`, `tsx::service`, colas y máscaras) | `docs/desarrollo/testing-sysex.md`; protocolo en la cabecera de `testSysex.h`; cliente `scripts/ark_test.py` y los `scripts/test_*.py`, `stress_*.py`, `measure_*.py` |
| Control remoto | `'R'` (previsto) | **propuesta, sin implementar** | `src/remoteSysex.h` (previsto) | `docs/temas/control-remoto-sysex.md` |
| MIDI Thing / MidiThingy (módulo de Befaco) | protocolo propio | por MIDI2 (Serial7) | `src/MidiThingSysEx.*` (protocolo), `src/MidiThingParams.*`, `src/MidiThingUI.*` (pantalla `MIDI_THING_CONFIGURATOR`) | `docs/temas/midithing-sysex.md` (especificación del MIDI Thing) |

## Entrada

- `usbMIDI` solo admite **un** handler: `arkSysexHandler(data, length, complete)` (`main.cpp`) se lo pasa a cada sistema, y cada uno se queda con lo suyo por la cabecera. Se registra en `setup` con `usbMIDI.setHandleSystemExclusive`. Solo se compila con `TEST_SYSEX`.
- El handler corre desde `usbMIDI.read()` en `seq.mainCheck()`, es decir, en el `loop`. Los mensajes pueden llegar en trozos (`complete = false`).
- MIDI Thing: `MIDI2.setHandleSystemExclusive` → `mtClient.handleSysEx` (`hardwareInit`, `hardware.h`).

## Receta: comando nuevo en un sistema que ya existe

1. Número de comando nuevo en el `enum` del sistema, y su descripción en la cabecera del fichero (es la especificación).
2. En el handler, **solo guardar** lo recibido y marcar trabajo pendiente. Si hay que leer la SD, rehacer un device o tocar la UI, se hace después desde el `loop`, en el `service…` del sistema (como `meta::serviceLive`, o `reqCmd` para LIST/GET).
3. La respuesta, con el formato del sistema (`meta::sxReply`/`sxReplyData`: `<cmd | 0x40> <status> <texto>`).
4. El cliente (web, `ark_test.py`) y su documentación.

## Trampas

- **Nada pesado dentro del handler**: corre en mitad de `mainCheck` y retrasa el secuenciador. Leer la SD o reconstruir un device va al `service…` del `loop`.
- **Con `TEST_SYSEX` apagado el firmware tiene que quedar igual**: los enganches del test fuera de `testSysex.h` van con `#ifdef TEST_SYSEX`. Tras tocarlos, compilar sin `TEST_SYSEX` y comparar el `.hex` con el de la rama base (hasta ahora salía idéntico byte a byte).
- **Test por la UI**: el test monta y actúa con botones, encoders y clock simulados, por el mismo camino que un dedo. Por SysEx directo solo van las **lecturas**.
- **Control remoto**: tiene que estar siempre, también en las versiones públicas, así que no puede depender de `TEST_SYSEX` como hoy `arkSysexHandler`.
- **Bytes de 7 bits**: los datos de SysEx no pueden llevar el bit alto. Los números van en `lo7`/`hi7` y los textos en ASCII.
