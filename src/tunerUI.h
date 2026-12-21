// Afinador de UTILITIES, versión ligera (sustituye al antiguo tuner.h, el de YIN).
//
// No tiene muestreo propio: cvAdcUpdate() (cvAdcDma.h) le pasa con tunerFeed() las tomas de la entrada elegida
// (tunerInput, 0..5: CV A..F), que ya lee el ADC por DMA a TUNER_FS. Cuando el buffer se llena, pide repintado;
// al pintar, drawTuner() (con tunerProcess()) mide por cruces con histéresis y le pasa la frecuencia a tunerSetFrequency(), que la suaviza según
// FAST / MEDIUM / SLOW; drawTuner() la pinta. Sin interrupciones, sin floats por muestra; el buffer (4 KB, RAM2)
// solo existe con el afinador abierto.
#pragma once


bool tunerActive = false;
uint8_t tunerInput = 0;                          // 0..5: CV A..F
uint8_t tunerSpeed = 1;                          // 0 FAST, 1 MEDIUM, 2 SLOW

// ─── Tomas ──────────────────────────────────────────────────────────────────
const uint32_t TUNER_FS = 20000;                 // tomas por segundo: tiene que ser CV_ADC_RATE (cvAdcDma.h lo comprueba)
const uint16_t TUNER_BUF = 2048;                 // ~100 ms: dos periodos de A0 (27,5 Hz), una medida cada ~100 ms
static uint16_t* tunerBuf = nullptr;             // lecturas de 12 bits; malloc al abrir, free al salir
static uint16_t tunerCount = 0;                  // tomas guardadas; se vacía al medir

// Desde cvAdcUpdate(), una toma de la entrada elegida. Lleno: no se guarda más hasta que se mida al pintar.
inline void tunerFeed(uint16_t value)
{
    if(tunerBuf != nullptr && tunerCount < TUNER_BUF)
    {
        tunerBuf[tunerCount++] = value;
        if(tunerCount == TUNER_BUF) displayNeedsUpdate = true; // lleno: a medir en el siguiente pintado
    }
}

// ─── Medida mostrada ────────────────────────────────────────────────────────
static bool tunerHasSignal = false;
static float tunerCents = 0;                     // desviación suavizada, en cents
static int16_t tunerNote = 0;                    // nota MIDI mostrada
static float tunerFreq = 0;                      // frecuencia mostrada
static float tunerMidiSmooth = 0;                // pitch suavizado en notas MIDI con decimales
static float tunerRecent[3];                     // FAST: mediana de las tres últimas medidas
static uint8_t tunerRecentCount = 0;
static elapsedMillis tunerSinceGood;             // desde la última medida válida
static elapsedMillis tunerSinceMeasure;          // entre medidas, para el suavizado

// La de Global Pitch: el ARK cambia la frecuencia de muestreo, y con ella todo el audio
FLASHMEM
static float tunerReferenceA()
{
    return (440.0f * newSampleRate) / 44100.0f;
}

// Entrada para el detector: una frecuencia medida, en Hz
FLASHMEM
void tunerSetFrequency(float freq)
{
    if(!tunerActive || freq <= 0.0f) return;
    const float midi = 69.0f + 12.0f * log2f(freq / tunerReferenceA());
    const float sinceMs = max(1.0f, (float)(uint32_t)tunerSinceMeasure);
    tunerSinceMeasure = 0;
    tunerSinceGood = 0;

    if(tunerSpeed == 0)
    {
        // FAST: mediana de las tres últimas, quita los saltos sueltos sin retrasar
        if(tunerRecentCount < 3) tunerRecent[tunerRecentCount++] = midi;
        else { tunerRecent[0] = tunerRecent[1]; tunerRecent[1] = tunerRecent[2]; tunerRecent[2] = midi; }
        float a = tunerRecent[0], b = tunerRecentCount > 1 ? tunerRecent[1] : a, c = tunerRecentCount > 2 ? tunerRecent[2] : b;
        tunerMidiSmooth = max(min(a, b), min(max(a, b), c));
    }
    else
    {
        // MEDIUM y SLOW: media exponencial de unos 150 y 400 ms; un cambio de más de medio tono empieza de cero
        const float tau = tunerSpeed == 1 ? 150.0f : 400.0f;
        const float k = 1.0f - expf(-sinceMs / tau);
        if(!tunerHasSignal || fabsf(midi - tunerMidiSmooth) > 0.5f) tunerMidiSmooth = midi;
        else tunerMidiSmooth += (midi - tunerMidiSmooth) * k;
        tunerRecentCount = 0;
    }

    tunerNote = (int16_t)lroundf(tunerMidiSmooth);
    tunerCents = (tunerMidiSmooth - tunerNote) * 100.0f;
    tunerFreq = tunerReferenceA() * exp2f((tunerMidiSmooth - 69.0f) / 12.0f);
    tunerHasSignal = true;
    displayNeedsUpdate = true;
}

