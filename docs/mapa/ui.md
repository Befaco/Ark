# Mapa: interfaz de usuario (entrada, menús, edición)

De pulsar un botón o girar un encoder a cambiar un valor. Lo que se pinta está en `tft.h` y tendrá su propio mapa (gráficos); aquí solo aparecen los puntos de enganche. Se cita por **nombre** de fichero y función, no por línea. Si cambias algo de esta zona, actualiza este fichero.

## Modelo en una frase

Toda entrada acaba en `processUI(buttonId, val, isEncoder)` (`UI.h`). Según el botón y el menú actual (`selMenu`), navega el árbol de menús (`menu`, `MenuSystem.h`), edita un valor con `mainEdit` o hace una acción con `listAction`. Después pone `displayNeedsUpdate = true` y el `loop` repinta con `displayUI(selMenu)`.

## Ficheros y piezas

| Qué | Dónde |
|---|---|
| `loop()`: `readUserInputs`, luego pintado (`printHeader` + `displayUI` + `updateScreenAsync`) cuando el audio no acaba de terminar un bloque | `main.cpp` |
| Lectura: `readUserInputs` → `readCoreButt` (shift register, debounce con `buttonTimer`), `readEncoder` (4 del core, aceleración con `encoderTimer`), `readController` (controller por `Serial8`/USB, mensajes `serialMsg` ya debounceados) | `UI.h` |
| Despacho: `processUI` (un `switch(buttonId)` enorme) | `UI.h` |
| Ids de botones y encoders: `BUTT_*`, `ENC_SELECT`, `ENC_VALUE`, `ENC_CORE_3`, `ENC_CORE_4`, `ENC_NOTE`… | `tukraEnums.h` |
| Ids de menú: `enum mainMenuID` | `tukraEnums.h` |
| Árbol de menús: `MenuItem` (título, id, `callback`, hijos, `kind`), `MenuSystem` (`enter`, `back`, `goToId`, `findById`); se construye en `initMenu` | `MenuSystem.h` |
| Líneas de DEVICE CONFIG (se muestran u ocultan según el device): tabla `deviceConfigLines`, `deviceConfigItemShown`, `refreshDeviceConfigItems` | `MenuSystem.h`, `UI.h` |
| Cambiar de menú: `setMenu(id, callBack)` (guarda `lastMenu`, para el preview, cierra apps al salir); navegar: `menuNavigate`, `menuEnter` | `UI.h` |
| Pantallas propias: `makeItSpecial` pone `specialUi = true` y prepara `uiSelect` | `tft.h` |
| Editar valores: `mainEdit(encId, rawAmount, amount, menuId)`, un `case` por id de menú | `UI.h` |
| Ayudas para sumar y limitar: `editParam`, `editChanParam`, `editTrackParam` | `seqDataProcess.h` |
| Valor de una línea de lista en pantalla: `printMasterToBuffer(buffer, menuId)` | `tft.h` |
| Acciones de lista o click (cargar, elegir device, sample…): `listAction(encNumber)` | `UI.h` |
| Clusters (4 params de un grupo en los 4 encoders): `ClusterPage` (`lfoCluster`, `mixCluster`…), `clusterMode`, `clusterEnc` | `MenuSystem.h`, `UI.h` |
| Mensajes y preguntas: `printMsg(texto, yesNo, …)`, `messageOn` (`FAST`, `NORMAL`, `YES_NO`, `ALERT`…), `popUpTimer`. El SÍ/NO se resuelve al final de `processUI` con un `switch(selMenu)` | `eepromManager.h`, `seqData.h`, `UI.h` |
| Escenas y p-locks al editar: `updateScene` (`UI.h`), `autoParamLock` (`modLanes.h`), `plockValue`, `selectedSteps`, `apply2All` | `UI.h`, `modLanes.h` |
| Undo: `backupSystem.autoBackup(...)` antes de cambiar | `backUpSystem.h` |
| Computer Link (webs de samples, files y wavetables por el serie del USB): `computerLink` entra en `FileManager::enterFileManagerMode`, que bloquea el `loop` hasta EXIT o `EX`. Una web también lo abre mandando `HELLO`: el `loop` lo mira en el bloque de `blinkTimer` (cada `BLINK_TIME_MAX`) con `computerLinkRequest`, que va a la línea de Computer Link y entra. Sonando, contesta `ARK_FM_PLAYING`: la web pregunta si se para y, si sí, manda `LINK`, que para y entra. Con una pregunta en pantalla no lee el serie | `UI.h`, `fileManagerMode.h`, `main.cpp` |
| LEDs: `drawCoreLeds` + `writeCoreLeds` (core, cada `BUTT_LED_REFRESH`), `drawControlGrid` + `drawControlLeds` (controller, con `controlNeedsUpdate`, que pone cada entrada en `processUI` y el secuenciador; se repinta en el mismo bloque, como mucho cada `BUTT_LED_REFRESH`), `writeControllerLed` | `UI.h`, `hardware.h` |
| Lo que muestra el controller: `selMenuController` (capa propia, no es `selMenu`) | `UI.h` |
| Pintado: `displayUI(selMenu)` reparte por menú | `tft.h` |

