#ifndef AudioSynthAcid_h_
#define AudioSynthAcid_h_

/*
Voz monofónica estilo TB-303 para el device ACID.

- Oscilador saw / square con antialiasing polyBLEP (Välimäki 2007).
- LP: filtro escalera de 4 polos con topología zero-delay-feedback (TPT,
  Zavalishin "The Art of VA Filter Design"), con dinámica estilo 303:
  - Envolvente de filtro (MEG) exponencial con tiempos en segundos.
  - Golpe (punch): envolvente aparte de duración fija que se suma al corte
    desde velocity 110 (empuja hacia arriba un momento).
  - Accent: decay fijo y un condensador ("accent sweep") que se acumula con
    accents seguidos.
  - Slide como lag exponencial en el dominio del pitch, con el slide time
    de la pista.
  - Overdrive con soft clipper cúbico y antialiasing ADAA de primer orden.
- BP / HP: mezclas de las salidas de las etapas del ladder (no hay otro filtro):
  LP = y4, BP = 4(y3 - y4), HP = 4(y1 - 3y2 + 3y3 - y4). El modo es continuo
  (morph 0..2) y se suaviza al cambiarlo.

El control (envolventes, glide, coeficientes del filtro) se calcula cada
CTRL_SAMPLES muestras; el audio, muestra a muestra.
 */

#include "Arduino.h"
#include "AudioStream.h"

class AudioSynthAcid : public AudioStream
{
public:
    enum FilterMode {
        LOWPASS = 0,
        HIGHPASS = 1,
        BANDPASS = 2
    };

    // el constructor ya no se mete en línea (muchos miembros): lo pesado va a initParams, en flash
    AudioSynthAcid() : AudioStream(0, NULL) { initParams(); }

    // en flash; sección propia porque es inline (gcc no la mezcla con el FLASHMEM normal)
    __attribute__((section(".flashmem.acid"), noinline)) void initParams()
    {
        setDecay(0.5f);
        setResonance(0.1f);
        setSlideTime(60);
    }

    ~AudioSynthAcid() {AUDIOSTREAM_DESCTRUCTOR;}

    virtual void update(void);

    // Golpe de filtro según la velocity: 0 hasta 110, sube linealmente a 1 en 127
    static float punchFromVel(uint8_t vel)
    {
        if (vel <= 110) return 0.0f;
        return (min<int>(vel, 127) - 110) * (1.0f / 17.0f);
    }

    // Accent como siempre: velocity por encima de 105 (los pasos nacen con 100, sin accent)
    static bool accentFromVel(uint8_t vel) { return vel > 105; }

    // Realce de volumen: va con el accent (+80 %); las rampas RC lo suavizan
    static float accentAmpFromVel(uint8_t vel) { return accentFromVel(vel) ? 1.0f : 0.0f; }

    // punchAmt (0..1): empuje extra del corte, independiente del accent (ver punchFromVel)
    // ampAmt (0..1): realce de volumen, independiente del accent (ver accentAmpFromVel)
    void noteOn(float freq, bool accentOn = false, bool slideOn = false, float punchAmt = 0.0f, float ampAmt = 0.0f)
    {
        pitchTarget = log2f(max(freq, 1.0f));
        accent = accentOn ? 1.0f : 0.0f;
        accentAmp = ampAmt;

        // Una nota con slide sobre una nota que suena no redispara envolventes
        bool legato = slideOn && (gate || vca > 0.01f);
        if (!legato)
        {
            pitch = pitchTarget;
            megT = 1.0f;
            punchT = punchAmt;
        }
        gate = true;
    }

    void noteOff() { gate = false; }

