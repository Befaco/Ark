#ifndef audio_elements_h
#define audio_elements_h 1
#include <Arduino.h>
#include <Audio.h>
#include "voice.h"


#include "newFloatMixer.h"
#include "EffectReverbSc.h"
#include "EffectReverbFDN.h"
#include "effect_delay_xfade_ext.h"
#include "filter_biquad_df2t.h"
#include "effect_platervbstereo.h"
#include "EffectReverbBase.h"


extern "C" char* sbrk(int incr);


bool stereo[MAX_TRACKS];
int16_t oscArray[158];
int16_t oscPos;
DMAMEM AudioPlaySdResmp samPreview;
AudioConnection samPreL, samPreR;

AudioAmplifier vca[8]; // volumen de cada salida física (con slew de un bloque)
AudioConnection vcaInCord[8]; // del device al vca

FloatMixerStereo masterMixer(36 + 2);

AudioOutputI2SOct i2s_oct1; 

// reverbBase:
AudioEffectReverbBase* reverb = new AudioEffectReverbNone();
uint8_t reverbActive = REVERB_OFF;   // tipo de la reverb realmente instanciada (reverbType puede ser otro si el send esta apagado)

AudioEffectDelay preDelay[2];

AudioMixer4 feedBackMix[2];

AudioEffectDelayXfadeExt delayExt1(AUDIO_MEMORY_EXTMEM, 2000.0f, true);
AudioEffectDelayXfadeExt delayExt2(AUDIO_MEMORY_EXTMEM, 2000.0f, true);

AudioFilterBiquad delayFilterL;
AudioFilterBiquad delayFilterR;

AudioConnection delCord1(masterMixer, 4, feedBackMix[0], 0);
AudioConnection delCord2; 
AudioConnection delCord3(delayExt1, 0, delayFilterL, 0);
AudioConnection delCord4; 

AudioConnection delCord5(delayFilterL, 0, masterMixer, 18);

AudioConnection delCord6; 
AudioConnection delCord7; // inicializado en initAudio() 
AudioConnection delCord8(delayExt2, 0, delayFilterR, 0);
AudioConnection delCord9; 

AudioConnection delCord10(delayFilterR, 0, masterMixer, 19);

// conexiones fx, si no usamos el masterMixer esto es un desperdicio de recursos:
// MAX_TRACKS = 16, son 16 canales que van del 0 al 15
AudioConnection deviceToMix[MAX_TRACKS * 2];
AudioConnection deviceToFx[MAX_TRACKS * 2];
AudioConnection fxCord1; 
AudioConnection fxCord2;

// reverbBase:
AudioConnection fxCord3;
AudioConnection fxCord4;
AudioConnection fxCord5;
AudioConnection fxCord6;

AudioConnection outCord[8]; //[MAX_TRACKS]; // estos conectan a las salidas físicas
// qué ha conectado connectMasterMixer en cada salida: 128 + salida del masterMixer (un bus), 0 libre, 254 otra
// cosa (un track).
// Quien toque outCord fuera de connectMasterMixer pone 254, para que vuelva a conectar el bus si hace falta
uint8_t outWired[8] = {255, 255, 255, 255, 255, 255, 255, 255};
uint16_t deviceInfo[MAX_TRACKS] = {0}; // guarda toda la info del tipo de device
uint16_t fxInfo[MAX_TRACKS] = {0}; // lo mismo para el fx, mismos bits
SynthVoice *waves[MAX_TRACKS] = {NULL};
SynthVoice *wavesFx[MAX_TRACKS] = {NULL};

// valores reales que tienen device, fx y mixer de cada track, ya con modulación, p-locks, etc.
// 0-7 device, 8-11 fx, 12-15 mixer (mismo orden que DEV_1_PARAM...MIXER_SEND2_PARAM)
// NO_LIVE_VALUE: aún no se ha mandado nada desde que se creó el device (ver liveValue en UI.h)
constexpr uint8_t NO_LIVE_VALUE = 255;
uint8_t liveParam[MAX_TRACKS][16] = {{0}};

// manda un parámetro al device (p 0-7) o al fx (p 8-11) y lo apunta en liveParam;
// todo setParam de parámetros de pot pasa por aquí
inline void sendParam(uint8_t t, uint8_t p, uint8_t val)
{
    liveParam[t][p] = val;
    if(p < 8) waves[t]->setParam(p, val);
    else wavesFx[t]->setParam(p - 8, val);
}

AudioAnalyzePeak vuMeter[2];
AudioConnection vuCable[2];

AudioRecordQueue oscilloscope;
AudioConnection oscCable;

// Tiempo del delay en modo Steps: cuántas semicorcheas caben en los 2 s del delay al tempo actual
// (15000 / BPM ms cada una: 40 a 300 BPM, 16 a 120). En modo Seconds (fv bit 5), el rango entero.
inline uint8_t delayStepsFit()
{
    return (uint8_t)constrain((int)(2000.0f * tempo / 15000.0f), 1, 127);
}
inline uint8_t delayStepsMax()
{
    return bitRead(prj.fv, 5) ? 127 : delayStepsFit();
}

// Al cambiar el modo del tiempo del delay: el valor del otro modo que da un tiempo parecido
// (de Steps a Seconds, el de la tabla exponencial más cercano; de Seconds a Steps, las semicorcheas más cercanas)
FLASHMEM
uint8_t delayTimeConvert(uint8_t val, bool toSeconds)
{
    if(toSeconds)
    {
        const uint8_t steps = min(val, delayStepsFit());
        const float ms = constrain(steps == 0 ? 10.0f : steps * 15000.0f / tempo, 10.0f, 2000.0f);
        // delayTimes[i] = 10 * 200^(i/127)
        return (uint8_t)constrain(lroundf(127.0f * logf(ms / 10.0f) / logf(200.0f)), 0L, 127L);
    }
    return (uint8_t)constrain(lroundf(delayTimes[val] * tempo / 15000.0f), 0L, (long)delayStepsFit());
}

void applyFxParams(uint8_t param, uint8_t val)
{
    switch(param)
    {
        case REVERB_TIME_PARAM:
            reverb->size(lineal[val]);
            break;
        case REVERB_PREDELAY_PARAM:
            if(reverbType == REVERB_SC)
            {
                preDelay[0].delay(0, val);
                preDelay[1].delay(0, val);
            }
            else if(reverbType == REVERB_PLATE)
            ((AudioEffectPlateReverb*)reverb)->lowpass((127 - val) / 127.0f);
            else if(reverbActive == REVERB_FDN)   // el hueco de PREDELAY es ROOM en la FDN
            ((AudioEffectReverbFDN*)reverb)->room((127 - val) / 127.0f);   // invertido: 0 = sala grande
            break;
        case REVERB_LP_PARAM:
            reverb->hidamp(lineal[val]);
            break;
        case DELAY_TO_REVERB_PARAM:
            reverb->lodamp(lineal[val]);
            break;
        case DELAY_TIME_PARAM:
        {
            float stepTime;
            // fv bit 5: en tiempo, con la tabla exponencial de 10 ms a 2 s (voiceTables.h)
            if(bitRead(prj.fv, 5)) stepTime = delayTimes[val];
            else
            {
                // en steps (semicorcheas) al tempo actual; los proyectos antiguos tienen el bit a 0
                // como mucho los steps que caben en 2 s (p-locks, modulación o un tempo más rápido)
                stepTime = min(val, delayStepsMax()) * (15000.0 / tempo);
                if(stepTime == 0.0) stepTime = 10.0;
            }
            delayExt1.delay(0, stepTime);
            delayExt2.delay(0, stepTime);
        }
            break;
        case DELAY_FEEDBACK_PARAM:
            feedBackMix[0].gain(1, lineal[val]);
            feedBackMix[1].gain(1, lineal[val]);
            break;
        case DELAY_LP_PARAM:    
            delayFilterL.setCoefficients(0, LP_COEFS[val]);    
            delayFilterR.setCoefficients(0, LP_COEFS[val]);    
            break;
        case DELAY_HP_PARAM:
            delayFilterL.setCoefficients(1, HP_COEFS[val]);    
            delayFilterR.setCoefficients(1, HP_COEFS[val]);    
            break;
    }
}

bool fxInternal(uint8_t bus);

FLASHMEM
void setReverbType()
{
    // la reverb interna suena si AUX1 va a MIX o a SUB; enviado fuera o sin ruta, se apaga
    uint8_t reverbType_ = reverbType;
    if(!fxInternal(BUS_AUX1))
    reverbType_ = REVERB_OFF;

    // rehacerla solo si cambia: crea y borra objetos, y cortaría la cola
    static uint8_t builtType = 255;
    if(reverbType_ == builtType) return;
    
    delete reverb;

    switch (reverbType_) {
        case REVERB_PLATE: 
        {
            reverb = new AudioEffectPlateReverb(); 
            preDelay[0].delay(0, 0);
            preDelay[1].delay(0, 0);
            break;

        }
        case REVERB_SC:
        {
            reverb = new AudioEffectReverbSc();    
            applyFxParams(REVERB_PREDELAY, REVERB_PREDELAY_PARAM);
            break;
        }
        case REVERB_FDN:
        {
            reverb = new AudioEffectReverbFDN();
            preDelay[0].delay(0, 0);
            preDelay[1].delay(0, 0);
            break;
        }
        default:  
        {
            reverb = new AudioEffectReverbNone();  
            preDelay[0].delay(0, 0);
            preDelay[1].delay(0, 0);
            break;
        }

    }

    // sin memoria para esta reverb: nos quedamos sin ella. AudioEffectReverbNone no reserva
    // buffers y cabe en lo que acabamos de liberar. prj.fv no se toca: el proyecto conserva
    // la reverb elegida y la vuelve a intentar al cargarse
    if(reverb == NULL || !reverb->ready())
    {
        delete reverb;
        reverb = new AudioEffectReverbNone();
        reverbType = REVERB_OFF;
        reverbType_ = REVERB_OFF;
        preDelay[0].delay(0, 0);
        preDelay[1].delay(0, 0);

        tft.fillScreen(UiWarningBg);
        tft.setCursor(80, 60, true);
        tft.print("No memory for reverb");
        tft.updateScreenAsync();
        tftTimer = 0;
        delay(1000);
    }

    // la reverb realmente creada (OFF si no había memoria)
    reverbActive = reverbType_;
    if(reverbType_ < REVERB_OFF)
    {
        fxCord3.connect(preDelay[0], 0, *reverb, 0);
        fxCord4.connect(preDelay[1], 0, *reverb, 1);
        fxCord5.connect(*reverb, 0, masterMixer, 16);
        fxCord6.connect(*reverb, 1, masterMixer, 17);

        applyFxParams(REVERB_TIME_PARAM, prj.fxParams[REVERB_TIME_PARAM]);
        applyFxParams(REVERB_PREDELAY_PARAM, prj.fxParams[REVERB_PREDELAY_PARAM]);
        applyFxParams(REVERB_LP_PARAM, prj.fxParams[REVERB_LP_PARAM]);
        applyFxParams(DELAY_TO_REVERB_PARAM, prj.fxParams[DELAY_TO_REVERB_PARAM]);

    }
    else reverb->setClanActive(true);
    builtType = reverbType_;

    #ifdef ARK_DEBUG
    Serial.print("Reverb type: ");
    Serial.println(reverbType_);
    #endif

}

FLASHMEM void setDelayMode();

// Sin ninguna conexion la libreria deja de llamar a update(): en SEND2 el delay no se usa y asi
// no gasta CPU ni accesos a la PSRAM. Las entradas las quita connectMasterMixer().
bool delayStopped = false;

FLASHMEM void setDelayRunning(bool run)
{
    if(run != delayStopped) return;
    delayStopped = !run;
    if(run)
    {
        // el buffer conserva lo ultimo que sonaba: borrarlo antes de arrancar
        delayExt1.clear();
        delayExt2.clear();
        delCord3.connect(delayExt1, 0, delayFilterL, 0);
        delCord8.connect(delayExt2, 0, delayFilterR, 0);
    }
    else
    {
        delCord3.disconnect();
        delCord8.disconnect();
    }
}

// ---------- Matriz de ruteo: buses MIX, SUB, AUX1 (envío de reverb) y AUX2 (envío de delay) ----------
// Sus destinos van en ext.mixOuts (EXTRA.DAT), no en prj: [bus * 2] es el destino (MixOuts: OFF, salida 1-8,
// MASTER o GROUP) y [bus * 2 + 1] su R (0 o salida 1-8). prj.trackOuts solo tiene tracks. Sin EXTRA.DAT
// (proyectos antiguos) las rutas salen del Mixer Mode (prj.masterMixerActive) en connectMasterMixer.
inline uint8_t& busDest(uint8_t bus) { return ext.mixOuts[bus * 2]; }
inline uint8_t& busRight(uint8_t bus) { return ext.mixOuts[bus * 2 + 1]; }
inline bool busToMix(uint8_t bus) { return busDest(bus) == MIXOUT_MASTER; }
inline bool busToSub(uint8_t bus) { return busDest(bus) == MIXOUT_GROUP; }

// salida (0-7) de un lado del bus, o -1
FLASHMEM int8_t busOut(uint8_t bus, bool right)
{
    const uint8_t d = busDest(bus);
    if(d < MIXOUT_OUT_1 || d > MIXOUT_OUT_8) return -1;
    if(!right) return d - 1;
    const uint8_t r = busRight(bus);
    return (r >= MIXOUT_OUT_1 && r <= MIXOUT_OUT_8) ? r - 1 : -1;
}

// bus que sale por la salida o (y en right si es su R), o NUM_ROUTE_BUSES
FLASHMEM uint8_t busAtOut(uint8_t o, bool* right = nullptr)
{
    for(uint8_t b = 0; b < NUM_ROUTE_BUSES; b++)
    {
        if(busOut(b, false) == o) { if(right) *right = false; return b; }
        if(busOut(b, true) == o) { if(right) *right = true; return b; }
    }
    return NUM_ROUTE_BUSES;
}

// encendido = su ruta llega a una salida, directa o a través de MIX o SUB encendidos
FLASHMEM bool busOn(uint8_t bus)
{
    if(busOut(bus, false) >= 0) return true;
    if(busToMix(bus)) return busOn(BUS_MIX);
    if(busToSub(bus)) return busOn(BUS_SUB);
    return false;
}

