# Mapa: secuenciador

Reloj, avance de steps, notas, patrones, partes, escenas, LFO y p-locks. La modulación y los p-locks tienen su propio documento con más detalle: `docs/temas/modulacion-y-plocks.md`. Se cita por **nombre** de fichero y función, no por línea. Si cambias algo de esta zona, actualiza este fichero.

## Modelo en una frase

El objeto `seq` (`class sequencer`, `sequencer.h`) corre en el **main loop**: `mainCheck()` mira el reloj (interno, entrada de clock o MIDI) y en cada tic de 24 PPQN llama a `ticProcess()`. Esa función decide si toca avanzar un step (`go()`) y tocarlo (`grid()`), o solo un microstep (`microGrid()`). `grid()` calcula nota, velocity, length y probabilidades de cada track y llama a `playSynth()`, que manda params y `noteOn` al device y al MIDI.

## Datos

| Qué | Dónde |
|---|---|
| Patrones: `tukraPattern pat[MAX_PATTERNS + 1]` en **PSRAM** (EXTMEM). Cada uno tiene `trk[16]` (`tukraTrack`) y `master` (`masterTrack`: pista de acordes, lanes, tresillos, reset) | `seqData.h` |
| Step: `tukraStep` (`lanes[MAX_MOD_LANES]` p-locks, `dot` microtiming y marcas, `note`, `vel`, `leng`, `noteProb`/`velProb`/`lengProb` = 3 bits de prob + 5 de rango, `nChance`/`rChance`/`sChance` con el bit de ON en el último bit) | `seqData.h` |
| Track de un patrón: `tukraTrack` (steps, `del` = repeats/MIDI delay, `arp`, `paramId`/`laneMode` de los lanes, `size`, `div`, `playMode`, euclidiano `euclDens`/`euclRot`) | `seqData.h` |
| Canal (track del proyecto): `tukraChannel chan[16]` en **RAM2** (DMAMEM): `scn[16]` escenas (8 params de device, 4 de FX, 4 de mixer), `mod` (fuente y cantidad por param + `contModControl`), device, FX, salida, MIDI, LFO, escala, samples… | `seqData.h` |
| Proyecto: `tukraProject prj` (tempo, escalas, reverb/delay, dinámica, `fv` = bits de opciones…); extras en `extrArk ext` (EXTRA.DAT); partes en `part[MAX_PARTS + 1][66]` | `seqData.h` |
| Valores vivos por track: `trkScn[16][24]` (escena actual o lane encima); `trkScnLaned[t]`: bits de los que pisa un lane | `seqData.h` |
| Inicializar steps y ayudas de edición: `initStepData`, `editParam`… | `seqDataProcess.h` |

## Piezas del motor

