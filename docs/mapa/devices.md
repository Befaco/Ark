# Mapa: devices y FX

Qué tocar para trabajar con devices (voces) y FX del track. Se citan ficheros y funciones por **nombre**, no por línea. Si cambias algo de esta zona, actualiza este fichero.

## Modelo en una frase

Cada track tiene un device (`waves[t]`) y, opcionalmente, un FX (`wavesFx[t]`). Los dos son clases que heredan de `SynthVoice` (`src/voice.h`). `deviceConstructor` los crea y los conecta. El secuenciador les manda parámetros con `sendParam` y notas con `noteOn`/`noteOff`.

## Ficheros y piezas

| Qué | Dónde |
|---|---|
| Clase base `SynthVoice`, bits de `getInfo()` (`IS_*`, `NEEDS_*`…), params especiales (`slideTime__`, `tempo__`, `track__`, `output__`, `update__`, `mute__`, `reload__`) | `voice.h`, al principio |
| Clases de devices y FX (casi todas) | `voice.h`. Aparte: `MultiOsc` (`multiOsc.h`), el 303 (`acid.h`) |
| Objetos de audio propios | `lib/Audio`, nunca en `src/` |
| Enums `devices` y `devEffects`, listas `deviceList`/`devFxList`, tablas de nombres, params y máximos, `deviceMeta`/`fxMeta` | `audioElements.h` |
| Acceso a las tablas: `devParamName`, `devMaxVar`, `fxParamName`, `fxMaxVar`, `paramMaxFor`, `contModAllowed` | `audioElements.h` (no leer las tablas a pelo) |
| Crear y conectar: `deviceConstructor`, `connectToMixer`, `connectDevice` (salida física), `trackOutsFollowDevice` | `audioElements.h` |
| Valores por defecto al crear: `setDefParams`, `setDefFxParams` (llaman a `defParamSet`) | `audioElements.h` |
| Estado por track: `deviceInfo[t]`, `fxInfo[t]`, `stereo[t]`, `liveParam[t][16]` | `audioElements.h` |
| Mandar un param: `sendParam(t, p, val)` (p 0-7 device, 8-11 FX) | `audioElements.h`; todo param de pot pasa por aquí |
| Notas y params por step: `playSynth` | `sequencer.h` |
| `tempo__` (`NEEDS_TEMPO`) y `update__` (`NEEDS_UPDATE`, tic de 1..72) | `sequencer.h` |
| Escenas y `DIRECT_PLOCKS`: `updateScene`, `setScene` | `UI.h` |
| Formato de los valores en pantalla: `printDeviceParamToBuffer`, `printDevFxParamToBuffer` | `tft.h` (un `case` por device/FX) |
| Pantalla del device: `printDevice` (pantallas propias, p. ej. `printChordMidi`); lista: `printSelectDevice` | `tft.h` |
| Al elegir device/FX en la lista: `listAction` (llama a `deviceConstructor`, abre el menú de salida si `ASSIGN_OUTPUT`) | `UI.h` |
| Al cargar proyecto: `checkProjectIntegrity`, y luego `deviceConstructor(t, false, false)` | `sdFunctions.h` |
| Coste medido de CPU/RAM | `docs/desarrollo/coste-devices.md`, `docs/desarrollo/devices.csv`, `docs/desarrollo/fx.csv`, `scripts/measure_cost.py` |

## Flujo

1. **Crear:** `deviceConstructor(t, isNew, fxIsNew)` borra el FX y el device viejos y hace `new` según `chan[t].device`. Luego guarda `getInfo()` en `deviceInfo[t]`, crea el FX si lo hay y conecta device → FX → `masterMixer`. Después llama a `connectDevice` para la salida física. Si `isNew`, pone los valores por defecto; si no, recupera los de la escena. Al final ajusta los bits de CONT en `contModControl`.
   - Los CV (`IS_CV`) y los MIDI (`IS_MIDI_ONLY`) no van al mixer y no tienen FX.
   - Si falla el `new` (sin RAM), sale el aviso "No memory…" y el track se queda en `NO_DEVICE`.