// el efecto interno de un AUX suena si el AUX va a MIX o SUB; enviado fuera, se apaga
FLASHMEM bool fxInternal(uint8_t bus)
{
    return busOut(bus, false) < 0 && busOn(bus);
}

// quita el destino del bus (sus salidas y su ruta interna)
FLASHMEM void clearBusRoute(uint8_t bus)
{
    busDest(bus) = MIXOUT_OFF;
    busRight(bus) = 0;
}

// un bus que pierde su salida (o su L): vuelve al MIX si puede (MIX se queda sin destino)
FLASHMEM void busLosesOut(uint8_t bus, bool right)
{
    if(right) { busRight(bus) = 0; return; } // su R: el bus sigue en mono por su L, como un track
    clearBusRoute(bus);
    if(bus != BUS_MIX) busDest(bus) = MIXOUT_MASTER;
}

// al cargar con EXTRA.DAT: si un firmware anterior ha puesto un track en la salida de un bus, gana el track
FLASHMEM void busOutsYieldToTracks()
{
    for(uint8_t b = 0; b < NUM_ROUTE_BUSES; b++)
    {
        if(busDest(b) > MIXOUT_GROUP) clearBusRoute(b);          // valor desconocido
        // MIX no va a sí mismo ni al SUB, y SUB no va a sí mismo (busOn() no terminaría)
        if(b == BUS_MIX && busDest(b) > MIXOUT_OUT_8) clearBusRoute(b);
        if(b == BUS_SUB && busDest(b) == MIXOUT_GROUP) clearBusRoute(b);
        if(busOut(b, false) < 0) busRight(b) = 0;                  // R sin L
        const int8_t r = busOut(b, true);
        if(r >= 0 && prj.trackOuts[r] != 0) busLosesOut(b, true);
        const int8_t l = busOut(b, false);
        if(l >= 0 && prj.trackOuts[l] != 0) busLosesOut(b, false);
    }
}

// libera una salida para otro dueño. Un track que la pierde vuelve al mixer (un CV se queda sin salida);
// un bus pierde su ruta y vuelve al mixer si puede (MIX se queda sin salida).
// Devuelve el track que pierde la salida, o MAX_TRACKS si no era de un track.
FLASHMEM uint8_t releaseOutput(uint8_t o)
{
    bool right;
    const uint8_t bus = busAtOut(o, &right);
    if(bus < NUM_ROUTE_BUSES)
    {
        busLosesOut(bus, right);
        // la conexión física del bus se quita ya: si el nuevo dueño no la reconecta, el bus seguiría sonando
        outCord[o].disconnect();
        vcaInCord[o].disconnect();
        outWired[o] = 254;
        return MAX_TRACKS;
    }
    const uint8_t code = prj.trackOuts[o];
    if(code == 0) return MAX_TRACKS;
    const uint8_t t = (code - 1) % MAX_TRACKS;
    if(code <= MAX_TRACKS) // era su L (o mono): el track entero vuelve al mixer
    {
        const uint8_t d = chan[t].deviceOut;
        if(d >= 1 && d <= 8)
        {
            prj.trackOuts[d - 1] = 0;
            if(d < 8 && prj.trackOuts[d] == t + 1 + MAX_TRACKS) { prj.trackOuts[d] = 0; outCord[d].disconnect(); vcaInCord[d].disconnect(); outWired[d] = 254; }
        }
        chan[t].deviceOut = 0;
    }
    prj.trackOuts[o] = 0; // su R: el track sigue en mono por su L
    outCord[o].disconnect();
    vcaInCord[o].disconnect();
    outWired[o] = 254;
    return t;
}

// Mixer Mode antiguo (0-4) a rutas: lo que se cargaba antes suena igual
FLASHMEM void routingFromMixerMode(int8_t mode)
{
    for(uint8_t b = 0; b < NUM_ROUTE_BUSES; b++) clearBusRoute(b);
    if(mode < MASTER_MIXER_ON || mode > MASTER_MIXER_SEND2) return; // OFF: todo apagado
    uint8_t bus56 = NUM_ROUTE_BUSES;
    if(mode == MASTER_MIXER_GROUP) bus56 = BUS_SUB;
    else if(mode == MASTER_MIXER_SEND1) bus56 = BUS_AUX1;
    else if(mode == MASTER_MIXER_SEND2) bus56 = BUS_AUX2;
    // como antes connectMasterMixer: los tracks que estaban en 7-8 (o 5-6) vuelven al mixer
    for(uint8_t o = 4; o < 8; o++)
    {
        if(o < 6 && bus56 == NUM_ROUTE_BUSES) continue;
        const uint8_t t = releaseOutput(o);
        if(t < MAX_TRACKS) applyMixerParams(t);
    }
    busDest(BUS_MIX) = 7; busRight(BUS_MIX) = 8;
    if(bus56 < NUM_ROUTE_BUSES) { busDest(bus56) = 5; busRight(bus56) = 6; }
    if(bus56 != BUS_AUX1) busDest(BUS_AUX1) = MIXOUT_MASTER;
    if(bus56 != BUS_AUX2) busDest(BUS_AUX2) = MIXOUT_MASTER;
}

// Mixer Mode antiguo más parecido a las rutas, para PRJ.DAT (un firmware anterior solo entiende 0-4):
// ON si MIX está en 7-8, y GROUP, SEND1 o SEND2 si además SUB, AUX1 o AUX2 están en 5-6
FLASHMEM int8_t legacyMixerMode()
{
    if(busOut(BUS_MIX, false) != 6 || busOut(BUS_MIX, true) != 7) return MASTER_MIXER_OFF;
    const uint8_t b = busAtOut(4);
    if(b < NUM_ROUTE_BUSES && busOut(b, false) == 4 && busOut(b, true) == 5)
    {
        if(b == BUS_SUB) return MASTER_MIXER_GROUP;
        if(b == BUS_AUX1) return MASTER_MIXER_SEND1;
        if(b == BUS_AUX2) return MASTER_MIXER_SEND2;
    }
    return MASTER_MIXER_ON;
}

// retornos de reverb (16-17) y delay (18-19): al MIX o al SUB según su ruta
FLASHMEM void applyFxReturns()
{
    const float rev = volumeTable[prj.revReturn], del = volumeTable[prj.delReturn];
    for(uint8_t i = 0; i < 2; i++)
    {
        masterMixer.setGain(16 + i, 0, busToMix(BUS_AUX1) ? rev : 0.0f);
        masterMixer.setGain(16 + i, 3, busToSub(BUS_AUX1) ? rev : 0.0f);
        masterMixer.setGain(18 + i, 0, busToMix(BUS_AUX2) ? del : 0.0f);
        masterMixer.setGain(18 + i, 3, busToSub(BUS_AUX2) ? del : 0.0f);
    }
}

FLASHMEM
void connectMasterMixer()
{
    // sin EXTRA.DAT (proyecto antiguo o nuevo): las rutas de los buses salen del Mixer Mode, una vez
    if(!extRoutesValid)
    {
        #ifdef TEST_SYSEX
        tsxLegacyMix = prj.masterMixerActive;
        #endif
        routingFromMixerMode(prj.masterMixerActive);
        extRoutesValid = true;
    }

    // salidas físicas de los buses; las libres se desconectan
    // solo se reconecta lo que cambia: cada reconexión puede cortar un bloque de audio
    for(int o = 0; o < 8; o++)
    {
        bool right;
        const uint8_t bus = busAtOut(o, &right);
        if(bus < NUM_ROUTE_BUSES)
        {
            // salida del masterMixer: la de su bus (routeBus sigue el orden de los buses del mixer)
            const uint8_t mixOut = bus * 2 + right;
            const uint8_t mark = 128 + mixOut; // en outWired: 128 + salida del mixer
            if(outWired[o] == mark) continue;
            vcaInCord[o].disconnect();
            outCord[o].disconnect();
            outCord[o].connect(masterMixer, mixOut, i2s_oct1, o);
            outWired[o] = mark;
        }
        else if(prj.trackOuts[o] == 0)
        {
            if(outWired[o] == 0) continue;
            outCord[o].disconnect();
            vcaInCord[o].disconnect();
            outWired[o] = 0;
        }
        else outWired[o] = 254; // la conecta connectDevice
    }

    // reverb y delay internos: solo si su AUX va a MIX o SUB
    const bool revIn = fxInternal(BUS_AUX1), delIn = fxInternal(BUS_AUX2);
    static uint8_t wiredRev = 2, wiredDel = 2; // 2: aún sin conectar
    if(wiredRev != revIn)
    {
        fxCord1.disconnect();
        fxCord2.disconnect();
        if(revIn)
        {
            fxCord1.connect(masterMixer, 2, preDelay[0], 0);
            fxCord2.connect(masterMixer, 3, preDelay[1], 0);
        }
        wiredRev = revIn;
    }
    if(wiredDel != delIn)
    {
        delCord2.disconnect();
        delCord4.disconnect(); // puede estar en delayExt2 si estaba en ping-pong
        delCord7.disconnect();
        setDelayRunning(delIn);
        if(delIn)
        {
            delCord2.connect(feedBackMix[0], 0, delayExt1, 0);
            delCord7.connect(feedBackMix[1], 0, delayExt2, 0);
            // arriba se quita delCord4 y se conecta delCord7 aunque sea ping-pong: dejarlos segun el modo
            setDelayMode();
        }
        wiredDel = delIn;
    }
    applyFxReturns();

    // SUB al MIX: el mixer suma el bus 3 al master tras el compresor y antes del limitador (los tracks en SUB
    // y los retornos que van al SUB no pasan por el compresor)
    masterMixer.setSubToMaster(busToMix(BUS_SUB));

    // cualquiera que haya sido el cambio adaptamos la reverb
    setReverbType();
}

const uint32_t TUKRA_AUDIO_MEMORY = 250; 

FLASHMEM void setFxPan()
{
    // normal
    if(bitRead(prj.fv, 2) == false)
    {
        masterMixer.pan(16, -1.0);
        masterMixer.pan(17, 1.0);
        masterMixer.pan(18, -1.0);
        masterMixer.pan(19, 1.0);
    }
    else // invertido
    {
        masterMixer.pan(16, 1.0);
        masterMixer.pan(17, -1.0);
        masterMixer.pan(18, 1.0);
        masterMixer.pan(19, -1.0);
    }
}

FLASHMEM void setDelayMode()
{
    if(bitRead(prj.fv, 1) == false)
    {
        delCord4.disconnect();
        delCord6.disconnect(); 
        delCord7.disconnect(); 
        delCord9.disconnect(); 

        delCord4.connect(delayFilterL, 0, feedBackMix[0], 1);
        delCord6.connect(masterMixer, 5, feedBackMix[1], 0); 
        if(!delayStopped) delCord7.connect(feedBackMix[1], 0, delayExt2, 0);
        delCord9.connect(delayFilterR, 0, feedBackMix[1], 1);
    }
    else // pingopong delay
    {
        delCord4.disconnect();
        delCord6.disconnect(); 
        delCord7.disconnect(); 
        delCord9.disconnect(); 
    
        if(!delayStopped) delCord4.connect(delayFilterL, 0, delayExt2, 0);// este al del2
        delCord6.connect(masterMixer, 5, feedBackMix[0], 2); // a feedback del 1
        // delCord7.connect(feedBackMix[1], 0, delayExt2, 0); //  este quitado
        delCord9.connect(delayFilterR, 0, feedBackMix[0], 1); // este al feedback 1

    }
}

// compresor y limitador del master con los valores de prj (al cargar un proyecto y al deshacer)
// compresor del master, página 2 (en ext.comp2, EXTRA.DAT: todo a 0 por defecto)
const uint8_t COMP_SC_SUB = MAX_TRACKS + 1;  // sidechain: el sub-mix
inline uint8_t compMix() { return ext.comp2[0] > 100 ? 0 : 100 - ext.comp2[0]; } // 0-100 %, 100 = todo comprimido
inline void setCompMix(uint8_t m) { ext.comp2[0] = 100 - m; }
inline uint8_t compSc() { return ext.comp2[1] > COMP_SC_SUB ? 0 : ext.comp2[1]; }
// make up: 0 AUTO (el mixer lo calcula con threshold y ratio), 1-49 = 0-24 dB de 0.5 en 0.5
const uint8_t COMP_MAKEUP_MAX = 49;
inline uint8_t compMakeup() { return ext.comp2[2] > COMP_MAKEUP_MAX ? 0 : ext.comp2[2]; }
// HP del detector a pasos fijos, como el low cut de una mesa: 0 OFF, 1-9 = las frecuencias de la tabla
PROGMEM const uint16_t compScHpTable[] = {0, 30, 50, 80, 100, 120, 150, 200, 300, 500};
const uint8_t COMP_SC_HP_MAX = sizeof(compScHpTable) / sizeof(compScHpTable[0]) - 1;
inline uint8_t compScHp() { return ext.comp2[3] > COMP_SC_HP_MAX ? 0 : ext.comp2[3]; }
inline float compScHpHz(uint8_t v) { return compScHpTable[v > COMP_SC_HP_MAX ? 0 : v]; }
inline void applyCompScHp() { masterMixer.setCompressorScHp(compScHpHz(compScHp())); }
inline void applyCompMakeup()
{
    const uint8_t m = compMakeup();
    if(m == 0) masterMixer.setCompressorAutoMakeup(true);
    else masterMixer.setCompressorMakeup((m - 1) * 0.5f);
}

// aplica el sidechain al compresor del master: OFF, una pista (su R va en el canal +20) o el sub-mix
inline void applyCompSidechain()
{
    const uint8_t sc = compSc();
    if(sc == COMP_SC_SUB) masterMixer.setCompressorSidechain(FloatMixerBase::SC_SUBMIX);
    else masterMixer.setCompressorSidechain(sc ? sc - 1 : 255, 20);
}

