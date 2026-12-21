# Mapa: pantalla (TFT)

Cómo se pinta la pantalla de 160×128. La entrada y los menús están en `ui.md`. Se cita por **nombre** de fichero y función, no por línea. Si cambias algo de esta zona, actualiza este fichero.

## Modelo en una frase

Cada fotograma se dibuja **entero** en un framebuffer en RAM: `printHeader` borra la pantalla y pinta la cabecera, `displayUI(selMenu)` pinta el resto, y `tft.updateScreenAsync()` lo manda por DMA mientras el Ark sigue trabajando. Se repinta cuando alguien pone `displayNeedsUpdate = true`, como mucho cada `TFT_REFRESH` (40 ms, 25 Hz).

## Ficheros y piezas

| Qué | Dónde |
|---|---|
| Driver: objeto `tft` (`ST7735_t3`, por SPI1), framebuffer `my_frame_buffer[160*128]`, `setRotation(1)`; arranque en `hardwareInit` | `hardware.h`; librería en `lib/ST7735_t3` |
| Cuándo se pinta: rama de `displayNeedsUpdate` en `loop()` (`printHeader` → `displayUI` → `updateScreenAsync`) | `main.cpp` |
| Reparto por pantalla: `displayUI(m)`. Con `specialUi`, un `case` por `selMenu`; sin él, `displayMenu(menu)` (la lista genérica) | `tft.h` |
| Cabecera: `printHeader` (borra todo, barra de progreso del master, avisos `headerWarning`: CPU OVERLOAD, memoria, temperatura y "SD TOO SLOW", que pone `sdioReadStall()` de `main.cpp`) | `tft.h` |
| Constantes de sitio: `HEADER_H` (17), `HEADER_TEXT_Y`, `DISPLAY_OFFSET` (17, en `tukraEnums.h`); `setOrigin(0, 2)` deja 2 filas arriba para la barra de progreso | `tft.h`, `tukraEnums.h` |
| Temas: `struct UiTheme` y tabla `uiThemes[]` (PROGMEM); `applyUiTheme` copia el tema a las variables de color globales (`UiHeader`, `UiCell`, `Green`, `Red`…) | `hardware.h` |
| Negrita del tema: `uiBold` (EEPROM, bit 7 del byte del tema); macros `HEADER_FONT`, `PARAM_FONT`, `MOD_SMALL_FONT` | `eepromManager.h`, `tft.h` |
| Fuentes: `Arial_8` a `Arial_12` y sus `_Bold` | `src/st7735_t3_font_Arial.c`, `lib/ST7735_t3/st7735_t3_font_ArialBold.c` |
| Lista genérica de menús: `displayMenu`, líneas con `drawMenuLineIcon`, `drawMenuGridIcon`, título con `printMenuHeader`, `drawMenuTitleFolder`/`Gear` | `tft.h` |
| Valor de cada línea: `printMasterToBuffer(buffer, menuId)` (cualquier línea, no solo el master), `printParamToBuffer` | `tft.h` |
| Formateadores a buffer: `printNoteToBuffer`, `printDecayToBuffer`, `printPercentToBuffer`, `printWaveformToBuffer`, `printBoolToBuffer`, `printChanceToBuffer`… | `tft.h` |
| Valores de devices y FX: `printDeviceParamToBuffer`, `printDevFxParamToBuffer` (un `case` por device) | `tft.h` |
| Barras y mandos: `drawParamBar`, `drawParamLine` (con la marca de modulación), `printCirclePage` (puntos de página), `drawScrollArrows` | `tft.h` |
| VU por capas: `drawVuBandsH/V`, `drawVuUnlitH/V`, `drawVuGapsH/V`, `vuLitLeds`; `printHorizontalVu`, `processVuHolder` | `tft.h` |
| Pantalla del device: `printDevice` (4 params por página; pantallas propias: `printEnvelope`, `printSample`, `printSlicer`, `printGranular`, `printChordMidi`, `printMidiCC`; WAVETABLE: `printWavetableView`, la tabla en perspectiva con su fondo precalculado en un buffer del heap que se libera al salir (`wtView`, `wtViewFree`); FM: `printFmScope` (2 ciclos de la nota, con ganancia según el pico, a ras de las barras izquierdas; anillo de audio `wtView::feedRing`) + `printFmMode` (esquema del algoritmo sobre MODE); el resto, osciloscopio `printOsc`/`printSlowOsc`). Master: `printCompressor` | `tft.h` |
| Otras pantallas: `printMixer`, `printDynamics`, `printMacros`, `printScale`, `printChordTrack`, `printPart`, `printPlocks`, `drawAllTracks`, `displayMicroGrid`, `displayRouting`, `printSelectDevice`… | `tft.h` |
| ALL TRACKS (`ALL_TRACKS_VIEW`): `drawAllTracks`, 16 filas de 16 LEDs. Todas las pistas muestran el mismo banco, `selBank` (el de la pista elegida; con `followPlayhead`, lo mueve `drawControlLeds` en `UI.h`). Las pistas más cortas que el banco se repiten (`% steps`). Se probó que cada pista siguiera a su cabezal y se descartó (2026-12-01) | `tft.h` |
| Listas de ficheros: `printFileListTitle`, `printFileListName`, `drawInUseMark`; `printSamplePool`, `printSampleSelect`, `printWavetableList`, `printProjectList` (load, save, erase y template) | `tft.h` |
| Diálogos: `printMsg` → `drawDialogText` (+ `drawDialogButton` SÍ/NO); un diálogo nuevo repinta antes la pantalla si ya hay otro (`dismissPreviousDialog`, estado en `dialogShown`: ninguno, otro, micro nudge o aviso, con `noticeHash` para no repintar al repetir el mismo aviso), `drawDialogNotice`, `drawDialogQuestion`, iconos `drawFloppyIcon`, `drawCheckIcon`…; progreso: `printProgressDialog`; ayuda de SHIFT: `shiftMsg` | `tft.h` |
| Apps con su propio fichero: osciloscopio (`scopeUI.h`), afinador (`tunerUI.h`), MIDI monitor (`midiMonitor.h`), routing (`routingMatrix.h`), wavetables (`wavetableMenu.h`), MidiThing (`MidiThingUI.*`) | sus ficheros |
| Captura de pantalla a BMP: `takeScreenshot`, `saveScreenshotBMP` | `captureTftBitmap.h` |

