// Entradas CV leídas por hardware: QuadTimer -> XBAR -> ADC_ETC -> ADC1 + ADC2 -> DMA -> anillo en RAM2.
//
// Un temporizador dispara a la vez los dos ADC a ritmo fijo (CV_ADC_RATE por canal). El ADC_ETC encadena las
// conversiones de cada ADC (4 entradas en el ADC1, 2 en el ADC2), a 12 bits y con media por hardware de 4
// conversiones. Al terminar la cadena del ADC1 (la larga: la del ADC2 ya ha acabado) el ADC_ETC pide un DMA,
// que copia sus 4 resultados al anillo, y otro DMA encadenado copia los 2 del ADC2. La CPU no hace nada por muestra.
//
// cvAdcUpdate(), una vez por bloque de audio (al principio del bloque AUDIO_CALLBACK_DONE del loop), hace la media
// de todas las tomas nuevas desde la llamada anterior y deja cvMemory / cvVal / cvVoct como antes (mismo dominio:
// la lectura de 8 bits x 1000), así que la calibración (cvInOffset) y el resto del código no cambian.
//
// Con el ADC en disparo por hardware, analogRead() no sirve para las entradas CV: se colgaría esperando una
// conversión que nunca empieza. Todo lo que lea CV tiene que pasar por aquí.
#pragma once


extern "C" void xbar_connect(unsigned int input, unsigned int output);

const uint32_t CV_ADC_RATE = 20000;        // tomas por segundo de cada entrada
// tomas en el anillo: 3,2 ms a 20 kHz, más de dos bloques de audio. Si el loop tarda más, se promedia lo último
// que haya. Múltiplo de 8 (invalidación de caché por líneas de 32 bytes) y como mucho 511 (enlace de DMA).
const uint16_t CV_ADC_FRAMES = 64;
const uint8_t CV_ADC1_LEN = 4;             // entradas en la cadena del ADC1
const uint8_t CV_ADC2_LEN = 2;             // entradas en la cadena del ADC2

static_assert(TUNER_FS == CV_ADC_RATE, "el afinador (tunerUI.h) mide con TUNER_FS: tiene que ser el ritmo del ADC");
static_assert(SCOPE_FS == CV_ADC_RATE, "el osciloscopio (scopeUI.h) cuenta el tiempo con SCOPE_FS: tiene que ser el ritmo del ADC");

// cada toma del ADC1 son 4 resultados de 16 bits (2 registros RESULT del ADC_ETC), y del ADC2, 2 (1 registro)
DMAMEM static uint16_t cvAdcRing1[CV_ADC_FRAMES][CV_ADC1_LEN] __attribute__((aligned(32)));
DMAMEM static uint16_t cvAdcRing2[CV_ADC_FRAMES][CV_ADC2_LEN] __attribute__((aligned(32)));
static DMAChannel cvAdcDma1(false);
static DMAChannel cvAdcDma2(false);

static uint8_t cvAdcSlot[6];               // entrada CV -> posición en la toma: 0-3 ADC1, 4-5 ADC2
static uint16_t cvAdcLastFrame = 0;        // primera toma aún sin leer
static uint32_t cvAdcBusHz = 0;            // F_BUS con el que se calculó el temporizador
static elapsedMicros cvAdcSinceUpdate;
static bool cvAdcRunning = false;
static uint32_t cvAdcOverflows = 0;        // diagnóstico: veces que el loop tardó más de lo que cabe en el anillo
// cvAdcAverage(): suma de todas las tomas en bruto de cada entrada durante la medida (para calibrar)
static bool cvAdcAccOn = false;
static uint32_t cvAdcAccSum[6];
static uint32_t cvAdcAccCount = 0;

// Aviso por el puerto serie de lecturas perdidas: como mucho una línea por segundo, y solo si se ha perdido algo.
// Quitar el define cuando no haga falta.
// #define CV_ADC_LOSS_REPORT
#ifdef CV_ADC_LOSS_REPORT
static uint32_t cvAdcLossCount = 0;        // desbordes del anillo en el segundo en curso
static uint32_t cvAdcLossMaxUs = 0;        // el mayor tiempo sin leer en ese segundo
static elapsedMillis cvAdcLossTimer;
#endif
static uint8_t cvAdcBeginFail = 0;         // diagnóstico: 0 ok, 1 pin sin ADC, 2 reparto distinto de 4 + 2