FLASHMEM void applyMasterDynamics()
{
    masterMixer.setCompressor(prj.compOn);
    masterMixer.setLimiter(prj.enableLimiter, prj.limiterGain / 100.0f);
    masterMixer.setCompressorThreshold(-prj.compThreshold * 0.2f);
    masterMixer.setCompressorRatio(prj.compRatio * 0.1f);
    const float atkMs = 0.2f * powf(350.0f, prj.compAtack / 250.0f);      // 0.2 - 70 ms
    masterMixer.setCompressorAttack(atkMs * 0.001f);
    const float relMs = 38.0f * powf(36.842f, prj.compDecay / 250.0f);    // 38 - 1400 ms
    masterMixer.setCompressorRelease(relMs * 0.001f);
    masterMixer.setCompressorMix(compMix() * 0.01f);
    applyCompSidechain();
    applyCompScHp();
    applyCompMakeup();
}

// niveles del master guardados en prj: volumen y retornos de reverb y delay
FLASHMEM void applyMixerLevels()
{
    masterMixer.setMasterVolume(volumeTable[prj.masterVol]);
    applyFxReturns();
    masterMixer.gainAux1(18, volumeTable[prj.delToRev]);
    masterMixer.gainAux1(19, volumeTable[prj.delToRev]);
}

FLASHMEM
void initAudio()
{
    // como AudioMemory(), pero en RAM1 en vez de DMAMEM: sin esperas y sin ocupar la caché que usa la PSRAM
    static audio_block_t audioBlocks[TUKRA_AUDIO_MEMORY];
    AudioStream::initialize_memory(audioBlocks, TUKRA_AUDIO_MEMORY);

    AudioEventResponder::setForceResponse(true); 
    
    for(int i = 0; i < 8; i++) vca[i].slew(true);
    
    masterMixer.setPreviewChannels(36);  // canales 36 y 37 = preview L y R
    masterMixer.setPreviewVolume(0.5f); //(0.8f);

    samPreL.connect(samPreview, 0, masterMixer, 36);
    samPreR.connect(samPreview, 1, masterMixer, 37);

    masterMixer.setGain(16, 1, 0.0);
    masterMixer.setGain(17, 1, 0.0);
    masterMixer.setGain(16, 2, 0.0);
    masterMixer.setGain(17, 2, 0.0);
    // para evitar feedback

    // delay
    delayExt1.setXfadeSamples(512);   // ~11.6ms - Más suave
    delayExt2.setXfadeSamples(512);   // ~11.6ms - Más suave

    // podríamos ahorrrarnos el feedback mixer...
    // y ponerle reverb al delay...tb
    masterMixer.setGain(18, 2, 0.0);
    masterMixer.setGain(19, 2, 0.0);

    // el proyecto ya está cargado: sus niveles mandan sobre los valores por defecto
    applyMixerLevels();
    
    vuCable[0].connect(masterMixer, 0, vuMeter[0], 0);
    vuCable[1].connect(masterMixer, 1, vuMeter[1], 0);
}

enum devEffects
{
    NO_FX,
    BIT_CRUSHER, // = 1,
    METALIZER,
    DELAY_PAN,
    STEREO_MAKER,
    FX_CUT,
    LP_GATE,
    SIDE_CHAIN,
    GATER,
    DECAPITATOR,
    META_DEVICE_FX,
    FX_REVERB,
    RING_MOD,       
    FOLDER,
    NOTCH,
    FREQ_SHIFT,
    // nuevos fx siempre al final (el número se guarda en el proyecto)
};

const uint8_t MAX_DEV_FX_2 = FREQ_SHIFT + 1; // tamaño de las tablas (el último del enum + 1)

const uint8_t MAX_DEV_FX = MAX_DEV_FX_2 - 1;

PROGMEM const uint8_t devFxList[] = { // orden en que aparecen los fx! (agrupados por categoría, ver fxMeta)
    NO_FX,

    // COLOR (dentro de cada categoría, por orden alfabético del nombre que se ve)
    BIT_CRUSHER,
    METALIZER,      // Comb Filt
    FX_CUT,         // Cut
    FOLDER,
    FREQ_SHIFT,
    LP_GATE,
    NOTCH,          // Notch Mod
    RING_MOD,       // Ring
    DECAPITATOR,    // Saturation

    // DYNAMICS
    GATER,
    SIDE_CHAIN,

    // SPACE
    DELAY_PAN,      // Dly Pan
    FX_REVERB,
    STEREO_MAKER,   // Stereoizer

    // USER
    META_DEVICE_FX  // el último: sin META_DEVICE_TEST_FX no se lista
};

PROGMEM const char devFxName[MAX_DEV_FX_2][14] ={
    "NO FX",
    "BIT CRUSHER",
    "COMB FILT",
    "DLY PAN",
    "STEREOIZER",
    "CUT",
    "LP GATE",
    "SIDE CHAIN",
    "GATER",
    "SATURATION",
    "META FX",
    "REVERB",
    "RING",
    "FOLDER",
    "NOTCH MOD",
    "FREQ SHIFT"
};

// nombres de la lista de SELECT FX, como los de los devices (en el orden de devEffects)
PROGMEM const char devFxNameLowercase[MAX_DEV_FX_2][14] ={
    "No FX",
    "Bit Crusher",
    "Comb Filt",
    "Dly Pan",
    "Stereoizer",
    "Cut",
    "LP Gate",
    "Side Chain",
    "Gater",
    "Saturation",
    "Meta FX",
    "Reverb",
    "Ring",
    "Folder",
    "Notch Mod",
    "Freq Shift"
};

PROGMEM const char devFxParamName[MAX_DEV_FX_2][4][10] = {
    // NO_FX
    {"dev.fx 1", "dev.fx 2", "dev.fx 3", "dev.fx 4"},
    // BIT_CRUSHER,
    {"BITS", "FREQ", "HP", "LP"},
    // METALIZER,
    {"DELAY", "FEEDBACK", " ", "DRY / WET"},
    // DELAY_PAN,
    {"L<>R", " ", " ", " "},
    // "STEREOIZER",
    {"DELAY", "FREQ", "FEEDBACK", "AMOUNT"},
    // cut
    {"HIGH PASS", "LOW PASS", "HP POLES", "LP POLES"},
    // LP_GATE,
    {"ATTACK", "DECAY", "CUTOFF", "ENV>FILT"},
    // SIDE_CHAIN
    {"DELAY", "ATTACK", "AMOUNT", "TRACK"},
    // GATER
    {"MODE", "SLEW", "AMOUNT", "TRACK"},
    // "SATURATION"
    {"DRIVE", "STYLE", "TONE", "DRY / WET"},
    // "META FX"
    {"PARAM 1", "PARAM 2", "PARAM 3", "PARAM 4"},
    // FX_REVERB
    {"DECAY", "ROOM", "DRK/BRG", "DRY / WET"},
    // RING_MOD
    {"AMOUNT", "WAVE", "SLEW", "PITCH"},
    // FOLDER
    {"AMOUNT", "SYMMETRY", "DECAY", "ENV>FOLD"},
    // NOTCH
    {"FREQ", "AMOUNT", "MANUAL", "MODE"},
    // FREQ_SHIFT
    {"SHIFT", "FEEDBACK", "DRY / WET", "STEREO"},
};

PROGMEM const uint8_t devFxMaxVar[MAX_DEV_FX_2][4] = {
    {127, 127, 127, 127},
// BIT_CRUSHER,
// {"BITS", "FREQ", "HP", "LP"},
    {15,    127,    127,    127},
// METALIZER,
// {"DELAY", "FEEDBACK", " ", "DRY / WET"},
    {127,       127,    127,    127},
// DELAY_PAN,
// {"L<>R", " ", " ", " "},
    {126, 127, 127, 127},
// "STEREOIZER",
// {"DELAY", "FREQ", "FEDDBACK", "AMOUNT"},
    {127,       127,    127,        127},
// cut
// {"HP FREQ", "LP FREQ", "HP POLES", "LP POLES"},
    {127,           127,        4,        4},
// LP_GATE,
// {"ATTACK", "DECAY", "CUTOFF", "ENV>FILT"},
    {127,       127,    127,        127},
// SIDE_CHAIN
// {"DELAY", "ATTACK", "AMOUNT", "track"},
    {127,       127,    127,     15},
// GATER
// {"MODE", "SLEW", "AMOUNT", "TRACK"},
    {2,         127,    127,     MAX_TRACKS},
// "SATURATION"
// {"DRIVE", "STYLE", "TONE", "DRY / WET"},
    {127,       4,    127,     127},
// "META FX"
// {"PARAM 1", "PARAM 2", "PARAM 3", "PARAM 4"},
    {127, 127, 127, 127},
// FX_REVERB
// {"DECAY", "ROOM", "DRK/BRG", "DRY / WET"},
    {127, 127, 126, 127},
// RING_MOD
// {"AMOUNT", "WAVE", "SLEW", "PITCH"},
    {127,       3,      127,    127},
// FOLDER
// {"AMOUNT", "SYMMETRY", "DECAY", "ENV>FOLD"},
    {127,       127,        127,    126},
// NOTCH
// {"FREQ", "AMOUNT", "MANUAL", "MODE"},
    {127,       127,    127,    127},
// FREQ_SHIFT
// {"SHIFT", "FEEDBACK", "DRY / WET", "STEREO"},
    {127,       127,        127,        1},
};

// Name and max value of an FX parameter of a track: from the tables above, except for a
// meta FX, whose preset defines them. Same idea as devParamName/devMaxVar for devices.
// (checkProjectIntegrity and the old loaders still read devFxMaxVar: they run before the
// FX exist; the meta FX clamps values above its max by itself.)
inline const char* fxParamName(uint8_t track, uint8_t param)
{
    return devFxParamName[chan[track].devFx][param];
}

inline uint8_t fxMaxVar(uint8_t track, uint8_t param)
{
    return devFxMaxVar[chan[track].devFx][param];
}

enum devices
{
    NO_DEVICE,
    KICK_DRUM,          
    FM_PERC_OK,            
    CYMBAL,          
    TOM2,           
    SAMPLE_PLAYER,     
    SAMPLE_PLAYER_MELODIC, 
    LADDER_SYNTH,    
    RUBBER_SYNTH,   
    NOISE_SYNTH,      
    SYNTH303,       
    PLUCK2,
    BELLS,            
    RAW_OSCILLATOR, 
    SLICER,         
    ENVELOPE,              
    VOCT,               
    LFO_DEVICE,         
    GRANULAR_SYNTH,         
    HARMONIC_OSCILLATOR,       
    CHORDS2,        
    VOICE,
    RESONATOR,
    RAW_COMPLEX,
    KICK_SYNTH_PLAITS,
    PAD,
    STEREO_SUPER_SAW,
    CV_RECORDER,
    ANALOG_SNARE_PLAITS, 
    META_DEVICE,    
    MIDI_CC,        
    CHORD_MIDI,     
    WAVETABLE,     
    POLY_GRAINS,    
    FM_SYNTH,      
};

PROGMEM const uint8_t deviceList[] = { // orden de la lista de devices! (agrupados por categoría, ver deviceMeta)
    NO_DEVICE,

    // CV (dentro de cada categoría, en el orden de siempre)
    ENVELOPE,
    CV_RECORDER,
    LFO_DEVICE,
    VOCT,

    // DRUM VOICES
    KICK_DRUM,
    KICK_SYNTH_PLAITS,
    ANALOG_SNARE_PLAITS, 
    CYMBAL,
    FM_PERC_OK,              
    TOM2,
    NOISE_SYNTH,

    // SYNTH VOICES (incluye los antiguos POLY)
    SYNTH303,           
    BELLS,
    HARMONIC_OSCILLATOR,           
    LADDER_SYNTH,
    RUBBER_SYNTH,
    STEREO_SUPER_SAW,   
    VOICE,
    WAVETABLE,
    FM_SYNTH,          
    CHORDS2,            
    PAD,

    // PHYSICAL MODELING
    PLUCK2,            
    RESONATOR,          

    // SAMPLE PLAYERS
    SAMPLE_PLAYER_MELODIC, 
    SAMPLE_PLAYER,     
    SLICER,
    GRANULAR_SYNTH,
    POLY_GRAINS,

    // OSCILLATORS
    RAW_OSCILLATOR,     
    RAW_COMPLEX,        

    // MIDI
    MIDI_CC,
    CHORD_MIDI,         

    // USER
    META_DEVICE,   
};

// categorías de la lista de devices, en el orden de deviceList
// (USER son los patches del usuario: META VOICE y META FX). Las tres últimas son de los FX, en el orden de devFxList
enum deviceCategory : uint8_t { CAT_CV, CAT_DRUM, CAT_SYNTH, CAT_PHYS, CAT_SAMPLE, CAT_OSC, CAT_MIDI, CAT_USER,
    CAT_COLOR, CAT_DYNAMICS, CAT_SPACE, CAT_NONE = 255 };

// Lo que enseña la ficha de SELECT DEVICE de cada device: categoría, RAM y CPU, y si es polifónico o estéreo
// (los mismos bits que su getInfo()).
// RAM y CPU son MEDIDOS (docs/desarrollo/coste-devices.md, 2026-11-22), en 4 niveles = segmentos claros de la barra de 3:
//   RAM (bytes que ocupa en el heap, RAM2; sin samples ni tablas en PSRAM): 0 < 1 KB, 1 de 1 a 4 KB, 2 de 4 a 8 KB, 3 > 8 KB
//   CPU (lo que añade a la CPU de audio, Δ %; sin overclock):                0 < 1, 1 de 1 a 3, 2 de 3 a 7, 3 > 7
//   META_NO_DATA: sin dato (no se pinta la barra), en META VOICE y META FX: depende del patch.
// Al lado de cada uno, la medida (bytes, Δ CPU). Si se miden otra vez, actualizar los niveles aquí.
struct DeviceMeta { uint8_t cat, ram, cpu; uint16_t caps; };
const uint8_t META_NO_DATA = 255;

