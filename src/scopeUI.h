// Osciloscopio de UTILITIES, versión ligera: la interfaz y la estética del antiguo scope.h, sin muestreo
// propio. Aspecto de tubo de fósforo: las seis entradas CV a la vez, cada una de un color, con estela del barrido
// anterior. Con bases rápidas el barrido espera al disparo; desde SCOPE_ROLL_FROM, modo rueda sin disparo.
//
// Datos, con malloc y free (heap en RAM2):
// - En bruto: cvAdcUpdate() (cvAdcDma.h) copia en cada bloque de audio las tomas nuevas de los canales encendidos,
//   en 12 bits, sin procesar (scopeRaw[ch], SCOPE_RAW_CAP tomas = 4 KB por canal: lo que entra entre dos pintados
//   con margen). Cada canal tiene el suyo solo mientras está encendido. Al arrancar el Ark, solo el canal A; luego
//   se recuerdan los canales encendidos. Sin memoria para alguno: se apaga y "Not enough memory".
// - De pantalla: por canal y columna, la fila de arriba y la de abajo ya en píxeles (scopeDisp, 6 x 160 x 2 bytes),
//   fijo mientras el osciloscopio está abierto. Sin memoria para él: "Not enough memory" y no se activa.
// Al pintar: la estela en tenue con lo que hay en scopeDisp, luego se procesan las tomas en bruto (disparo, mínimo y
// máximo de cada columna, escala a píxeles), se pinta en intenso y se vacía el buffer en bruto.
#pragma once

// Estela del barrido anterior en tenue: casi no se nota, desactivada de momento. Si vuelve, mejor solo hasta
// 4 ms/div (con bases más lentas el barrido no cabe en un pintado y la estela no se ve, pero dobla el pintado).
// #define SCOPE_TRAIL

// ─── Ajustes ────────────────────────────────────────────────────────────────
const uint32_t SCOPE_FS = 20000;                 // tomas por segundo de cada entrada: tiene que ser CV_ADC_RATE
const int16_t SCOPE_COLS = 160;
// tomas por columna de cada base de tiempo: con 16 columnas por división, ms/div = N * 0,8
static const uint16_t SCOPE_SPC[] = {1, 2, 5, 10, 25, 50, 125, 250, 625, 1250};
const uint8_t SCOPE_TIME_COUNT = sizeof(SCOPE_SPC) / sizeof(SCOPE_SPC[0]);
const uint8_t SCOPE_ROLL_FROM = 5;               // 40 ms/div: desde aquí, modo rueda sin disparo
static const float SCOPE_VOLTS[] = {0.5f, 1.0f, 2.0f, 5.0f};
enum ScopeSlope : uint8_t { SCOPE_RISING, SCOPE_FALLING, SCOPE_AUTO };
// los tres primeros son del canal elegido arriba a la derecha; TRIG y SYNC son de todo el osciloscopio
enum ScopeParam : uint8_t { SCOPE_PARAM_VOLTS, SCOPE_PARAM_OFFSET, SCOPE_PARAM_ONOFF, SCOPE_PARAM_TRIG, SCOPE_PARAM_SYNC, SCOPE_PARAM_COUNT };

bool scopeActive = false;
// canales encendidos: solo esos se copian y se pintan. Al arrancar, solo el A (6 a la vez es un mareo); luego se
// recuerdan al salir y volver a entrar (no se guardan en la EEPROM)
bool scopeOn[6] = {true, false, false, false, false, false};
uint8_t scopeTime = 1;                           // 1,6 ms/div
uint8_t scopeChannel = 0;                        // canal que se edita, con el encoder de arriba a la derecha
uint8_t scopeVolt[6] = {2, 2, 2, 2, 2, 2};       // 2 V/div
int8_t scopePos[6] = {0, 0, 0, 0, 0, 0};         // offset de cada canal, en medios voltios
uint8_t scopeSync = 0;                           // canal maestro: el que dispara
int8_t scopeTrig = 2;                            // en medios voltios: +1 V, va mejor con triangulares
uint8_t scopeSlope = SCOPE_RISING;
uint8_t scopeParam = SCOPE_PARAM_VOLTS;          // el que edita el encoder de abajo a la derecha
bool scopeHold = false;

// ─── Geometría y colores del tubo ───────────────────────────────────────────
const int16_t SCOPE_GY = 20, SCOPE_DW = 16, SCOPE_DH = 10, SCOPE_GH = 80, SCOPE_MID = SCOPE_GY + SCOPE_GH / 2;
const int16_t SCOPE_Y_TOP = SCOPE_GY + 1, SCOPE_Y_BOTTOM = SCOPE_GY + SCOPE_GH - 1; // filas donde se pintan los trazos
#define SCOPE_RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
// Colores del tema (se leen al dibujar): retícula y textos en grises, y cada canal de un color.
// El canal A usa el color de osciloscopio del tema; los demás son fijos para distinguirse entre sí.
static const uint16_t SCOPE_FIXED_COLOR[6] = {
    0,                        // A: UiScope del tema
    SCOPE_RGB(255, 190, 60),  // B ámbar
    SCOPE_RGB(90, 220, 255),  // C cian
    SCOPE_RGB(255, 110, 200), // D magenta
    SCOPE_RGB(240, 240, 110), // E amarillo
    SCOPE_RGB(255, 120, 90),  // F coral
};
#define SCOPE_CH_COLOR(ch) ((ch) == 0 ? UiScope : SCOPE_FIXED_COLOR[ch])
#define SCOPE_GRID DarkerGrey
#define SCOPE_AXIS DarkGrey
#define SCOPE_TEXT LightGrey
#define SCOPE_MARKER White

