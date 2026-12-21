# Mapa del código del Ark

Un fichero por zona, para ir directo al sitio cuando hay que implementar algo: qué hay en cada fichero, cómo fluye, recetas para lo habitual y trampas. Se lee este índice y luego solo la zona en la que se trabaja.

| Zona | Fichero | Para… |
|---|---|---|
| Devices y FX | [devices.md](devices.md) | añadir o tocar un device o un FX del track; `SynthVoice`, `deviceConstructor`, `playSynth` |
| Interfaz (entrada y menús) | [ui.md](ui.md) | botones, encoders, `processUI`, árbol de menús, `mainEdit`, mensajes, LEDs |
| Pantalla (TFT) | [tft.md](tft.md) | pintar una pantalla o un valor: `displayUI`, temas, fuentes, diálogos, coste del pintado |
| Audio y mixer | [audio.md](audio.md) | motor de audio, `masterMixer`, buses, reverb y delay, dinámica, salidas físicas y matriz de ruteo |
| Secuenciador | [secuenciador.md](secuenciador.md) | reloj, steps, notas, patrones y partes, LFO, p-locks |
| SysEx | [sysex.md](sysex.md) | los sistemas (test, control remoto previsto, MIDI Thing) |
| EEPROM y proyectos | [proyectos.md](proyectos.md) | qué se guarda y dónde, formatos, migraciones, unidades en la calle |

## Otros documentos

- `docs/hardware/`: esquemas en PDF del core (`ARK_CORE_V1a.pdf`) y del control (`ARK_Control_V1.pdf`).
- `docs/images/`: foto del Ark para el README.
- `.github/ISSUE_TEMPLATE/`: plantillas de issues (bug y feature request), traídas del repo de Befaco.
- `docs/temas/modulacion-y-plocks.md`: CONT/S&H, lanes y cómo aplica sus parámetros cada device.
- `docs/desarrollo/coste-devices.md`: CPU y RAM medidos.
- `docs/desarrollo/testing-sysex.md`: cómo se prueba el firmware por SysEx.
- `docs/desarrollo/politica.md`: principios, ramas, builds y la revisión de eficiencia que aplica el skill `ark-review`.

## Reglas comunes

- **Nombres, no líneas**: los mapas citan ficheros y funciones; las líneas cambian enseguida.
- **Si cambias una zona, actualiza su mapa** en el mismo commit. Un mapa viejo lleva al sitio equivocado.
- **Unidades en la calle**: enums de devices y FX, EEPROM, calibración y formatos de proyecto no se cambian sin avisar (ver `proyectos.md`).
- **Ahorro**: 16 tracks, bloque de audio de 64 muestras, RAM1 justa. Nada nuevo en el `loop`, pocas variables globales nuevas, `FLASHMEM` en lo que no es código caliente, tablas en PROGMEM.
- **Compilar solo `teensy41`** tras los cambios.