    // Todos los parámetros van de 0 a 1
    void setCutoff(float value)    { setSmoothed(value, cutoff, cutCoef, cutSince); }
    void setEnvMod(float value)    { envmod = constrain(value, 0.0f, 1.0f); }
    void setOverdrive(float value) { overdrive = constrain(value, 0.0f, 1.0f); }
    // NOT IN USE
    // void setFilterMode(FilterMode mode)
    // {
    //     filterMode = mode;
    //     modeTarget = (mode == LOWPASS) ? 0.0f : (mode == BANDPASS ? 1.0f : 2.0f);
    // }
    // Modo continuo, modulable: 0 = paso bajo, 1 = paso banda, 2 = paso alto (entre medias, mezcla)
    void setFilterMorph(float m) { modeTarget = constrain(m, 0.0f, 2.0f); }

    void setResonance(float value) { setSmoothed(value, resonanceT, resCoef, resSince); }

    void applyResonance()
    {
        // Curva cóncava: más resonancia útil en la zona media del potenciómetro
        kBase = K_MAX * (1.0f - powf(1.0f - resonance, 1.8f));
        // Los últimos pasos pasan de 4: el ladder autooscila, limitado por el tanh de la entrada
        float over = max(resonance - K_OVER_START, 0.0f) / (1.0f - K_OVER_START);
        kBase += K_OVER * over * over;
        // y el nivel de salida sube con ella, como al autooscilar un filtro de verdad
        resBoost = over * over;
        // Como en el 303, más resonancia = más acumulación del accent
        float sweepTau = 0.015f + 0.08f * resonance;
        sweepCoef = 1.0f - expf(-CTRL_DT / sweepTau);
    }

    void setDecay(float value)
    {
        decay = constrain(value, 0.0f, 1.0f);
        // geométrica: de 6 ms a 1,5 s, algo más lenta que lineal en el primer tramo del mando
        decayTau = DECAY_TAU_MIN * powf(DECAY_TAU_RATIO, powf(decay, DECAY_CURVE));
    }

    void setWaveform(float value)
    {
        waveform = constrain(value, 0.0f, 1.0f);
        // 0 -> saw, ~0.6 -> cuadrada, hasta 1 -> pulso estrecho (ancho 90 %)
        shapeMix = constrain(waveform * WAVE_MIX_SLOPE, 0.0f, 1.0f);
        pulseWidth = 0.5f + 0.4f * constrain((waveform - 0.6f) * 2.5f, 0.0f, 1.0f);
    }

    // Tiempo aproximado en ms para llegar a la nota destino (solo LP)
    void setSlideTime(float ms)
    {
        float tau = max(ms, 1.0f) * 0.001f / 3.0f;
        glideCoef = 1.0f - expf(-CTRL_DT / tau);
    }

    // NOT IN USE
    // float getCutoff() { return cutoff; }
    // NOT IN USE
    // float getResonance() { return resonance; }
    // NOT IN USE
    // float getEnvMod() { return envmod; }
    // NOT IN USE
    // float getDecay() { return decay; }
    // NOT IN USE
    // float getOverdrive() { return overdrive; }
    // float getWaveform() { return waveform; }
    // NOT IN USE
    // FilterMode getFilterMode() { return filterMode; }

private:
    static constexpr int CTRL_SAMPLES = 16;
    static_assert(AUDIO_BLOCK_SAMPLES % CTRL_SAMPLES == 0, "CTRL_SAMPLES debe dividir AUDIO_BLOCK_SAMPLES");

    static constexpr float FS = AUDIO_SAMPLE_RATE_EXACT;
    static constexpr float CTRL_DT = CTRL_SAMPLES / FS;

    static constexpr float CUTOFF_MIN_HZ = 60.0f;
    static constexpr float CUTOFF_RANGE_OCT = 7.0f;
    // Último cuarto del mando de corte: sube más rápido, para que se abra del todo
    static constexpr float CUTOFF_TOP_OCT = 1.0f;
    static constexpr float WAVE_MIX_SLOPE = 1.7f;      // el mando llega a cuadrada en 1 / 1.7