FLASHMEM
DeviceMeta deviceMeta(uint8_t dev)
{
    switch(dev)
    {
        case ENVELOPE:              return {CAT_CV, 0, 0, 0};                       //    584 B  +0,3
        case CV_RECORDER:           return {CAT_CV, 0, 0, 0};                       //    136 B  +0
        case LFO_DEVICE:            return {CAT_CV, 0, 0, 0};                       //    132 B  +0
        case VOCT:                  return {CAT_CV, 0, 0, 0};                       //    400 B  +0,2

        case KICK_DRUM:             return {CAT_DRUM, 1, 1, 0};                     //  1.396 B  +1,3
        case KICK_SYNTH_PLAITS:     return {CAT_DRUM, 0, 3, 0};                     //    260 B  +9,1
        case ANALOG_SNARE_PLAITS:   return {CAT_DRUM, 0, 0, 0};                     //    188 B  +0,8
        case CYMBAL:                return {CAT_DRUM, 1, 1, 0};                     //  2.236 B  +1,1
        case FM_PERC_OK:                 return {CAT_DRUM, 1, 1, 0};                     //  1.992 B  +1,2
        case TOM2:                  return {CAT_DRUM, 0, 0, 0};                     //    168 B  +0,6
        case NOISE_SYNTH:           return {CAT_DRUM, 0, 1, 0};                     //    716 B  +1,0

        case SYNTH303:              return {CAT_SYNTH, 0, 2, 0};                    //    248 B  +3,6 (ACID II, 2026-11-27)
        case BELLS:                 return {CAT_SYNTH, 1, 1, 0};                    //  1.916 B  +1,3
        case HARMONIC_OSCILLATOR:              return {CAT_SYNTH, 3, 2, 0};                    //  8.776 B  +4,3
        case LADDER_SYNTH:          return {CAT_SYNTH, 1, 3, 0};                    //  3.668 B  +8,7
        case RUBBER_SYNTH:          return {CAT_SYNTH, 1, 1, 0};                    //  1.820 B  +2,2
        case STEREO_SUPER_SAW:      return {CAT_SYNTH, 2, 2, IS_STEREO};            //  5.324 B  +5,2
        case VOICE:                 return {CAT_SYNTH, 0, 2, 0};                    //    180 B  +3,3
        case WAVETABLE:             return {CAT_SYNTH, 1, 3, 0};                    //  2.520 B  +11,9 (ladder, 25-nov)
        case FM_SYNTH:              return {CAT_SYNTH, 0, 2, IS_STEREO};            //    CPU estimada ~2 veces la mono (+1,1 LPG, 2026-12-04): sin medir
        case CHORDS2:               return {CAT_SYNTH, 2, 2, IS_CHORDS | IS_STEREO}; // 4.168 B  +4,7
        case PAD:                   return {CAT_SYNTH, 3, 3, IS_CHORDS | IS_STEREO}; // 14.296 B +8,6
        case PLUCK2:                return {CAT_PHYS, 2, 1, IS_STEREO};             //  5.964 B  +1,1
        case RESONATOR:             return {CAT_PHYS, 0, 2, 0};                     //    784 B  +5,9 (QUALITY al máximo, 2026-11-27)

        case SAMPLE_PLAYER_MELODIC: return {CAT_SAMPLE, 2, 2, IS_STEREO};           //  5.912 B  +5,9
        case SAMPLE_PLAYER:         return {CAT_SAMPLE, 1, 2, IS_STEREO};           //  1.092 B  +6,4
        case SLICER:                return {CAT_SAMPLE, 2, 2, IS_STEREO};           //  6.344 B  +3,0
        case GRANULAR_SYNTH:        return {CAT_SAMPLE, 2, 2, IS_STEREO};           //  6.340 B  +5,0
        case POLY_GRAINS:           return {CAT_SAMPLE, 2, 3, IS_CHORDS | IS_STEREO}; // 6.348 B +9,7

        case RAW_OSCILLATOR:        return {CAT_OSC, 1, 1, 0};                      //  2.376 B  +2,2
        case RAW_COMPLEX:           return {CAT_OSC, 1, 1, 0};                      //  2.516 B  +1,4

        case MIDI_CC:               return {CAT_MIDI, 0, 0, 0};                     //     20 B  +0
        case CHORD_MIDI:            return {CAT_MIDI, 0, 0, IS_CHORDS};             //     24 B  +0
        case META_DEVICE:           return {CAT_USER, META_NO_DATA, META_NO_DATA, 0}; // META VOICE: depende del patch
        default:                    return {CAT_NONE, META_NO_DATA, META_NO_DATA, 0};
    }
}

// solo para la ficha de SELECT FX (no es un bit de getInfo): el FX abre un device mono en estéreo
constexpr uint16_t MONO_TO_STEREO = 1 << 15;

// Lo mismo para la ficha de SELECT FX, con los mismos niveles. RAM: el objeto y sus buffers en el heap; CPU: lo
// que añade sobre TOM2 (docs/desarrollo/coste-devices.md). STEREO: todos procesan L y R (cada uno con su cadena); Dly Pan,
// Reverb, Stereoizer, Notch Mod (notches en contra) y Freq Shift (STEREO MIRROR) además hacen estéreo un device
// mono (MONO>STEREO). LP Gate deja el track en estéreo, pero
// con un device mono L y R salen iguales. SIDE_CHAIN y GATER se midieron sin fuente: con ella pueden costar algo más.
FLASHMEM
DeviceMeta fxMeta(uint8_t fx)
{
    switch(fx)
    {
        case BIT_CRUSHER:   return {CAT_COLOR, 0, 0, IS_STEREO};                    //    468 B  +0,9
        case METALIZER:     return {CAT_COLOR, 2, 1, IS_STEREO};                    //  5.900 B  +2,1
        case FX_CUT:        return {CAT_COLOR, 0, 2, IS_STEREO};                    //    676 B  +3,4
        case LP_GATE:       return {CAT_COLOR, 0, 1, IS_STEREO};                    //    756 B  +1,4
        case DECAPITATOR:   return {CAT_COLOR, 0, 1, IS_STEREO};                    //    844 B  +1,6
        case FOLDER:        return {CAT_COLOR, 0, 0, IS_STEREO};                    //    388 B  +0,2 (2026-11-27)
        case FREQ_SHIFT:    return {CAT_COLOR, 0, 2, IS_STEREO | MONO_TO_STEREO};   //    412 B  +3,1 (2026-11-27)
        case NOTCH:         return {CAT_COLOR, 0, 1, IS_STEREO | MONO_TO_STEREO};   //    800 B  +1,7 (2026-11-27)
        case RING_MOD:      return {CAT_COLOR, 1, 0, IS_STEREO};                    //  1.052 B  +0,5 (2026-11-27)
        case GATER:         return {CAT_DYNAMICS, 0, 0, IS_STEREO};                 //    196 B  +0,1
        case SIDE_CHAIN:    return {CAT_DYNAMICS, 0, 0, IS_STEREO};                 //    480 B  +0,3
        case DELAY_PAN:     return {CAT_SPACE, 1, 0, IS_STEREO | MONO_TO_STEREO};   //  2.184 B  +0,1
        case FX_REVERB:     return {CAT_SPACE, 3, 2, IS_STEREO | MONO_TO_STEREO};   // 23.476 B  +4,3
        case STEREO_MAKER:  return {CAT_SPACE, 3, 2, IS_STEREO | MONO_TO_STEREO};   //  8.452 B  +4,5
        case META_DEVICE_FX: return {CAT_USER, META_NO_DATA, META_NO_DATA, 0};      // depende del patch
        default:            return {CAT_NONE, META_NO_DATA, META_NO_DATA, 0};
    }
}

const uint8_t MAX_DEVICES_2 = FM_SYNTH + 1; // tamaño de las tablas (el último del enum + 1)

const uint8_t MAX_DEVICES = MAX_DEVICES_2 - 1;


PROGMEM 
const char deviceName[MAX_DEVICES_2][14] ={
    "NO DEVICE",
    "KICK",     
    "FM PERC",  
    "CYMBAL",   
    "TOM",
    "SD SAMPLER",  
    "SAMPLER",  
    "LADDER", 
    "RUBBER", 
    "NOISE",    
    "ACID",
    "PLUCK",
    "BELLS",
    "RAW OSC",
    "SLICER",
    "ENVELOPE",
    "VOCT",
    "LFO",
    "GRANULAR", 
    "HARM OSC",
    "ACORDES",
    "VOICE",
    "MODAL",
    "COMPLEX",
    "BASS DRUM",
    "PAD",
    "SUPERSAW", 
    "CV RECORD",
    "SNARE",
    "METADEV",
    "MIDI CC",
    "MIDI CHORD",
    "WAVETABLE",
    "POLYGRAINS",
    "FOMO",
};

PROGMEM const char deviceNameLowercase[MAX_DEVICES_2][14] ={
    "No Device",

    "Kick",     
    "FM Perc",  
    "Cymbal",   
    "Tom",
    "SD Sampler",  
    "Sampler", 
    "Ladder", 
    "Rubber",
    "Noise",    
    "Acid",
    "Pluck",
    "Bells",
    "Raw Osc",
    "Slicer",
    "Envelope",
    "V/Oct",
    "LFO",
    "Granular", 
    "Harm Osc",
    "Acordes",
    "Voice",
    "Modal",
    "Complex",
    "Bass Drum",
    "Pad",
    "Supersaw", 
    "CV Record",
    "Snare",
    "Metadev",
    "MIDI CC",
    "MIDI Chord",
    "Wavetable",
    "PolyGrains",
    "FoMo",
};

PROGMEM const char deviceParamName[MAX_DEVICES_2][8][10] =
{
    // NO_DEVICE,
    {" dev. 1", " dev. 2", " dev. 3", " dev. 4", " dev. 5", " dev. 6", " dev. 7", " dev. 8"},
    // KICK_DRUM,
    {"PITCH", "WAVE", "CUTOFF", "RES", "DECAY", "MOD.DEC", "MOD>FREQ", "MOD>FILT"},
    // FM_PERC_OK,
    {"MOD PITCH", "NOISE", "FM AMOUNT", "FM DECAY", "O.DECAY", "N.DECAY","BP FREQ", "RES" },
    // CYMBAL,
    {"PITCH", "TEXTURE", "NOISE", "DECAY", "FILT.FREQ", "RES", "ATTACK", "AMP"},
    // TOM2
    {"PITCH", "5TH LVL", "DECAY", "PITCH MOD", " ", " ", " ", " "},
    // SAMPLE_PLAYER
    {"SAMPLE", "BANK", "PITCH", "START", "AMP", "DECAY", "FILTER", "MODE"},
    // MELODIC_SAMPLE_PLAYER,
    {"SAMPLE", "PITCH", "ATTACK", "DECAY", "MODE", "XFADE","LOOP POS", "LOOP SIZE" },
    // LADDER_SYNTH,
    {"OCTAVE", "WAVE", "SUB/DTN", "ENV>FILT", "ATTACK", "DECAY", "CUTOFF", "RES"},
    // RUBBER_SYNTH,
    {"OCTAVE", "WAVE", "TIMBRE", "WIDTH", "ATTACK", "DECAY", "CUTOFF", "RES"},
    // NOISE_SYNTH
    {"CUTOFF", "RES", "MOD>FILT", "LP.BP.HP",  "ATTACK", "DECAY", "MOD.ATT", "MOD.DEC"},
    // SYNTH303
    {"OCTAVE", "WAVE", "DIST",  "LP.BP.HP", "MOD>FILT", "DECAY", "CUTOFF", "RES"},
    // PLUCK II
    {"OCTAVE", "MODE",  "STEREO", "BRIGHT", "DECAY", "RELEASE", "HARMONIC", "H.LEVEL" },
    // BELLS,
    {"OCTAVE", "PHS MOD", "DECAY", "MOD>PHS", "MOD.DEC", "MOD>FILT", "FILT.FREQ", "RES"},
    // RAW_OSCILLATOR,
    {"OCTAVE", "WAVE", "SLEW TIME", "PITCH2", "LVL2", "WAVE2", "LVL3", "WAVE3"},
    // SLICER 
    {"SAMPLE", "SLICES", "INIT", "MODE", "ATTACK", "DECAY", "PITCH", "FILTER"},  
    // ENVELOPE
    {"ATTACK", "DECAY", "SUSTAIN", "RELEASE", "AMP",  "OFFSET", "LIN / EXP", "DELAY"},
    // VOCT
    {"OCTAVE", "SLEW", "SOURCE", "S.MODE", "VIB.AMT", "VIB.FRQ", "VIB.ATT", "VIB.DCY"},
    // LFO_DEVICE,
    {"SLEW", "LFO NUM", "MODE", " ", " ", " ", " ", " "},
    // GRANULAR_SYNTH
    {"SAMPLE", "SIZE",  "DENSITY", "TEXTURE", "ATTACK", "DECAY", "POSITION", "SPRAY" },
    // HARMONIC_OSCILLATOR
    {"OCTAVE", "SCN.POS", "SCN.GAIN", "SCN.WIDTH", "ATTACK", "DECAY", "ENV.LVL", "HARMONIC"},
    // CHORDS2,
    {"C.TYPE", "INVERSION", "WAVEFORM", "ENV>FILT", "ATTACK", "DECAY", "CUTOFF", "RES"},
    // VOICE
    {"OCTAVE", "FORMANT", "RATIO", "SHAPE", "ATTACK", "DECAY", "AMP", " "},
    // RESONATOR
    {"OCTAVE", "STRUCT", "BRIGHT", "DAMP", "SCRAP", "AMP", "QUALITY", "ACCENT"},
    // RAW_COMPLEX,
    {"OCTAVE", "WAVE", "MOD.TUNE",  "INDEX", "TIMBRE", "MOD.TYPE", "MOD.ATT", "MOD.DEC"},
    // KICK_SYNTH_PLAITS,
    {"PITCH", "TONE", "DIRT",  "ACCENT", "DECAY", "MOD.PITCH", "MOD.DEC", "CLICK"},
    // PAD
    {"C.TYPE", "INV",  "CH.RATE", "CH.DEPTH", "ATTACK", "DECAY",  "CUTOFF", "ENV>FILT"},
    // STEREO_SUPER_SAW,
    {"OCTAVE", "WAVE", "DETUNE",  "LP.BP.HP", "ATTACK", "DECAY", "CUTOFF", "RES"},
    // CV_RECORDER,
    {"CV IN", "SMOOTH", "CC RANGE", "MIDI OUT",  " ", " ", " ", " "},
    // SNARE
    {"PITCH", "DECAY", "TONE", "PTCH.ENV", "ACCENT",  "NS.DECAY", "SNAPPY", "NS.COLOR"},
    
    // META_DEVICE",
    {"PARAM1", "PARAM2", "PARAM3", "PARAM4", "PARAM5",  "PARAM6", "PARAM7", "PARAM8"},
    // MIDI_CC
    {"CC VAL1", "CC VAL2", "CC VAL3", "CC VAL4", "CC NUM1", "CC NUM2", "CC NUM3", "CC NUM4"},
    // CHORD_MIDI
    {"C.TYPE", "INVERSION", "OCTAVE", "VOICING", "CC NUM1", "CC NUM2", "CC VAL1", "CC VAL2"},
    // WAVETABLE
    {"WIDTH", "WT.SCAN", "ENV>FILT", "ENV>SCAN", "RISE", "FALL", "CUTOFF", "RES"},
    // POLY_GRAINS
    {"C.TYPE", "SAMPLE", "SIZE",  "DENSITY", "TEXTURE", "ENVELOPE", "POSITION", "SCATTER" },
    // FM_SYNTH
    {"RATIO", "MODE", "ST DETUN", "TIMBRE", "M.ATTACK", "M.DECAY", "ATTACK", "DECAY"},
};