// Entrada para el detector: ha perdido la señal
FLASHMEM
void tunerSetNoSignal()
{
    if(!tunerHasSignal) return;
    tunerHasSignal = false;
    tunerRecentCount = 0;
    displayNeedsUpdate = true;
}

// Medida por cruces con histéresis (el afinador de audio de Vinia, adaptado a las lecturas del ADC):
// un cruce cuenta al subir por highLevel solo si antes ha bajado de lowLevel, así el ruido cerca del nivel
// no da periodos falsos. Los niveles salen del mínimo y máximo de la medida anterior. El resultado es
// periodos / tiempo entre el primer y el último cruce, cada uno interpolado entre dos tomas.
// Devuelve 0 si no hay medida válida (silencio, o menos de un periodo).
static bool tunerLevelsValid = false;

FLASHMEM
static float tunerMeasure(const uint16_t* buf, uint16_t count)
{
    static int16_t lowLevel = 0, highLevel = 0;
    // por debajo de esto es ruido o silencio: 16 cuentas de 12 bits, unos 60 mV de pico a pico
    const int32_t MIN_RANGE = 16;

    const bool measure = tunerLevelsValid;
    int16_t minValue = 32767, maxValue = -32768;
    int16_t lastValue = 0;
    bool armed = false;
    float firstCross = 0, lastCross = 0;
    uint16_t crossings = 0;

    // la entrada está invertida (más voltios, menos cuentas), pero para la frecuencia da igual
    for(uint16_t i = 0; i < count; i++)
    {
        const int16_t value = buf[i];
        if(value < minValue) minValue = value;
        if(value > maxValue) maxValue = value;
        if(measure)
        {
            if(value < lowLevel)
            {
                armed = true;
            }
            else if(armed && value >= highLevel)
            {
                armed = false;
                // lastValue < highLevel seguro: desde que se armó no ha llegado a highLevel
                lastCross = i - 1 + float(highLevel - lastValue) / float(value - lastValue);
                if(crossings == 0) firstCross = lastCross;
                crossings++;
            }
        }
        lastValue = value;
    }

    const int32_t range = int32_t(maxValue) - minValue;
    tunerLevelsValid = count > 0 && range >= MIN_RANGE;
    if(!tunerLevelsValid) return 0;
    const int32_t mid = (int32_t(maxValue) + minValue) / 2;
    lowLevel = mid - range / 4;
    highLevel = mid + range / 4;

    if(crossings < 2 || lastCross <= firstCross) return 0;
    return (float)TUNER_FS * (crossings - 1) / (lastCross - firstCross);
}

// Al pintar (desde drawTuner): con el buffer lleno, se mide y se vacía para la siguiente ventana
FLASHMEM
static void tunerProcess()
{
    if(!tunerActive) return;

    // buffer lleno: se mide y se vacía para la siguiente ventana
    if(tunerBuf != nullptr && tunerCount >= TUNER_BUF)
    {
        const float freq = tunerMeasure(tunerBuf, tunerCount);
        tunerCount = 0;
        if(freq > 0.0f) tunerSetFrequency(freq);
    }

#ifdef TUNER_UI_DEMO
    // sin señal: una nota que oscila ±40 cents alrededor de A4 cada 4 s, con una medida cada 30 ms
    static elapsedMillis demoTick;
    if(!tunerLevelsValid && demoTick >= 30)
    {
        demoTick = 0;
        const float cents = 40.0f * sinf(millis() * (2.0f * 3.14159265f / 4000.0f));
        tunerSetFrequency(tunerReferenceA() * exp2f(cents / 1200.0f));
    }
#endif

    // 300 ms sin medida válida: sin señal
    if(tunerHasSignal && tunerSinceGood > 300) tunerSetNoSignal();
}

// ─── Arranque, parada y ajustes ─────────────────────────────────────────────
FLASHMEM
void setTuner(bool enabled)
{
    if(enabled == tunerActive) return;
    if(enabled)
    {
        // el buffer solo existe con el afinador abierto (heap en RAM2)
        tunerCount = 0;
        tunerBuf = (uint16_t*)malloc(TUNER_BUF * sizeof(uint16_t));
    }
    else
    {
        // primero se deja de llenar, luego se libera
        uint16_t* buf = tunerBuf;
        tunerBuf = nullptr;
        free(buf);
    }
    tunerActive = enabled;
    tunerHasSignal = false;
    tunerLevelsValid = false;
    tunerRecentCount = 0;
    tunerSinceMeasure = 0;
    displayNeedsUpdate = true;
}

