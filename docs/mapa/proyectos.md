# Mapa: EEPROM, proyectos y ficheros en la SD

Lo que se guarda y cómo se carga: opciones y calibración en EEPROM, proyectos, presets de pista y otros ficheros de la SD. **Es la zona más delicada**, porque lo que se cambia aquí afecta a las unidades que ya están en la calle. Se cita por **nombre** de fichero y función, no por línea. Si cambias algo de esta zona, actualiza este fichero.

## EEPROM

| Qué | Dónde |
|---|---|
| Mapa de direcciones (comentado al principio del fichero): 0 magic `secNumber`; desde 4 el bloque de variables con checksum; 64 `lastProject`; 68 `VERSION_MAGIC_NUMBER`; 72 versión de firmware; 76 tema (+ bit 7 = sin negrita); 77 euclidiano por defecto; 78 MIDI Edit (`midiEdit`, sin versión: fuera de rango = NOTE) | `eepromManager.h` |
| Bloque de variables: tabla `eepromItems[]` (`quantizeRecord`, `midiPerform` (MIDI Perform: OFF o puerto y canal; desde la 109, en el byte del antiguo `useMidiToEdit`), `chordsMidiChannel` (Chords MIDI In: 1-16 cualquier puerto, 17-80 puerto y canal), `ledBright`, **`calibZero`, `calibPlusFive`** (calibración de las salidas CV), `cvInOffset`, `newSampleRate`, `cpuMode`…), con checksum de 1 byte al final | `eepromManager.h` |
| Leer y escribir: `initEeprom` (en `setup`; EEPROM virgen → guarda los valores por defecto), `loadEeprom` (comprueba el checksum **antes** de copiar: si falla, las globales se quedan con sus valores por defecto; si cuadra, acota los ajustes a los rangos de la UI), `saveEeprom`, `saveLastSavedProject` | `eepromManager.h` |
| Cuándo se guarda: al salir de GLOBAL CONFIG (`setMenu`) y con "Save Settings" (`saveEeprom`) | `UI.h`, `MenuSystem.h` |

**Añadir una opción a la EEPROM:**
- dentro del bloque: **no** sin una migración. Añadir algo a `eepromItems[]` mueve el checksum: en una unidad que ya tiene datos no cuadraría y `loadEeprom` descartaría todo el bloque, **calibración incluida**;
- **reutilizar un byte del bloque sin uso** (como `midiPerform` en el de `useMidiToEdit`, 109): en `migrateEeprom`, con la versión, poner el byte a su valor por defecto y corregir el checksum (`checksum − viejo + nuevo`): solo se escriben esos 2 bytes y la calibración no se toca;
- **fuera del bloque** (lo normal): una dirección propia libre (como `UI_THEME_ADDRESS`), que no mueve el checksum ni la calibración. Se registra en `migrateEeprom()` con la **última versión que no lo tenía**: si la EEPROM la guardó esa versión o una anterior, se escribe su valor por defecto y se actualiza la versión guardada (`FIRMWARE_VERSION_ADDRESS`). Hay que subir `firmwareVersion` con el ajuste nuevo. Si el byte tiene un rango corto, vale también validarlo al leer, sin versión (como `MIDI_EDIT_ADDRESS`: una EEPROM sin escribir tiene 0xFF, fuera de rango → valor por defecto). La versión guardada se lee con `eepromStoredVersion()`: 0 sin `VERSION_MAGIC` o con la serie antigua 160-179.

## Proyectos