// Diagnóstico temporal por el puerto serie: una línea por segundo con el estado de cada eslabón.
// Quitar el define cuando funcione.
// #define CV_ADC_DEBUG
uint16_t cvAdcRaw[6];                      // última media de cada entrada, 12 bits (0-4095)

// entrada CV del Teensy 4.1 -> ADC y canal (A14 y A15 solo están en el ADC2)
FLASHMEM
static bool cvAdcPinToAdc(uint8_t pin, bool& adc2, uint8_t& channel)
{
    switch(pin)
    {
        case 24: adc2 = false; channel = 1;  return true;   // A10
        case 25: adc2 = false; channel = 2;  return true;   // A11
        case 40: adc2 = false; channel = 9;  return true;   // A16
        case 41: adc2 = false; channel = 10; return true;   // A17
        case 38: adc2 = true;  channel = 1;  return true;   // A14
        case 39: adc2 = true;  channel = 2;  return true;   // A15
        default: return false;
    }
}

// periodo del temporizador según el reloj de bus actual: cambia con el overclock (set_arm_clock)
FLASHMEM
static void cvAdcSetRate()
{
    cvAdcBusHz = F_BUS_ACTUAL;
    // salida en modo "toggle on compare": un flanco de subida cada 2 comparaciones
    const uint16_t comp = (uint16_t)((float)cvAdcBusHz / (CV_ADC_RATE * 2.0f) + 0.5f);
    TMR4_COMP13 = comp;
    TMR4_CMPLD13 = comp;
}

// ADC en disparo por hardware desde el ADC_ETC, 12 bits, media de 4 conversiones
FLASHMEM
static void cvAdcConfigAdc(volatile uint32_t& cfgReg, volatile uint32_t& gcReg, volatile uint32_t* hcRegs, uint8_t len)
{
    uint32_t cfg = ADC_CFG_ADTRG;          // disparo por hardware
    cfg |= ADC_CFG_MODE(2);                // 12 bits
    cfg |= ADC_CFG_AVGS(0);                // media de 4 conversiones
    cfg |= ADC_CFG_ADSTS(3);               // tiempo de muestreo
    cfg |= ADC_CFG_ADHSC;                  // conversión rápida
    cfg |= ADC_CFG_ADICLK(0);              // reloj de bus...
    cfg |= ADC_CFG_ADIV(3);                // ... entre 8: <= 40 MHz también con overclock (bus de 204 MHz a 816 MHz)
    cfgReg = cfg;
    gcReg = (gcReg & ~ADC_GC_ADCO) | ADC_GC_AVGE;
    for(uint8_t i = 0; i < len; i++) hcRegs[i] = ADC_HC_ADCH(16); // 16: canal elegido por el ADC_ETC
}

// eslabón i de una cadena del ADC_ETC: canal, registro HC del ADC (uno por eslabón) y seguido del anterior
FLASHMEM
static uint32_t cvAdcChainPair(uint8_t i, uint8_t chA, uint8_t chB, bool hasB)
{
    uint32_t v = ADC_ETC_TRIG_CHAIN_CSEL0(chA) | ADC_ETC_TRIG_CHAIN_HWTS0(1 << i) | ADC_ETC_TRIG_CHAIN_B2B0;
    if(hasB) v |= ADC_ETC_TRIG_CHAIN_CSEL1(chB) | ADC_ETC_TRIG_CHAIN_HWTS1(1 << (i + 1)) | ADC_ETC_TRIG_CHAIN_B2B1;
    return v;
}