## Flujo

1. **Lectura** (`readUserInputs`, en cada vuelta del `loop`):
   - core: un botón por vuelta (`buttonId++`). Solo se procesa la pulsación, salvo PREV y NEXT, que también mandan la suelta;
   - controller: se procesan la pulsación y la suelta del grid (el estado de los steps usa la suelta).
   - Pulsado o suelto queda en `buttonRef[]`; se usa como modificador (SHIFT, botón de encoder mantenido).
2. **`processUI`**, en este orden:
   - un cartel `ALERT` se lo come todo: cualquier botón lo cierra y no hace nada más;
   - calcula `rawAmount` (±1) y `amount` (con aceleración; ×8/×12 si el encoder está pulsado);
   - pantallas especiales que se quedan los 4 encoders del core antes del `switch` general: ALL TRACKS, MICRO GRID, ROUTING, SCOPE, TUNER, SYSTEM INFO, MIDI MONITOR;
   - `switch(buttonId)`. Botones de modo (`BUTT_GLOBAL`, `BUTT_TRACK`, `BUTT_MIXER`, `BUTT_DEVICE`…) llaman a `setMenu`. Encoders del core:
     - sin `specialUi` (lista de menú): `ENC_SELECT` y `ENC_CORE_3` navegan, `ENC_VALUE` y `ENC_CORE_4` editan la línea (`mainEdit(1, …)`), el click entra (`menuEnter`);
     - con `specialUi`: en DEVICE, MIXER, MACRO y CHORDS cada encoder edita su param (`mainEdit(0..3, …)`); en listas mueven `uiSelect` y el click hace `listAction`. En MACRO, girar con el encoder pulsado salta entre 0, 64 y 127 (sin ×8), y SHIFT + click devuelve el macro a su valor guardado (`resetMacro`); En la lista de wavetables (`WAVETABLE_LOAD`, `wavetableMenu.h`), girar hace sonar la pista con la tabla del cursor (`wt::menuPreview`, una pista a la vez) sin cambiar `chan[].mixOut`; el click la elige. Al salir con otra tabla sonando, `setMenu` no sale: pregunta "Load before leave?" en la lista (`wt::askBeforeLeaving`, que apunta el destino en `wt::leaveTo`) y, al responder (YES/NO en `processUI`, `case WAVETABLE_LOAD` → `wt::menuAnswer`), sigue hasta ese destino. Si la pista no tenía tabla (su `mixOut` no está en la carpeta), al entrar suena la primera y al salir se elige la que suena sin preguntar (`wt::menuExit`);
   - SHIFT mantenido más un botón: `shiftMsg`, la ayuda del botón;
   - con `YES_NO_MESSAGE`: los dos encoders de la derecha son SÍ y los de la izquierda NO, resuelto por `selMenu`.
3. **`mainEdit`**: un `case` por id. Si hay steps seleccionados, `autoParamLock` lo convierte en p-lock. Si no, se edita la escena (`chan[t].scn[selScene]`), luego `updateScene` y `sendParam` para que suene ya (devices: ver `devices.md`).
4. **Repintado**: `displayNeedsUpdate = true`. El `loop` pinta cuando pasa `TFT_REFRESH`, no hay un `ALERT` y el TFT no está ocupado. DEVICE, MIXER… y CV IN CALIBRATION se repintan siempre (VU, scope).

