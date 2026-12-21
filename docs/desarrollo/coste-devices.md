# Coste de CPU y RAM de devices y FX

Medido por SysEx el 2026-11-22 con `scripts/measure_cost.py` (firmware con `TEST_SYSEX`).

- **Condiciones:** Teensy 4.1 **sin overclock** (los % son mayores que con overclock), proyecto de test con un par de notas en el track 1, secuenciador en play a 120 BPM, reverb desconectada. Cada device se mide 8 s (media de la CPU de audio cada 0,25 s tras 2 s de asentarse).
- **Base sin device: 8,95 % de CPU.** La columna Δ es lo que **añade** el device sobre esa base. Ruido de la medida: ±0,2.
- **Coste con un par de notas.** Un device polifónico con más voces suena más caro; esto es el mínimo realista, no el peor caso.
- **RAM:** deducida del código (sección final); el heap que lee el SysEx no cambia al crear devices.
- Repetir: `python -u scripts/measure_cost.py --devices` y `--fx --base TOM2`.

## Devices de audio

| Device | CPU % | Δ |
|---|---|---|
| SYNTH303 (ACID II) (3) | 17,55 | +3,6 |
| RESONATOR (MODAL, QUALITY al máximo) (3) | 19,81 | +5,9 |
| KICK_SYNTH_PLAITS | 18,06 | +9,1 |
| LADDER_SYNTH | 17,65 | +8,7 |
| PAD | 17,57 | +8,6 |
| STEREO_SUPER_SAW | 14,19 | +5,2 |
| CHORDS2 | 13,69 | +4,7 |
| TOM_DRUM | 13,21 | +4,3 |
| VOICE | 12,29 | +3,3 |
| RUBBER_SYNTH | 11,16 | +2,2 |
| RAW_OSCILLATOR (1) | 11,13 | +2,2 |
| RAW_COMPLEX (1) | 10,31 | +1,4 |
| BELLS | 10,27 | +1,3 |
| FM, modo LPG (5) | 12,87 | +1,1 |
| FM, modo VCA (5) | 12,56 | +0,8 |
| KICK_DRUM | 10,22 | +1,3 |
| HIHAT | 10,12 | +1,2 |
| CYMBAL | 10,07 | +1,1 |
| PLUCK2 | 10,03 | +1,1 |
| NOISE_SYNTH | 9,93 | +1,0 |
| ANALOG_SNARE_PLAITS | 9,75 | +0,8 |
| TOM2 | 9,51 | +0,6 |

## Devices CV y MIDI (sin audio)

| Device | CPU % | Δ |
|---|---|---|
| ENVELOPE | 9,27 | +0,3 |
| VOCT | 9,18 | +0,2 |
| LFO_DEVICE | 8,99 | 0 |
| CV_RECORDER | 8,99 | 0 |
| CHORD_MIDI | 8,97 | 0 |
| MIDI_CC | 8,92 | 0 |

## Devices con sample (sample largo cargado)

Medidos con un sample largo cargado. La media se queda corta en los que tienen picos altos: en SLICER, GRANULAR_SYNTH, SAMPLE_PLAYER y sobre todo POLY_GRAINS, el pico está bastante por encima. Con un par de notas; un patrón denso costará más.

| Device | CPU % | Δ | Pico |
|---|---|---|---|
| WAVETABLE (2) | 20,82 | +11,9 | 23,2 |
| POLY_GRAINS | 18,67 | +9,7 | 25,4 |
| SAMPLE_PLAYER (lee de SD) | 15,40 | +6,4 | 16,2 |
| SAMPLE_PLAYER_MELODIC | 14,87 | +5,9 | 15,7 |
| GRANULAR_SYNTH | 13,99 | +5,0 | 18,0 |
| SLICER | 11,98 | +3,0 | 16,4 |

Con el sample por defecto (más corto) salieron 9,5–11 %: el coste depende mucho del sample.

(5) FM medido el 2026-12-04 (rama `fm-device`, algoritmo 5 senoidal, valores por defecto) en un proyecto nuevo con 8 notas, **base 11,75 %**: la Δ es sobre esa base. Dos pasadas iguales (±0,03). En la misma sesión: BELLS +1,3, RUBBER +2,0, VOICE +2,7, SYNTH303 +2,9, LADDER +7,3. Pico: 13,6 (LPG) y 13,2 (VCA).

