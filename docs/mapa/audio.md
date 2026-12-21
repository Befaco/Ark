# Mapa: audio, mixer y conexiones

El motor de audio, el `masterMixer`, los buses (MIX, SUB, envíos de reverb y delay), la dinámica del master y las salidas físicas. Cómo se crea y conecta cada device está en `devices.md`. Se cita por **nombre** de fichero y función, no por línea. Si cambias algo de esta zona, actualiza este fichero.

## Modelo en una frase

Cada track entra en el `masterMixer` (L en el canal `t`, R en `t + 20`). El mixer reparte cada canal a 4 buses con su ganancia: MIX (0), AUX1 = envío de reverb (1), AUX2 = envío de delay (2) y SUB (3). La salida `bus * 2 + R` de cada bus va a una salida física, al MIX o al SUB, según la **matriz de ruteo**. Un track también puede ir directo a una salida física, por su `vca`.

## Base del motor

| Qué | Dónde |
|---|---|
| Librería de audio: fork "dynamic-updates" de h4yn0nnym0u5e con cambios propios (conexiones en tiempo de ejecución). Los objetos propios van aquí | `lib/Audio` |
| Core de Teensy parcheado: `AudioStream.*` (bloque de **64** muestras, clanes, `getCallBackStatus`), `MassStorageDriver.cpp` | `framework-patches/`; los copia `scripts/patch_framework.py` antes de cada build |
| Memoria de audio: `initAudio` reserva `TUKRA_AUDIO_MEMORY` (250) bloques en RAM1, no con `AudioMemory()` | `audioElements.h` |
| Estado del callback en el `loop`: `AUDIO_CALLBACK_DONE` (CV, macros, `continuousMod`), `AUDIO_OVERLOAD` (aviso "CPU OVERLOAD") | `main.cpp` |
| Clanes: un objeto sin conexiones no se actualiza. `setClanActive(true)` activa solo su clan; `setAllClansActive` es global | `AudioStream.h` parcheado |
| `-fcheck-new`: `new` devuelve NULL sin heap; por eso los `new` de devices, FX y reverb comprueban NULL | `platformio.ini` |

## Mixer y buses

| Qué | Dónde |
|---|---|
| `FloatMixerStereo masterMixer(38)`: buses en float, slew de ganancias por bloque, compresor y limitador en MIX | `lib/Audio/newFloatMixer.h`; objeto en `audioElements.h` |
| Canales de entrada: 0-15 tracks (L/mono), 16-17 retorno de reverb, 18-19 retorno de delay, 20-35 tracks R, 36-37 preview de samples (`samPreview`) | `audioElements.h`, `initAudio` |
| Ganancia de un canal a un bus: `masterMixer.setGain(canal, bus, g)`; pan: `masterMixer.pan(canal, -1..1)` | `newFloatMixer.h` |
| Volumen, pan y envíos de un track: `applyMixerParams(t, onlyIfChanged)`. Calcula con `calcMod` (modulación y p-locks), lo apunta en `liveParam[t][12..15]` y va al mixer o al `vca` si tiene salida propia | `UI.h` |
| CONT del mixer: `continuousMod` llama a `applyMixerParams(t, true)` una vez por bloque | `UI.h` |
| Enum de buses `routeBus` (`BUS_MIX`, `BUS_AUX1`, `BUS_AUX2`, `BUS_SUB`), en el mismo orden que los buses del mixer | `tukraEnums.h` |
| Destinos de los buses: `ext.mixOuts` (EXTRA.DAT), con `busDest`/`busRight` (valores `MixOuts`: OFF, salida 1-8, MASTER, GROUP); consultas `busOut`, `busAtOut`, `busOn`, `fxInternal` | `audioElements.h`, `seqData.h` |
| Aplicar las rutas: `connectMasterMixer` (salidas de los buses, reverb y delay internos, retornos, SUB al MIX, `setReverbType`) | `audioElements.h` |
| Retornos: `applyFxReturns` (al MIX o al SUB según la ruta del AUX); niveles del master: `applyMixerLevels` | `audioElements.h` |
| Reverb: `reverb` (`AudioEffectReverbBase*`: Plate, SC, FDN o None), `setReverbType` la crea solo si cambia; `preDelay[2]`; params con `applyFxParams` | `audioElements.h` |
| Delay: `delayExt1/2` (`AudioEffectDelayXfadeExt`, buffer en PSRAM, 2 s), `feedBackMix[2]`, `delayFilterL/R`; normal o ping-pong con `setDelayMode` (`prj.fv` bit 1); parado si no se usa (`setDelayRunning`); tiempo en steps o en ms (`prj.fv` bit 5, `delayTimeConvert`) | `audioElements.h` |
| Compresor y limitador del master: `applyMasterDynamics` (de `prj`), página 2 en `ext.comp2` (`compMix`, `compSc`, `compMakeup`, `compScHp`; sidechain con `applyCompSidechain`; HP del detector a pasos fijos (`compScHpTable`: OFF, 30 a 500 Hz) con `applyCompScHp` → `masterMixer.setCompressorScHp`, biquad de 12 dB/oct antes de `|x|`, también con el propio master como fuente). Limiter Gain está en MIXER SETTINGS | `audioElements.h` |
| Pantallas: `printMixer`, `printDynamics`, `printHorizontalVu`; VU con `vuMeter[2]` y los picos del mixer (`getBusPeakL/R`, `getChannelPeak`) | `tft.h` |

## Salidas físicas