// Se llama una vez al arrancar, después de hardwareInit()
FLASHMEM
void cvAdcBegin()
{
    // reparto de las 6 entradas entre los dos ADC, en el orden de cvInput[]
    uint8_t ch1[CV_ADC1_LEN], ch2[CV_ADC2_LEN];
    uint8_t n1 = 0, n2 = 0;
    for(uint8_t i = 0; i < 6; i++)
    {
        bool adc2; uint8_t channel;
        if(!cvAdcPinToAdc(cvInput[i], adc2, channel)) { cvAdcBeginFail = 1; return; }
        if(!adc2 && n1 < CV_ADC1_LEN) { cvAdcSlot[i] = n1; ch1[n1++] = channel; }
        else if(adc2 && n2 < CV_ADC2_LEN) { cvAdcSlot[i] = CV_ADC1_LEN + n2; ch2[n2++] = channel; }
        else { cvAdcBeginFail = 2; return; }
    }
    if(n1 != CV_ADC1_LEN || n2 != CV_ADC2_LEN) { cvAdcBeginFail = 2; return; }

    // temporizador: QuadTimer 4, canal 3 (el de AudioInputAnalog, que el Ark no usa)
    CCM_CCGR6 |= CCM_CCGR6_QTIMER4(CCM_CCGR_ON);
    TMR4_ENBL &= ~(1 << 3);
    TMR4_SCTRL3 = TMR_SCTRL_OEN | TMR_SCTRL_FORCE;
    TMR4_CSCTRL3 = TMR_CSCTRL_CL1(1);
    TMR4_CNTR3 = 0;
    TMR4_LOAD3 = 0;
    cvAdcSetRate();
    TMR4_CTRL3 = TMR_CTRL_CM(1) | TMR_CTRL_PCS(8) | TMR_CTRL_LENGTH | TMR_CTRL_OUTMODE(3);

    // la misma salida del temporizador dispara el trigger 0 (ADC1) y el 4 (ADC2) del ADC_ETC
    CCM_CCGR2 |= CCM_CCGR2_XBAR1(CCM_CCGR_ON);
    xbar_connect(XBARA1_IN_QTIMER4_TIMER3, XBARA1_OUT_ADC_ETC_TRIG00);     // trigger 0
    xbar_connect(XBARA1_IN_QTIMER4_TIMER3, XBARA1_OUT_ADC_ETC_TRIG10);     // trigger 4

    // el ADC_ETC arranca en reset (SOFTRST): hay que quitarlo y darle tiempo antes de configurar las cadenas,
    // o la configuración se pierde (la librería ADC espera 5 ms). TSC_BYPASS a 0 para poder usar el ADC2.
    if(ADC_ETC_CTRL & (ADC_ETC_CTRL_SOFTRST | ADC_ETC_CTRL_TSC_BYPASS))
    {
        ADC_ETC_CTRL = 0; // quita SOFTRST
        delay(5);
        ADC_ETC_CTRL = 0; // quita TSC_BYPASS
    }
    IMXRT_ADC_ETC.TRIG[0].CTRL = ADC_ETC_TRIG_CTRL_TRIG_CHAIN(CV_ADC1_LEN - 1) | ADC_ETC_TRIG_CTRL_TRIG_PRIORITY(7);
    IMXRT_ADC_ETC.TRIG[0].CHAIN_1_0 = cvAdcChainPair(0, ch1[0], ch1[1], true);
    IMXRT_ADC_ETC.TRIG[0].CHAIN_3_2 = cvAdcChainPair(2, ch1[2], ch1[3], true);
    IMXRT_ADC_ETC.TRIG[4].CTRL = ADC_ETC_TRIG_CTRL_TRIG_CHAIN(CV_ADC2_LEN - 1) | ADC_ETC_TRIG_CTRL_TRIG_PRIORITY(7);
    IMXRT_ADC_ETC.TRIG[4].CHAIN_1_0 = cvAdcChainPair(0, ch2[0], ch2[1], true);

    cvAdcConfigAdc(ADC1_CFG, ADC1_GC, &ADC1_HC0, CV_ADC1_LEN);
    cvAdcConfigAdc(ADC2_CFG, ADC2_GC, &ADC2_HC0, CV_ADC2_LEN);

    // DMA del ADC1: en cada petición del ADC_ETC (fin de la cadena del trigger 0) copia RESULT_1_0 y RESULT_3_2
    cvAdcDma1.begin();
    cvAdcDma1.TCD->SADDR = &IMXRT_ADC_ETC.TRIG[0].RESULT_1_0;
    cvAdcDma1.TCD->SOFF = 4;
    // SMOD(3): el origen gira dentro de una ventana de 8 bytes (RESULT_1_0 y RESULT_3_2, que empieza en un
    // múltiplo de 8), así que tras cada toma vuelve solo a RESULT_1_0. SLAST solo actúa al dar la vuelta al anillo,
    // y sin esto el DMA iba avanzando por los registros del ADC_ETC hasta dar error de bus.
    cvAdcDma1.TCD->ATTR = DMA_TCD_ATTR_SSIZE(2) | DMA_TCD_ATTR_DSIZE(2) | DMA_TCD_ATTR_SMOD(3);
    cvAdcDma1.TCD->NBYTES_MLNO = CV_ADC1_LEN * 2;
    cvAdcDma1.TCD->SLAST = 0;
    cvAdcDma1.TCD->DADDR = cvAdcRing1;
    cvAdcDma1.TCD->DOFF = 4;
    cvAdcDma1.TCD->CITER_ELINKNO = CV_ADC_FRAMES;
    cvAdcDma1.TCD->BITER_ELINKNO = CV_ADC_FRAMES;
    cvAdcDma1.TCD->DLASTSGA = -(int32_t)sizeof(cvAdcRing1);
    cvAdcDma1.TCD->CSR = 0;

    // DMA del ADC2: lo arranca el del ADC1 tras cada copia (su cadena es más corta y ya ha terminado)
    cvAdcDma2.begin();
    cvAdcDma2.TCD->SADDR = &IMXRT_ADC_ETC.TRIG[4].RESULT_1_0;
    cvAdcDma2.TCD->SOFF = 0;
    cvAdcDma2.TCD->ATTR = DMA_TCD_ATTR_SSIZE(2) | DMA_TCD_ATTR_DSIZE(2);
    cvAdcDma2.TCD->NBYTES_MLNO = CV_ADC2_LEN * 2;
    cvAdcDma2.TCD->SLAST = 0;
    cvAdcDma2.TCD->DADDR = cvAdcRing2;
    cvAdcDma2.TCD->DOFF = 4;
    cvAdcDma2.TCD->CITER_ELINKNO = CV_ADC_FRAMES;
    cvAdcDma2.TCD->BITER_ELINKNO = CV_ADC_FRAMES;
    cvAdcDma2.TCD->DLASTSGA = -(int32_t)sizeof(cvAdcRing2);
    cvAdcDma2.TCD->CSR = 0;

    // el enlace por toma no se hace en la última toma de cada vuelta al anillo: ahí lo hace el enlace de fin de
    // vuelta. Con los dos, el DMA del ADC2 corre exactamente una vez por toma y los dos anillos van a la par.
    cvAdcDma2.triggerAtTransfersOf(cvAdcDma1);
    cvAdcDma2.triggerAtCompletionOf(cvAdcDma1);
    cvAdcDma1.triggerAtHardwareEvent(DMAMUX_SOURCE_ADC_ETC);
    cvAdcDma2.enable();
    cvAdcDma1.enable();

    // ADC_ETC: triggers 0 y 4, petición de DMA (en pulso) solo al acabar el 0
    ADC_ETC_DMA_CTRL = ADC_ETC_DMA_CTRL_TRIQ_ENABLE(0);
    ADC_ETC_CTRL |= ADC_ETC_CTRL_TRIG_ENABLE((1 << 0) | (1 << 4)) | ADC_ETC_CTRL_DMA_MODE_SEL;

    TMR4_CNTR3 = 0;
    TMR4_ENBL |= (1 << 3);

    cvAdcLastFrame = 0;
    cvAdcSinceUpdate = 0;
    cvAdcRunning = true;
}

