# Política de desarrollo del Ark

Cómo se trabaja en el firmware del Ark y qué se revisa antes de dar un cambio por bueno. Es la fuente única de estas reglas: el skill `ark-review` (`.claude/skills/ark-review/`) aplica la sección "Revisión de eficiencia", y `CLAUDE.md` resume lo esencial.

El Ark corre en un Teensy 4.1 con 16 pistas: la RAM (sobre todo RAM1/DTCM) y la CPU son escasas.

## Principios

- **Unidades en la calle.** Un cambio de firmware no puede hacer que los aparatos vendidos se comporten distinto sin querer. Antes de tocar datos guardados (EEPROM, calibración, proyectos, presets) o fórmulas que dependan de ellos, avisar del efecto y proponer conversión o compatibilidad. Ejemplo: `cvInOffset` se guarda en el dominio "12 bits × 62,5" de `cvMemory`; cambiar ese dominio o la fórmula estropearía las calibraciones existentes. Detalle en `docs/mapa/proyectos.md`.
- **Firmware con cuidado.** Ante un fallo: diagnosticar → explicar → preguntar → cambiar lo mínimo. Nada de arreglos especulativos uno tras otro ni tocar lo que funciona. Si hace falta información del aparato, proponer antes un diagnóstico (p. ej. un aviso por serie). En las utilidades web hay libertad para cambiar lo que haga falta.
- **Ahorro.** 16 tracks: cada device, FX u objeto de audio nuevo tiene que ser barato en CPU y RAM. Elegir la estructura más barata (menos objetos de audio, sin mixers de más, poco estado, tablas en vez de funciones trascendentes), estimar su coste y decirlo. Medir con `scripts/measure_cost.py` (`docs/desarrollo/coste-devices.md`).
- **Pocas variables.** No llenar el código de globales, `static`, flags o temporizadores nuevos, aunque cuesten poco: es cuestión de estilo. Antes, probar a calcularlo al vuelo, pasarlo como parámetro o reutilizar algo que ya existe.
- **Nada nuevo en el `loop()`.** El secuenciador corre en el `loop`. Las apps opcionales (afinador, osciloscopio…) trabajan solo mientras están abiertas, desde su pintado o su UI, sin un `xxxService()` en cada vuelta. Si algo parece necesitar el `loop`, justificarlo y preguntar.
- **Decir lo que se ha visto.** Distinguir siempre entre "compila" y "probado en el Ark".

## Ramas, commits y builds

- Comprobar la rama (`git branch --show-current`) antes de editar.
- Commit y push solo cuando se pide.
- Compilar solo `pio run -e teensy41` tras los cambios.
- `TEST_SYSEX` está apagado (`_TEST_SYSEX`); con él apagado, el firmware tiene que quedar igual que sin el sistema de test.
- Al cambiar una zona, actualizar su mapa (`docs/mapa/`) en el mismo commit.

## Compilar y flashear

- `upload_protocol = teensy-gui` (por defecto en PlatformIO). Si responde `No Teensy boards were found`, el Ark no está visible por USB: conectarlo y pulsar el botón de programa del Teensy. Con `teensy-gui`, `SUCCESS` solo significa que se abrió el Teensy Loader: la carga se comprueba en el aparato.
- Para recuperar un Ark colgado: primero lanzar la subida del `.hex` bueno (aunque responda `No Teensy boards were found`) y después pulsar el botón. Al revés, vuelve a grabar el firmware malo. Guardar copia de los `.hex` buenos fuera de carpetas temporales.
- `scripts/patch_framework.py` parchea el core de Teensy (y `SdioTeensy.cpp` de SdFat) en cada build desde `framework-patches/`. Los ficheros copiados se quedan en el framework: otras ramas compiladas después también los llevan. `scripts/boot_first.ld` fija la dirección del arranque: si se actualiza el framework de Teensy, regenerarlo desde su `imxrt1062_t41.ld`.
- **RAM1 en bloques de 32 KB:** el código que no lleva `FLASHMEM` se ejecuta desde ITCM, que se reserva en bloques de 32 KB. Si `code` pasa de un múltiplo de 32768, el espacio para variables locales cae 32 KB de golpe. Mirar la línea `RAM1` de `teensy_size` tras cada cambio.

## Revisión de eficiencia