| Qué | Dónde |
|---|---|
| Reloj: `mainCheck` (reset in, clock in, reloj interno con `timerMainInternal`/`ticMainRef`, lectura de MIDI y clock MIDI out) | `sequencer.h` |
| Tempo: `setTempo`, `tapTempo`, `tempoNudge`, `applyTempoX`/`tempoX*` (×2 / ÷2) | `sequencer.h` |
| Tics: `ticProcess` (24 por negra; tresillos, shuffle y recto), `tic72` (tic en un ciclo de 3 negras, para `update__`) | `sequencer.h` |
| Arranque y parada: `play`, `contPlay`, `stop`, `pause` (parada con clock externo: cierra notas sin volver al principio), `resetSeq`. `stop` aplica lo que esperaba al fin de patrón: mutes sincronizados y el patrón elegido a mano (no el siguiente de una parte); CONTINUE sigue en el mismo step. Al pulsar PLAY se cierran antes los previews del grid (teclas pulsadas en STEP_ON con el secuenciador parado: `keyStepRef` + `gridKey[k].menu`) | `sequencer.h`, `UI.h` (`case BUTT_PLAY`) |
| Avance: `go` (tareas pendientes `todoList`, cambio de patrón o parte, `advanceStep` por track según `playMode`); `advanceMasterTrack`. Al entrar un patrón en un track (`go`, `setPart`): `fillFlags` y `endSlideIfEmpty` (corta un slide que espera nota si el patrón nuevo está vacío) | `sequencer.h` |
| Tocar el step: `grid` (LFO `lfoSys.tick()`, `update__` de los `NEEDS_UPDATE`, gates y clock out, MIDI file, y por track: fuente, probabilidades, transposición, escala, euclidiano, slide/roll) → `playSynth` | `sequencer.h` |
| Microtiming y rolls: `microGrid` | `sequencer.h` |
| Enviar la nota: `playSynth(track, noteOn)` (params con `calcMod`/`sendParam`, `noteOn` de device y FX, MIDI out, acordes con `getChord`, side-chain/gater de otros tracks) | `sequencer.h` |
| Modulación: `calcMod(track, param, val)`, incluido **dentro** de la clase (se llama `seq.calcMod`) | `modulation.h` |
| P-locks por lanes: `initLane`, `plockLaneVal`, `plockValue`, `autoParamLock`, `laneFlags`… | `modLanes.h` |
| LFO por track: `lfoSys` (`tick`, `getValue`, `getLfo(t).retrigger()`) | `lfoSystem.h` |
| Escalas y acordes: `projectScale` (enum en `scales.h`: OFF, Scale I, Scale II, Chords, Chrds Root, Chrds no Rt, Chrds Bass y la interna `TEMP_EXPERT_SCALE`; arrays de `NUM_PROJECT_SCALES`), escalas derivadas del acorde en `makeChordDerived` (Bass = fundamental + 3.ª nota del acorde), `makeChord`, `makeChordFromNotes` (pista de acordes desde el track 1, con la nota más grave del acorde como fundamental: la inversión del device cuenta) | `scales.h` |
| Patrones y partes: `setPart`, `selectPart`; mute y solo: `toggleMute`, `toggleSolo`, `recalcMute` | `sequencer.h` |
| Grabar en vivo y entrada MIDI: `record`, `handleNote` (con el puerto: enum `MidiPort` de `midiMonitor.h`; cada entrada registra `handlePortNoteOn/Off<puerto>` en `main.cpp`, el MIDI file llega con `PORT_MIDI_FILE`; `noinline` para no copiarla en cada una). Orden de `handleNote`: 1) **MIDI Perform** (`midiPerform`, puerto y canal de GLOBAL CONFIG) → `performNote` de `UI.h`: edita steps (MIDI Edit), toca (REC armado) o graba la pista seleccionada, o hace el acorde en INPUT si coincide con Chords MIDI In; si no, la nota sigue; fija el destino con la primera tecla y manda cada note off a donde fue su note on (`performHeld`, `performDest`); 2) **Chords MIDI In** (`chordInMatch` de `scales.h`: canal en cualquier puerto o puerto y canal) → `midiScaleNoteOn/Off`, y en INPUT no sigue; 3) entrada MIDI por canal de cada pista (`trackInput`, monitor). `closeRecNote`; arpegio: `processArp*` | `sequencer.h`, `main.cpp`, `UI.h`, `scales.h` |
| Archivo MIDI: `MidiFilePlayer midiPlayer`, `loadMidiFile` | `midiFilePlayer.h`, `sequencer.h` |
| Undo: `backupSystem` (`autoBackup`, `autoBackupTrack`, `restoreLastBackup`) | `backUpSystem.h` |

## Flujo de un step

1. `mainCheck` → tic → `ticProcess`. Con shuffle, los tracks de `shuffledTrk` avanzan en otro tic que los rectos (`TO_STRAIGHT` / `TO_ALL`).
2. `go()`: `advanceStep(t)` mueve `pos[t]` según el play mode (que puede estar modulado) y cuenta ciclos (`cycleCounter`, reset del LFO por track).
3. `grid()`: por cada track no muteado (o en fill):
   - fuente (`trackSource`: interna, otro track, LFO, MIDI/CV con monitor) y transposición;
   - step ON (con su chance), nota/vel/length con su prob y rango, escala (`followProjectScale`), slide y roll;
   - p-locks de los lanes sobre `trkScn`;
   - `playSynth(i, true)`. El note off sale después en `microGrid` o en el step siguiente, según el length.
4. `playSynth`: ver `devices.md` (params → `noteOn` de device y FX, MIDI out, triggers).

## Recetas

**Parámetro nuevo de step o de track**:
1. El campo en `tukraStep`/`tukraTrack` (cambia el formato de los proyectos: ver `proyectos.md`) o, mejor, reutilizar bits libres de uno que ya existe.
2. Su lectura en `grid`/`microGrid`.
3. UI: id de menú, `mainEdit`, `printMasterToBuffer` (ver `ui.md`). Si se puede modular o bloquear con p-lock: id en `parameters` (`tukraEnums.h`), `maxVal[]` (`seqData.h`), `menuToParam` (`modLanes.h`).
4. Si se copia/pega o duplica: `copy`/`paste`/`duplicate` (`UI.h`).