PROGMEM const uint8_t deviceMaxVar[MAX_DEVICES_2][8] =
{
// NO_DEVICE,
    {100, 100, 100, 100, 100, 100, 100, 100},
// KICK_DRUM,
// {"Frequency", "Waveform", "Cutoff", "Resonance", "Decay", "Mod decay", "Mod->freq", "Mod->filt"},
    {127,          3,          127,        127,        127,        63,       127,        127},
// FM_PERC_OK,
//   {"OSC FREQ", "NOISE", "FM AMOUNT", "FM DECAY", "O.DECAY", "N.DECAY","BP FREQ", "RES" },
    {126,       127,        127,        127,        127,        127,       127,        127},
// CYMBAL,
// {"FREQ", "texture", "noise", "DECAY", "FILT.FREQ", "RES", "ATTACK", "AMP"},
    {127,     127,     127,        127,      100,      127,       127,        127},
// TOM2
// {"FREQ", "5TH LVL", "DECAY", "PITCH MOD", "---", "---", "---", "---"},
    {127, 127, 120, 126},
// SAMPLE_PLAYER
// {"SAMPLE", "BANK",         "PITCH", "START", "AMPLITUDE", "DECAY", "FILTER", "MODE"},
    {127, MAX_SAMPLE_BANKS - 1, 127,     126,        127,       127,    126,      5},
// MELODIC_SAMPLE_PLAYER    
// {"SAMPLE", "PITCH", "ATTACK", "DECAY", "MODE",, "CROSSFADE","LOOP STRT", "LOOP END" },
    {15,        127,     127,      127,      7,      127,      126,        127},
// LADDER_SYNTH,
// {"OCTAVE", "WAVE", "SUB LEVEL", "ENV->FILT", "ATTACK", "DECAY", "CUTOFF", "RES"},
    {10,       15,        126,        126,        127,        127,    127,     127},
// RUBBER_SYNTH,
// {"OCTAVE", "WAVE", "TIMBRE", "APERTURE", "ATTACK", "DECAY", "CUTOFF", "RES"},
    {10,       3,       127,      127,        127,     127,     127,     127},
// NOISE_SYNTH
// {"CUTOFF", "RES", "MOD>FILT", "FILT.MODE", "ATTACK", "DECAY", "MOD.ATTCK", "MOD.DCY"},
    {127,       127,    126,        126,         127,    127,       127,        127},
// SYNTH303
// {"OCTAVE", "WAVE", "DIST", "LP.BP.HP", "MOD>FILT", "DECAY", "CUTOFF", "RES"},
// LP.BP.HP es continuo: 0 = LP, 63-64 = BP, 127 = HP (entre medias, mezcla)
    {10,       127,     127,    127,         127,      127,       127,    127},
// PLUCK II
//{"OCTAVE", "MODE", "STEREO", "HARMONIC", "AMP", "H.LVL", " ", " "},
//{"OCTAVE", "MODE",  "STEREO", "BRIGHT", "DECAY", "RELEASE", "HARMONIC", "H.LEVEL" },
    {10,       2,       126,     127,        127,    100,       30,         127},
// BELLS,
// {"OCTAVE", "PHASE MOD", "DECAY", "MOD>PHASE", "MOD.DECAY", "MOD>FILT", "FILT.FREQ", "RES"}, 
    {10,       127,           127,       126,     127,          126,       127,        127},
// RAW_OSCILLATOR
// {"OCTAVE", "WAVE", "SLEW TIME", "PITCH2", "LVL2", "WAVE2", "LVL3", "WAVE3"},
    {10,       3,        127,        24,       127,     3,      127,      3},
// SLICER LOOP PLAYER
// {"SAMPLE", "SLICES", "INIT", "MODE", "ATTACK", "DECAY", "PITCH", "FILTER"},  
    {15,       127,      127,     4,        100,     100,     127,     126},
// ENVELOPE
// {"Attack", "Decay", "Sustain",  "Release", "Amplitude", offset, lin/exp,  delay},
    {127,       127,        127,       127,        127,      126,     127,        127},
// VOCT
// {"OCTAVE", "SLEW", "SOURCE",                  "S.MODE", "VIB.AMT", "VIB.FRQ", "VIB.ATT", "VIB.DCY"},
    {10,       127,  Voct::source_::chords_root,  1,        127,         127,        127,     127},
// LFO_DEVICE,
// {"Slew", "Lfo number", "Mode", "---", "---", "---", "---", "---"},  
    {1,     MAX_TRACKS - 1,      1,        127,        127,       127,       127,        127},
// GRANULAR_SYNTH
//{"SAMPLE", "SIZE",  "DENSITY", "TEXTURE", "ATTACK", "DECAY", "POSITION", "SPRAY" },
    {31,       127,      126,       127,      127,      127,       254,      127}, // SAMPLE 16..31: el mismo slot con SYNC
// HARMONIC_OSCILLATOR
// {"OCTAVE", "SCN.POS", "SCN.GAIN", "SCN.WIDTH", "ATTACK", "DECAY", "ENV.LVL", "HARMONICS"},
    {10,       127,        127,        127,        127,        127,       127,        10},
// CHORDS2,
// {"C.TYPE", "INVERSION", "WAVEFORM", "ENV>FILT", "ATTACK", "DECAY", "CUTOFF", "RES"},
    {MAX_CHORD_TYPES + 1,  4,   3,        126,        127,     127,     127,     127},
// VOICE
// {"OCTAVE", "FREQ", "RATIO", "SHAPE", "ATTACK", "DECAY", "AMP", "---"},
    {10,     127,      127,      126,      127,     127,     127,     127},
// RESONATOR
// {"OCTAVE", "STRUCT", "BRIGHT", "DAMP", "SCRAP", "AMPLITUDE", "QUALITY", "accent"},
    {10,        127,        127,    127,      127,   127,           5,     127},
// RAW_COMPLEX,
// {"OCTAVE", "WAVE", "MOD.TUNE",  "INDEX", "TIMBRE", "MOD.TYPE", "---", "---"},    
    {10,       3,         120,        127,     127,      3,       127,    127},
// KICK_SYNTH_PLAITS,
// {"FREQUENCY", "TONE", "DIRT",  "ACCENT", "DECAY", "MOD.PITCH", "MOD.DECAY", "---"},
    {127,       127,        127,        127,        127,        127,       127,        127},
// PAD
// {"C.TYPE",            "inv" "CH.RATE", "CH.DEPTH",    "ATTACK",     "DECAY",  "CUTOFF", "ENV->FILT"},
    {MAX_CHORD_TYPES + 1,  4,     127,        127,        127,        127,        127,         126},
// STEREO_SUPER_SAW,
// {"Octave", "Waveform", " DETUNE", "filtMode", "Attack", "Decay", "Cutoff", "Resonance"},
    {10,       3,            127,        126,        127,    127,       127,        127},
// CV_RECORDER,
// {"CV IN", "SMOOTH", "range"  "MIDI CC",  "---", "---", "---", "---", "---"},
    {5,       1,        2,        128,        127,        127,       127,        127},
// SNARE
// {"FREQ", "DECAY", "TONE", "PTCH.ENV", "ACCENT",  "NS.DECAY", "SNAPPY", "NS.COLOR"},
    {127,      127,    127,      127,       127,        127,       127,     90},
// META_DEVICE",
// {"PARAM1", "PARAM2", "PARAM3", "PARAM4", "PARAM5",  "PARAM6", "PARAM7", "PARAM8"},
    {127,      127,    127,      127,       127,        127,       127,     127},
// MIDI_CC
// {"CC VAL1", "CC VAL2", "CC VAL3", "CC VAL4", "CC NUM1", "CC NUM2", "CC NUM3", "CC NUM4"}, num: 0 = off
    {127,       127,       127,       127,       128,       128,       128,       128},
// CHORD_MIDI
// {"C.TYPE", "INVERSION", "OCTAVE", "VOICING", "CC NUM1", "CC NUM2", "CC VAL1", "CC VAL2"}, num: 0 = off
    {MAX_CHORD_TYPES + 1,  4,  10,  NUM_VOICINGS - 1,  128,       128,       127,       127},
// WAVETABLE
// {"WIDTH", "WT.SCAN", "ENV>FILT", "ENV>SCAN", "RISE", "FALL", "CUTOFF", "RES"},
    {127,      254,       126,     126,        127,      127,     127,      127},
// POLY_GRAINS
// {"C.TYPE", "SAMPLE", "SIZE",  "DENSITY", "TEXTURE", "ENVELOPE", "POSITION", "SPRAY" },
    {MAX_CHORD_TYPES + 1,  31,  127,   126,       127,       127,        254,       127}, // SAMPLE 16..31: el mismo slot con SYNC
// FM_SYNTH
// {"RATIO", "MODE", "ST DETUN", "TIMBRE", "M.ATTACK", "M.DECAY", "ATTACK", "DECAY"},
    {63,       63,        127,       127,      127,        127,       127,      127},
};

PROGMEM const char samplePlayerEndName[] = "END"; // START del SD SAMPLER en reverse

// Name and max value of a device parameter of a track. Use these instead of reading the tables
// directly. (checkProjectIntegrity and the old loaders still read deviceMaxVar: they run before
// the devices exist.)
inline const char* devParamName(uint8_t track, uint8_t param)
{
    // SD SAMPLER en reverse: START marca dónde acaba (suena del final del sample a START)
    if (chan[track].device == SAMPLE_PLAYER && param == samplePlayer::setStart
        && trkScn[track][samplePlayer::setMode] >= samplePlayer::REVERSE) return samplePlayerEndName;
    return deviceParamName[chan[track].device][param];
}

inline uint8_t devMaxVar(uint8_t track, uint8_t param)
{
    return deviceMaxVar[chan[track].device][param];
}

// máximo real de cualquier parámetro de modulación de una pista: device y fx según lo que tenga cargado,
// el resto según maxVal
inline uint8_t paramMaxFor(uint8_t track, uint8_t param)
{
    if(param >= DEV_1_PARAM && param <= DEV_8_PARAM) return devMaxVar(track, param - DEV_1_PARAM);
    if(param >= DEV_FX_1_PARAM && param <= DEV_FX_4_PARAM) return fxMaxVar(track, param - DEV_FX_1_PARAM);
    return maxVal[param];
}

// si un parámetro admite modulación continua (CONT): los del device según su getConstModParams(),
// los del fx según los 4 primeros bits de su getConstModParams(), y los del mixer siempre
inline bool contModAllowed(uint8_t track, uint8_t param)
{
    if(param >= DEV_1_PARAM && param <= DEV_8_PARAM)
        return (deviceInfo[track] & IS_DEVICE) && bitRead(waves[track]->getConstModParams(), param - DEV_1_PARAM);
    if(param >= DEV_FX_1_PARAM && param <= DEV_FX_4_PARAM)
        return (fxInfo[track] & IS_DEVICE) && bitRead(wavesFx[track]->getConstModParams() & 0x0F, param - DEV_FX_1_PARAM);
    return param >= MIXER_VOL_PARAM && param <= MIXER_SEND2_PARAM;
}

FLASHMEM
void setDefParams(uint8_t track_)
{
    modData2 mData;
    for (int i = 0; i < 8; i++)
    {
        mData = waves[track_]->defParamSet(track_, i);
        for(int s = 0; s < MAX_SCENES; s++)
        {
            chan[track_].scn[s].deviceParams[i] = mData.defVal;
        }
        chan[track_].mod.p[DEV_1_PARAM + i].amount = mData.amount;
        chan[track_].mod.p[DEV_1_PARAM + i].source = mData.source;
        // trkScn
        updateScene(i, track_); // + TRKSCN_DEV_1
    }
}

FLASHMEM
void setDefFxParams(uint8_t track_)
{
    modData2 mData;
    for (int i = 0; i < 4; i++)
    {
        mData = wavesFx[track_]->defParamSet(track_, i);
        for(int s = 0; s < MAX_SCENES; s++)
        {
            chan[track_].scn[s].fxParams[i] = mData.defVal;
        }
        chan[track_].mod.p[DEV_FX_1_PARAM + i].amount = mData.amount;
        chan[track_].mod.p[DEV_FX_1_PARAM + i].source = mData.source;
        // trkScn:
        updateScene(i + TRKSCN_DEV_FX_1);
    }
}

void setSlideTime(uint8_t slide, uint8_t track = selTrack)
{
    if(slide != trkScn[track][TRKSCN_SLIDE_TIME])
    {
        updateScene(TRKSCN_SLIDE_TIME, track);
        if(deviceInfo[track] & IS_DEVICE)
        {
            waves[track]->setParam(SynthVoice::param_::slideTime__, trkScn[track][TRKSCN_SLIDE_TIME]); 
        }
    }
}