(2) WAVETABLE medido de nuevo el 2026-11-25 (rama `wavetable-test`, con tabla cargada y en play), tras pasar al filtro ladder (el de LADDER, sobremuestreado 4x), con envolvente de modulación, PWM y posición por CV. La Δ es sobre la base del 22-nov (8,97 %), no medida de nuevo con este firmware. Con el filtro SVF de antes medía 10,13 % (+1,2). La rama con el PR #262 tal cual (`wavetable-test-original`) mide lo mismo (20,73 %): la vista en perspectiva no carga el audio.

(3) Medidos de nuevo el 2026-11-27 (firmware 108, sin overclock) en otro proyecto, con **base 13,91 %**: la Δ es sobre esa base. Antes: MODAL 32,41 (+23,5) y ACID +2,9 (base 11,7).

(1) RAW_OSCILLATOR y RAW_COMPLEX abren el menú de salida al crearse; el valor es plausible pero conviene confirmarlo.

## FX

Sobre TOM2 (9,52 % con el device solo). Δ = CPU con el FX − 9,52. Los marcados (4) se midieron el 2026-11-27 sobre TOM2 con base 14,58 % (otro proyecto); BIT_CRUSHER, medido de nuevo como referencia, dio +0,95, igual que antes.

| FX | CPU % | Δ |
|---|---|---|
| STEREO_MAKER | 14,02 | +4,5 |
| FX_REVERB | 13,81 | +4,3 |
| FREQ_SHIFT (4) | 17,63 | +3,1 |
| FX_CUT | 12,92 | +3,4 |
| METALIZER | 11,57 | +2,1 |
| NOTCH (4) | 16,25 | +1,7 |
| DECAPITATOR | 11,15 | +1,6 |
| LP_GATE | 10,92 | +1,4 |
| BIT_CRUSHER | 10,41 | +0,9 |
| RING_MOD (4) | 15,09 | +0,5 |
| SIDE_CHAIN | 9,78 | +0,3 |
| FOLDER (4) | 14,81 | +0,2 |
| GATER | 9,65 | +0,1 |
| DELAY_PAN | 9,64 | +0,1 |

SIDE_CHAIN y GATER usan otra pista como fuente (ver notas de FX); aquí sin fuente, así que su coste real puede ser algo mayor.

## Pintado de la pantalla

El pintado de la TFT va en el `loop`, en las vueltas en que no hay bloque de audio nuevo: mientras pinta no se leen entradas ni corre `continuousMod()`. Objetivo: que ninguna vuelta pase de 1,4 ms.

- Medir con `scripts/measure_tft.py` (firmware con `TEST_SYSEX`; lectura `times`):
  - `python -u scripts/measure_tft.py`: vigila mientras se navega a mano; cada 2 s, una línea con la función que pinta, el device, el pintado (media y máximo) y el loop (media, máximo y vueltas de más de 1400 µs).
  - `python -u scripts/measure_tft.py --devices [--only A,B]`: crea cada device en el track 1 y mide su pantalla de device 5 s.
- Tiempos con las interrupciones de audio dentro (lo que espera el resto del loop). El envío a la TFT es por DMA: solo cuenta su arranque.

Medido el 2026-12-04 en el Ark (rama `experimentos`, proyecto con un solo WAVETABLE con tabla cargada, pantalla del device, 10 s por medida, ~24 frames/s):

