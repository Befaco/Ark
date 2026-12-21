# Testear el Ark por SysEx

Roadmap para comprobar cambios del firmware desde el ordenador. Es un **check puramente técnico**: que lo implementado hace lo que debe y que nada se ha roto. Si el sonido es bueno o una función es cómoda lo deciden Mangu y los betatesters.

- Firmware: `src/testSysex.h`, activo con `#define TEST_SYSEX` en `main.cpp`.
- Cliente: `scripts/ark_test.py`, como línea de comandos o como librería (`from ark_test import Ark`).
- Protocolo detallado: la cabecera de `src/testSysex.h`.

## Cómo probar una función nueva

1. **Leer el diff** de la rama y sacar la lista de comportamientos, incluidos los casos límite.
2. **Confirmar con Mangu** lo que el código no deja claro: qué debe pasar, no solo qué hace.
3. **Crear una rama temporal** desde la que tenga el sistema de test y mergear ahí la rama a probar. No subirla; borrarla al acabar. Los arreglos van a la rama original, no a la temporal.
4. **Decidir qué lecturas faltan** y añadirlas en `test-sysex`, para no perderlas con la temporal.
5. **Escribir los escenarios** (ver plantilla) y añadirlos al catálogo.
6. **Flashear y ejecutar.** Mangu no toca el Ark mientras corren las pruebas.
7. **Informar** de cada escenario con lo esperado y lo obtenido. Lo no comprobado se dice.

## Reglas

- **Montar y actuar por la UI.** Proyecto, devices, notas, p-locks, modos de lane, mutes: con botones y encoders simulados, por el mismo camino que un dedo. Por SysEx directo solo van las **lecturas**.
- **Una función por acción** (`crear_device()`, `poner_plock()`…) que, tras cada paso, compruebe menú y datos. Un fallo debe decir "no llegué al menú de device", no "el mute está mal". Si cambia un menú, solo se toca esa función.
- **Avanzar step a step con el clock simulado**, no a tiempo real, y leer el valor tras cada pulso.
- **Comprobar resultados, no detalles internos.** Mejor mirar el valor del parámetro que una variable privada de la implementación: el test sobrevive a un refactor y compila sin la rama probada.
- **Cada escenario parte de un estado conocido**: proyecto nuevo o stop + play desde el inicio.
- **Nunca guardar sobre un proyecto real.** Los proyectos de test viven en RAM y se pierde lo no guardado al crearlos, así que avisar antes si puede haber trabajo sin guardar.
- **Con `TEST_SYSEX` apagado el firmware debe quedar igual.** Tras tocar enganches fuera de `testSysex.h`, compilar sin `TEST_SYSEX` y comparar el `.hex` con el de la rama base (hasta ahora, idéntico byte a byte).

## Qué se puede simular

| Qué | Cómo | Vía en el firmware |
|---|---|---|
| Botones del core (TEMPO…PREV, clicks de encoder) | `press`, `release`, `tap <ms>` | máscara tras `readCoreButt()` |
| Botones del controller (SHIFT, STEP, GRID 1-16…) | igual | cola de `readController()` |
| Encoders del controller (NOTE, LENGTH, VELOCITY, CHANCE) | `enc <pasos> <ms>` | cola de `readController()` |
| Encoders del core (ENC_CORE_3/4, VALUE, SELECT) | igual; menos de 70 ms entre pasos acelera | contador de cuadratura |
| Clock eurorack | `clock <n> <ms> [ancho]`, `clock_bpm()`, `pulses()` | `readClockIn()` |
| Reset eurorack | `resetin high`, `low`, `pulse <ms>` | `readResetIn()` |

Un long press es un `tap` largo: lo mide el firmware, sin el jitter del USB. `reset` suelta todo lo simulado.

El firmware no tiene comandos para crear proyectos, devices, notas o p-locks: a propósito, todo eso se hace por la UI.

## Qué se puede leer