FLASHMEM
void tunerSelectInput(int8_t amount)
{
    const uint8_t next = constrain((int16_t)tunerInput + amount, 0, 5);
    if(next == tunerInput) return;
    tunerInput = next;
    tunerCount = 0;         // otra entrada: lo guardado y lo medido ya no valen
    tunerLevelsValid = false;
    tunerHasSignal = false;
    tunerRecentCount = 0;
    displayNeedsUpdate = true;
}

FLASHMEM
void tunerSelectSpeed(int8_t amount)
{
    tunerSpeed = constrain((int16_t)tunerSpeed + amount, 0, 2);
    tunerRecentCount = 0;
    displayNeedsUpdate = true;
}

// ─── Pantalla (opción B: aguja) — igual que en el antiguo tuner.h ──────────────────────
// Escala de un color RGB565 hacia negro: 0 apagado, 256 sin cambios
FLASHMEM
static uint16_t tunerDim(uint16_t c, uint16_t level)
{
    const uint16_t r = ((c >> 11) & 31) * level >> 8;
    const uint16_t g = ((c >> 5) & 63) * level >> 8;
    const uint16_t b = (c & 31) * level >> 8;
    return (r << 11) | (g << 5) | b;
}

// Mezcla RGB565: t de 0 (a) a 256 (b)
FLASHMEM
static uint16_t tunerMix(uint16_t a, uint16_t b, uint16_t t)
{
    const int16_t r = ((a >> 11) & 31) + ((((int16_t)((b >> 11) & 31) - ((a >> 11) & 31)) * t) >> 8);
    const int16_t g = ((a >> 5) & 63) + ((((int16_t)((b >> 5) & 63) - ((a >> 5) & 63)) * t) >> 8);
    const int16_t bl = (a & 31) + ((((int16_t)(b & 31) - (a & 31)) * t) >> 8);
    return (r << 11) | (g << 5) | bl;
}

// Verde en la nota; fuera de ella, degradado de amarillo a rojo hasta el borde de la escala (±50 cents)
FLASHMEM
static uint16_t tunerZoneColor(float cents)
{
    const float a = fabsf(cents);
    if(a <= 3.0f) return UiVuGreen;
    const float t = constrain((a - 3.0f) / (50.0f - 3.0f), 0.0f, 1.0f);
    return tunerMix(UiVuYellow, UiVuRed, (uint16_t)(t * 256.0f));
}

// LED de 4x4 sin los 4 píxeles de las esquinas: los mismos píxeles que fillRoundRect(x, y, 4, 4, 1), con 3 llamadas
static inline void tunerLed(int16_t x, int16_t y, uint16_t color)
{
    tft.drawFastHLine(x + 1, y, 2, color);
    tft.fillRect(x, y + 1, 4, 2, color);
    tft.drawFastHLine(x + 1, y + 3, 2, color);
}

// Letras de 5x7 para la nota, en el formato de los dígitos del display de tempo (bit 4 a la izquierda)
static const uint8_t TUNER_GLYPHS[][7] PROGMEM = {
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, // A
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, // B
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, // C
    {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}, // D
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, // E
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, // F
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, // G
    {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}, // #
    {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1E}, // b
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, // -
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, // 0
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, // 2
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, // 3
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // 4
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // 5
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // 6
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // 8
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // 9
};

FLASHMEM
static int8_t tunerGlyphIndex(char ch)
{
    if(ch >= 'A' && ch <= 'G') return ch - 'A';
    if(ch == '#') return 7;
    if(ch == 'b') return 8;
    if(ch == '-') return 9;
    if(ch >= '0' && ch <= '9') return 10 + ch - '0';
    return -1;
}

extern const char keyName[48][8];