// toma que el DMA del ADC1 escribirá a continuación
static inline uint16_t cvAdcWriteFrame()
{
    const uintptr_t addr = (uintptr_t)cvAdcDma1.TCD->DADDR;
    return (uint16_t)((addr - (uintptr_t)cvAdcRing1) / sizeof(cvAdcRing1[0])) % CV_ADC_FRAMES;
}

// Media de las tomas nuevas de cada entrada y valores para la modulación. Una vez por bloque de audio.
#ifdef CV_ADC_DEBUG
// Cada eslabón: el temporizador cuenta (CNTR cambia), el ADC_ETC termina cadenas (DONE), los registros RESULT
// tienen lecturas, el DMA avanza (frame) y no tiene errores (ES).
FLASHMEM
static void cvAdcDebugPrint()
{
    static elapsedMillis t = 0;
    if(t < 1000) return;
    t = 0;
    Serial.printf("CVADC run=%d fail=%d | TMR4 cntr=%u ctrl=%04X comp=%u | ETC ctrl=%08lX done01=%08lX dmactrl=%08lX\n",
        cvAdcRunning, cvAdcBeginFail, TMR4_CNTR3, TMR4_CTRL3, TMR4_COMP13,
        ADC_ETC_CTRL, IMXRT_ADC_ETC.DONE0_1_IRQ, ADC_ETC_DMA_CTRL);
    Serial.printf("      T0 res10=%08lX res32=%08lX | T4 res10=%08lX | ADC1 cfg=%08lX gc=%08lX hs=%08lX hc0=%08lX | ADC2 cfg=%08lX hs=%08lX\n",
        IMXRT_ADC_ETC.TRIG[0].RESULT_1_0, IMXRT_ADC_ETC.TRIG[0].RESULT_3_2, IMXRT_ADC_ETC.TRIG[4].RESULT_1_0,
        ADC1_CFG, ADC1_GC, ADC1_HS, ADC1_HC0, ADC2_CFG, ADC2_HS);
    Serial.printf("      DMA1 ch=%u frame=%u citer=%u src=+%03X | DMA2 ch=%u frame=%u src=+%03X | ES=%08lX ERR=%08lX ERQ=%08lX\n",
        cvAdcDma1.channel, (unsigned)((uintptr_t)cvAdcDma1.TCD->DADDR - (uintptr_t)cvAdcRing1) / 8,
        cvAdcDma1.TCD->CITER_ELINKYES & 0x1FF, (unsigned)((uintptr_t)cvAdcDma1.TCD->SADDR - IMXRT_ADC_ETC_ADDRESS),
        cvAdcDma2.channel, (unsigned)((uintptr_t)cvAdcDma2.TCD->DADDR - (uintptr_t)cvAdcRing2) / 4,
        (unsigned)((uintptr_t)cvAdcDma2.TCD->SADDR - IMXRT_ADC_ETC_ADDRESS),
        DMA_ES, DMA_ERR, DMA_ERQ);
    Serial.printf("      raw %u %u %u %u %u %u | cvVal %d %d %d %d %d %d | desbordes %lu\n",
        cvAdcRaw[0], cvAdcRaw[1], cvAdcRaw[2], cvAdcRaw[3], cvAdcRaw[4], cvAdcRaw[5],
        cvVal[0], cvVal[1], cvVal[2], cvVal[3], cvVal[4], cvVal[5], (unsigned long)cvAdcOverflows);
}
#endif