    // LP
    static constexpr float ENVMOD_RANGE_OCT = 4.5f;
    static constexpr float ACCENT_DIRECT_OCT = 0.4f;   // realce inmediato de la nota con accent
    static constexpr float ACCENT_SWEEP_OCT = 1.2f;    // realce acumulado con accents seguidos
    static constexpr float PUNCH_OCT = 3.0f;           // octavas que empuja el corte con punch = 1
    static constexpr float PUNCH_RISE = CTRL_DT / (0.0015f + CTRL_DT);        // ataque del golpe, tau ~1,5 ms
    static constexpr float MEG_RISE = CTRL_DT / (0.0005f + CTRL_DT);          // ataque de la envolvente de filtro, tau ~0,5 ms
    static constexpr float AMP_SAMPLE_SMOOTH = 1.0f / (0.001f * FS);          // suavizado por muestra del realce, tau ~1 ms
    static constexpr float AMP_ACCENT_SMOOTH = CTRL_DT / (0.0025f + CTRL_DT); // rampa del accent (volumen y filtro), tau ~2,5 ms
    static constexpr float PUNCH_COEF = 1.0f - CTRL_DT / 0.04f;  // duración fija, ~40 ms
    static constexpr float ACCENT_DECAY_TAU = 0.08f;   // decay fijo de las notas con accent, como en el 303

    // Con poca resonancia los 4 polos iguales dejan el -3 dB muy por debajo del
    // corte; se separa el polo para que el -3 dB caiga cerca del corte nominal
    static constexpr float POLE_SPREAD = 1.3f;
    static constexpr float K_MAX = 3.995f;
    static constexpr float K_OVER_START = 0.6f;        // desde aquí la resonancia pasa de K_MAX
    static constexpr float K_OVER = 0.3f;              // cuánto pasa en el tope del mando
    static constexpr float RES_OUT_BOOST = 1.6f;       // nivel extra de salida con la resonancia al tope
    static constexpr float RES_CEIL_BOOST = 0.414f;    // 1.414 = +3 dB de techo con la resonancia al tope
    static constexpr float RES_BOOST_DRIVE_CUT = 1.0f; // cuánto del nivel extra se quita con overdrive al máximo
    static constexpr float FC_MAX_RES_HZ = 9000.0f;    // techo del corte con la resonancia a FC_MAX_RES_K
    static constexpr float FC_MAX_RES_K = 1.5f;
    static constexpr float K_LIMIT = K_MAX + K_OVER + 0.3f;  // con el barrido del accent
    static constexpr float FILTER_IN = 0.35f;           // nivel de entrada al ladder (antes del tanh)
    static constexpr float DRIVE_MAKEUP_EXP = 0.15f;   // compensación de nivel del overdrive: g^-exp
    static constexpr float PRE_CLIP = 0.3f;            // margen antes del soft clipper
    static constexpr float LP_RES_COMP = 0.8f;         // compensa parte de la pérdida de graves con resonancia
    static constexpr float OUT_GAIN = 0.5f;
    // Ataque RC: carga hacia 1,5 y se corta en 1 (curva de condensador, pega más que lineal).
    // Llega a 1 en tau * ln(3): con tau = 2,28 ms, en 2,5 ms
    static constexpr float ATTACK_TARGET = 1.5f;
    static constexpr float ATTACK_COEF = 1.0f / (0.00228f * FS);
    static constexpr float RELEASE_COEF = 0.99717f;    // tau ~8 ms (con ~3 ms clickaba al final de las notas)