Cada cambio de firmware (código nuevo, PR integrado o rama mergeada) se revisa contra esta lista. Se revisan solo las líneas nuevas o cambiadas (`git diff`, `git diff master...<rama>` o `gh pr diff <n>`). El informe es una lista corta `fichero:línea — punto incumplido — arreglo propuesto`, o una línea si todo está bien. Los arreglos se explican primero y se aplican solo con el visto bueno (salvo en código que se está escribiendo en esa misma tarea). Después, compilar `teensy41` y comparar RAM1/RAM2/FLASH con el de antes.

### 1. RAM: no crear variables o buffers innecesarios
- Evitar variables globales nuevas (y `static` dentro de funciones, flags, temporizadores): antes, calcular al vuelo, pasar como parámetro o reutilizar.
- Temporizadores que ya existen (no crear otro para lo mismo):
  - `popUpTimer` (`seqData.h`): avisos y pop-ups; mientras hay un aviso, los otros pop-ups no se pintan.
  - `buttonTimer[MAX_BUTTONS + 1]` (`UI.h`): uno por botón, incluidos los clicks de los encoders del core (`ENC_SELECT`, `ENC_VALUE`, `ENC_CORE_3`, `ENC_CORE_4`); se pone a 0 al pulsar y al soltar.
  - `encoderTimer[8]` (`UI.h`): uno por encoder, al girarlo (aceleración).
  - `tftTimer`, `blinkTimer`, `headerWarningTimer`: refresco de pantalla, parpadeos y avisos de cabecera.
- El tipo más pequeño que sirva (`uint8_t`/`int16_t` en vez de `int`/`float`), y `bool` empaquetados si hay muchos.
- Buffers grandes de una sola pantalla o app (osciloscopio, afinador, editores): **dinámicos**, se reservan al abrir y se liberan al cerrar (patrón: `src/scopeUI.h`, `malloc` al entrar, `free` al salir, comprobar `nullptr`). Para datos grandes o persistentes, `extmem_malloc` (PSRAM).
- Nada de arrays grandes en la pila de funciones.
- Nada de `String` ni asignaciones dinámicas en el callback de audio.

### 2. Arrays de valores fijos en PROGMEM
- Tablas, textos, nombres, LUTs, bitmaps: `static const ... PROGMEM` (y `const` siempre).
- Un array `const` sin PROGMEM en Teensy 4 se copia a RAM1: es un error a señalar.
- Excepción: tablas leídas por muestra en el callback de audio, si se ha medido que la flash las ralentiza (DMAMEM/RAM es válido entonces, justificándolo).
- Fuentes: sus `_data[]` e `_index[]` también en PROGMEM. Comprobar con `arm-none-eabi-nm -S` sobre `firmware.elf` que ninguna quede en 0x2000xxxx (DTCM).

### 3. Funciones en FLASHMEM
- Toda función de UI, menús, pintado, carga/guardado, SysEx o setup: `FLASHMEM`.
- **No** en código caliente: `update()` de los `AudioStream`, lo que se llama desde el callback de audio, ISRs, y lo que corre por muestra o por bloque. Eso se queda en ITCM (por defecto) o `FASTRUN`.
- Si una función nueva no lleva FLASHMEM, comprobar por qué.

### 4. Pintado TFT eficiente
- Cada fotograma se pinta entero (`printHeader` borra la pantalla), así que lo que cuesta es el **número de llamadas** y las cuentas para pintar: un `fillRect`/`fillScreen` grande de fondo y dibujar encima, en vez de rellenar huecos con muchas líneas o rects pequeños (como en `printMixer`).
- Cachear lo caro de calcular o de leer (curvas, lecturas de `pat` en PSRAM) y recalcular solo cuando cambia.
- En barras y VU, pintar por capas (fondo, tapa de lo apagado, huecos) en vez de LED a LED.
- Primitivas baratas: círculos pequeños con `fillRect` y quitar las 4 esquinas (o un mini-bitmap), no `drawCircle`/`fillCircle`; `fillRoundRect` solo si el tamaño lo justifica; líneas horizontales y verticales con `drawFastHLine`/`drawFastVLine`, no `drawLine`.
- Texto: evitar `sprintf` con `float` en cada fotograma; usar los formateadores existentes y tablas.
- Colores siempre del tema (`UiHeader`, `Green`…), nunca hex sueltos.