## Flujo de un fotograma

1. Un cambio pone `displayNeedsUpdate = true` (lo hace `processUI` en cada entrada).
2. En `loop()`, si el audio no acaba de terminar un bloque, ha pasado `TFT_REFRESH`, no hay un `ALERT_MESSAGE` y el DMA anterior ha terminado (`!tft.asyncUpdateActive()`):
   - `printHeader()`: `fillRect` negro de toda la pantalla, cabecera y `setOrigin(0, 2)`;
   - `displayUI(selMenu)`;
   - `tft.updateScreenAsync()`;
   - `displayNeedsUpdate = false`, salvo en las pantallas animadas (DEVICE, MIXER y FX, CV IN CALIBRATION), que se repintan siempre.
3. Los diálogos (`printMsg`, `printFilledMsg`, `shiftMsg`) pintan **encima** del fotograma: `tft.waitUpdateAsyncComplete()`, dibujan, `updateScreenAsync()` y ponen `displayNeedsUpdate = false` para que el siguiente fotograma no los borre. `messageOn` y `popUpTimer` deciden cuándo se quitan.

## Recetas

**Pantalla nueva** (con `specialUi`):
1. La función `FLASHMEM void printAlgo()` en `tft.h`, o en su propio fichero si es una app.
2. `case ID: printAlgo(); break;` en `displayUI`.
3. Pintar solo debajo de la cabecera (y ≥ `DISPLAY_OFFSET`), con los colores del tema y las fuentes de arriba. Si el texto es "normal", usar las macros de negrita.
4. Si se anima (VU, scope), mirar cómo DEVICE y MIXER mantienen `displayNeedsUpdate` en `loop()`, o pedir repintado desde su propia ruta. Nada nuevo en el `loop`.

**Valor nuevo en una lista de menú**: `case ID:` en `printMasterToBuffer`, con un formateador `printXxxToBuffer` si ya existe.

**Valor de un device o FX**: `case` en `printDeviceParamToBuffer` o `printDevFxParamToBuffer`. Si la conversión ya está en la clase, se llama a su función `static`, como hace `FreqShifter::shiftOf` o `Folder::gainOf`.

## Trampas

- **Se repinta todo en cada fotograma**: guardar el último valor no ahorra el pintado, porque `printHeader` borra la pantalla. Lo que cuesta es **el número de llamadas** y las cuentas que se hacen para pintar. Por eso: un `fillRect` grande de fondo y dibujar encima, VU por capas (unas 50 llamadas en vez de ~300 en el mixer), y cachear lo caro (curva de la envolvente en `envelopeCurveY`, alturas de los p-locks en `plockStripHeights`).
- **`pat` está en PSRAM**: leer muchos steps por fotograma es lento y echa de la caché al secuenciador. Cachear en RAM, como hace `refreshPlockStrips`.
- **Primitivas baratas**: `drawFastHLine`/`drawFastVLine` en vez de `drawLine`. Para círculos pequeños, un `fillRect` y quitar las esquinas en vez de `drawCircle`/`fillCircle`. `fillRoundRect` solo si el tamaño lo justifica.
- **Texto**: `sprintf` con `float` en cada fotograma cuesta. Usar los formateadores existentes y tablas (`lineal100`, `decayTable`…).
- **Colores**: siempre las variables del tema, no valores hex sueltos. Si no, el tema oscuro o el de daltónicos sale mal. Un color nuevo de UI va a `struct UiTheme`, a los 4 temas de `uiThemes[]` y a `applyUiTheme`.
- **Fuentes nuevas**: sus `_data[]` e `_index[]` tienen que llevar PROGMEM, como las demás. Si no, ocupan RAM1. Comprobar con `arm-none-eabi-nm -S` sobre `firmware.elf` que no quede ninguna en 0x2000xxxx.
- **Funciones de pintado en `FLASHMEM`**: no son código caliente.
- **Diálogo con DMA en curso**: antes de pintar fuera del fotograma normal, `tft.waitUpdateAsyncComplete()`.
- **Origen**: después de `printHeader` el origen es `(0, 2)`. Si se cambia con `setOrigin` (como `MOD_MENU`), hay que dejarlo como estaba.
