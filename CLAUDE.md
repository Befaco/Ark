# Ark (Tukra-mkII)

Firmware del Ark: secuenciador y sintetizador de 16 pistas sobre un Teensy 4.1, con pantalla TFT de 160 × 128. PlatformIO, C++, librería de audio de Teensy (fork con cambios propios en `lib/Audio`).

Toda la documentación está en `docs/`. Antes de tocar nada:

1. **Comprueba la rama** (`git branch --show-current`).
2. **Lee la política**: `docs/desarrollo/politica.md` (principios, ramas, builds, revisión de eficiencia, estilo de la UI).
3. **Lee el mapa**: `docs/mapa/README.md` y el fichero de la zona en la que vas a trabajar.

Lo esencial:
- Hay unidades en la calle: no cambies sin avisar lo que se guarda (EEPROM, calibración, proyectos) ni los números de los enums de devices y FX.
- Firmware con cuidado: diagnostica, explica y pregunta antes de cambiar; nada de arreglos especulativos.
- 16 pistas: todo tiene que ser barato en CPU y RAM. Bloque de audio de 64 muestras. Nada nuevo en el `loop()`, pocas variables nuevas.
- Compila solo `pio run -e teensy41`. Commit y push solo cuando se pida.
- Al cambiar una zona, actualiza su mapa (`docs/mapa/`).
- Usa el skill `ark-review` al escribir firmware o mergear.
- Di siempre si algo se ha probado en el Ark o solo compila.