- `state`: menú (`menu`, `ctl`, `cur`), `special`, track, patrón, part, page, `uiSelect`, mensaje, play, origen del clock, tempo, nivel de clock y reset, device, FX, botones pulsados, `busy`, steps seleccionados (`steps`), steps pulsados (`ksr`, keyStepRef), `a2a` (apply2All) y banco (`bank`).
- `screen`: qué función de `displayUI()` pinta la pantalla. El script lee el `switch` de `tft.h`. Los pop-ups no se detectan. El contenido de la TFT no se lee, a propósito.
- `track(t)`: `mute`, `solo`, `mem`, `upd` (mutes pendientes), `sync` (`synchMutes`), `fill`, `pos`, `patt`, `size`, `laned`.
- `lanes(t)`: de cada lane activo, parámetro, modo (1 = THIS_PATTERN, 2 = THIS_STEPS) y valor actual en `trkScn`.
- `sys(reset_max)`: CPU y CPU máxima, memoria de audio (actual, máxima, total), temperatura, `lastProject` (0 si la última carga falló) y heap libre (cima de RAM2, no la memoria libre real). `reset_max` pone a cero los máximos tras leer.
- `times(reset)`: tiempos en µs del pintado de la pantalla (`paintavg`, `paintmax`, `paints`: `printHeader` + `displayUI` + arranque del envío a la TFT, en el `loop`) y de la vuelta del loop (`loopavg`, `loopmax`, `loops`, `over` = vueltas de más de 1400 µs). Con el reloj de ciclos y las interrupciones de audio dentro. Las vueltas que contestan un SysEx no cuentan. `parts`, `partavg`, `partmax`: una parte del frame, entre `tsx::partBegin()` y `tsx::partEnd()` (ahora, alrededor de `printWavetableView()` en `tft.h`). Script: `scripts/measure_tft.py` (ver `coste-devices.md`).
- `crash(clear)`: el último fallo grave guardado por el Teensy (`CrashReport`): dirección, `cfsr`, `hfsr`, `bfar`, `mmfar`. Sobrevive a un reinicio, no a un apagado. Con `firmware.elf` de la misma compilación, `addr2line` da la función.
- `routing(clear)`: matriz de ruteo, con el formato de antes de `EXTRA.DAT` (el firmware lo traduce de `ext.mixOuts` y `ext.CROuts`, así los scripts no cambian). `outs` (prj.trackOuts con los buses como códigos 33-40), `route` (0x40 y los bits de las rutas internas de los buses), `on` (buses encendidos), `dev` y `trig` de las 16 pistas, `clk` y `rst` (destino del clock y el reset), `map` (fuente de cada salida de gate: 0-15 gates, 16 = jack R, 17 = jack C; en `trig`, 17 y 18), `seen` (salidas de gate que se han activado desde el último `clear`), `legacy` (Mixer Mode antiguo convertido al cargar, -1 si no), `cur` (cursor de la matriz) y `ask` (pregunta abierta).
- `wiring()`: conexiones de audio reales, para comprobar que siguen a los datos de la matriz. `w` (qué está conectado a cada salida física: `-`, `B<n>` salida n del masterMixer, `T<t>L`/`T<t>R` track por su vca, `C<t>` CV directo), `g` (si cada track entra con ganancia al MIX o al SUB, por canal; el mixer de un track se aplica al tocar una nota, antes vale 0), `fx` (reverb y delay internos conectados), `ret` (retornos), `st`, `cv`, `dv` (máscaras de estéreo, CV y device con salida), `s2m` (el mixer suma el bus SUB al master después del compresor y antes del limitador: SUB va al MIX).
- `devices()`, `project()`, `master_lanes()`: device, FX y salida de las 16 pistas; número, nombre, tempo, `fv`, modo del mixer, reverb, patrón y part del proyecto; lanes del master track.

Los nombres (`controls`, `mainMenuID`, `parameters`, `devices`, `clockSources`) los lee el script de los enums del código.

**Aún no disponible:** inyectar MIDI (notas, CC, clock), leer valores por step, `liveParam`, salida del LFO. Se añaden como comandos nuevos cuando una prueba los necesite.

## Uso

Con el firmware de test flasheado y el puerto MIDI libre (en Windows solo lo puede abrir un programa: cerrar el DAW):

```bash
python scripts/ark_test.py ping
```

```bash
python scripts/ark_test.py state
```

```bash
python scripts/ark_test.py tap BUTT_PATTERN 800
```

Como librería:

```python
from ark_test import Ark
with Ark() as ark:
    ark.tap("BUTT_DEVICE")
    ark.wait_idle()
    assert ark.state()["menu"] == ...
```

`wait_idle()` espera a que acabe todo lo programado; hay que llamarlo antes de comprobar nada. Si se ejecuta con la salida redirigida, usar `python -u` para no perderla si algo falla.

### Tests de estrés y lectura de proyectos

`TEST_SYSEX` está en master, desactivado (`#define _TEST_SYSEX` en `main.cpp`): quitar el guion bajo solo para probar.