| Qué | Dónde |
|---|---|
| `AudioOutputI2SOct i2s_oct1`: 8 salidas | `audioElements.h` |
| Track a una salida: `chan[t].deviceOut` (0 mixer, 1-8 salida, 9 SUB). Dueño de cada salida: `prj.trackOuts[o]` (`t+1` = su L o mono, `t+1+16` = su R) | `seqData.h` |
| Cables: `vcaInCord[o]` (device → `vca[o]`, volumen con slew) y `outCord[o]` (`vca` o bus → `i2s_oct1`). Los CV van directos, sin `vca` | `audioElements.h`, `connectDevice` |
| `outWired[o]`: qué conectó `connectMasterMixer` (128 + salida del bus, 0 libre, 254 otra cosa). Quien toque `outCord` fuera de ahí pone 254 | `audioElements.h` |
| Cambios de ruta desde la matriz: `routeTrackToOuts`, `routeTrackToBus`, `routeBusToOuts`, `routeBusInternal`, `takeOutputs`/`releaseOutput`, `freeTrackOuts`, `trackOutsFollowDevice` | `audioElements.h` |
| Pantalla y UI de la matriz (audio y gates): `displayRouting`, `routingTurn`, `routingClick`, `routingAnswer`… (namespace propio) | `routingMatrix.h` |
| Proyectos sin EXTRA.DAT: `routingFromMixerMode(prj.masterMixerActive)` convierte el Mixer Mode antiguo (0-4) a rutas; `legacyMixerMode` hace lo contrario para PRJ.DAT | `audioElements.h` |

## Flujo

- **Al cambiar volumen, pan o envío:** `mainEdit` (MIXER) → escena → `applyMixerParams`. En cada step también lo llama `playSynth`, y en cada bloque `continuousMod` si hay CONT.
- **Al cambiar una ruta:** la matriz llama a `routeTrackToOuts`/`routeBusToOuts`… → `connectDevice` (track) y/o `connectMasterMixer` (buses). `connectMasterMixer` solo reconecta lo que cambia, porque cada reconexión puede cortar un bloque.
- **Reverb:** suena si AUX1 va al MIX o al SUB (`fxInternal`). Si AUX1 sale por una salida física, la reverb interna se apaga (`REVERB_OFF`) y el envío sale crudo. Lo mismo con el delay y AUX2.
- **SUB:** se suma al master **después** del compresor y antes del limitador (`setSubToMaster`). Lo que va al SUB no se comprime.

## Recetas

**Parámetro nuevo de mixer o FX del master** (p. ej. de delay o reverb):
1. Su id en `parameters` (`tukraEnums.h`) y su valor en `prj.fxParams` u otro campo de `prj`/`ext`.
2. `case` en `applyFxParams` (o la función que aplique), y aplicarlo también al cargar (`setReverbType` lo hace con los de la reverb).
3. UI: `mainEdit` y `printMasterToBuffer` (ver `ui.md`).
4. Si va en `prj`, cambia el formato del proyecto: ver "Trampas".

**Objeto de audio nuevo** (en un device o FX): en `lib/Audio`, con `update()` sin `FLASHMEM`, pensado para bloques de 64, intrínsecas DSP y tablas en vez de `sinf`/`powf` por muestra. Medir su coste (`scripts/measure_cost.py`).

## Trampas

- **Bloque de 64 muestras**, no 128. Está fijado en el `AudioStream.h` parcheado; no asumir 128 en ningún objeto.
- **Los parches del core se aplican en cada build** desde `framework-patches/`. Si se toca el core de Teensy en el framework, se pierde en el siguiente build: hay que tocar la copia de esa carpeta.
- **Clanes**: en el constructor de un device, `setClanActive(true)` del propio clan, nunca `setAllClansActive(true)`, que es global y actualiza objetos a medio construir (crash de la reverb plate).
- **Reconectar corta audio**: `connectMasterMixer` usa `outWired` y `wiredRev`/`wiredDel` para no rehacer lo que ya está. Mantener esa contabilidad si se añaden cables.
- **Canal R = canal L + 20** en el mixer (no + 16), pero en `deviceToMix`/`deviceToFx` el R es `t + MAX_TRACKS`. Son dos convenciones distintas.
- **`setReverbType` crea y borra la reverb**: corta la cola y puede quedarse sin RAM2 (pasa a `REVERB_OFF` con aviso, sin tocar el proyecto). Solo se rehace si cambia el tipo.
- **Formatos guardados**: las rutas van en EXTRA.DAT (`ext`), y se mantiene `prj.masterMixerActive` para firmwares anteriores. Cambiar `prj` o `ext` afecta a los proyectos de las unidades en la calle: hay que avisar y pensar la migración.
- **Ahorro**: 16 tracks y 250 bloques de audio. Un objeto o una conexión de más se nota. `AudioMemoryUsage()` cerca del máximo saca un aviso en la cabecera.
- **Preview de samples**: `samPreview` entra por los canales 36-37 y se para en `setMenu` al salir de las listas de samples. Su volumen lo guarda el propio mixer (`masterMixer.setPreviewVolume`/`getPreviewVolume`; `initAudio` lo pone en 0.5). En SAMPLES ON SD, SELECT SAMPLE y SAMPLE POOL lo cambian los dos encoders de la derecha (5-70 %, `processUI` antes de `isListScreen`) y se pinta con `drawPreviewVolume` (`tft.h`: altavoz y barra verde abajo a la derecha; esas listas tienen 5 filas, `SAMPLE_LIST_ROWS`). No se guarda.