**Algo que ocurra una vez por negra o al cambiar de compás**: usar `todoList` (se procesa en `ticProcess` o en `go`), no un flag ni un timer nuevo.

## Trampas

- **El secuenciador corre en el `loop`**, no en una interrupción. Cualquier cosa lenta en el `loop` (pintado largo, SD, `delay`) retrasa los tics. Lo lento va fuera de `mainCheck` y con cuidado con los `delay()` de los avisos.
- **`pat` está en PSRAM**: cada acceso es lento y puede echar datos de la caché. En el secuenciador se lee lo necesario por step; en la UI, cachear (ver `tft.md`).
- **`chan` está en RAM2** (DMAMEM) y `prj` en RAM1.
- **Bits empaquetados**: el bit de ON va en el último bit de `nChance`/`rChance`/`sChance` (`STEP_ON_BIT`); `noteProb` = 3 bits de prob + 5 de rango; `dot` = microtiming + marcas (`DOT_GRID_MASK`, la marca de borrado del euclidiano). Usar las máscaras, no números.
- **`chan[t].mixOut`** dice "EN DESUSO", pero `WavetableSynth` lo recibe en su constructor (`deviceConstructor`): se está reutilizando para el wavetable.
- **Fill desde el teclado isomórfico** (FILL + REC, `seq.fillIso`): la tecla pone `fill[t]`, su nota en `note[t]` y el bit de `rawLiveHeld`; `grid()` dispara el fill en cada step sin recalcular la nota desde el patrón y, grabando, escribe esa nota en el step. Los triggers y el roll son los del fill normal.
- **Roll y duración**: con roll (del step o del fill, `roll[i]`), `grid()` limita al reproducir `lengControl` a 2, 1 o 0 tics según `defRoll` (golpes cada 3, 2 o 1 tics), para que la nota acabe antes del siguiente golpe. Si no, el note off y el note on caen en el mismo tic y la salida de gate se queda ligada. Fill sin roll: como mucho 5 tics (un step menos uno): el fill va siempre en la rejilla normal, también con el tempo dividido (`tempDiv` solo multiplica la duración). El patrón no cambia; el slide 303 se aplica después y sigue alargando la nota.
- **Slide 303**: alarga la nota hasta la siguiente (`lengControl = 0x7FFF`) y espera a que llegue, esté donde esté. Solo se corta si entra un patrón sin ningún step encendido (`endSlideIfEmpty`), y solo si el track usa los triggers de su patrón (`ownPatternTriggers`: la misma regla que `grid` y `microGrid`).
- **Euclidiano no destructivo**: el ritmo se calcula aparte (`euclPattern`) y se suma a los steps al tocar; no se escribe en el patrón salvo con FREEZE TRACK. Modo en `prj.fv` bit 6 (escribe o máscara).
- **Mute y `update__`**: con mute (sin fill) los `NEEDS_UPDATE` no reciben `update__`, así que LFO y CV Recorder se quedan en su último valor.
- **Cambiar de patrón sin multipattern**: el patrón sale de la parte (`part[prj.actPart]`; un patrón suelto es la parte `MAX_PARTS`), y `play()` y el fin de patrón vuelven a ella. Cambiarlo con `setPart`, no escribiendo `actPatt`/`nextPatt` a mano (así lo hace `duplicate` desde el menú PATTERN).
- **Datos que apuntan a un track**: `moveTrack` (`audioElements.h`) los reasigna al intercambiar dos tracks: fuentes de mod, `trackInput`, CHOKE de `nChance`/`rChance`/`sChance`, el track del LFO_DEVICE, SIDE_CHAIN y GATER (escenas y p-locks de sus lanes), `prj.trackOuts`, `ext.comp2[1]` (sidechain del master); mutes y shuffle (`prj.swingTracks`) en `seq.swapChannels`. Un campo nuevo que guarde un número de track tiene que añadirse ahí.
- **El master track** es `MASTER_TRACK` (= 16) en `seq.pos`/`actPatt`, pero no tiene `chan` ni device.
- **Formatos guardados**: `tukraStep`, `tukraTrack`, `tukraChannel` y `tukraProject` se escriben tal cual a la SD. Cambiar su tamaño u orden rompe los proyectos de las unidades en la calle si no hay migración (ver `proyectos.md`).