- `scripts/stress_projects.py`: carga proyectos por la interfaz (PROJECT > LOAD, clic, YES), los deja sonar y anota CPU, memoria, temperatura y heap. Si una carga falla vuelve al primero; una carpeta que no existe se salta. Si el Ark se reinicia, vuelve a abrir el puerto MIDI (Windows lo crea de nuevo) y lee el crash. Opciones: `--first/--last`, `--rounds`, `--random --seed --loads`, `--sequence 49,59`, `--play`, `--csv`.
- `scripts/stress_reverb.py`: con el secuenciador en marcha, cambia sin parar el tipo de reverb en MIXER CONFIG (y con `--mixer`, el modo del mixer).
- `scripts/inspect_project.py [proyectos]`: carga cada proyecto y lista devices, FX, salidas y lanes de cada pista y del master.
- El encoder acelera con menos de 70 ms entre pasos: los scripts usan 100 ms para mover cursores.

## Plantilla de escenario

```
### Nombre
Parte de: estado inicial
Pasos: acciones por UI, con el step exacto
Esperado: valor concreto y en qué momento
Fuera de alcance: lo que se comprueba de oído o no se comprueba
```

## Catálogo de escenarios

### Mute (`mute-extra-functions`)

**Ejecutado el 2026-11-09 en el Ark: 56 de 56 comprobaciones correctas**, todos los escenarios. Script: `python -u scripts/test_mute.py --setup` (monta el proyecto en RAM por la UI; el escenario 7 necesita el Ark recién arrancado, con el clock sin definir). Fuente: `applyModLanes()` en `modLanes.h`.