FLASHMEM
void connectDevice(uint8_t track_) 
{
    #ifdef ARK_DEBUG
    Serial.printf("connect device %d", track_ + 1);
    Serial.println();
    #endif
    
    if((deviceInfo[track_] & IS_DEVICE) && !(deviceInfo[track_] & IS_MIDI_ONLY) && (chan[track_].deviceOut > 0))
    {
        #ifdef ARK_DEBUG
        Serial.print("conn.OUT");
        #endif
        const uint8_t out = chan[track_].deviceOut - 1;
        
        // Canal L (mono o stereo)
        AudioStream* outDevPtr = &waves[track_]->getOutputStream();
        if(fxInfo[track_] & IS_DEVICE) 
            outDevPtr = &wavesFx[track_]->getOutputStream();

        outCord[out].disconnect();
        vcaInCord[out].disconnect();
        outWired[out] = 254;

        if(deviceInfo[track_] & IS_CV)
        {
            outCord[out].connect(*outDevPtr, 0, i2s_oct1, out);
            prj.trackOuts[out] = track_ + 1;
        }
        else // es audio, no cv:
        {
            vcaInCord[out].connect(*outDevPtr, 0, vca[out], 0);
            outCord[out].connect(vca[out], 0, i2s_oct1, out);
            prj.trackOuts[out] = track_ + 1;
        }

        // Silenciar el mixer para este track (sale por salida física)
        masterMixer.setGain(track_, 0, 0.0f);
        masterMixer.setGain(track_ + 20, 0, 0.0f);
        masterMixer.setGain(track_, 3, 0.0f);
        masterMixer.setGain(track_ + 20, 3, 0.0f);

        // Canal R (solo si es stereo Y la salida R está asignada a este track en prj.trackOuts)
        if(stereo[track_] == true && out < 7)
        {
            // Comprobar si la salida R está asignada a este track
            if(prj.trackOuts[out + 1] == track_ + 1 + MAX_TRACKS)
            {
                AudioStream* outDevPtr2 = &waves[track_]->getOutputStream2();
                if(fxInfo[track_] & IS_DEVICE)
                    outDevPtr2 = &wavesFx[track_]->getOutputStream2();

                outCord[out + 1].disconnect();
                vcaInCord[out + 1].disconnect();
                outWired[out + 1] = 254;
                // no hay cv stereo asi que conectamos al vca:
                vcaInCord[out + 1].connect(*outDevPtr2, 0, vca[out + 1], 0);
                outCord[out + 1].connect(vca[out + 1], 0, i2s_oct1, out + 1);
            }
        }
        
        if(deviceInfo[track_] & NEEDS_OUT_NUMBER)
        {
            waves[track_]->setParam(SynthVoice::param_::output__, chan[track_].deviceOut - 1);
        }
    }
}

// ---------- Cambios de ruta desde la matriz ----------
// quita las salidas físicas de un track (su L y su R)
FLASHMEM void freeTrackOuts(uint8_t t)
{
    const uint8_t d = chan[t].deviceOut;
    if(d < 1 || d > 8) return;
    for(uint8_t o = d - 1; o <= d && o < 8; o++)
    {
        if(prj.trackOuts[o] == t + 1 || prj.trackOuts[o] == t + 1 + MAX_TRACKS)
        {
            prj.trackOuts[o] = 0;
            outCord[o].disconnect();
            vcaInCord[o].disconnect();
            outWired[o] = 254;
        }
    }
}

// las salidas siguen al device (al cambiarlo, al cambiar el fx o al cargar): sin audio ni CV, ninguna;
// mono, sin la R que tuviera; un CV no va a SUB
FLASHMEM void trackOutsFollowDevice(uint8_t t)
{
    const bool audio = (deviceInfo[t] & IS_DEVICE) && !(deviceInfo[t] & IS_MIDI_ONLY);
    const uint8_t d = chan[t].deviceOut;
    if(!audio)
    {
        freeTrackOuts(t);
        chan[t].deviceOut = 0;
        return;
    }
    if((deviceInfo[t] & IS_CV) && d == 9) chan[t].deviceOut = 0;
    if(d >= 1 && d < 8 && !stereo[t] && prj.trackOuts[d] == t + 1 + MAX_TRACKS)
    {
        prj.trackOuts[d] = 0;
        outCord[d].disconnect();
        vcaInCord[d].disconnect();
        outWired[d] = 254;
    }
}

// libera las salidas o (y o + 1 si right) para otro dueño; los tracks que las pierden vuelven al mixer
FLASHMEM void takeOutputs(uint8_t o, bool right, uint8_t keepTrack)
{
    for(uint8_t k = 0; k <= right; k++)
    {
        const uint8_t lost = releaseOutput(o + k);
        if(lost < MAX_TRACKS && lost != keepTrack && !(deviceInfo[lost] & IS_CV)) applyMixerParams(lost);
    }
}

// track a la salida o (L o mono) y, si right, su R en la siguiente
FLASHMEM void routeTrackToOuts(uint8_t t, uint8_t o, bool right)
{
    freeTrackOuts(t);
    takeOutputs(o, right, t);
    chan[t].deviceOut = o + 1;
    prj.trackOuts[o] = t + 1;
    if(right) prj.trackOuts[o + 1] = t + 1 + MAX_TRACKS;
    connectDevice(t);
    if(!(deviceInfo[t] & IS_CV)) applyMixerParams(t);
    connectMasterMixer(); // por si un bus ha perdido su salida
}

// track al mixer (0) o a SUB (9). Un CV con 0 se queda sin salida
FLASHMEM void routeTrackToBus(uint8_t t, uint8_t dest)
{
    freeTrackOuts(t);
    chan[t].deviceOut = dest;
    if(!(deviceInfo[t] & IS_CV)) applyMixerParams(t);
}

// bus a la salida o (L o mono) y, si right, su R en la siguiente
FLASHMEM void routeBusToOuts(uint8_t bus, uint8_t o, bool right)
{
    clearBusRoute(bus);
    takeOutputs(o, right, MAX_TRACKS);
    busDest(bus) = o + 1;
    if(right) busRight(bus) = o + 2;
    connectMasterMixer();
}

// bus a MIX (MIXOUT_MASTER) o a SUB (MIXOUT_GROUP), o sin destino (MIXOUT_OFF)
FLASHMEM void routeBusInternal(uint8_t bus, uint8_t dest)
{
    clearBusRoute(bus);
    busDest(bus) = dest;
    connectMasterMixer();
}

FLASHMEM void connectToMixer(uint8_t track_)
{
    /* ESTA FUNCION CONNECTA EL DEVICE A FX Y MIXER CON SEGURIDAD */
    #ifdef ARK_DEBUG
    Serial.println("Connect to Mixer");
    #endif
    // desconectamos:
    deviceToMix[track_].disconnect();
    deviceToMix[track_ + MAX_TRACKS].disconnect();

    deviceToFx[track_].disconnect();
    deviceToFx[track_ + MAX_TRACKS].disconnect();
    
    stereo[track_] = false;
    bool fx = false;
     
    // device checks:
    if(!(deviceInfo[track_] & IS_DEVICE) || (deviceInfo[track_] & IS_MIDI_ONLY)) return;

    if(waves[track_] == NULL) 
    {
        tft.fillScreen(UiWarningBg);
        tft.setCursor(80, 60, true);
        tft.print("No memory for device");
        tft.updateScreenAsync();
        tftTimer = 0;
        delay(1000);
        chan[track_].device = NO_DEVICE;
        chan[track_].devFx = NO_DEVICE;
        return;
    }
    else if(deviceInfo[track_] & IS_STEREO) stereo[track_] = true;

    // fx check:
    if(!(deviceInfo[track_] & IS_CV) && (fxInfo[track_] & IS_DEVICE))
    {
        if(wavesFx[track_] == NULL) 
        {
            tft.fillScreen(UiWarningBg);
            tft.setCursor(80, 60, true);
            tft.print("No memory for device");
            tft.updateScreenAsync();
            tftTimer = 0;
            delay(1000);
            chan[track_].devFx = NO_DEVICE;
        }
        else
        {
            fx = true;
            if(fxInfo[track_] & IS_STEREO) stereo[track_] = true;
        }
    }

    // los CV no van al mixer (como en deviceConstructor); stereo[] ya está puesto para connectDevice
    if(deviceInfo[track_] & IS_CV) return;

    // conexiones para instrumentos

    if(fx == false)
    {
        deviceToMix[track_].connect(waves[track_]->getOutputStream(), 0, masterMixer, track_);
        if(stereo[track_] == true)
        {
            deviceToMix[track_ + 16].connect(waves[track_]->getOutputStream2(), 0, masterMixer, track_ + 20);
            masterMixer.pan(track_, -1.0f);
            masterMixer.pan(track_ + 20, 1.0f);
        }
        else 
        {
            masterMixer.setGain(track_ + 20, 0, 0.0f);
            masterMixer.setGain(track_ + 20, 1, 0.0f);
            masterMixer.setGain(track_ + 20, 2, 0.0f);
            masterMixer.setGain(track_ + 20, 3, 0.0f);
        }
    }
    else // fx existe
    {
        deviceToFx[track_].connect(waves[track_]->getOutputStream(), 0, wavesFx[track_]->getInputStream(), 0);
        deviceToMix[track_].connect(wavesFx[track_]->getOutputStream(), 0, masterMixer, track_);
        if(stereo[track_] == true)
        {
            deviceToFx[track_ + MAX_TRACKS].connect(waves[track_]->getOutputStream2(), 0, wavesFx[track_]->getInputStream2(), 0);
            deviceToMix[track_ + MAX_TRACKS].connect(wavesFx[track_]->getOutputStream2(), 0, masterMixer, track_ + 20);  
            masterMixer.pan(track_, -1.0f);
            masterMixer.pan(track_ + 20, 1.0f);
        }
        else 
        {
            masterMixer.setGain(track_ + 20, 0, 0.0f);
            masterMixer.setGain(track_ + 20, 1, 0.0f);
            masterMixer.setGain(track_ + 20, 2, 0.0f);
            masterMixer.setGain(track_ + 20, 3, 0.0f);
        }
    }
}