| Qué | Dónde |
|---|---|
| Carpeta `PROJECTS/<n>/`: `PAT.DAT` (`pat`), `CHAN.DAT` (`chan`), `PRJ.DAT` (`prj`), `PRTS.DAT` (`part`), `FIRM.VER` (`firmwareVersion`), `EXTRA.DAT` (`ext`), `NAME.TXT`, `MIDI.mid` opcional | `sdFunctions.h` |
| Guardar: `saveProject` en dos fases, a prueba de cortes: escribe cada fichero entero como `X.TMP` (`NAME.TXT` el último), crea `COMMIT.TMP` (punto de no retorno) y `recoverProjectFolder()` sustituye cada original por su `.TMP`. Estructuras tal cual, con `AudioNoInterrupts`; antes pasa los macros a `ext` y calcula `prj.masterMixerActive` con `legacyMixerMode` | `sdFunctions.h` |
| Cargar: `loadProject` → `destroyer` (borra devices) → `recoverProjectFolder()` (remata o limpia un guardado cortado; también lo hace `readProjectName` si falta `NAME.TXT` y hay `COMMIT.TMP`) → lee los 4 `.DAT`, que tienen que tener **el tamaño exacto** o falla → `loadExtra` → `setProject(versión guardada)` | `sdFunctions.h` |
| `setProject`: `checkProjectIntegrity` (arregla valores y migra por versión), escalas, FX del master, `deviceConstructor` de los 16 tracks, reverb, rutas (`connectMasterMixer`), dinámica, macros, escena 0, primera parte | `sdFunctions.h` |
| Migraciones por versión: `checkProjectIntegrity(storedVersion)` (p. ej. `fix303FilterType` para proyectos anteriores a la 108; los 170-179 son la serie 1.7x, anterior a la renumeración a 1.00) | `sdFunctions.h` |
| Versión del firmware: `uint8_t firmwareVersion` | `main.cpp` |
| EXTRA.DAT: `struct extrArk` (macros, destino de clock/reset, rutas de los buses `mixOuts`, compresor página 2 `comp2`, `extra[8][4]` libre). Se lee **lo que haya** (`loadExtra`): un fichero más corto deja el resto por defecto | `seqData.h`, `sdFunctions.h` |
| Plantillas, borrar y nombres: `loadTemplate`, `deleteProject`, `readProjectName` | `sdFunctions.h` |
| Undo en RAM: `backupSystem` (se vacía al cargar) | `backUpSystem.h` |

## Otros ficheros de la SD

| Qué | Dónde |
|---|---|
| Presets de pista: `/CHANNELS/<nombre>.CHN` = `ChannelPresetHeader` (versión, track original, device) + `tukraChannel` entero; `saveChannelPreset`, `loadChannelPreset`, `listChannelPresets`, `remapChannelModSources` | `channelPresets.h` |
| Escalas: `loadScales`, `saveScales` | `sdFunctions.h` |
| Samples: `SAMPLES/<banco>/…`, tabla `audioTable` (PSRAM) con `saveAudioTable`/`verifyTableIntegrity`; pool por pista en `samplePoolManager.h`; gestor por USB | `sampleManagerUsb.h`, `samplePoolManager.h` (el gestor de samples es **solo web**: no se toca el firmware) |
| Copia de seguridad a USB: `backupToUSB`, `restoreFromUSB` | `backUpToUsb.h` |

## Trampas

- **Unidades en la calle**: cualquier cambio en `eepromItems[]`, en el mapa de la EEPROM o en el significado de la calibración cambia el comportamiento de aparatos ya vendidos. Siempre avisar antes.
- **Las estructuras van tal cual a la SD**: `tukraPattern`/`tukraTrack`/`tukraStep`, `tukraChannel`, `tukraProject` y `part`. Si cambia su **tamaño**, `loadProject` rechaza los proyectos guardados (comprueba el tamaño exacto). Si cambia el **orden o el significado** de un campo, se cargan pero mal.
- **Dónde poner un dato nuevo del proyecto**, de mejor a peor:
  1. un campo libre o en desuso que ya existe (bits libres de `prj.fv`, `ext.comp2[3]`, `ext.extra`). Ojo: `chan[t].mixOut` dice "EN DESUSO" pero lo usan el wavetable;
  2. **al final de `extrArk`** (EXTRA.DAT): los proyectos anteriores lo cargan con valores por defecto, y los firmwares anteriores lo ignoran;
  3. cambiar una estructura de PAT/CHAN/PRJ: hace falta migración, y los firmwares anteriores no podrán abrir el proyecto.