**Release de las teclas del grid (issue #248).** `python -u scripts/test_grid_release.py`, con el secuenciador parado: step mantenido y soltado en MUTE o con SHIFT, TRACK soltado antes que la tecla (`apply2All`), mute temporal, FILL al pasar a MUTE y un toque normal en STEP. Ejecutado el 2026-11-18 en el Ark: 20 de 20.

**Pegar un track con p-locks (issue #247).** `python -u scripts/test_paste_track.py` (crea un proyecto nuevo en RAM; clock por pulsos simulados): pegar con otro patrón en cola va al de la cola, y pegar en el patrón que suena carga sus lanes (`laneFlags`, el campo `flag` de LANES) y suelta el p-lock del parámetro anterior. Ejecutado el 2026-11-18 en el Ark: 11 de 11.

Montaje: track 1 con device con VCA, 16 steps con notas; lane A THIS_PATTERN en un parámetro del device, con p-locks en steps 5, 9 y 13 (valores distintos entre sí y del de la escena); lane B THIS_STEPS en otro parámetro, con p-lock en el step 5. Steps numerados desde 1; `pos` empieza en 0.

| # | Escenario | Esperado |
|---|---|---|
| 0 | Sin mute, step a step | Un pulso = un step; A cambia en 5, 9 y 13 |
| 1 | Mute antes del 5, llegar al 7 | A sigue en el valor de la escena |
| 2 | MUTE + pista en el 7, un pulso más | A toma el valor del step 5 en el step 8, no antes |
| 3 | En mute pasando por 5 y 9, desmutear en el 11 | Gana el del step 9 |
| 4 | Desmutear justo antes del 13 | Gana el p-lock propio del 13 |
| 5 | Lane B, en mute en el 5, desmutear | B no se recupera |
| 6 | Cambiar de patrón en mute | Los guardados se descartan |
| 7 | Stop y play desde el inicio en mute | Se descartan |
| 8 | Fill en mute | Aplica p-locks y consume los guardados |
| 9 | Desmutear sin mantener MUTE (`sync=1`) | No cambia hasta el fin de patrón, luego aplica |

Sin confirmar con Mangu: que el p-lock se aplique en el siguiente step y no al instante (2). En el 9, el mute se quita al acabar el patrón pero lo guardado se aplica un step después (step 2). El consumo de los guardados por el fill (8) no se distingue por sus efectos; sí se comprueba que el fill aplica los p-locks.

De oído: corte de RAW OSC y COMPLEX en mute (con slew). Para otra tanda: LFO congelado, CV Recorder sin grabar y MIDI CC sin enviar.

### Matriz de ruteo (`ui-improvements`)

`python3 -u scripts/test_routing.py` (proyecto nuevo en RAM; clock por pulsos simulados). Con `--legacy 1-20` además carga esos proyectos y comprueba la conversión del Mixer Mode antiguo, sin guardar nada. **Ejecutado el 2026-11-19 en el Ark: 60 de 60 en los escenarios y 27 de 27 en la conversión (P1-P9).**

| # | Escenario | Esperado |
|---|---|---|
| 0 | Proyecto nuevo | MIX en 7-8, AUX1 y AUX2 al MIX, SUB apagado; G01-G08 en las gates 1-8; CLK en C y RST en R |
| 1 | PROJECT + GLOBAL, clic | PROJECT CONFIG con Routing en la primera línea; abre la matriz en CH01, columna M |
| 2 | G01 a la gate 3 (de G03): NO y YES | NO no cambia; YES deja G01 en la 3 y G03 sin gate |
| 3-4 | Clic en celda encendida; gate libre | Quita la salida; en una libre no pregunta |
| 5-6 | CLK a la gate 8 (de G08), con clock | G08 sin gate; los pulsos salen por la gate 8 y no por C |
| 7-8 | G03 al jack C; CLK de vuelta a C | Pregunta OVERWRITE CLOCK OUT; los pulsos vuelven a C |
| 9 | CLK sin salida | Ni C ni las gates se activan |
| 10 | RST a la gate 1 y de vuelta | El jack R queda libre y luego recupera el reset |
| 11 | CH01 a S con SUB apagado | Pregunta SUBMIX IS NOT ROUTED; con YES, SUB al MIX y CH01 al SUB |
| 12 | CH01 a la salida 1, CH02 encima | Pregunta OVERWRITE OUTPUT; CH01 vuelve al mixer |
| 13 | Quitar el MIX de 7-8, M desde CH03 | Cascada: todo apagado; MIXER IS OFF con YES lo pone en 7-8 |
| 14-15 | PREV/NEXT, encoder, entrar desde fuera | Orden T01…MIX, G01…RST; el track sigue a la fila |

**Casos raros y clics al azar:** `python3 -u scripts/test_routing_stress.py` (`--fuzz N --seed S`, `--only-fuzz`, `--with-device`). Monta T1 mono (KICK), T2 y T5 estéreo (SUPER SAW, PAD), T3 CV (V/OCT) y T4 mono, les pone notas y, tras cada paso, comprueba que los datos son coherentes (sin salidas repetidas, R con su L, un destino por bus, buses encendidos según sus rutas, gates) y que `wiring()` sigue a los datos (conexiones de las salidas, ganancias hacia MIX/SUB, reverb/delay internos, retornos). Escenarios: mono sobre la R de un estéreo y al revés, clic en la L y la R de una pareja, estéreo en la 8 con el MIX en 7-8, MIX en mono, cadena AUX2 → SUB → salidas, SUB al MIX, AUX1 fuera (reverb interna apagada), SUB sin ruta, cambio de device estéreo → mono, quitar el device, CV en una salida de audio, celdas que no existen. **Ejecutado el 2026-11-19 en el Ark tras los arreglos: 61 de 61 en los escenarios y 255 de 255 en 250 clics al azar (semilla 1, todos los tracks).**

Encontrado y corregido con este test: pisar la R de un bus lo apagaba entero (ahora queda mono por su L, como un track); un bus que perdía una salida seguía conectado a ella; al cambiar a un device mono quedaba reservada su R, y al quitar el device, sus salidas; `applyMixerParams` leía `trackOuts[8]` con un estéreo mono en la 8. Decidido: un estéreo en una sola salida saca solo su L; un track sin device (o solo MIDI) tiene sus celdas de CV/AUDIO muy tenues y, al pinchar una, pregunta "No device. / Select device?": con YES abre la lista de devices y, al elegir uno, vuelve a la matriz y hace el clic en esa celda (escenario Q). Salir de la lista sin elegir lo olvida. **Tras este cambio: 289 de 289 (escenarios, Q y 200 clics al azar, semilla 3) y 61 de 61 en `test_routing.py`.**

Sin cubrir: la conversión de OFF, GROUP y SEND2 (en la SD de prueba solo había ON y SEND1, y desde la UI ya no se puede elegir Mixer Mode), guardar y cargar rutas nuevas (habría que guardar un proyecto), el undo, el reset por salida de gate con el secuenciador en marcha y cómo se ve la pantalla.

## Notas prácticas

- **Clock:** con `prj.clockInSelect = 3` (el de un proyecto nuevo), `clockInSettings = 1`, que en teoría es un pulso por step. Validado con el escenario 0. El primer pulso arranca el secuenciador con `CLOCK_EXTERNAL`. PLAY con clock externo solo pausa: `clockSource` no vuelve a `CLOCK_UNDEF`.
- **`menu` es el item seleccionado**, no la página: al entrar en TRACK_MENU sale `EUCLIDEAN`.
- **`synchMutes` es un ajuste guardado en EEPROM**: leerlo (`sync`) antes de suponer cómo se comporta el mute.
- **Flashear reinicia el Ark.** Si un test está corriendo, sus lecturas dejan de valer. Tras un proyecto de prueba, el arranque puede no traer el último proyecto: se carga a mano desde LOAD_PROJECT.
- **Ark colgado:** deja de contestar a `ping`, y `pio run -t upload` se queda esperando porque no atiende el reinicio. Hay que apagarlo y encenderlo.
- **`python-rtmidi`** no tiene build para Python 3.13 en Windows; el script usa `winmm` directamente.

## Incidencias abiertas

- **Crash en la reverb plate al cargar proyectos (corregido 2026-11-17, falta comprobar a mano la salida de los devices CV).** Aplicado el arreglo de abajo en `voice.h`: con LFO, CV Recorder, V/Oct y Envelope creados, 800 cambios de reverb (`--min-ms 20 --max-ms 200 --mixer`) sin fallo; antes caía al primero. Pendiente: comprobar que esos devices siguen modulando sin salida física asignada. Historial: Con `stress_projects.py` el Ark se reinicia a veces al cargar; se reproduce alternando P49 (reverb Sc) y P59 (reverb Plate): `--sequence 49,59` cae hacia la 9.ª vuelta. Siempre en `AudioEffectPlateReverb::update()`, con un puntero de sus buffers pisado: `lp_dly3_buf` = 0x326cec36 (un float) una vez y `lp_dly4_buf` = NULL otra. La plate es la víctima: algo escribe en su memoria. El destructor de la plate y el reproductor de la SD (`AudioPlaySdResmp`, `detach()` antes de liberar) están bien. Al cargar se crean los devices y luego la reverb, que queda detrás en el heap.

  **Causa encontrada (2026-11-17), sin corregir todavía.** Los constructores de `CvRecorder`, `LfoDev` y `Voct` (`voice.h`) llaman a `dc.setAllClansActive(true)`, que es **estático**: desde que se crea uno de esos devices, y hasta apagar, la interrupción de audio hace `update()` de todos los objetos sin conectar. El constructor base `AudioStream` mete el objeto en la lista de clanes y vuelve a habilitar la interrupción antes de que corra el constructor de la clase hija (lo avisa el comentario de `allClansActive` en `AudioStream.cpp`). El de la plate tarda (reserva y pone a cero 18 buffers, ~150 KB), así que un bloque de audio cae dentro con facilidad y `update()` corre con los punteros a medio asignar. La plate nueva ocupa la memoria de la Sc recién borrada: `lp_dly3_buf` y `lp_dly4_buf` (offsets 0x9C y 0xA0, los últimos que asigna el constructor) coinciden con `comb_filter_[0]` y `[1]` de la Sc, que son floats pequeños o 0. De ahí el "float" y el NULL de los informes: no hay nadie escribiendo en la plate, es memoria vieja.

  Comprobado en otra unidad: P08 (PAD y NOISE_SYNTH) aguanta 300 cambios con y sin `--mixer`; tras añadir un LFO_DEVICE en la pista 16, cae al primer cambio en `AudioEffectPlateReverb::update()`, cfsr 0x82. El modo del mixer no influye. Por eso dependía del proyecto: hace falta haber creado un LFO, CV Recorder o V/Oct desde el arranque.

  Arreglo propuesto: `dc.setClanActive(true)` (como ya hace `Envelope`) en los tres constructores. Ojo: cambia el comportamiento en unidades en la calle; hoy, con uno de esos devices creado, cualquier objeto de audio sin conectar se actualiza, y puede haber algo que dependa de ello sin saberlo. La misma carrera afecta a cualquier `new` de un device mientras `allClansActive` está activo.

- **Cortes de USB (resuelto, 2026-11-09).** Tras enviar consultas seguidas, el Ark dejaba de contestar por USB aunque el panel seguía funcionando; a veces Windows dejaba de reconocerlo y había que apagarlo. Haciendo lo mismo a mano no ocurría, y el cable no influía. Causa probable: `testSysex.h` respondía dentro del `usbMIDI.read()` del secuenciador y con `send_now` en cada mensaje. Ahora guarda el mensaje y lo atiende desde `loop()`, sin `send_now`: aguantó 986 consultas en 20 s y una batería completa. No se aisló cuál de los dos cambios lo arregla.