FLASHMEM
void cvAdcUpdate()
{
#ifdef CV_ADC_DEBUG
    cvAdcDebugPrint();
#endif
    if(!cvAdcRunning) return;
    if(F_BUS_ACTUAL != cvAdcBusHz) cvAdcSetRate(); // ha cambiado el reloj (overclock)

    // la última toma escrita puede tener aún el ADC2 a medias: se deja para la siguiente vez
    const uint16_t end = (cvAdcWriteFrame() + CV_ADC_FRAMES - 1) % CV_ADC_FRAMES;
    uint16_t start = cvAdcLastFrame;
    uint16_t count = (end + CV_ADC_FRAMES - start) % CV_ADC_FRAMES;
    // más tiempo sin leer del que cabe en el anillo: se promedia el anillo entero menos la toma en curso
    const bool overflow = (uint32_t)cvAdcSinceUpdate > (uint32_t)(CV_ADC_FRAMES - 2) * 1000000UL / CV_ADC_RATE;
    if(overflow) cvAdcOverflows++;
#ifdef CV_ADC_LOSS_REPORT
    if(overflow)
    {
        cvAdcLossCount++;
        cvAdcLossMaxUs = max(cvAdcLossMaxUs, (uint32_t)cvAdcSinceUpdate);
    }
    if(cvAdcLossTimer >= 1000)
    {
        cvAdcLossTimer = 0;
        if(cvAdcLossCount > 0)
            Serial.printf("CV ADC: %lu lecturas del anillo perdidas en 1 s (hasta %lu us sin leer; caben %lu us)\n",
                (unsigned long)cvAdcLossCount, (unsigned long)cvAdcLossMaxUs,
                (unsigned long)((uint32_t)(CV_ADC_FRAMES - 2) * 1000000UL / CV_ADC_RATE));
        if(scopeRawFullCount > 0)
            Serial.printf("CV ADC: %lu tomas del osciloscopio perdidas en 1 s (su buffer en bruto, lleno)\n",
                (unsigned long)scopeRawFullCount);
        scopeRawFullCount = 0;
        cvAdcLossCount = 0;
        cvAdcLossMaxUs = 0;
    }
#endif
    if(overflow)
    {
        start = (end + 1) % CV_ADC_FRAMES;
        count = CV_ADC_FRAMES - 1;
    }
    if(count == 0) return;
    cvAdcSinceUpdate = 0;
    cvAdcLastFrame = end;

    // lo ha escrito el DMA: la caché puede tener datos viejos
    arm_dcache_delete(cvAdcRing1, sizeof(cvAdcRing1));
    arm_dcache_delete(cvAdcRing2, sizeof(cvAdcRing2));

    // afinador abierto: también se le pasan las tomas en bruto de su entrada. Si faltan tomas (el loop ha
    // tardado más de lo que cabe en el anillo), la onda tendría un salto: se empieza una ventana nueva.
    const bool feedTuner = tunerActive;
    const uint8_t tunerSlot = cvAdcSlot[tunerInput];
    if(feedTuner && overflow) tunerCount = 0;
    // osciloscopio abierto: las tomas en bruto de los seis canales a su buffer; se procesan al pintar
    const bool feedScope = scopeActive && !scopeHold; // activo: tiene sus buffers (scopeFeed solo escribe los de canales encendidos)
    if(feedScope && overflow) scopeRawGap = true;

    uint32_t sum[CV_ADC1_LEN + CV_ADC2_LEN] = {0};
    uint16_t f = start;
    for(uint16_t n = 0; n < count; n++)
    {
        for(uint8_t s = 0; s < CV_ADC1_LEN; s++) sum[s] += cvAdcRing1[f][s] & 0x0FFF;
        for(uint8_t s = 0; s < CV_ADC2_LEN; s++) sum[CV_ADC1_LEN + s] += cvAdcRing2[f][s] & 0x0FFF;
        if(feedTuner)
        {
            tunerFeed((tunerSlot < CV_ADC1_LEN ? cvAdcRing1[f][tunerSlot] : cvAdcRing2[f][tunerSlot - CV_ADC1_LEN]) & 0x0FFF);
        }
        if(feedScope)
        {
            uint16_t v[6];
            for(uint8_t i = 0; i < 6; i++)
            {
                const uint8_t s = cvAdcSlot[i];
                v[i] = (s < CV_ADC1_LEN ? cvAdcRing1[f][s] : cvAdcRing2[f][s - CV_ADC1_LEN]) & 0x0FFF;
            }
            scopeFeed(v);
        }
        if(++f >= CV_ADC_FRAMES) f = 0;
    }

    for(uint8_t i = 0; i < 6; i++)
    {
        const uint32_t s = sum[cvAdcSlot[i]];
        if(cvAdcAccOn) cvAdcAccSum[i] += s;
        cvAdcRaw[i] = (uint16_t)((s + count / 2) / count);
        // mismo dominio que antes: lectura de 8 bits x 1000 = lectura de 12 bits x 62,5
        cvMemory[i] = (int)((s * 125UL + count) / (2UL * count));
        // con resistencias de 21k8 en el circuito de entrada, no hay que retocar la escala, solo el offset
        const int tempCv = 200 + cvMemory[i] - cvInOffset[i];
        // valores usados para modulación etc:
        cvVal[i] = 127 - (tempCv * 190 + 127500) / 255000;
        // para V/oct
        cvVoct[i] = 120 - (tempCv * 180 + 127500) / 255000;
    }
    if(cvAdcAccOn) cvAdcAccCount += count;
}