| Pantalla del WAVETABLE | Pintado medio | Pintado máx. | Loop máx. | Vueltas > 1,4 ms |
|---|---|---|---|---|
| Osciloscopio normal (master), parado | 674 µs | 885 µs | 900 µs | 0 |
| Osciloscopio normal (master), play | 690 µs | 954 µs | 958 µs | 0 |
| Vista en perspectiva (PR #287), parado | 2.391 µs | 2.544 µs | 2.548 µs | todas |
| Vista en perspectiva (PR #287), play | 2.875 µs | 3.433 µs | 3.437 µs | todas |
| Prueba en `experimentos`: fondo precalculado en PSRAM (1 byte/píxel, `writeRect8BPP`) + línea blanca, play | 970 µs (la vista sola: 365 µs) | 1.190 µs (vista: 670 µs) | 1.200 µs | 0 |
| Igual, con el fondo en RAM2 (`malloc` al abrir, `free` al salir), play | 750 µs (la vista sola: 145 µs) | 1.000 µs (vista: 460 µs) | 1.000 µs | 0 |
| Igual, con la línea suave (mezcla de ondas, profundidad exacta), play | 685 µs (vista: 165 µs) | 942 µs (vista: 490 µs) | 1.046 µs | 0 |
| Igual, con un ciclo del audio encima (periodo de la nota del `noteOn`, en enteros; probado y descartado el 2026-12-07), play | 970 µs (vista: 400 µs) | 1.175 µs (vista: 690 µs) | 1.180 µs | 0 |

La CPU de audio no cambia (22,5 % en play con las dos). La vista del PR pasa de 1,4 ms en cada frame. Del resto del frame (cabecera y parámetros del device) son unos 600 µs, así que el osciloscopio normal cuesta ~90 µs. La vista con el fondo en PSRAM gasta casi todo en leer los 7,5 KB de PSRAM, que es lenta y no se queda en la caché entre frames (estimado, no medido por separado).

## RAM (heap)

Deducida del código el 2026-11-22 (revisada el 2026-12-14): `sizeof` de cada clase, sacado del compilador (`teensy41`), más los buffers que reservan con `new` fuera del objeto. Es lo que ocupa **cada device o FX creado** en el heap (RAM2); se libera al cambiarlo o quitarlo.

- El `sizeof` ya incluye los objetos de audio, las voces y los `AudioConnection` que lleva dentro.
- **No incluye:** los datos de samples y wavetables (PSRAM), el pool de bloques de audio (250 bloques, compartido) ni la mezcla y la reverb general del proyecto.
- Cada reserva del heap suma unos 8 bytes de cabecera: despreciable.
- Solo los FX tienen buffers aparte del objeto: la FDN reserva 4 líneas de 907, 1.173, 1.501 y 1.843 floats más 2 de 160. El resto de devices y FX lo llevan todo dentro del objeto.

### Devices

| Device | Clase | Bytes |
|---|---|---|
| PAD | AmbientPad | 14.296 |
| TOM_DRUM | MultiOsc | 8.776 |
| POLY_GRAINS | PolyGrains | 6.360 |
| SLICER | loopPlayer | 6.348 |
| GRANULAR_SYNTH | samplePlayerGranular | 6.352 |
| PLUCK2 | PluckSynth2 | 5.964 |
| SAMPLE_PLAYER_MELODIC | samplePlayerMelodic | 5.916 |
| STEREO_SUPER_SAW | StereoSuperSaw | 5.324 |
| CHORDS2 | Chords2 | 4.168 |
| LADDER_SYNTH | LadderSynth | 3.668 |
| WAVETABLE | WavetableSynth | 2.524 |
| RAW_COMPLEX | ComplexRaw | 2.516 |
| RAW_OSCILLATOR | RawOscillator | 2.376 |
| CYMBAL | Cymbal | 2.236 |
| HIHAT | HiHat | 1.992 |
| BELLS | Bells | 1.916 |
| RUBBER_SYNTH | RubberSynth | 1.820 |
| KICK_DRUM | KickDrum | 1.396 |
| SAMPLE_PLAYER | samplePlayer | 1.100 |
| RESONATOR | ModalVoiceSynth | 788 |
| NOISE_SYNTH | NoiseSynth | 716 |
| ENVELOPE | Envelope | 584 |
| FM | FmSynth | 572 |
| VOCT | Voct | 400 |
| SYNTH303 | Synth303 | 248 |
| KICK_SYNTH_PLAITS | BassDrumVoice | 260 |
| ANALOG_SNARE_PLAITS | AnalogSnareDrum | 188 |
| VOICE | VosimSynth | 180 |
| TOM2 | TomDrumNew | 168 |
| CV_RECORDER | CvRecorder | 136 |
| LFO_DEVICE | LfoDev | 132 |
| CHORD_MIDI | ChordMidi | 24 |
| MIDI_CC | MidiCC | 20 |

### FX

| FX | Clase | Bytes |
|---|---|---|
| FX_REVERB | FdnReverb | 23.476 (500 objeto + 22.976 líneas) |
| STEREO_MAKER | StereoMaker | 8.452 |
| METALIZER | CombFilter | 5.900 |
| DELAY_PAN | DelPanner | 2.184 |
| RING_MOD | RingMod | 1.052 |
| DECAPITATOR | Decapitator | 844 |
| NOTCH | NotchFx | 800 |
| LP_GATE | LowPassGate | 756 |
| FX_CUT | EffectCut | 676 |
| SIDE_CHAIN | SideChain | 480 |
| FREQ_SHIFT | FreqShifter | 412 |
| FOLDER | Folder | 388 |
| BIT_CRUSHER | Bitcrusher | 468 |
| GATER | Gater | 196 |

Lo más caro en RAM es la reverb FDN (23,5 KB) y el PAD (14,3 KB); el resto está por debajo de 9 KB. Para repetir la medida: añadir al final de `main.cpp` líneas `ProbeSz<sizeof(Clase)> probe;` (con `template<unsigned long N> struct ProbeSz;`), compilar y leer el tamaño en los errores; después restaurar `main.cpp`.