2. **Por step:** `playSynth`:
   - calcula la modulación (`calcMod`) de los 8 params y los manda con `sendParam`, luego `waves[t]->noteOn`;
   - lo mismo con los 4 del FX y `wavesFx[t]->noteOn` (los FX reciben las notas de su propio track);
   - MIDI out: si `IS_CHORDS`, manda las notas de `getChord()`;
   - SIDE_CHAIN y GATER de **otros** tracks reciben `update__` con la velocity del track que escuchan.
3. **`DIRECT_PLOCKS`:** los params van a `setParam` al cambiar escena o p-lock, sin esperar al `noteOn` (`updateScene`, `setScene`, `modLanes.h`).
4. **CONT (modulación continua):** solo en los params cuyos bits devuelve `getConstModParams()`. Para el FX cuentan solo los 4 bits bajos. Más detalle en `docs/temas/modulacion-y-plocks.md`.

## Receta: device nuevo

Plantilla: copiar el último que se añadió (`POLY_GRAINS`, commit 0b083fa; antes `CHORD_MIDI`). Hacer `grep -n "POLY_GRAINS\|PolyGrains" src` enseña todos los sitios.

1. **Enum `devices`**: añadir **al final**. El número se guarda en los proyectos, así que nunca se inserta en medio.
2. **`MAX_DEVICES_2`** = último del enum + 1.
3. **`deviceList`**: posición en la lista, dentro de su categoría.
4. **`deviceMeta`**: `case` con categoría, nivel de RAM y CPU, y `caps` (`IS_STEREO`, `IS_CHORDS`). Si aún no está medido, ver "Coste" abajo.
5. **Tablas en orden del enum**: `deviceName`, `deviceNameLowercase` (14 caracteres), `deviceParamName` (8 etiquetas, `" "` si no se usa), `deviceMaxVar` (8 máximos).
6. **`deviceConstructor`**: `case X: waves[track_] = new MiDevice;`. Los samplers comprueban `maxWav[0]` y cargan su pool más abajo, en la misma función.
7. **Clase en `voice.h`**, `final : public SynthVoice`:
   - `getOutputStream` (y `getOutputStream2` si es estéreo; `audioNull` si no tiene audio);
   - `enum param_` (máximo 8), `setParam`, `noteOn`, `noteOff`, `isPlaying`;
   - `getInfo()` con sus bits; `defParamSet()` con los defaults y mods; `getConstModParams()` (un device nuevo empieza en CONT en esos params);
   - constructor, destructor y `defParamSet` en `FLASHMEM`; el destructor lleva `DEVICE_DESTRUCTOR`.
8. **`tft.h`**: un `case` en `printDeviceParamToBuffer`. Si quiere pantalla propia, se llama desde `printDevice`.
9. **Si es un sampler con pool en PSRAM**: `IS_PSRAM_SAMPLER` en `getInfo()`, y añadirlo a los `if` por nombre de `trackSamplePool` (`tft.h`), `listAction` (`UI.h`), `checkProjectIntegrity` (`sdFunctions.h`) y la carga del pool en `deviceConstructor`.
10. **Build** solo teensy41. **Coste**: medir y apuntarlo en `docs/desarrollo/coste-devices.md`/`devices.csv` y en los niveles de `deviceMeta`. Después, al changelog.

## Receta: FX nuevo

Igual que un device, pero con estas piezas:

- `devEffects` (al final), `MAX_DEV_FX_2`, `devFxList`, `fxMeta` (`MONO_TO_STEREO` si abre un device mono en estéreo).
- Tablas `devFxName`, `devFxNameLowercase`, `devFxParamName` (4), `devFxMaxVar` (4).
- `case` en el `switch` del FX dentro de `deviceConstructor`.
- La clase define también `getInputStream` (y `getInputStream2`). Normalmente es estéreo: L y R con su propia cadena.
- `case` en `printDevFxParamToBuffer` (`tft.h`). Plantilla reciente: `FREQ_SHIFT` (commit 5613d5c), o `Folder` como FX sencillo.
- Si necesita RAM grande que puede fallar, se hace como `FdnReverb::ready()`: se borra y se trata como un `new` fallido.

## Trampas

- **Números de enum**: se guardan en proyectos y en unidades en la calle. Añadir siempre al final.
- **Tablas en orden del enum**, la lista en orden visual: son dos órdenes distintos.
- **Leer nombres y máximos** con `devParamName`/`devMaxVar` (o los de FX), no con las tablas: el SD SAMPLER en reverse llama END a su START. Excepción: `checkProjectIntegrity` y los loaders viejos corren antes de crear los devices.
- **Sin param AMP** en devices nuevos: la velocity va al `noteOn`. ENVELOPE es la excepción.
- **Bloque de audio de 64 muestras**, no 128.
- **`setClanActive(true)`** del propio clan, nunca `setAllClansActive` en un constructor (crash de la reverb plate).
- **`NEEDS_NOTES`** se pone pero nadie lo lee. No confundirlo con el side-chain/gater, que va por `update__`.
- **Ahorro**: 16 tracks, así que los objetos tienen que ser baratos. Dar una estimación de CPU/RAM al diseñar.
- **`IS_RAW`** (suena sin notas): el mute corta su salida con `mute__` (`updateRawMute`).
- **`IS_CHORDS`** pone `followProjectScale = NO_SCALE` al crearlo.