FLASHMEM
void deviceConstructor(uint8_t track_, bool isNew, bool fxIsNew = false)
{
    #ifdef ARK_DEBUG
    char label[64];
    snprintf(label, sizeof(label), "CREATE %s %s", 
    deviceName[chan[track_].device], 
    devFxName[chan[track_].devFx]);
    printMemoryStatus(label);

    Serial.println("Destruyendo fx + device");
    #endif

    if (NULL != wavesFx[track_]) {
        delete wavesFx[track_];
        wavesFx[track_] = NULL;
        #ifdef ARK_DEBUG
        Serial.println("fx eliminado OK");
        #endif
    }
    if (NULL != waves[track_]) {
        delete waves[track_];
        waves[track_] = NULL;
        #ifdef ARK_DEBUG
        Serial.println("device eliminado OK");
        #endif
    }
    // a 0 hasta que el device y el fx estén creados y conectados
    deviceInfo[track_] = 0;
    fxInfo[track_] = 0;
    bitClear(rawMuted, track_); // el device nuevo empieza sonando; updateRawMute() lo corta si hace falta
    // device nuevo: todavía no tiene valores (así CONT los manda la primera vez)
    memset(liveParam[track_], NO_LIVE_VALUE, sizeof(liveParam[track_]));

    #ifdef ARK_DEBUG
    Serial.println("Creando device");
    #endif

    #ifdef ARK_DEBUG
    int heapFree = (char*)0x20280000 - (char*)sbrk(0);
    Serial.printf("heap free: %d\n", heapFree);
    #endif


    switch(chan[track_].device)
    {
        case KICK_DRUM:
            waves[track_] = new KickDrum;
            break;
        case SAMPLE_PLAYER:  
            if(maxWav[0] == 0)
            {
                chan[track_].device = NO_DEVICE;
                printMsg("No samples available", false);
            }
            else    
            waves[track_] = new samplePlayer;     
            break;
        case LADDER_SYNTH:
            waves[track_] = new LadderSynth;
            break;
        case FM_PERC_OK:
            waves[track_] = new HiHat;
            break;
        case NOISE_SYNTH:
            waves[track_] = new NoiseSynth;
            break;
        case ENVELOPE:
            waves[track_] = new Envelope;
            break;
        case VOCT:
            waves[track_] = new Voct;
            break;
        case RUBBER_SYNTH:
            waves[track_] = new RubberSynth;
            break;
        case HARMONIC_OSCILLATOR:
            waves[track_] = new MultiOsc;
            break;
        case PLUCK2:
            waves[track_] = new PluckSynth2;
            break;
        case BELLS:
            waves[track_] = new Bells;
            break;
        case SAMPLE_PLAYER_MELODIC:
            if(maxWav[0] == 0)
            {
                chan[track_].device = NO_DEVICE;
                printMsg("No samples available", false);
            }
            else
            waves[track_] = new samplePlayerMelodic;
            break;
        case RAW_OSCILLATOR:
            waves[track_] = new RawOscillator;
            break;
        case LFO_DEVICE:
            waves[track_] = new LfoDev;
            break;
        case CYMBAL:
            waves[track_] = new Cymbal;
            break;
        case TOM2:
            waves[track_] = new TomDrumNew;
            break;
        case SLICER: // slicer!
            if(maxWav[0] == 0)
            {
                chan[track_].device = NO_DEVICE;
                printMsg("No samples available", false);
            }
            else
            waves[track_] = new loopPlayer;
            break;
        case SYNTH303:
            waves[track_] = new Synth303;
            break;
        case CHORDS2:
            waves[track_] = new Chords2;
            break;
        case VOICE:
            waves[track_] = new VosimSynth;
            break;
        case RESONATOR:
            waves[track_] = new ModalVoiceSynth;
            break;
        case RAW_COMPLEX:
            waves[track_] = new ComplexRaw;
            break;
        case KICK_SYNTH_PLAITS:
            waves[track_] = new BassDrumVoice;
            break;
        case PAD:
            waves[track_] = new AmbientPad;
            break;
        case STEREO_SUPER_SAW:
            waves[track_] = new StereoSuperSaw;
            break;
        case CV_RECORDER:
            waves[track_] = new CvRecorder;
            break;
        case ANALOG_SNARE_PLAITS:
            waves[track_] = new AnalogSnareDrum;
            break;
        case GRANULAR_SYNTH:
            if(maxWav[0] == 0)
            {
                chan[track_].device = NO_DEVICE;
                printMsg("No samples available", false);
            }
            else
            waves[track_] = new samplePlayerGranular;
            break;
        case MIDI_CC:
            waves[track_] = new MidiCC(track_);
            break;
        case CHORD_MIDI:
            waves[track_] = new ChordMidi(track_);
            break;
        case FM_SYNTH:
            waves[track_] = new FmSynth;
            break;
        case WAVETABLE:
            waves[track_] = new WavetableSynth(chan[track_].mixOut);
            break;
        case POLY_GRAINS:
            if(maxWav[0] == 0)
            {
                chan[track_].device = NO_DEVICE;
                printMsg("No samples available", false);
            }
            else
            waves[track_] = new PolyGrains;
            break;
            
        
        default:
            chan[track_].device = NO_DEVICE;
            // esto es necesario porque podría quedar un 'fx gater' al que intente acceder el playSynth -> crash!!
            chan[track_].devFx = NO_FX;
            break;
    }
   
    stereo[track_] = false; // esto puede quitarse si vamos a usar el connectomixer

    // conexiones para instrumentos
    // si es == NO_DEVICE ya no hace nada el codigo...
    if(chan[track_].device != NO_DEVICE)
    {
        PSRAM_RELAX;
        
        if(waves[track_] == NULL) {
            tft.fillScreen(UiWarningBg);
            tft.setCursor(80, 60, true);
            tft.print("No memory for device");
            #ifdef ARK_DEBUG
            Serial.println("*** CONSTRUCTOR - DEVICE NULL ***");
            #endif
            tft.updateScreenAsync();
            tftTimer = 0;
            delay(1000);
            chan[track_].device = NO_DEVICE;
            chan[track_].devFx = NO_DEVICE;
            trackOutsFollowDevice(track_); // sin device: sin salidas
            
            AudioInterrupts();
            return;
        }

        // el track no llega por defParamSet al cargar un proyecto (solo con device nuevo)
        waves[track_]->setParam(SynthVoice::param_::track__, track_);

        deviceInfo[track_] = waves[track_]->getInfo();
        // los polifónicos (acordes) van sin cuantizar: el acorde ya sale de su propio cálculo
        if(deviceInfo[track_] & IS_CHORDS) chan[track_].followProjectScale = NO_SCALE;

        if (!(deviceInfo[track_] & (IS_CV | IS_MIDI_ONLY)))
        {
            if(chan[track_].devFx == NO_DEVICE)
            {
                #ifdef ARK_DEBUG
                Serial.print("conn.MIX, ");
                #endif
                deviceToMix[track_].connect(waves[track_]->getOutputStream(), 0, masterMixer, track_);
                if (deviceInfo[track_] & IS_STEREO)
                {
                    #ifdef ARK_DEBUG
                    Serial.print("conn.MIX2, ");
                    #endif
                    deviceToMix[track_ + 16].connect(waves[track_]->getOutputStream2(), 0, masterMixer, track_ + 20);
                    masterMixer.pan(track_, -1.0f);
                    masterMixer.pan(track_ + 20, 1.0f);
                    stereo[track_] = true;
                }
                else 
                {
                    masterMixer.setGain(track_ + 20, 0, 0.0f);
                    masterMixer.setGain(track_ + 20, 1, 0.0f);
                    masterMixer.setGain(track_ + 20, 2, 0.0f);
                    masterMixer.setGain(track_ + 20, 3, 0.0f);
                }

            }
            else 
            {
                #ifdef ARK_DEBUG
                Serial.println("Creando fx");
                #endif
                switch(chan[track_].devFx)
                {
                    case BIT_CRUSHER:
                        wavesFx[track_] = new Bitcrusher;
                        break;
                    case SIDE_CHAIN:
                        wavesFx[track_] = new SideChain;
                        break;
                    case DELAY_PAN:
                        wavesFx[track_] = new DelPanner;
                        break;
                    case STEREO_MAKER:
                        wavesFx[track_] = new StereoMaker;
                        break;
                    case METALIZER:
                        wavesFx[track_] = new CombFilter;
                        break;
                    case FX_CUT:
                        wavesFx[track_] = new EffectCut;
                        break;
                    case GATER:
                        wavesFx[track_] = new Gater;
                        break;
                    case LP_GATE:
                        wavesFx[track_] = new LowPassGate;
                        break;
                    case DECAPITATOR:
                        wavesFx[track_] = new Decapitator;
                        break;
                    case RING_MOD:
                        wavesFx[track_] = new RingMod;
                        break;
                    case FOLDER:
                        wavesFx[track_] = new Folder;
                        break;
                    case NOTCH:
                        wavesFx[track_] = new NotchFx;
                        break;
                    case FREQ_SHIFT:
                        wavesFx[track_] = new FreqShifter;
                        break;
                    case FX_REVERB:
                        wavesFx[track_] = new FdnReverb;
                        // sin RAM2 para sus buffers el objeto existe pero no sirve: se trata como un new fallido
                        if(wavesFx[track_] != NULL && !((FdnReverb*)wavesFx[track_])->ready())
                        {
                            delete wavesFx[track_];
                            wavesFx[track_] = NULL;
                        }
                        break;


                    default:
                        chan[track_].devFx = NO_FX;
                        break;
                }

                if(wavesFx[track_] == NULL) {
                    tft.fillScreen(UiWarningBg);
                    tft.setCursor(80, 60, true);
                    tft.print("No memory for fx");
                        #ifdef ARK_DEBUG
                        Serial.println("*** CONSTRUCTOR - FX NULL ***");
                        #endif
                    tft.updateScreenAsync();
                    tftTimer = 0;
                    delay(1000);

                    PSRAM_RELAX;

                    chan[track_].devFx = NO_DEVICE;
                    // esto esta peor porque no se conecta el device...
                    #ifdef ARK_DEBUG
                    Serial.print("conn.MIX, ");
                    #endif
                    deviceToMix[track_].connect(waves[track_]->getOutputStream(), 0, masterMixer, track_);
                    if (deviceInfo[track_] & IS_STEREO)
                    {
                        #ifdef ARK_DEBUG
                        Serial.print("conn.MIX2, ");
                        #endif
                        deviceToMix[track_ + 16].connect(waves[track_]->getOutputStream2(), 0, masterMixer, track_ + 20);
                        masterMixer.pan(track_, -1.0f);
                        masterMixer.pan(track_ + 20, 1.0f);
                        stereo[track_] = true;
                    }
                    else 
                    {
                        masterMixer.setGain(track_ + 20, 0, 0.0f);
                        masterMixer.setGain(track_ + 20, 1, 0.0f);
                        masterMixer.setGain(track_ + 20, 2, 0.0f);
                        masterMixer.setGain(track_ + 20, 3, 0.0f);
                    }
                }
                else
                {
                    fxInfo[track_] = wavesFx[track_]->getInfo();
                    #ifdef ARK_DEBUG
                    Serial.print("conn.FX, ");
                    #endif
                    deviceToFx[track_].connect(waves[track_]->getOutputStream(), 0, wavesFx[track_]->getInputStream(), 0);
                    #ifdef ARK_DEBUG
                    Serial.print("conn.FX2MIX, ");
                    #endif
                    deviceToMix[track_].connect(wavesFx[track_]->getOutputStream(), 0, masterMixer, track_);
                    if((deviceInfo[track_] | fxInfo[track_]) & IS_STEREO)
                    {
                        #ifdef ARK_DEBUG
                        Serial.print("conn.FX2, ");
                        #endif
                        
                        deviceToFx[track_ + MAX_TRACKS].connect(waves[track_]->getOutputStream2(), 0, wavesFx[track_]->getInputStream2(), 0);
                        
                        #ifdef ARK_DEBUG
                        Serial.print("conn.FX2MIX2, ");
                        #endif
                        deviceToMix[track_ + MAX_TRACKS].connect(wavesFx[track_]->getOutputStream2(), 0, masterMixer, track_ + 20);
                        
                        masterMixer.pan(track_, -1.0f);
                        masterMixer.pan(track_ + 20, 1.0f);
                        stereo[track_] = true;
                    }
                    else 
                    {
                        masterMixer.setGain(track_ + 20, 0, 0.0f);
                        masterMixer.setGain(track_ + 20, 1, 0.0f);
                        masterMixer.setGain(track_ + 20, 2, 0.0f);
                        masterMixer.setGain(track_ + 20, 3, 0.0f);
                    }
                }
            }
        }
        else chan[track_].devFx = NO_DEVICE; // IS_CV o IS_MIDI_ONLY: sin fx

        // conexion a la salida física
        #ifdef ARK_DEBUG
        Serial.println("ConnectDevice");
        #endif
        connectDevice(track_);
        
        if(isNew == true)
        {
            setDefParams(track_);
        }
        else for(int p = TRKSCN_DEV_1; p <= TRKSCN_DEV_8; p++)
        {
            updateScene(p, track_);
        }
        
        if(fxIsNew == true && chan[track_].devFx != NO_FX)
        {
            setDefFxParams(track_);
        }
        else for(int p = TRKSCN_DEV_FX_1; p <= TRKSCN_DEV_FX_4; p++)
        {
            updateScene(p, track_);
        }

        
        if(chan[track_].device != NO_DEVICE)
        {
            waves[track_]->setParam(SynthVoice::param_::slideTime__, chan[track_].slideTime); 

            if(chan[track_].device == SAMPLE_PLAYER_MELODIC)
            {
                samplePlayerMelodic* sampler = static_cast<samplePlayerMelodic*>(waves[track_]);
                for(int i = 0; i < 16; i++)
                {
                    sampler->myPool.loadSample(i, chan[track_].samples[i]);
                }
            }
            else if(chan[track_].device == SLICER)
            {
                loopPlayer* slicer = static_cast<loopPlayer*>(waves[track_]);
                for(int i = 0; i < 16; i++)
                {
                    #ifdef ARK_DEBUG
                    Serial.print(" slicer_S:");
                    Serial.print(i);
                    #endif

                    slicer->myPool.loadSample(i, chan[track_].samples[i]);
                }
            }
            else if(chan[track_].device == GRANULAR_SYNTH || chan[track_].device == POLY_GRAINS)
            {
                samplePlayerGranular* granular = static_cast<samplePlayerGranular*>(waves[track_]);
                for(int i = 0; i < 16; i++)
                {
                    granular->myPool.loadSample(i, chan[track_].samples[i]);
                }
            }
        }
    }
    // CONT (contModControl: bits 0-7 device, 8-11 fx): un device o fx nuevo empieza con CONT
    // en todos los parámetros que lo admiten; si no es nuevo (p.ej. al cargar un proyecto),
    // device y fx solo conservan los que admiten (limpia bits sobrantes o corruptos; a 0 si no hay)
    uint16_t& cont = chan[track_].mod.contModControl;
    const uint16_t devCont = (deviceInfo[track_] & IS_DEVICE) ? waves[track_]->getConstModParams() : 0;
    if(isNew) cont = (cont & 0xFF00) | devCont;
    else cont &= 0xFF00 | devCont;
    const uint16_t fxCont = (fxInfo[track_] & IS_DEVICE) ? (wavesFx[track_]->getConstModParams() & 0x0F) : 0;
    if(fxIsNew) cont = (cont & ~(uint16_t)(0x0F << 8)) | (uint16_t)(fxCont << 8);
    else cont &= ~(uint16_t)(0x0F << 8) | (uint16_t)(fxCont << 8);

    // un device IS_RAW nuevo en una pista en mute: cortar su salida
    updateRawMute(track_);
    trackOutsFollowDevice(track_);

    #ifdef ARK_DEBUG
    Serial.print("Device constructor completed");
    #endif
}

// Los samples de la SD han cambiado (se llama desde saveAudioTable): los que leen de la SD en streaming
// (SD SAMPLER y el preview) sueltan su fichero, para que la siguiente
// nota lo abra de nuevo. Si no, seguirían leyendo un fichero borrado o sustituido con el mismo nombre.
FLASHMEM
void releaseSdPlayers()
{
    samPreview.forgetFile();
    for(uint8_t t = 0; t < MAX_TRACKS; t++)
    {
        if(!(deviceInfo[t] & IS_DEVICE) || waves[t] == NULL) continue;
        // directo, sin pasar por setParam: el del SD SAMPLER es código caliente (ITCM)
        if(chan[t].device == SAMPLE_PLAYER) static_cast<samplePlayer*>(waves[t])->forgetFile();
        else if(chan[t].device == META_DEVICE) waves[t]->setParam(SynthVoice::reload__, 0);
        if((fxInfo[t] & IS_DEVICE) && wavesFx[t] != NULL && chan[t].devFx == META_DEVICE_FX)
            wavesFx[t]->setParam(SynthVoice::reload__, 0);
    }
}

// stop y mute: el SD SAMPLER en one shot sigue sonando hasta el final del sample (su noteOff no hace nada),
// así que se para con un fundido corto. tracks: máscara de pistas (stop: todas; mute: las que acaban de entrar)
FLASHMEM
void stopSdOneShots(uint16_t tracks)
{
    for(uint8_t t = 0; t < MAX_TRACKS; t++)
    {
        if(!bitRead(tracks, t) || !(deviceInfo[t] & IS_DEVICE) || waves[t] == NULL) continue;
        if(chan[t].device == SAMPLE_PLAYER) static_cast<samplePlayer*>(waves[t])->stopOneShot();
    }
}