    static constexpr float DECAY_TAU_MIN = 0.006f;     // tau de la envolvente del filtro con decay 0
    static constexpr float DECAY_TAU_RATIO = 250.0f;   // tau(decay 1) / tau(decay 0): 1,5 s
    static constexpr float DECAY_CURVE = 1.6f;
    static constexpr float BP_GAIN = 0.9f;             // nivel relativo de cada modo respecto al paso bajo
    static constexpr float HP_GAIN = 1.15f;
    static constexpr float HP_RES_COMP = 0.0f;         // el paso alto pierde nivel con la resonancia
    // Suavizado de cutoff y resonancia con velocidad adaptativa (como los macros): cambios
    // grandes y seguidos se siguen deprisa; pasos finos y aislados se suavizan más.
    // Coeficientes por paso de control: 0.006 ~ 60 ms, 0.06 ~ 6 ms
    static constexpr float SMOOTH_MIN = 0.006f;
    static constexpr float SMOOTH_MAX = 0.06f;
    static constexpr float SMOOTH_STEP_REF = 8.0f;     // salto (en pasos de 1/127) que cuenta como brusco
    static constexpr float SMOOTH_RATE_REF = 10.0f;    // cambios por segundo que cuentan como rápidos
    static constexpr float MODE_SMOOTH = 0.06f;        // por paso de control: el cambio de modo no hace clic

    // Parámetros
    float cutoff = 0.3f;
    float cutCoef = 0.06f, resCoef = 0.06f;
    uint32_t cutSince = 100000, resSince = 100000;   // pasos de control desde el último cambio
    float cutoffS = 0.3f;   // cutoff suavizado, el que usa el filtro
    float resonance = 0.1f;
    bool resDirty = true;      // calcula los derivados la primera vez
    float resonanceT = 0.1f;   // objetivo; 'resonance' lo alcanza suavemente
    float envmod = 0.5f;
    float decay = 0.5f;
    float overdrive = 0.0f;
    float overdriveS = 0.0f;    // overdrive con rampa
    float waveform = 0.0f;
    float shapeMix = 0.0f;
    float pulseWidth = 0.5f;
    FilterMode filterMode = LOWPASS;

    float decayTau = 0.1f;
    float kBase = 0.0f;
    float resBoost = 0.0f;      // 0..1, sube con la resonancia al tope
    float sweepCoef = 0.1f;
    float glideCoef = 0.1f;

    // Estado de nota
    bool gate = false;
    float accent = 0.0f;
    float accentS = 0.0f;       // accent suavizado (RC ~2,5 ms) para el corte y la resonancia
    float accentAmp = 0.0f;     // realce de volumen (rampa por velocity, ver accentAmpFromVel)
    float pitch = 7.0f;         // log2(Hz)
    float pitchTarget = 7.0f;

    // Estado de control
    float punch = 0.0f;         // envolvente del golpe de filtro (fija, se suma a la del filtro)
    float punchT = 0.0f;        // objetivo del golpe: cae con PUNCH_COEF y punch lo sigue con PUNCH_RISE
    float meg = 0.0f;           // envolvente del filtro
    float megT = 0.0f;          // objetivo de meg: cae con el decay y meg lo sigue con MEG_RISE
    float sweep = 0.0f;         // accent sweep (LP)
    float phaseInc = 0.0f;
    float ampAccent = 1.0f;
    float ampAccentS = 1.0f;    // ampAccent suavizado por muestra
    float fG = 0.0f;            // g / (1 + g)
    float fH = 1.0f;            // 1 / (1 + g)
    float fG4 = 0.0f;
    float fK = 0.0f;            // realimentación del ladder
    float driveGain = 1.0f;
    float driveMakeup = 1.0f;

    // Modo del filtro: mezcla de las entradas y salidas de las etapas del ladder (u, y1..y4).
    // LP = y4; BP = 4(y3 - y4) (sube 6 dB/oct y baja 18); HP = 4(y1 - 3y2 + 3y3 - y4) (sube 18 y
    // baja 6): ambos con ganancia 1 en la frecuencia de corte. Con ellas el modo es
    // continuo y no hace falta otro filtro: sin RAM extra y con 5 multiplicaciones por muestra
    float modeMix = 0.0f;       // 0 LP, 1 BP, 2 HP
    float modeTarget = 0.0f;
    float mixU = 0.0f, mixY1 = 0.0f, mixY2 = 0.0f, mixY3 = 0.0f, mixY4 = 1.0f;
    float modeGain = 1.0f;
    float resComp = LP_RES_COMP;   // compensación de graves, según el modo