- **FM**, en pantalla FOMO (FoMo en la lista; `FmSynth`, `voice.h`; DSP en `lib/Audio/synth_fm4`): 4 operadores en un solo objeto. MODE (0..63) son 16 posiciones por onda (los 8 algoritmos seguidos, cada uno sin y con LPG): `onda × 16 + posición × 2 + LPG` (se lee con `FmSynth::modeAlgorithm/modeWave/modeLpg`). Las ondas van en el orden SIN, HALF, ALT, SQR (`modeWave` las traduce al `Wave` del objeto). Las posiciones van de más armónico a más inarmónico: `modeAlgorithm` las traduce con su tabla `order` al algoritmo de la tabla del `.cpp` (que sigue en su orden); si se reordenan, cambia lo que significa un MODE guardado. En LPG el objeto filtra (`lowPassGate`, SVF en float con el corte según `getGain()²` de la envolvente y siguiendo a la nota al 50 % (sin cambio en el Do central)); la envolvente es la misma que en VCA, así que la nota se sostiene. La tabla `algorithms` del `.cpp` dice quién modula a quién, qué operadores suenan y de dónde sale la ratio de los operadores 2 a 4 (1, 2, o la ratio A o B de la pareja de RATIO); el operador 1 es la nota. RATIO (0..63) elige una pareja de `fmPairs` (`voice.h`, 64 valores con el centro en el 32 (`1:1`): del 33 al 63 lo musical (intervalos y acordes), de lo más redondo a lo menos; del 31 al 0 lo no musical, cada vez más estridente; si se reordenan o se insertan, cambia lo que significa un RATIO guardado; `FmPair.name` es el intervalo o acorde, si lo tiene; el popup de RATIO enseña solo el nombre si lo tiene (la parte musical) y, si no, `a:b`); ST DETUN (el parámetro `detune`) hace dos cosas (cuadrática la ratio B, cúbica el estéreo): desafina la ratio B hacia arriba, hasta un 3 % (medio semitono), y abre el estéreo (`setRatios` y `spread`). El device es estéreo (`IS_STEREO`, `ampEnvR`, `getOutputStream2`) y el objeto renderiza la voz dos veces, una `spread_` más aguda (izquierda) y otra más grave (derecha), hasta un 4 % a cada lado (unos 70 cents); el índice, la ganancia y el corte del LPG son comunes y solo la fase y el estado del filtro van por canal (el doble de CPU que en mono). La envolvente del índice (ataque M.ATTACK y caída M.DECAY) está dentro del objeto (una por bloque, con rampa). TIMBRE es índice y feedback en un solo control (las curvas, en `setParam`): el índice (con el tope más bajo en los algoritmos de cadena 1 a 4: 50 % y 60 %) llega al tope hacia el 70 % y el feedback (hasta 2,5 rad, cúbico) entra desde el 55 %; en los algoritmos sin moduladores el recorrido entero es feedback; la de volumen es un `AudioEffectExpEnvelope` y el oscilador no calcula nada mientras `isSilent()`. Un cambio de MODE con sonido se funde en `FADE_BLOCKS` bloques de bajada con el modo viejo y otros tantos de subida con el nuevo, en curva en S (`mode()` y `mode_next`/`mode_now`). El nivel de cada sonido sale de la tabla `levels` (medida en el Mac: todo hacia −5 dB sin pasar del peor pico de cada uno; en VCA se aplica en las portadoras y en LPG a la entrada del filtro; si se toca el filtro, las ondas o los algoritmos hay que volver a medirla). Las portadoras se promedian (sin clipping) y el índice baja cuando un modulador pasa de 2 kHz. La velocity multiplica el índice y el feedback (`bright`: del 40 % con velocity 0 al 100 % con 127, lineal), además del volumen y, en LPG, del corte. El popup de MODE lleva una nota musical en los algoritmos donde las dos ratios son portadoras (`FmSynth::modeMusical`: ahí RATIO es un intervalo).
- **Samplers que se paran solos**: el reproductor (`AudioPlaySdResmp`, `AudioPlayArrayResmp`, en `include/`) recibe su envolvente con `stopWhenSilent(&env)` y en su `update()` para cuando `AudioEffectExpEnvelope::isSilent()` (apagada o sustain a 0; en `lib/Audio`). Así no lee en silencio hasta el final del fichero o del loop. Lo usan el SD SAMPLER, el Sampler y el Slicer. Requisito: en `noteOn`, `env.noteOn()` antes de `playRaw`.
- **SD SAMPLER** (`samplePlayer`, `voice.h`): lee de la SD con `AudioPlaySdResmp`, un solo cabezal (el doble cabezal con crossfade está apagado: es arriesgado para la SD). El parámetro MODE (`modeType_`) se lee con `mode % 3` (one shot, gate, loop) y `mode >= REVERSE`. Reverse = velocidad negativa, del final a START (sin loop, el tope es `setLoopStart(start)` después de `playRaw`). Todo se aplica en `noteOn` (sentido, punto de inicio, loop). `updateEnv()` (FLASHMEM) usa DECAY como decay o como release; en one shot deja el release en 10 ms para la parada. Stop y mute: `stopSdOneShots(máscara)` (`audioElements.h`, desde `sequencer::stop()` y `recalcMute`) llama a `stopOneShot()`, que solo actúa en one shot (en gate y loop para el noteOff de `playSynth(t, false)`).

- **Samplers con pool en PSRAM**: llevan `IS_PSRAM_SAMPLER` en `getInfo()` (Sampler, Slicer, Granular, PolyGrains). El SD Sampler no lo lleva porque lee directamente de la SD. Para saber *si* un track tiene pool, mirar el bit. Para *llegar* al pool hace falta el cast a la clase concreta, y eso se hace por nombre en `trackSamplePool` (`tft.h`) y en la carga del pool de `deviceConstructor`. Para el pool de un track, usar `trackSamplePool` y no repetir los `if`. Hasta 2026-11-29 `trackPoolSlotLoaded` (`UI.h`) tenía su propia copia, a la que le faltaba `POLY_GRAINS`.