### 5. CPU: evitar float y matemáticas caras si no hace falta
- Entero o punto fijo (`int32_t`, Q15/Q16, desplazamientos) antes que `float`/`double` cuando se pueda.
- `double` vale si hace falta precisión; lo que se señala es el `double` involuntario: un literal `1.0` en vez de `1.0f`, o `sin()`/`pow()` en vez de `sinf()`/`powf()`.
- Nada de `pow`, `exp`, `log`, `sin`, `sqrt`, divisiones ni `%` en bucles o por muestra: LUT en PROGMEM, multiplicar por el inverso precalculado, potencias de 2 con desplazamientos y máscaras.
- En audio, las intrínsecas DSP del Cortex-M7 (`signed_multiply_32x16b`, etc.), como el resto de objetos.

### 6. No recalcular invariantes dentro de bucles
- Lo que no depende de la variable del bucle, antes: punteros base, índices, colores, escalas, `getXxx()` repetidos, inversos.
- Evitar `obj->a->b[i]` repetido dentro del bucle: guardar el puntero en una local.
- Condiciones constantes dentro del bucle: sacarlas fuera, con dos bucles si hace falta.

### 7. Nada en el main loop si no hace falta
- Cada llamada nueva en `loop()` (o en algo que corre en cada vuelta) se ejecuta miles de veces por segundo. Preguntarse cuándo cambia de verdad lo que calcula:
  - si cambia al pulsar un botón o mover un encoder → en `processUI()` o en la función de esa acción;
  - si solo sirve para pintar → en `displayUI()` o sus funciones de pintado;
  - si depende de un evento (nota, clock, carga de proyecto, cambio de ruta) → donde ocurre el evento.
- En el `loop` solo lo que hay que mirar en cada vuelta: entradas, secuenciador, MIDI, audio, timers del sistema.
- Señalarlo también en código ajeno (PR, ramas de colaboradores).

### 8. Otros
- No cambiar el comportamiento de las unidades en la calle (EEPROM, calibración, formatos guardados) sin señalarlo.
- Bloque de audio de **64 muestras** (`AUDIO_BLOCK_SAMPLES = 64`): no asumir 128.
- En constructores de devices, `setClanActive(true)` del propio clan, nunca `setAllClansActive(true)`.

## Estilo de la interfaz

Reglas de diseño que pidió el autor (de la rama `ui-improvements`):
- Estilo técnico y minimalista, con referencia a Teenage Engineering OP-1. Para ideas de diseño, enseñar opciones en una página web antes de flashear.
- **Mayúsculas:** las líneas de un menú que se abre desde el panel van en mayúsculas; las de sus submenús, en minúsculas con inicial mayúscula (`Clock In`), conservando siglas como `MIDI` y `FX`. Las cabeceras y las pantallas de encoders, siempre en mayúsculas.
- **Listas:** el icono va justo después del texto, y los puntos siguen hasta el final de la línea.
- **Sin icono `!`:** el diálogo ya avisa del peligro.
- **Colores de parámetros:** nombre blanco, cian con p-lock y naranja en edición; valor verde, o cian con p-lock. Los gráficos respetan esta lógica.
- **Barras bipolares:** ninguna marca sobresale de la altura de la barra.
- Ya rechazado: toggles, números con ceros de relleno, puntos gruesos al resaltar, columnas a la derecha en Repeats, el bocadillo con pico en los diálogos, títulos de Config a la derecha, líneas de menú de 15 px, esquinas rectas en el bloque inferior de MOD, un color por parámetro o encoder, nodos y líneas de modulación en las barras, rehacer del todo las pantallas STEP, y las opciones de MOD probadas hasta ahora (los 4 bloques son las 4 posiciones de los encoders).

## Hardware que no se deduce del código

- Esquemas de las dos placas en `docs/hardware/`, en PDF: `ARK_CORE_V1a.pdf` (procesador, audio, CV, MIDI, pantalla, SD) y `ARK_Control_V1.pdf` (RP2350 con las teclas, sus LEDs y los encoders). Son del hardware NORMAL. Los `.sch` de Eagle se quitaron el 2026-12-21 (siguen en el historial de git, commit 7648fe3).
- Los cuatro encoders del core están en **dos filas**, no en una:
  ```
  ENC_SELECT   ENC_VALUE
  ENC_CORE_3   ENC_CORE_4
  ```
  La columna izquierda responde NO y la derecha SÍ. Suponer una sola fila, por el orden del enum, ya causó un fallo.
- La pantalla y las barras de parámetros están centradas en 79,5, entre dos píxeles: un elemento de ancho impar no puede quedar centrado, así que se usan anchos pares.
- Si un comportamiento no se explica leyendo el código, añadir `Serial.printf` temporales y leer el puerto serie.