FLASHMEM
void moveTrack(uint8_t t, bool up)
{
    // necesitamos un stop y separar los master modLanes...
    if((t > 0 && up == false) || (t < MAX_TRACKS - 1 && up == true))
    {
        // añadir aqui un stop() para los modLane
        int8_t tempT = t + (up * 2) - 1; // track q va a ser reemplazado por t
        tukraTrack tempTrack;
        
        restoreLaneParams(/* getActPatt(t), */ t);
        restoreLaneParams(/* getActPatt(tempT), */ tempT);
        swapChan(t, tempT);


        for(int i = 0; i < MAX_PATTERNS; i++)
        {
            // guardamos el que vamos a borrar
            tempTrack = pat[i].trk[tempT];
            // escribimos el nuevo:
            pat[i].trk[tempT] = pat[i].trk[t];
            pat[i].trk[t] = tempTrack;
        }

        tukraChannel tempChan = chan[tempT];
        chan[tempT] = chan[t];
        chan[t] = tempChan;
        // sin device constructor, es más seguro y rápido:
        std::swap(waves[t], waves[tempT]);
        std::swap(wavesFx[t], wavesFx[tempT]);
        std::swap(deviceInfo[t], deviceInfo[tempT]);
        std::swap(fxInfo[t], fxInfo[tempT]);
        // el estado de mute__ de los IS_RAW va con el device
        {
            const bool a = bitRead(rawMuted, t), b = bitRead(rawMuted, tempT);
            bitWrite(rawMuted, t, b);
            bitWrite(rawMuted, tempT, a);
            // con los mutes ya intercambiados (swapChan, más arriba): comprobar las dos pistas
            updateRawMute(t);
            updateRawMute(tempT);
        }
        // parámetro track__ de los devices, solo lo usa cvRecorder
        if(deviceInfo[t] & IS_DEVICE) waves[t]->setParam(SynthVoice::param_::track__, t);
        if(deviceInfo[tempT] & IS_DEVICE) waves[tempT]->setParam(SynthVoice::param_::track__, tempT);
        
        // Actualizar prj.trackOuts para reflejar el swap de tracks
        for(int i = 0; i < 8; i++)
        {
            if(prj.trackOuts[i] == t + 1)
                prj.trackOuts[i] = tempT + 1;
            else if(prj.trackOuts[i] == tempT + 1)
                prj.trackOuts[i] = t + 1;
            else if(prj.trackOuts[i] == t + 1 + MAX_TRACKS)
                prj.trackOuts[i] = tempT + 1 + MAX_TRACKS;
            else if(prj.trackOuts[i] == tempT + 1 + MAX_TRACKS)
                prj.trackOuts[i] = t + 1 + MAX_TRACKS;
        }

        // liberar las entradas de ambos tracks antes de reconectar
        deviceToMix[t].disconnect();      deviceToMix[t + MAX_TRACKS].disconnect();
        deviceToFx[t].disconnect();       deviceToFx[t + MAX_TRACKS].disconnect();
        deviceToMix[tempT].disconnect();  deviceToMix[tempT + MAX_TRACKS].disconnect();
        deviceToFx[tempT].disconnect();   deviceToFx[tempT + MAX_TRACKS].disconnect();
        // ajustamos conexiones:
        connectToMixer(t);
        connectToMixer(tempT);
        connectDevice(t);
        connectDevice(tempT);

        selTrack = tempT;
        selectTrack(tempT);
        setTrack(t);
        setTrack(tempT);

        // trigOut y deviceOut viajan con el chan: los gates y las salidas de cv/audio siguen al track
        setTtriggOut(false); // rehacer triggMap con los nuevos índices

        for(int trk = 0; trk < MAX_TRACKS; trk++)
        {
            // remapear todas modulaciones
            for(int p = 0; p < MAX_MOD_PARAMS; p++)
            {
                switch(chan[trk].mod.p[p].source)
                {
                    case LFO_1 ...LFO_16:
                        if(chan[trk].mod.p[p].source == LFO_1 + t)
                            chan[trk].mod.p[p].source = LFO_1 + tempT;
                        else if(chan[trk].mod.p[p].source == LFO_1 + tempT)
                            chan[trk].mod.p[p].source = LFO_1 + t;
                        break;
                    case TRACK_NOTE_1 ...TRACK_NOTE_16:
                        if(chan[trk].mod.p[p].source == TRACK_NOTE_1 + t)
                            chan[trk].mod.p[p].source = TRACK_NOTE_1 + tempT;
                        else if(chan[trk].mod.p[p].source == TRACK_NOTE_1 + tempT)
                            chan[trk].mod.p[p].source = TRACK_NOTE_1 + t;
                        break;
                    case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                        if(chan[trk].mod.p[p].source == TRACK_VELOCITY_1 + t)
                            chan[trk].mod.p[p].source = TRACK_VELOCITY_1 + tempT;
                        else if(chan[trk].mod.p[p].source == TRACK_VELOCITY_1 + tempT)
                            chan[trk].mod.p[p].source = TRACK_VELOCITY_1 + t;
                        break;
                    case TRACK_OUT_1 ...TRACK_OUT_16:
                        if(chan[trk].mod.p[p].source == TRACK_OUT_1 + t)
                            chan[trk].mod.p[p].source = TRACK_OUT_1 + tempT;
                        else if(chan[trk].mod.p[p].source == TRACK_OUT_1 + tempT)
                            chan[trk].mod.p[p].source = TRACK_OUT_1 + t;
                        break;
                }
            }
            
            // remapear trackInput
            switch(chan[trk].trackInput)
            {
                case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                    if(chan[trk].trackInput == SOURCE_TRACK_1 + t)
                        chan[trk].trackInput = SOURCE_TRACK_1 + tempT;
                    else if(chan[trk].trackInput == SOURCE_TRACK_1 + tempT)
                        chan[trk].trackInput = SOURCE_TRACK_1 + t;
                    break;
                case SOURCE_LFO_1 ...SOURCE_LFO_16:
                    if(chan[trk].trackInput == SOURCE_LFO_1 + t)
                        chan[trk].trackInput = SOURCE_LFO_1 + tempT;
                    else if(chan[trk].trackInput == SOURCE_LFO_1 + tempT)
                        chan[trk].trackInput = SOURCE_LFO_1 + t;
                    break;
                case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                    if(chan[trk].trackInput == SOURCE_NOTE_1 + t)
                        chan[trk].trackInput = SOURCE_NOTE_1 + tempT;
                    else if(chan[trk].trackInput == SOURCE_NOTE_1 + tempT)
                        chan[trk].trackInput = SOURCE_NOTE_1 + t;
                    break;
                case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                    if(chan[trk].trackInput == SOURCE_VELOCITY_1 + t)
                        chan[trk].trackInput = SOURCE_VELOCITY_1 + tempT;
                    else if(chan[trk].trackInput == SOURCE_VELOCITY_1 + tempT)
                        chan[trk].trackInput = SOURCE_VELOCITY_1 + t;
                    break;
                case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                    if(chan[trk].trackInput == SOURCE_TRACKOUT_1 + t)
                        chan[trk].trackInput = SOURCE_TRACKOUT_1 + tempT;
                    else if(chan[trk].trackInput == SOURCE_TRACKOUT_1 + tempT)
                        chan[trk].trackInput = SOURCE_TRACKOUT_1 + t;
                    break;

            }
            
            // actualizar trackSource
            if(chan[trk].monitor & 1)
            {   // trackInput es el input source: 0 = internal, 1 = midi, 2 = trigger, 3 = cv
                trackSource[trk] = chan[trk].trackInput;
            } 
            else
            {
                trackSource[trk] = trk; // monitor desactivado, usar fuente interna
            }

            // re-mapear son los devices que usen uno de esos tracks
            if(chan[trk].devFx == SIDE_CHAIN || chan[trk].devFx == GATER)
            {
                for(int s = 0; s < MAX_SCENES; s++)
                {
                    if(chan[trk].scn[s].fxParams[Gater::param_::setTrack] == t)
                        chan[trk].scn[s].fxParams[Gater::param_::setTrack] = tempT;
                    else if(chan[trk].scn[s].fxParams[Gater::param_::setTrack] == tempT)
                        chan[trk].scn[s].fxParams[Gater::param_::setTrack] = t;
                }
                updateScene(TRKSCN_DEV_FX_1 + Gater::param_::setTrack, trk);
            }

            if(chan[trk].device == LFO_DEVICE)
            {
                for(int s = 0; s < MAX_SCENES; s++)
                {
                    if(chan[trk].scn[s].deviceParams[LfoDev::param_::chan] == t)
                        chan[trk].scn[s].deviceParams[LfoDev::param_::chan] = tempT;
                    else if(chan[trk].scn[s].deviceParams[LfoDev::param_::chan] == tempT)
                        chan[trk].scn[s].deviceParams[LfoDev::param_::chan] = t;
                }
                updateScene(TRKSCN_DEV_1 + LfoDev::param_::chan, trk);
            }

            // en los patrones: CHOKE de los steps y p-locks de los parámetros que apuntan a un track
            uint8_t trackParam = NO_PARAM;
            if(chan[trk].device == LFO_DEVICE) trackParam = DEV_1_PARAM + LfoDev::param_::chan;
            uint8_t trackParamFx = NO_PARAM;
            if(chan[trk].devFx == SIDE_CHAIN) trackParamFx = DEV_FX_1_PARAM + SideChain::param_::setTrack_;
            else if(chan[trk].devFx == GATER) trackParamFx = DEV_FX_1_PARAM + Gater::param_::setTrack;
            for(int i = 0; i < MAX_PATTERNS; i++)
            {
                tukraTrack& k = pat[i].trk[trk];
                uint16_t trackLanes = 0; // lanes con p-locks de un track
                for(int l = 0; l < MAX_MOD_LANES; l++)
                {
                    const uint8_t id = k.paramId[l];
                    if(id == NO_PARAM) continue; // los lanes libres también
                    if(id == trackParam
                        || id == trackParamFx
                    ) bitSet(trackLanes, l);
                }
                for(int s = 0; s < MAX_STEPS; s++)
                {
                    tukraStep& st = k.step[s];
                    uint8_t* const ch[3] = {&st.nChance, &st.rChance, &st.sChance};
                    for(int c = 0; c < 3; c++)
                    {
                        const uint8_t v = *ch[c] & ~(1 << STEP_ON_BIT);
                        if(v == CHOKE_1 + t) *ch[c] = (*ch[c] & (1 << STEP_ON_BIT)) | (CHOKE_1 + tempT);
                        else if(v == CHOKE_1 + tempT) *ch[c] = (*ch[c] & (1 << STEP_ON_BIT)) | (CHOKE_1 + t);
                    }
                    for(uint16_t m = trackLanes; m != 0; m &= m - 1)
                    {
                        uint8_t& v = st.lanes[__builtin_ctz(m)];
                        if(v == t) v = tempT;
                        else if(v == tempT) v = t;
                    }
                }
            }
        }

        // sidechain del compresor del master (1-16: track + 1)
        if(ext.comp2[1] == t + 1) ext.comp2[1] = tempT + 1;
        else if(ext.comp2[1] == tempT + 1) ext.comp2[1] = t + 1;
        applyCompSidechain();

    }
}

RELATED_TO(DUPLICATE_TRACK)
FLASHMEM void duplicateTrack()
{
    if(selTrack < MAX_TRACKS - 1)
    {
        const uint8_t nextTrack = selTrack + 1;
        const uint8_t memDevOut = chan[nextTrack].deviceOut; 
        const uint8_t memGateOut = chan[nextTrack].trigOut; 
        chan[nextTrack] = chan[selTrack];
        chan[nextTrack].deviceOut = memDevOut;
        chan[nextTrack].trigOut = memGateOut;
        for(int i = 0; i < MAX_PATTERNS; i++)
        {
            pat[i].trk[nextTrack] = pat[i].trk[selTrack];
        }

        // remapear las fuentes de mod./trackInput que apuntaban al propio
        // selTrack para que sigan apuntando 'a si mismo' pero en nextTrack
        // (p.ej. un filtro modulado por su propio LFO_1 -> pasa a LFO_2)
        for(int p = 0; p < MAX_MOD_PARAMS; p++)
        {
            switch(chan[nextTrack].mod.p[p].source)
            {
                case LFO_1 ...LFO_16:
                    if(chan[nextTrack].mod.p[p].source == LFO_1 + selTrack)
                        chan[nextTrack].mod.p[p].source = LFO_1 + nextTrack;
                    break;
                case TRACK_NOTE_1 ...TRACK_NOTE_16:
                    if(chan[nextTrack].mod.p[p].source == TRACK_NOTE_1 + selTrack)
                        chan[nextTrack].mod.p[p].source = TRACK_NOTE_1 + nextTrack;
                    break;
                case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                    if(chan[nextTrack].mod.p[p].source == TRACK_VELOCITY_1 + selTrack)
                        chan[nextTrack].mod.p[p].source = TRACK_VELOCITY_1 + nextTrack;
                    break;
                case TRACK_OUT_1 ...TRACK_OUT_16:
                    if(chan[nextTrack].mod.p[p].source == TRACK_OUT_1 + selTrack)
                        chan[nextTrack].mod.p[p].source = TRACK_OUT_1 + nextTrack;
                    break;
            }
        }

        switch(chan[nextTrack].trackInput)
        {
            case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                if(chan[nextTrack].trackInput == SOURCE_TRACK_1 + selTrack)
                    chan[nextTrack].trackInput = SOURCE_TRACK_1 + nextTrack;
                break;
            case SOURCE_LFO_1 ...SOURCE_LFO_16:
                if(chan[nextTrack].trackInput == SOURCE_LFO_1 + selTrack)
                    chan[nextTrack].trackInput = SOURCE_LFO_1 + nextTrack;
                break;
            case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                if(chan[nextTrack].trackInput == SOURCE_NOTE_1 + selTrack)
                    chan[nextTrack].trackInput = SOURCE_NOTE_1 + nextTrack;
                break;
            case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                if(chan[nextTrack].trackInput == SOURCE_VELOCITY_1 + selTrack)
                    chan[nextTrack].trackInput = SOURCE_VELOCITY_1 + nextTrack;
                break;
            case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                if(chan[nextTrack].trackInput == SOURCE_TRACKOUT_1 + selTrack)
                    chan[nextTrack].trackInput = SOURCE_TRACKOUT_1 + nextTrack;
                break;
        }

        deviceConstructor(nextTrack, false, false);
        setTrack(nextTrack);
        selectTrack(nextTrack);
    }
}

FLASHMEM
void setSampleRate(int freq)
{ // code by Frank B https://forum.pjrc.com/threads/38753-Discussion-about-a-simple-way-to-change-the-sample-rate?p=266346&viewfull=1#post266346
   // PLL between 27*24 = 648MHz und 54*24=1296MHz
  int n1 = 4; //SAI prescaler 4 => (n1*n2) = multiple of 4
  int n2 = 1 + (24000000 * 27) / (freq * 256 * n1);
  double C = ((double)freq * 256 * n1 * n2) / 24000000;
  int c0 = C;
  int c2 = 10000;
  int c1 = C * c2 - (c0 * c2);
  set_audioClock(c0, c1, c2, true);
  CCM_CS1CDR = (CCM_CS1CDR & ~(CCM_CS1CDR_SAI1_CLK_PRED_MASK | CCM_CS1CDR_SAI1_CLK_PODF_MASK))
       | CCM_CS1CDR_SAI1_CLK_PRED(n1-1) // &0x07
       | CCM_CS1CDR_SAI1_CLK_PODF(n2-1); // &0x3f   
}


#endif