- **Si el significado de un valor cambia**, subir `firmwareVersion` y migrar en `checkProjectIntegrity` según `FIRM.VER` (ejemplo: el LP.BP.HP del 303 en la 108).
- **Compatibilidad hacia atrás de las rutas**: se sigue guardando `prj.masterMixerActive` (el Mixer Mode antiguo, con `legacyMixerMode`) para que un firmware anterior abra el proyecto con un sonido parecido.
- **Presets de pista**: guardan `tukraChannel` entero; si cambia su tamaño, los `.CHN` anteriores dejan de valer. `remapChannelModSources` adapta las fuentes de modulación al track de destino. `FILE_WRITE` añade al final, así que al guardar se borra antes el fichero anterior; hasta la 1.09 no se hacía, y un `.CHN` con varias copias seguidas se carga leyendo la última. Lo mismo con las escalas (`SCALES/SCL.DAT`, `saveScales`/`loadScales`).
- **Samples que cambian en la SD**: `saveAudioTable()` llama a `releaseSdPlayers()` (`audioElements.h`), que hace que el SD SAMPLER y el preview suelten su fichero (`AudioPlaySdResmp::forgetFile()`). La librería reutiliza el fichero abierto si el nombre coincide, así que sin esto seguirían leyendo uno borrado o sustituido. Todo lo que cambie samples tiene que terminar en `saveAudioTable()`. Restore from USB no la llama: al terminar recarga la tabla como al arrancar (`loadAudioTable()` + `verifyTableIntegrity()`) y llama a `releaseSdPlayers()`; lo cargado en la PSRAM se queda.
- **SD y audio**: los reproductores de SD (`AudioPlaySdResmp`) leen la tarjeta solo desde `AudioEventResponder::runPolled()`, al final del `loop()`, así que no chocan con otros accesos a la SD del código principal. Las llamadas a `disableResponse()`/`enableResponse()` están comentadas porque no hacían nada (2026-11-30). Si el `loop` se bloquea mucho rato (Computer Link, cargas largas), esos reproductores se quedan sin datos. Al guardar, `AudioNoInterrupts()`.
- **Lecturas de la SD por vuelta**: cada `runPolled()` atiende a un reproductor; el `loop()` hace dos por vuelta. Medido el 2026-12-01 con un contador temporal en el test por SysEx (las muestras que el audio pide sin estar leídas, el `fails` de `SdBufferCache` sumado de todos los reproductores; quitado después), 16 SD SAMPLER a 300 BPM: con dos, 15 % menos cortes y lecturas pendientes en el 41 % de las vueltas en vez del 60 %. Con tanta carga sigue habiendo cortes: el límite es la tarjeta, no la CPU (`AudioProcessorUsage()` no lo ve). Los buffers (`RESAMPLE_BUFFER_SAMPLE_SIZE` 1024 × `RESAMPLE_BUFFER_COUNT` 3, en `PlaySdResmp.h`) se eligieron probando: más grandes ahorran recargas pero retrasan el noteOn, que precarga los buffers antes de sonar.
- **Tarjeta lenta o dañada** (issue #289, 2026-12): el parche de `SdioTeensy.cpp` (`framework-patches/`, lo copia `patch_framework.py`) hace que una lectura FIFO atascada pida continuar a los 50 ms y se dé por fallida a los 100 ms, en vez de colgar el `loop` 1 s (el tempo se paraba y luego recuperaba los tics de golpe). En cada atasco llama a `sdioReadStall()` (weak en la librería, la de verdad en `main.cpp`): aviso "SD TOO SLOW" en la cabecera y `sdStallCount` (System Info, "SD slow reads"). Si aparece, la causa casi seguro es la tarjeta: cambiarla. El SD SAMPLER lee con `AudioPlaySdResmp` (`include/PlaySdResmp.h`, caché `SdBufferCache.h`: 3 buffers de 1024 muestras por player, rellenados por `AudioEventResponder::runPolled()` del `loop`). Una lectura fallida deja `buffer_size` = -1 y ese buffer no se usa; una muestra que no está en la caché suena a 0 y suma `fails` (por player, se reinicia en cada nota). Con `SD_PERF_STATS` (`main.cpp`, apagado como `_SD_PERF_STATS` desde 2026-12-14), System Info enseña en una línea "SD slow" (`sdStallCount`) y "cut" (`AudioPlaySdResmp::underruns`, experimental, 2026-12-14): bloques de audio en los que algún player tuvo un hueco (subió `fails`), todos los players juntos; lo suma `update()` en la interrupción de audio.
- **Los ids de menú no se guardan** en los proyectos (ver `ui.md`); los enums de devices y FX **sí** (ver `devices.md`).