// Media exacta de cada entrada durante ms milisegundos (todas las tomas, no la media de las medias de cada bloque),
// en el dominio de cvMemory (12 bits x 62,5). Bloquea: el loop y la pantalla se paran mientras tanto. Lee el anillo
// al ritmo del audio, como el loop (consume los avisos de bloque terminado de ese rato). Para calibrar.
FLASHMEM
void cvAdcAverage(uint16_t ms, int* out)
{
    cvAdcUpdate();                          // descarta lo anterior
    for(uint8_t i = 0; i < 6; i++) cvAdcAccSum[i] = 0;
    cvAdcAccCount = 0;
    cvAdcAccOn = true;
    elapsedMillis t = 0;
    while(t < ms)
    {
        if(AudioStream::getCallBackStatus() != AUDIO_NO_CALLBACK) cvAdcUpdate();
    }
    cvAdcUpdate();                          // lo que haya entrado desde el último bloque
    cvAdcAccOn = false;
    for(uint8_t i = 0; i < 6; i++)
    {
        out[i] = cvAdcAccCount == 0 ? cvMemory[i]
               : (int)(((uint64_t)cvAdcAccSum[i] * 125ULL + cvAdcAccCount) / (2ULL * cvAdcAccCount));
    }
}

// Para los bucles de prueba y calibración, fuera del loop normal: espera ms milisegundos y promedia todo
// lo que haya entrado (hasta lo que cabe en el anillo).
FLASHMEM
void cvAdcSettle(uint16_t ms)
{
    cvAdcUpdate();                          // descarta lo anterior
    elapsedMillis t = 0;
    while(t < ms) { }
    cvAdcUpdate();
}