// letras de los canales en la cabecera: paso y centro de la A
const int16_t SCOPE_LETTER_PITCH = 12;
const int16_t SCOPE_LETTER_X = 157 - 5 * SCOPE_LETTER_PITCH - 6;

FLASHMEM
static uint16_t scopeDim(uint16_t c, uint16_t level) // level de 0 a 256
{
    return ((((c >> 11) & 31) * level >> 8) << 11) | ((((c >> 5) & 63) * level >> 8) << 5) | ((c & 31) * level >> 8);
}

// Voltios de una lectura de 12 bits del canal ch, con la misma escala y el mismo offset que cvVoct
FLASHMEM
static float scopeVoltsOf(uint8_t ch, int16_t raw)
{
    return 10.0f - (200.0f + raw * 62.5f - cvInOffset[ch]) / 17000.0f;
}

// lectura de 12 bits para un nivel en voltios (la entrada está invertida: más voltios, menos cuentas)
FLASHMEM
static float scopeRawForVolts(uint8_t ch, float volts)
{
    return ((10.0f - volts) * 17000.0f - 200.0f + cvInOffset[ch]) / 62.5f;
}

// ─── Buffers ────────────────────────────────────────────────────────────────
const uint16_t SCOPE_RAW_CAP = 2048;             // ~100 ms por canal: lo que entra entre dos pintados (40 ms) con margen
// tomas de 12 bits de cada canal: 4 KB que solo existen con el canal encendido (scopeOn[ch] <=> scopeRaw[ch] != nullptr)
static uint16_t* scopeRaw[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static uint16_t scopeRawCount = 0;               // tomas guardadas por canal desde el último pintado (común a todos)
static bool scopeRawGap = false;                 // faltan tomas (buffer lleno o anillo del ADC desbordado)
static uint32_t scopeRawFullCount = 0;           // tomas descartadas por buffer lleno (diagnóstico)

// Columna de pantalla: fila de arriba en el byte bajo y la de abajo en el alto. Vacía: arriba > abajo.
static uint16_t* scopeDisp = nullptr;            // [6][SCOPE_COLS]
const uint16_t SCOPE_COL_EMPTY = 0x00FF;
#define SCOPE_COL(top, bottom) (uint16_t)((uint16_t)(top) | ((uint16_t)(bottom) << 8))
#define SCOPE_COL_TOP(c) (int16_t)((c) & 0xFF)
#define SCOPE_COL_BOTTOM(c) (int16_t)((c) >> 8)

// Desde cvAdcUpdate(): una toma de los seis canales (los apagados no se guardan)
inline void scopeFeed(const uint16_t* values)
{
    if(scopeRawCount >= SCOPE_RAW_CAP)
    {
        scopeRawGap = true;
        scopeRawFullCount++; // para el aviso por serie de cvAdcDma.h
        return;
    }
    for(uint8_t ch = 0; ch < 6; ch++)
        if(scopeRaw[ch] != nullptr) scopeRaw[ch][scopeRawCount] = values[ch];
    scopeRawCount++;
    displayNeedsUpdate = true; // tomas nuevas: se procesan y se pintan en el siguiente refresco
}

// Buffer en bruto de un canal: se reserva al encenderlo y se libera al apagarlo
FLASHMEM
static bool scopeAllocChannel(uint8_t ch)
{
    if(scopeRaw[ch] == nullptr) scopeRaw[ch] = (uint16_t*)malloc(SCOPE_RAW_CAP * sizeof(uint16_t));
    return scopeRaw[ch] != nullptr;
}

FLASHMEM
static void scopeFreeChannel(uint8_t ch)
{
    uint16_t* raw = scopeRaw[ch];
    scopeRaw[ch] = nullptr;
    free(raw);
}

// ─── Estado del procesado (se mantiene entre pintados) ──────────────────────
enum ScopeState : uint8_t { SCOPE_WAIT, SCOPE_FILL };
static uint8_t scopeState = SCOPE_WAIT;
static uint16_t scopeCol = 0;                    // columna que se está rellenando
static uint16_t scopeColN = 0;                   // tomas ya acumuladas en esa columna
static uint16_t scopeColLo[6], scopeColHi[6];    // mínimo y máximo de esa columna, en cuentas
static uint32_t scopeWaited = 0;                 // tomas esperando al disparo
static bool scopeTrigArmed = false;              // histéresis del disparo
static bool scopeRollFilled = false;             // modo rueda: ya ha dado una vuelta
static bool scopeHasTrace = false;               // hay algo pintado (para la estela)
const int16_t SCOPE_TRIG_HYST = 12;              // cuentas de 12 bits, ~45 mV
const uint32_t SCOPE_AUTO_WAIT = SCOPE_FS / 5;   // 200 ms sin disparo: se dibuja igual

// escala de cada canal en coma fija: fila = (A + B * cuentas) >> 16
static int32_t scopeScaleA[6], scopeScaleB[6];

FLASHMEM
static void scopeUpdateScale(uint8_t ch)
{
    const float V = SCOPE_VOLTS[scopeVolt[ch]];
    const float p = scopePos[ch] * 0.5f;
    // fila = MID - (voltios + offset) / V * DH, con voltios = 10 - (200 + cuentas * 62,5 - offset de calibración) / 17000
    const float A = SCOPE_MID - SCOPE_DH / V * (10.0f + p - (200.0f - cvInOffset[ch]) / 17000.0f);
    const float B = SCOPE_DH / V * 62.5f / 17000.0f;
    scopeScaleA[ch] = (int32_t)lroundf(A * 65536.0f) + 32768; // +0,5 para redondear
    scopeScaleB[ch] = (int32_t)lroundf(B * 65536.0f);
}

static inline uint8_t scopeRowOf(uint8_t ch, uint16_t raw)
{
    const int32_t y = (scopeScaleA[ch] + scopeScaleB[ch] * (int32_t)raw) >> 16;
    return (uint8_t)constrain(y, (int32_t)SCOPE_Y_TOP, (int32_t)SCOPE_Y_BOTTOM);
}

// Medidas del canal elegido.
// - Nivel: mínimo y máximo por ventanas de 250 ms; Vpp, Vp y los niveles de los cruces salen de las últimas ventanas
//   que cubren lo que se ve en pantalla (entre 1 y 4 s), así un LFO lento no se mide sobre un trozo de su onda.
// - Frecuencia: cruces con histéresis (como el afinador) contados sin cortar entre ventanas; se calcula al juntar
//   al menos 3 cruces y 50 ms, así se miden LFOs lentos y las notas promedian muchos periodos. 8 s sin cruces: sin frecuencia.
static float scopeFreq = 0;                      // 0: sin periodo claro
static float scopeVpp = 0;
static float scopeVp = 0;                        // pico: la tensión más alta
static bool scopeHasLevel = false;
const uint32_t SCOPE_MEASURE_WINDOW = SCOPE_FS / 4;
const uint8_t SCOPE_MEASURE_WINDOWS = 16;        // 4 s de historia de nivel
static uint16_t scopeMeasWinLo[SCOPE_MEASURE_WINDOWS], scopeMeasWinHi[SCOPE_MEASURE_WINDOWS];
static uint8_t scopeMeasWinCount = 0, scopeMeasWinNext = 0;
static uint32_t scopeMeasN = 0;                  // tomas de la ventana en curso
static uint16_t scopeMeasLo = 0xFFFF, scopeMeasHi = 0;
static int16_t scopeMeasLow = 0, scopeMeasHigh = 0; // niveles de histéresis
static bool scopeMeasLevels = false, scopeMeasArmed = false;
static int16_t scopeMeasLast = 0;
static uint32_t scopeMeasT = 0;                  // tomas desde el cruce que hace de origen de la medida
static uint32_t scopeMeasSinceCross = 0;         // tomas desde el último cruce
static float scopeMeasFirst = 0, scopeMeasLastCross = 0;
static uint16_t scopeMeasCrossings = 0;

FLASHMEM
static void scopeMeasureReset()
{
    scopeMeasN = 0;
    scopeMeasLo = 0xFFFF;
    scopeMeasHi = 0;
    scopeMeasWinCount = 0;
    scopeMeasWinNext = 0;
    scopeMeasLevels = false;
    scopeMeasArmed = false;
    scopeMeasCrossings = 0;
    scopeMeasT = 0;
    scopeMeasSinceCross = 0;
}

// Canal que dispara: el maestro de SYNC
FLASHMEM
static uint8_t scopeTrigSource()
{
    return scopeSync;
}

FLASHMEM
static void scopeClearChannel(uint8_t ch)
{
    if(scopeDisp == nullptr) return;
    for(int16_t x = 0; x < SCOPE_COLS; x++) scopeDisp[ch * SCOPE_COLS + x] = SCOPE_COL_EMPTY;
}

// Barrido nuevo esperando al disparo, con la columna en curso vacía
FLASHMEM
static void scopeRestartSweep()
{
    scopeState = SCOPE_WAIT;
    scopeCol = 0;
    scopeColN = 0;
    scopeWaited = 0;
    scopeTrigArmed = false;
}

// Todo vacío: al abrir, al cambiar la base de tiempo y al soltar HOLD
FLASHMEM
static void scopeReset()
{
    scopeRawCount = 0;
    scopeRawGap = false;
    scopeRollFilled = false;
    scopeHasTrace = false;
    scopeHasLevel = false;
    scopeFreq = 0;
    scopeRestartSweep();
    scopeMeasureReset();
    for(uint8_t ch = 0; ch < 6; ch++) { scopeClearChannel(ch); scopeUpdateScale(ch); }
}

// Reescala lo ya pintado de un canal al cambiar VOLTS u OFFSET, alrededor de su línea de 0 V
FLASHMEM
static void scopeRescale(uint8_t ch, float oldV, float oldP)
{
    scopeUpdateScale(ch);
    if(scopeDisp == nullptr) return;
    const float newV = SCOPE_VOLTS[scopeVolt[ch]];
    const float newP = scopePos[ch] * 0.5f;
    const float k = oldV / newV;
    const float shift = (newP - oldP) * SCOPE_DH / newV;
    for(int16_t x = 0; x < SCOPE_COLS; x++)
    {
        uint16_t& c = scopeDisp[ch * SCOPE_COLS + x];
        if(c == SCOPE_COL_EMPTY) continue;
        const float t = SCOPE_MID - (SCOPE_MID - SCOPE_COL_TOP(c)) * k - shift;
        const float b = SCOPE_MID - (SCOPE_MID - SCOPE_COL_BOTTOM(c)) * k - shift;
        c = SCOPE_COL(constrain((int16_t)lroundf(t), SCOPE_Y_TOP, SCOPE_Y_BOTTOM),
                      constrain((int16_t)lroundf(b), SCOPE_Y_TOP, SCOPE_Y_BOTTOM));
    }
}

// ─── Procesado de las tomas en bruto (al pintar) ────────────────────────────
// Medida del canal elegido, toma a toma
static inline void scopeMeasureSample(int16_t v)
{
    // mínimo y máximo sin signo: scopeMeasLo empieza en 0xFFFF (con signo sería -1 y nunca bajaría)
    if((uint16_t)v < scopeMeasLo) scopeMeasLo = v;
    if((uint16_t)v > scopeMeasHi) scopeMeasHi = v;
    if(scopeMeasCrossings == 0) scopeMeasT = 0;  // el tiempo se cuenta desde el primer cruce
    if(scopeMeasLevels)
    {
        // como el afinador: se arma al bajar de un nivel y cuenta al subir del otro, interpolando el cruce
        if(v < scopeMeasLow) scopeMeasArmed = true;
        else if(scopeMeasArmed && v >= scopeMeasHigh)
        {
            scopeMeasArmed = false;
            scopeMeasSinceCross = 0;
            // en coma flotante: scopeMeasT es sin signo y en el primer cruce vale 0 (0 - 1 daría 4294967295)
            scopeMeasLastCross = (float)scopeMeasT - 1.0f + float(scopeMeasHigh - scopeMeasLast) / float(v - scopeMeasLast);
            if(scopeMeasCrossings == 0) scopeMeasFirst = scopeMeasLastCross;
            // al menos dos periodos y 50 ms de señal: los LFOs lentos con 3 cruces, las notas con decenas de periodos
            if(++scopeMeasCrossings >= 3 && scopeMeasLastCross - scopeMeasFirst >= SCOPE_FS / 20)
            {
                scopeFreq = (float)SCOPE_FS * (scopeMeasCrossings - 1) / (scopeMeasLastCross - scopeMeasFirst);
                // el último cruce pasa a ser el primero de la siguiente medida
                scopeMeasT -= (uint32_t)scopeMeasLastCross;
                scopeMeasFirst = scopeMeasLastCross = scopeMeasLastCross - (uint32_t)scopeMeasLastCross;
                scopeMeasCrossings = 1;
            }
        }
    }
    scopeMeasLast = v;
    scopeMeasT++;
    // 8 s sin cruces (por debajo de ~0,125 Hz, o sin señal): sin frecuencia
    if(++scopeMeasSinceCross > 8 * SCOPE_FS) { scopeFreq = 0; scopeMeasCrossings = 0; scopeMeasSinceCross = 0; }
    if(++scopeMeasN < SCOPE_MEASURE_WINDOW) return;

    // fin de la ventana de 250 ms: a la historia de nivel
    scopeMeasWinLo[scopeMeasWinNext] = scopeMeasLo;
    scopeMeasWinHi[scopeMeasWinNext] = scopeMeasHi;
    scopeMeasWinNext = (scopeMeasWinNext + 1) % SCOPE_MEASURE_WINDOWS;
    if(scopeMeasWinCount < SCOPE_MEASURE_WINDOWS) scopeMeasWinCount++;
    scopeMeasN = 0;
    scopeMeasLo = 0xFFFF;
    scopeMeasHi = 0;

    // las ventanas que cubren lo que se ve en pantalla: entre 1 y 4 s
    const uint32_t screenWindows = ((uint32_t)SCOPE_SPC[scopeTime] * SCOPE_COLS + SCOPE_MEASURE_WINDOW - 1) / SCOPE_MEASURE_WINDOW;
    const uint8_t use = min((uint32_t)scopeMeasWinCount, constrain(screenWindows, (uint32_t)4, (uint32_t)SCOPE_MEASURE_WINDOWS));
    uint16_t lo = 0xFFFF, hi = 0;
    for(uint8_t k = 0; k < use; k++)
    {
        const uint8_t w = (scopeMeasWinNext + SCOPE_MEASURE_WINDOWS - 1 - k) % SCOPE_MEASURE_WINDOWS;
        lo = min(lo, scopeMeasWinLo[w]);
        hi = max(hi, scopeMeasWinHi[w]);
    }
    const uint8_t ch = scopeChannel;
    const int16_t range = (int16_t)hi - (int16_t)lo;
    scopeHasLevel = true;
    scopeVpp = scopeVoltsOf(ch, lo) - scopeVoltsOf(ch, hi); // más cuentas son menos voltios
    scopeVp = scopeVoltsOf(ch, lo);
    const bool wasValid = scopeMeasLevels;
    scopeMeasLevels = range >= 16;
    if(!scopeMeasLevels) { scopeFreq = 0; scopeMeasCrossings = 0; }
    else if(!wasValid) scopeMeasArmed = false;
    const int16_t mid = ((int16_t)hi + (int16_t)lo) / 2;
    scopeMeasLow = mid - range / 4;
    scopeMeasHigh = mid + range / 4;
}

// Cierra la columna en curso: mínimo y máximo a filas de pantalla (más cuentas son menos voltios: más abajo)
static inline void scopeCloseColumn(uint16_t col)
{
    for(uint8_t ch = 0; ch < 6; ch++)
    {
        if(!scopeOn[ch]) continue;
        scopeDisp[ch * SCOPE_COLS + col] = SCOPE_COL(scopeRowOf(ch, scopeColLo[ch]), scopeRowOf(ch, scopeColHi[ch]));
    }
}

static inline void scopeAddToColumn(uint32_t i)
{
    for(uint8_t ch = 0; ch < 6; ch++)
    {
        if(!scopeOn[ch]) continue;
        const uint16_t v = scopeRaw[ch][i];
        if(scopeColN == 0) { scopeColLo[ch] = v; scopeColHi[ch] = v; }
        else
        {
            if(v < scopeColLo[ch]) scopeColLo[ch] = v;
            if(v > scopeColHi[ch]) scopeColHi[ch] = v;
        }
    }
}

FLASHMEM
static void scopeProcess()
{
    if(scopeDisp == nullptr) return;
    const uint16_t n = scopeRawCount;
    if(scopeRawGap)
    {
        // faltan tomas: no se unen trozos separados
        if(scopeTime < SCOPE_ROLL_FROM) scopeRestartSweep();
        scopeMeasureReset();
        scopeRawGap = false;
    }

    // medidas del canal elegido (si está encendido)
    if(scopeOn[scopeChannel])
    {
        const uint16_t* m = scopeRaw[scopeChannel];
        for(uint16_t i = 0; i < n; i++) scopeMeasureSample(m[i]);
    }

    const uint16_t spc = SCOPE_SPC[scopeTime];
    if(scopeTime >= SCOPE_ROLL_FROM)
    {
        // rueda: columnas seguidas, sin disparo
        for(uint16_t i = 0; i < n; i++)
        {
            scopeAddToColumn(i);
            if(++scopeColN >= spc)
            {
                scopeCloseColumn(scopeCol);
                scopeColN = 0;
                scopeHasTrace = true;
                if(++scopeCol >= SCOPE_COLS) { scopeCol = 0; scopeRollFilled = true; }
            }
        }
    }
    else
    {
        const uint8_t src = scopeTrigSource();
        const bool useTrigger = scopeSlope != SCOPE_AUTO && scopeOn[src];
        const int16_t level = (int16_t)constrain(scopeRawForVolts(src, scopeTrig * 0.5f), 0.0f, 4095.0f);
        // en cuentas la entrada está invertida: una subida en voltios es una bajada en cuentas
        const bool rising = scopeSlope == SCOPE_RISING;
        const uint16_t* trig = scopeRaw[src]; // con useTrigger, el canal está encendido y tiene buffer
        for(uint16_t i = 0; i < n; i++)
        {
            if(scopeState == SCOPE_WAIT)
            {
                bool start = !useTrigger || scopeWaited >= SCOPE_AUTO_WAIT; // AUTO, o 200 ms sin disparo
                if(useTrigger && !start)
                {
                    const int16_t v = trig[i];
                    if(rising)
                    {
                        if(v > level + SCOPE_TRIG_HYST) scopeTrigArmed = true;          // por debajo del nivel, en voltios
                        else if(scopeTrigArmed && v <= level) start = true;
                    }
                    else
                    {
                        if(v < level - SCOPE_TRIG_HYST) scopeTrigArmed = true;          // por encima del nivel, en voltios
                        else if(scopeTrigArmed && v >= level) start = true;
                    }
                }
                if(!start) { scopeWaited++; continue; }
                scopeState = SCOPE_FILL;
                scopeCol = 0;
                scopeColN = 0;
            }
            scopeAddToColumn(i);
            if(++scopeColN >= spc)
            {
                scopeCloseColumn(scopeCol);
                scopeColN = 0;
                scopeHasTrace = true;
                if(++scopeCol >= SCOPE_COLS)
                {
                    // barrido completo: el resto de este pintado se descarta, así la estela es el barrido anterior
                    scopeRestartSweep();
                    break;
                }
            }
        }
    }
    scopeRawCount = 0;
}

// ─── Arranque, parada y mandos ──────────────────────────────────────────────
FLASHMEM
void setScope(bool enabled)
{
    if(enabled == scopeActive) return;
    if(enabled)
    {
        // buffer de pantalla: sin memoria para él, el osciloscopio no se activa
        scopeDisp = (uint16_t*)malloc(6 * SCOPE_COLS * sizeof(uint16_t));
        if(scopeDisp == nullptr)
        {
            printMsg("Not enough memory", false);
            displayNeedsUpdate = true;
            return;
        }
        // los canales encendidos de la última vez, con su buffer en bruto; sin memoria para alguno, se apaga
        bool missing = false;
        for(uint8_t ch = 0; ch < 6; ch++)
        {
            if(scopeOn[ch] && !scopeAllocChannel(ch)) { scopeOn[ch] = false; missing = true; }
        }
        if(missing) printMsg("Not enough memory", false);
        scopeHold = false;
        scopeReset();
        scopeActive = true;
    }
    else
    {
        // primero se deja de copiar, luego se libera
        scopeActive = false;
        for(uint8_t ch = 0; ch < 6; ch++) scopeFreeChannel(ch);
        uint16_t* disp = scopeDisp;
        scopeDisp = nullptr;
        free(disp);
    }
    displayNeedsUpdate = true;
}

FLASHMEM
static void scopeSetOn(uint8_t ch, bool on)
{
    if(scopeOn[ch] == on) return;
    if(on)
    {
        // sin memoria para su buffer en bruto: el canal se queda apagado
        if(!scopeAllocChannel(ch)) { printMsg("Not enough memory", false); return; }
        // las tomas pendientes de los demás canales no las tiene este: se descartan y el barrido empieza de nuevo
        scopeRawCount = 0;
        scopeRawGap = false;
        if(scopeTime < SCOPE_ROLL_FROM) scopeRestartSweep();
    }
    else scopeFreeChannel(ch);
    scopeOn[ch] = on;
    scopeClearChannel(ch);
}

// knob: 0 arriba izquierda (TIME), 1 arriba derecha (canal), 2 abajo izquierda (parámetro), 3 abajo derecha (valor)
FLASHMEM
void scopeTurn(uint8_t knob, int8_t amount)
{
    const uint8_t ch = scopeChannel;
    switch(knob)
    {
        case 0: // TIME/DIV: se empieza de cero
        {
            const uint8_t t = constrain((int16_t)scopeTime + amount, 0, SCOPE_TIME_COUNT - 1);
            if(t != scopeTime) { scopeTime = t; scopeReset(); }
            break;
        }
        case 1: // canal que se edita
        {
            const uint8_t c = constrain((int16_t)scopeChannel + amount, 0, 5);
            if(c != scopeChannel) { scopeChannel = c; scopeMeasureReset(); scopeHasLevel = false; scopeFreq = 0; }
            break;
        }
        case 2: // parámetro
            scopeParam = constrain((int16_t)scopeParam + amount, 0, SCOPE_PARAM_COUNT - 1);
            break;
        case 3: // valor del parámetro elegido
            switch(scopeParam)
            {
                case SCOPE_PARAM_VOLTS:
                {
                    const float oldV = SCOPE_VOLTS[scopeVolt[ch]];
                    scopeVolt[ch] = constrain((int16_t)scopeVolt[ch] + amount, 0, 3);
                    scopeRescale(ch, oldV, scopePos[ch] * 0.5f);
                    break;
                }
                case SCOPE_PARAM_OFFSET:
                {
                    const float oldP = scopePos[ch] * 0.5f;
                    scopePos[ch] = constrain((int16_t)scopePos[ch] + amount, -20, 20);
                    scopeRescale(ch, SCOPE_VOLTS[scopeVolt[ch]], oldP);
                    break;
                }
                case SCOPE_PARAM_ONOFF: scopeSetOn(ch, amount > 0); break;
                case SCOPE_PARAM_TRIG:
                    scopeTrig = constrain((int16_t)scopeTrig + amount, -10, 20);
                    if(scopeState == SCOPE_WAIT) scopeTrigArmed = false;
                    break;
                case SCOPE_PARAM_SYNC:
                    scopeSync = constrain((int16_t)scopeSync + amount, 0, 5);
                    if(scopeTime < SCOPE_ROLL_FROM) scopeRestartSweep();
                    break;
            }
            break;
    }
    displayNeedsUpdate = true;
}

FLASHMEM
void scopeClick(uint8_t knob)
{
    switch(knob)
    {
        case 0: // HOLD: se congela lo que hay; al soltar, se sigue sin mezclar lo que entró mientras
            scopeHold = !scopeHold;
            scopeRawCount = 0;
            scopeRawGap = false;
            if(!scopeHold && scopeTime < SCOPE_ROLL_FROM) scopeRestartSweep();
            break;
        case 1: // enciende o apaga el canal elegido
            scopeSetOn(scopeChannel, !scopeOn[scopeChannel]);
            break;
        case 3:
            if(scopeParam == SCOPE_PARAM_TRIG)
            {
                scopeSlope = (scopeSlope + 1) % 3; // subida, bajada o AUTO
                if(scopeTime < SCOPE_ROLL_FROM) scopeRestartSweep();
            }
            else if(scopeParam == SCOPE_PARAM_OFFSET)
            {
                const float oldP = scopePos[scopeChannel] * 0.5f;
                scopePos[scopeChannel] = 0;
                scopeRescale(scopeChannel, SCOPE_VOLTS[scopeVolt[scopeChannel]], oldP);
            }
            else if(scopeParam == SCOPE_PARAM_ONOFF) scopeSetOn(scopeChannel, !scopeOn[scopeChannel]);
            else return;
            break;
        default:
            return;
    }
    displayNeedsUpdate = true;
}

// ─── Pantalla ───────────────────────────────────────────────────────────────
FLASHMEM
static int16_t scopeY(uint8_t ch, float volts)
{
    const int16_t y = (int16_t)lroundf(SCOPE_MID - (volts + scopePos[ch] * 0.5f) / SCOPE_VOLTS[scopeVolt[ch]] * SCOPE_DH);
    return constrain(y, SCOPE_Y_TOP, SCOPE_Y_BOTTOM);
}

// Retícula sencilla para una pantalla pequeña: divisiones en líneas continuas muy oscuras y la cruz central en
// dos líneas normales, sin marcas (unas 16 llamadas en vez de ~490 de la versión punteada)
FLASHMEM
static void scopeGraticule()
{
    const uint16_t division = scopeDim(SCOPE_GRID, 150);
    for(int16_t i = 1; i < 10; i++)
    {
        if(i != 5) tft.drawFastVLine(i * SCOPE_DW, SCOPE_GY + 1, SCOPE_GH - 1, division);
    }
    for(int16_t j = 1; j < 8; j++)
    {
        if(j != 4) tft.drawFastHLine(1, SCOPE_GY + j * SCOPE_DH, 158, division);
    }
    tft.drawRect(0, SCOPE_GY, 160, SCOPE_GH + 1, SCOPE_GRID);
    tft.drawFastHLine(1, SCOPE_MID, 158, SCOPE_GRID);
    tft.drawFastVLine(80, SCOPE_GY + 1, SCOPE_GH - 1, SCOPE_GRID);
}

// Un trazo: cada columna de su fila de arriba a la de abajo, unida con la anterior. Sin cuentas: ya está en píxeles.
FLASHMEM
static void scopeDrawTrace(const uint16_t* cols, uint16_t color, int16_t gapFrom, int16_t gapTo)
{
    int16_t prevTop = -1, prevBottom = -1;
    for(int16_t x = 0; x < SCOPE_COLS; x++)
    {
        const uint16_t c = cols[x];
        if(c == SCOPE_COL_EMPTY || (x >= gapFrom && x < gapTo)) { prevTop = -1; continue; }
        const int16_t topY = SCOPE_COL_TOP(c), bottomY = SCOPE_COL_BOTTOM(c);
        int16_t top = topY, bottom = bottomY;
        if(prevTop >= 0)
        {
            if(top > prevBottom) top = prevBottom; // sin huecos entre columnas, aunque la señal salte
            if(bottom < prevTop) bottom = prevTop;
        }
        tft.drawFastVLine(x, top, bottom - top + 1, color);
        prevTop = topY;
        prevBottom = bottomY;
    }
}

// Marca de nivel discreta: triángulo de 5 de alto y 3 de ancho pegado al borde, apuntando hacia dentro
// (desde la izquierda, x es la columna del borde izquierdo; desde la derecha, la del derecho)
FLASHMEM
static void scopeMarker(int16_t x, int16_t y, bool fromLeft, uint16_t color)
{
    for(int16_t d = -2; d <= 2; d++)
    {
        const int16_t w = 3 - abs(d);
        tft.drawFastHLine(fromLeft ? x : x - w + 1, y + d, w, color);
    }
}

// Flecha de 7 de alto, hacia arriba o hacia abajo, para el flanco de disparo
FLASHMEM
static void scopeSlopeArrow(int16_t x, int16_t y, bool up, uint16_t color)
{
    tft.drawFastVLine(x + 2, y, 7, color);
    for(int16_t i = 0; i < 3; i++) tft.drawFastHLine(x + 2 - i, up ? y + i : y + 6 - i, 1 + 2 * i, color);
}

FLASHMEM
static void scopeHalfVolts(char* out, int8_t half)
{
    if(half == 0) strcpy(out, "0V");
    else sprintf(out, abs(half) % 2 ? "%c%d.5V" : "%c%dV", half > 0 ? '+' : '-', abs(half) / 2);
}

// Texto de disparo (flecha y nivel, o AUTO); devuelve su ancho. Con draw = false solo lo mide
FLASHMEM
static int16_t scopeTrigText(int16_t x, int16_t y, uint16_t color, bool draw)
{
    char text[10];
    const bool arrow = scopeSlope != SCOPE_AUTO;
    if(arrow) scopeHalfVolts(text, scopeTrig);
    else strcpy(text, "AUTO");
    const int16_t w = tft.strPixelLen(text) + (arrow ? 7 : 0);
    if(draw)
    {
        if(arrow) { scopeSlopeArrow(x, y, scopeSlope == SCOPE_RISING, color); x += 7; }
        tft.setTextColor(color);
        tft.setCursor(x, y);
        tft.print(text);
    }
    return w;
}

FLASHMEM
void drawScope()
{
    // sin borrar: printHeader() ya deja la pantalla entera en negro antes de llamar aquí
    scopeGraticule();

    // trazos: el canal que dispara se dibuja el último, por encima de los demás
    const uint8_t src = scopeTrigSource();
    const bool roll = scopeTime >= SCOPE_ROLL_FROM;
    if(scopeDisp != nullptr)
    {
#ifdef SCOPE_TRAIL
        // 1) estela: lo que había, en tenue (solo con disparo)
        if(!roll && !scopeHold && scopeHasTrace && scopeRawCount > 0)
        {
            for(uint8_t n = 0; n < 6; n++)
            {
                const uint8_t ch = (src + 1 + n) % 6;
                if(scopeOn[ch]) scopeDrawTrace(scopeDisp + ch * SCOPE_COLS, scopeDim(SCOPE_CH_COLOR(ch), 90), 0, 0);
            }
        }
#endif
        // 2) las tomas nuevas a columnas de pantalla
        if(!scopeHold) scopeProcess();
        // 3) lo actual, en intenso; en rueda, con un hueco de 6 columnas delante del punto de escritura
        for(uint8_t n = 0; n < 6; n++)
        {
            const uint8_t ch = (src + 1 + n) % 6;
            if(!scopeOn[ch]) continue;
            if(roll) scopeDrawTrace(scopeDisp + ch * SCOPE_COLS, SCOPE_CH_COLOR(ch), scopeCol, scopeRollFilled ? scopeCol + 6 : SCOPE_COLS);
            else scopeDrawTrace(scopeDisp + ch * SCOPE_COLS, SCOPE_CH_COLOR(ch), 0, 0);
        }
    }

    // 0 V de cada canal encendido: triangulito en el borde izquierdo apuntando hacia dentro, en su color;
    // el del canal elegido, por encima
    for(uint8_t n = 0; n < 6; n++)
    {
        const uint8_t ch = (scopeChannel + 1 + n) % 6;
        if(!scopeOn[ch]) continue;
        scopeMarker(0, scopeY(ch, 0.0f), true, SCOPE_CH_COLOR(ch));
    }
    // nivel de disparo: triangulito en el borde derecho apuntando hacia dentro, en el color del canal maestro
    const bool triggered = scopeSlope != SCOPE_AUTO && !roll && scopeOn[src];
    if(triggered) scopeMarker(159, scopeY(src, scopeTrig * 0.5f), false, SCOPE_CH_COLOR(src));

    // triángulo bajo la letra del canal maestro (SYNC), apuntando a ella
    {
        const int16_t cx = SCOPE_LETTER_X + scopeSync * SCOPE_LETTER_PITCH;
        for(int16_t r = 0; r < 3; r++) tft.drawFastHLine(cx - r, SCOPE_GY - 3 + r, 1 + 2 * r, SCOPE_CH_COLOR(scopeSync));
    }

    // esquinas de arriba: frecuencia y tensión pico a pico del canal elegido, en su color
    tft.setFont(Arial_8);
    {
        const uint16_t chColor = SCOPE_CH_COLOR(scopeChannel);
        char text[12];
        if(scopeFreq <= 0.0f) strcpy(text, "--- Hz");
        else if(scopeFreq >= 1000.0f) sprintf(text, "%.2fkHz", scopeFreq / 1000.0f);
        else if(scopeFreq >= 100.0f) sprintf(text, "%dHz", (int)lroundf(scopeFreq));
        else if(scopeFreq >= 10.0f) sprintf(text, "%.1fHz", scopeFreq);
        else sprintf(text, "%.2fHz", scopeFreq);
        tft.setTextColor(chColor);
        tft.setCursor(3, SCOPE_GY + 3);
        tft.print(text);
        if(scopeHasLevel) sprintf(text, "%.1fVpp", scopeVpp);
        else strcpy(text, "--- Vpp");
        tft.setCursor(157 - tft.strPixelLen(text), SCOPE_GY + 3);
        tft.print(text);
        // esquina de abajo a la derecha: la tensión de pico
        if(scopeHasLevel) sprintf(text, "%+.1fVp", scopeVp);
        else strcpy(text, "--- Vp");
        tft.setCursor(157 - tft.strPixelLen(text), SCOPE_GY + SCOPE_GH - 10);
        tft.print(text);
    }
    if(scopeHold) // congelado: HOLD arriba en el centro del tubo
    {
        tft.fillRect(64, SCOPE_GY + 2, 32, 11, Black);
        tft.setTextColor(SCOPE_MARKER);
        tft.setCursor(80, SCOPE_GY + 7, true);
        tft.print("HOLD");
    }

    // arriba, como sus encoders: TIME a la izquierda y el canal que se edita a la derecha
    char value[12];
    // divisor de la zona de abajo en la misma columna que la línea central del tubo
    tft.drawFastVLine(80, SCOPE_GY + SCOPE_GH + 1, 113 - SCOPE_GY - SCOPE_GH - 1, SCOPE_GRID);
    tft.drawFastHLine(0, 113, 160, SCOPE_GRID);
    {
        // ms/div = tomas por columna x 16 columnas / 20 tomas por ms
        const uint32_t tenthsMs = (uint32_t)SCOPE_SPC[scopeTime] * 16 * 10 / (SCOPE_FS / 1000);
        if(tenthsMs >= 10000) sprintf(value, "%lus", (unsigned long)(tenthsMs / 10000));
        else if(tenthsMs % 10 == 0) sprintf(value, "%lums", (unsigned long)(tenthsMs / 10));
        else sprintf(value, "%lu.%lums", (unsigned long)(tenthsMs / 10), (unsigned long)(tenthsMs % 10));
    }
    {
        const int16_t nameW = tft.strPixelLen("TIME");
        const int16_t x0 = (80 - (nameW + 4 + tft.strPixelLen(value))) / 2;
        tft.setTextColor(SCOPE_AXIS);
        tft.setCursor(x0, 103);
        tft.print("TIME");
        tft.setTextColor(SCOPE_TEXT);
        tft.setCursor(x0 + nameW + 4, 103);
        tft.print(value);
    }
    {
        char channel[6];
        sprintf(channel, "CV %c", 'A' + scopeChannel);
        tft.setTextColor(scopeOn[scopeChannel] ? SCOPE_CH_COLOR(scopeChannel) : scopeDim(SCOPE_CH_COLOR(scopeChannel), 110));
        tft.setCursor(120, 107, true);
        tft.print(channel);
    }

    // abajo: el parámetro a la izquierda, = en el centro y su valor a la derecha
    char name[10];
    uint16_t color = SCOPE_CH_COLOR(scopeChannel);
    switch(scopeParam)
    {
        case SCOPE_PARAM_VOLTS:
            strcpy(name, "VOLTS");
            if(SCOPE_VOLTS[scopeVolt[scopeChannel]] < 1.0f) strcpy(value, ".5V");
            else sprintf(value, "%dV", (int)SCOPE_VOLTS[scopeVolt[scopeChannel]]);
            break;
        case SCOPE_PARAM_OFFSET:
            strcpy(name, "OFFSET");
            scopeHalfVolts(value, scopePos[scopeChannel]);
            break;
        case SCOPE_PARAM_ONOFF:
            strcpy(name, "STATE");
            strcpy(value, scopeOn[scopeChannel] ? "ON" : "OFF");
            break;
        case SCOPE_PARAM_TRIG:
            strcpy(name, "TRIG");
            color = SCOPE_CH_COLOR(src);
            break;
        default:
            strcpy(name, "SYNC");
            sprintf(value, "CV %c", 'A' + scopeSync);
            color = SCOPE_CH_COLOR(scopeSync);
            break;
    }
    tft.setTextColor(color);
    tft.setCursor(40, 119, true);
    tft.print(name);
    tft.setTextColor(SCOPE_AXIS);
    tft.setCursor(80, 119, true);
    tft.print("=");
    if(scopeParam == SCOPE_PARAM_TRIG)
    {
        const int16_t w = scopeTrigText(0, 0, 0, false);
        scopeTrigText(120 - w / 2, 115, color, true);
    }
    else
    {
        tft.setTextColor(color);
        tft.setCursor(120, 119, true);
        tft.print(value);
    }
}

// Cabecera con los colores del tema: SCOPE a la izquierda y, a la derecha, las letras de
// los seis canales en su color, apagadas si están en OFF; la del canal que se edita va invertida
FLASHMEM
void drawScopeHeader(int16_t textY)
{
    tft.setTextColor(UiHeaderText);
    tft.setFont((uiBold || UiHeaderText == Black) ? Arial_12_Bold : Arial_12); // como HEADER_FONT de tft.h
    const int16_t titleW = tft.strPixelLen("SCOPE");
    tft.setCursor(4 + titleW / 2, textY, true);
    tft.print("SCOPE");
    tft.setFont(Arial_10);
    // las letras de colores, sobre negro para que se lean en cualquier cabecera
    // cada letra en una casilla de 12; el canal que se edita, invertido: negro sobre un recuadro de su color
    const int16_t PITCH = SCOPE_LETTER_PITCH;
    const int16_t firstX = SCOPE_LETTER_X;
    tft.fillRoundRect(firstX - 7, 1, 5 * PITCH + 14, 16, 3, Black);
    for(uint8_t ch = 0; ch < 6; ch++)
    {
        const int16_t cx = firstX + ch * PITCH;
        const uint16_t color = scopeOn[ch] ? SCOPE_CH_COLOR(ch) : scopeDim(SCOPE_CH_COLOR(ch), 70);
        char letter[2] = {(char)('A' + ch), 0};
        if(ch == scopeChannel)
        {
            tft.fillRoundRect(cx - 6, 2, 12, 14, 2, color);
            tft.setTextColor(Black);
        }
        else tft.setTextColor(color);
        tft.setCursor(cx, textY, true);
        tft.print(letter);
    }
}