// Nota y octava en una rejilla de 17 x 7 LEDs: letra, alteración y octava, centradas si no hay alteración
FLASHMEM
static void tunerDrawNote(uint16_t unlit)
{
    char glyph[3] = {'-', '-', 0};
    uint8_t count = 2;
    if(tunerHasSignal)
    {
        const int16_t note = constrain(tunerNote, 0, 127);
        const char* name = keyName[note % 12 + (accidentalMode * 12)];
        const int8_t octave = constrain(note / 12 - 1, 0, 9);
        glyph[0] = name[0];
        if(name[1] == '#' || name[1] == 'b')
        {
            glyph[1] = name[1];
            glyph[2] = '0' + octave;
            count = 3;
        }
        else glyph[1] = '0' + octave;
    }
    const int8_t starts3[3] = {0, 6, 12};
    const int8_t starts2[2] = {3, 9};
    const int8_t* starts = count == 3 ? starts3 : starts2;
    // el glifo de cada letra se busca una vez, no en cada LED
    int8_t idx[3];
    for(uint8_t g = 0; g < count; g++) idx[g] = tunerGlyphIndex(glyph[g]);
    const int16_t OX = 38, OY = 21;
    for(int16_t row = 0; row < 7; row++)
    {
        // la fila de la rejilla como 17 bits: cada letra pone sus 5 columnas en su sitio
        uint32_t lit = 0;
        for(uint8_t g = 0; g < count; g++)
            if(idx[g] >= 0) lit |= (uint32_t)pgm_read_byte(&TUNER_GLYPHS[idx[g]][row]) << (12 - starts[g]);
        for(int16_t col = 0; col < 17; col++)
            tunerLed(OX + col * 5, OY + row * 5, (lit & ((uint32_t)1 << (16 - col))) ? White : unlit);
    }
}

FLASHMEM
void drawTuner()
{
    tunerProcess();

    // LEDs apagados como en el display de tempo: el gris más oscuro del tema al 70 %
    const uint16_t unlit = ((DarkerGrey >> 1) & 0x7BEF) + ((DarkerGrey >> 3) & 0x18E3) + ((DarkerGrey >> 4) & 0x0861);
    tunerDrawNote(unlit);

    // aguja: campo de 31 x 5 LEDs para ±50 cents, con marcas cada 10 cents y el centro en verde
    const int16_t OX = 3, OY = 64;
    for(int16_t c = 0; c <= 30; c += 5)
    {
        const bool centre = c == 15;
        const int16_t h = centre ? 4 : 2;
        tft.fillRect(OX + c * 5 + 1, 59, 2, h, centre ? UiVuGreen : DarkGrey);
    }
    const float needle = tunerHasSignal ? constrain(tunerCents / 50.0f * 15.0f, -15.0f, 15.0f) : 0.0f;
    const uint16_t zone = tunerZoneColor(tunerCents);
    // el color solo depende de la columna: se calcula una vez por columna y se pintan sus 5 LEDs
    const uint16_t centreColor = tunerDim(UiVuGreen, 102);
    const uint16_t nearColor = tunerDim(zone, 115);
    for(int16_t c = 0; c < 31; c++)
    {
        uint16_t color = c == 15 ? centreColor : unlit;
        if(tunerHasSignal)
        {
            const float dist = fabsf((c - 15) - needle);
            if(dist < 0.5f) color = zone;
            else if(dist < 1.5f) color = nearColor;
        }
        for(int16_t row = 0; row < 5; row++) tunerLed(OX + c * 5, OY + row * 5, color);
    }

    // frecuencia y cents
    char buffer[16];
    if(tunerHasSignal)
    {
        tft.setFont(Arial_10);
        tft.setTextColor(White);
        if(tunerFreq >= 1000.0f) sprintf(buffer, "%d Hz", (int)lroundf(tunerFreq));
        else sprintf(buffer, "%.1f Hz", tunerFreq);
        tft.setCursor(4, 94);
        tft.print(buffer);
        const int cents = (int)lroundf(tunerCents);
        sprintf(buffer, cents > 0 ? "+%d ct" : "%d ct", cents);
        tft.setTextColor(zone);
        tft.setCursor(156 - tft.strPixelLen(buffer), 94);
        tft.print(buffer);
    }
    else
    {
        tft.setFont(Arial_9);
        tft.setTextColor(LightGrey);
        tft.setCursor(80, 98, true);
        tft.print("NO SIGNAL");
    }

    // entrada a la izquierda y velocidad a la derecha, como los encoders que las cambian
    tft.drawFastHLine(0, 111, 160, DarkGrey);
    tft.drawFastVLine(79, 112, 14, DarkGrey);
    tft.setFont(Arial_10);
    tft.setTextColor(LightGrey);
    sprintf(buffer, "CV %c", 'A' + tunerInput);
    tft.setCursor(40, 119, true);
    tft.print(buffer);
    static const char* const SPEEDS[3] = {"FAST", "MEDIUM", "SLOW"};
    tft.setCursor(120, 119, true);
    tft.print(SPEEDS[tunerSpeed]);
}