    // Estado de audio
    float phase = 0.0f;
    float vca = 0.0f;
    float s[4] = {0, 0, 0, 0};  // integradores del ladder

    float clipPrev = 0.0f;

    static float polyBlep(float t, float dt)
    {
        if (t < dt)
        {
            float x = t / dt;
            return x + x - x * x - 1.0f;
        }
        if (t > 1.0f - dt)
        {
            float x = (t - 1.0f) / dt;
            return x * x + x + x + 1.0f;
        }
        return 0.0f;
    }

    // Aproximación racional de tanh, para limitar la entrada del ladder
    static float fastTanh(float x)
    {
        x = constrain(x, -3.0f, 3.0f);
        float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // Soft clipper cúbico: pendiente 1 en el origen, satura a ±1 en |x| = 1.5
    static float softClip(float x)
    {
        if (x >= 1.5f) return 1.0f;
        if (x <= -1.5f) return -1.0f;
        return x - (4.0f / 27.0f) * x * x * x;
    }

    // Antiderivada del residuo softClip(x) - x. El ADAA se aplica solo al residuo:
    // en la zona lineal la señal pasa tal cual (el ADAA de la señal entera promedia
    // dos muestras y quita agudos: -14 dB a 19 kHz aun sin overdrive)
    static float softClipResidualIntegral(float x)
    {
        float ax = fabsf(x);
        float x2 = x * x;
        if (ax >= 1.5f) return ax - 0.5625f - 0.5f * x2;
        return -x2 * x2 / 27.0f;
    }

    // Antiderivada de softClip, para el ADAA completo
    static float softClipIntegral(float x)
    {
        float ax = fabsf(x);
        if (ax >= 1.5f) return ax - 0.5625f;
        float x2 = x * x;
        return 0.5f * x2 - x2 * x2 / 27.0f;
    }

    // Con la señal baja solo se promedia el residuo (los agudos pasan intactos); con la señal
    // alta, ADAA completo: el residuo promediado más la señal instantánea se pasaba de 1
    float softClipAdaa(float x)
    {
        float d = x - clipPrev;
        float r, full;
        if (fabsf(d) > 1e-3f)
        {
            r = (softClipResidualIntegral(x) - softClipResidualIntegral(clipPrev)) / d;
            full = (softClipIntegral(x) - softClipIntegral(clipPrev)) / d;
        }
        else
        {
            float m = 0.5f * (x + clipPrev);
            r = softClip(m) - m;
            full = softClip(m);
        }
        float peak = max(fabsf(x), fabsf(clipPrev));
        float w = constrain((peak - 0.8f) * (1.0f / 0.7f), 0.0f, 1.0f);
        clipPrev = x;
        return x + r + w * (full - (x + r));
    }

    float ladderStage(int i, float in)
    {
        float v = (in - s[i]) * fG;
        float y = v + s[i];
        s[i] = y + v;
        return y;
    }

    void setSmoothed(float value, float &target, float &coef, uint32_t &since)
    {
        value = constrain(value, 0.0f, 1.0f);
        float mag = fabsf(value - target) * 127.0f / SMOOTH_STEP_REF;
        float rate = (FS / CTRL_SAMPLES) / (float)(since + 1);
        float aggr = constrain(mag * rate / SMOOTH_RATE_REF, 0.0f, 1.0f);
        coef = SMOOTH_MIN + aggr * (SMOOTH_MAX - SMOOTH_MIN);
        since = 0;
        target = value;
    }

    void controlStep()
    {
        cutSince++; resSince++;
        // Slide
        pitch += (pitchTarget - pitch) * glideCoef;
        phaseInc = min(exp2f(pitch) / FS, 0.45f);

        // Envolvente de filtro: las notas con accent ignoran el decay del panel
        float tau = (accent > 0.0f) ? ACCENT_DECAY_TAU : decayTau;
        megT *= expf(-CTRL_DT / tau);
        meg += (megT - meg) * MEG_RISE;   // ataque RC corto: el corte no salta al empezar la nota
        if (meg < 1e-5f && megT < 1e-5f) meg = megT = 0.0f;
        // Golpe: el objetivo cae y punch lo sigue con un ataque RC corto (sin saltos en el corte)
        punchT *= PUNCH_COEF;
        punch += (punchT - punch) * PUNCH_RISE;
        if (punch < 1e-3f && punchT < 1e-3f) punch = punchT = 0.0f;

        // El condensador del accent se carga con la envolvente de las notas con
        // accent y se descarga en las demás: solo afecta a notas con accent
        sweep += (accent * meg - sweep) * sweepCoef;
        if (sweep < 1e-5f) sweep = 0.0f;
        // como en el 303, la resonancia también controla cuánto se acumula
        // el filtro usa el accent con una rampa RC corta: sin saltos de corte ni de resonancia entre notas
        accentS += (accent - accentS) * AMP_ACCENT_SMOOTH;
        float accentOct = accentS * (ACCENT_DIRECT_OCT * meg + ACCENT_SWEEP_OCT * (0.25f + 0.75f * resonance) * sweep);

        // Filtro
        fK = min(kBase + accentS * sweep * 0.3f, K_LIMIT);
        float spread = max(1.0f - fK / K_MAX, 0.0f);
        spread = spread * spread * spread;
        cutoffS += (cutoff - cutoffS) * cutCoef;
        if (resDirty || resonance != resonanceT)
        {
            resDirty = false;
            resonance += (resonanceT - resonance) * resCoef;
            if (fabsf(resonanceT - resonance) < 1e-4f) resonance = resonanceT;
            applyResonance();
        }
        float top = max(cutoffS - 0.75f, 0.0f) * 4.0f;
        float oct = CUTOFF_RANGE_OCT * cutoffS + CUTOFF_TOP_OCT * top * top * (1.0f - resonance) * (1.0f - resonance) + ENVMOD_RANGE_OCT * envmod * meg + accentOct + PUNCH_OCT * punch;
        // Con poca resonancia el -3 dB del ladder queda por debajo del polo
        // Techo del corte: sin resonancia llega a casi fs/2 (se abre del todo); con ella baja a
        // ~9 kHz, para que el barrido de la envolvente no empiece
        // por encima de lo audible
        float fcMax = 0.45f * FS - (0.45f * FS - FC_MAX_RES_HZ) * min(fK * (1.0f / FC_MAX_RES_K), 1.0f);
        float fc = min(CUTOFF_MIN_HZ * exp2f(oct) * (1.0f + POLE_SPREAD * spread), fcMax);
        float g = tanf(PI * fc / FS);
        fH = 1.0f / (1.0f + g);
        fG = g * fH;
        float g2 = fG * fG;
        fG4 = g2 * g2;

        // el realce de volumen sigue a su valor con un RC corto: sin saltos entre notas
        ampAccent += (1.0f + 0.8f * accentAmp + accent * 0.6f * sweep - ampAccent) * AMP_ACCENT_SMOOTH;

        // DIST con rampa (como CUTOFF): sin escalones de ganancia al girarlo. Solo se recalcula
        // mientras se mueve
        if (overdriveS != overdrive)
        {
            overdriveS += (overdrive - overdriveS) * cutCoef;
            if (fabsf(overdrive - overdriveS) < 1e-4f) overdriveS = overdrive;
            // escala exponencial (lineal en dB): 0..+24 dB, sutil al principio
            driveGain = exp2f(4.0f * overdriveS);
            driveMakeup = exp2f(-4.0f * DRIVE_MAKEUP_EXP * overdriveS);   // = driveGain^-exp
        }

        // Modo: el objetivo se alcanza suavemente (también al modular el morph) y se mezcla
        // linealmente entre LP (0), BP (1) y HP (2)
        modeMix += (modeTarget - modeMix) * MODE_SMOOTH;
        float wBp = constrain(1.0f - fabsf(modeMix - 1.0f), 0.0f, 1.0f);
        float wHp = constrain(modeMix - 1.0f, 0.0f, 1.0f);
        float wLp = constrain(1.0f - modeMix, 0.0f, 1.0f);
        mixU  = 0.0f;
        mixY1 = 4.0f * wHp;
        mixY2 = -12.0f * wHp;
        mixY3 = 4.0f * wBp + 12.0f * wHp;
        mixY4 = wLp - 4.0f * wBp - 4.0f * wHp;
        modeGain = wLp + BP_GAIN * wBp + HP_GAIN * wHp;
        resComp = LP_RES_COMP * wLp + HP_RES_COMP * wHp;
    }

    float renderSample()
    {
        // Oscilador
        float t = phase;
        float dt = phaseInc;
        float blep0 = polyBlep(t, dt);
        float saw = t + t - 1.0f - blep0;
        float tpw = t - pulseWidth;
        if (tpw < 0.0f) tpw += 1.0f;
        // Pulso en fase con el saw (baja al dar la vuelta la fase, sube en pulseWidth): si no,
        // al mezclarlos se anula la fundamental y en WAVE ~0.2 suena un saw a la octava
        float pulse = (t < pulseWidth ? -1.0f : 1.0f) - blep0 + polyBlep(tpw, dt);
        float x = saw + (pulse - saw) * shapeMix;

        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;

        return renderLadder(x);
    }

    float renderLadder(float x)
    {
        // VCA: ataque RC corto y release exponencial
        if (gate) vca = min(vca + (ATTACK_TARGET - vca) * ATTACK_COEF, 1.0f);
        else
        {
            vca *= RELEASE_COEF;
            if (vca < 1e-5f) vca = 0.0f;
        }

        // Ladder ZDF: se resuelve la realimentación de forma instantánea
        float sum = (fG * fG * fG * s[0] + fG * fG * s[1] + fG * s[2] + s[3]) * fH;
        float u = fastTanh((x * FILTER_IN - fK * sum) / (1.0f + fK * fG4));
        float y1 = ladderStage(0, u);
        float y2 = ladderStage(1, y1);
        float y3 = ladderStage(2, y2);
        float y4 = ladderStage(3, y3);
        float y = mixU * u + mixY1 * y1 + mixY2 * y2 + mixY3 * y3 + mixY4 * y4;
        // Compensa en parte la pérdida de nivel con la resonancia, según el modo
        y *= modeGain * (1.0f + resComp * fK);

        // El nivel extra de la resonancia entra antes del soft clip (con overdrive al máximo se
        // anula: ya está saturado). Así la salida satura con suavidad y nunca pasa de OUT_GAIN
        float resGain = 1.0f + RES_OUT_BOOST * resBoost * (1.0f - RES_BOOST_DRIVE_CUT * overdriveS);
        // el realce se calcula cada CTRL_SAMPLES: se suaviza también por muestra para que no vaya a escalones
        ampAccentS += (ampAccent - ampAccentS) * AMP_SAMPLE_SMOOTH;
        float v = y * (PRE_CLIP / FILTER_IN) * vca * ampAccentS * resGain;
        v = softClipAdaa(v * driveGain) * driveMakeup;
        // el techo sube de -6 a -3 dBFS con la resonancia al tope (sin tocar el resto de ajustes)
        return v * OUT_GAIN * (1.0f + RES_CEIL_BOOST * resBoost * (1.0f - RES_BOOST_DRIVE_CUT * overdriveS));
    }

};

inline void AudioSynthAcid::update(void)
{
    audio_block_t *block = allocate();
    if (!block) return;

    for (int base = 0; base < AUDIO_BLOCK_SAMPLES; base += CTRL_SAMPLES)
    {
        controlStep();
        for (int i = 0; i < CTRL_SAMPLES; i++)
        {
            int32_t val = (int32_t)(renderSample() * 32767.0f);
            block->data[base + i] = (int16_t)constrain(val, -32768, 32767);
        }
    }

    transmit(block);
    release(block);
}

#endif