## Recetas

**Parámetro nuevo en una lista de menú** (p. ej. en GLOBAL CONFIG):
1. Id en `enum mainMenuID` (`tukraEnums.h`). Antes de moverlo o meterlo en medio, ver "Trampas".
2. Línea en `initMenu`: `padre->addChild(new MenuItem("Título", ID))` (título de 19 caracteres como mucho).
3. `case ID:` en `mainEdit`, que edita la variable.
4. Cómo se muestra el valor: `case ID:` en `printMasterToBuffer` (`tft.h`). Pese al nombre, formatea el valor de cualquier línea de lista por su id.
5. Si se guarda: en EEPROM (opciones globales, se guardan al salir de GLOBAL CONFIG) o en el proyecto (`prj`/`chan`). Si es EEPROM, ver "Trampas".

**Acción con pregunta** (SÍ/NO):
1. Id y línea con `callback` y `MENU_LINE_ASK`: `new MenuItem("Título", ID, askAlgo, MENU_LINE_ASK)`.
2. `askAlgo()` en `MenuSystem.h`: `printMsg("¿...?", true, false, DIALOG_CRITICAL)`.
3. `case ID:` en el bloque del SÍ de `processUI`.

**Pantalla propia** (lista o app):
1. Id y línea con `makeItSpecial` (o su propio `startXxx`) y `MENU_LINE_OPENS`.
2. En `makeItSpecial`, preparar `uiSelect` si hace falta.
3. Encoders y clicks: `case` por `selMenu` en los encoders de `processUI`, o un bloque antes del `switch` si se queda los 4 encoders (como SCOPE).
4. Acción del click: `listAction`. Pintado: `displayUI` en `tft.h`.
5. Si es una app opcional (afinador, scope…), trabaja solo mientras está abierta: se cierra en `setMenu` al salir, y nada en el `loop`.

## Trampas

- **`selMenu` es `uint8_t`**: los ids de menú tienen que quedar por debajo de `DUMB_MENU` (255). Hay un `static_assert` que lo comprueba.
- **Ids de menú y proyectos**: los ids **no** se guardan en los proyectos, a pesar del comentario junto a `TUNER_MENU`. Lo que sí importa son los **rangos** que usa la UI: `case A ... B`, comparaciones `menuId > X`, y `menuToParam` (`modLanes.h`), que pasa de id a parámetro con restas. Comprobarlos antes de mover o meter ids.
- **`specialUi`** cambia el sentido de los 4 encoders. `setMenu(id, false)` lo apaga; `makeItSpecial` lo enciende.
- **`selMenu` y `menu.getCurrentMenu()` no son lo mismo**: `selMenu` es la línea o pantalla activa; `getCurrentMenu()` es la lista padre. Hay código que mira cada uno.
- **Nada nuevo en el `loop`**: lo que cambia por un botón va en `processUI`; lo que solo sirve para pintar, en `displayUI`.
- **Temporizadores**: reutilizar `popUpTimer`, `buttonTimer[]`, `encoderTimer[]`, `tftTimer`, `blinkTimer`, `headerWarningTimer` (lista en `ark-review`). No crear otros.
- **EEPROM y unidades en la calle**: las opciones globales y la calibración viven en EEPROM. Cambiar su formato o significado cambia las unidades que ya están vendidas, así que hay que avisar.
- **Master track** (`masterSelect`): muchos menús no aplican o hacen otra cosa (en DEVICE edita el compresor). `MASTER_TRACK_EDIT_FIX` sale de `mainEdit`.
- **REC y FILL**: REC con FILL pulsado (o FILL con REC pulsado) activa `seq.fillIso` (fill desde el teclado isomórfico); soltar FILL o REC no lo quita, se sale con REC solo. En ese modo las teclas ISO no llaman a `seq.record()`: ponen el fill del track con su nota.
- **Pulsar y soltar**: los botones del core solo procesan la pulsación (salvo PREV/NEXT); el grid del controller procesa las dos.
