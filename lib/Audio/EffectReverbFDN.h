#ifndef effect_reverb_fdn_h_
#define effect_reverb_fdn_h_

#include "EffectReverbBase.h"
#include <math.h>

/* Puerto de paso sin copia (receiveReadOnly + transmit): el sistema de devices FX
 * conecta siempre el puerto 0 de getInputStream2/getOutputStream2, asi que para
 * llegar a la 2a entrada / 2a salida de la FDN hace falta un stream intermedio. */
class AudioFDNPort : public AudioStream
{
public:
    AudioFDNPort() : AudioStream(1, inputQueueArray) {}
    ~AudioFDNPort() { AUDIOSTREAM_DESCTRUCTOR; SAFE_RELEASE_INPUTS(); }
    virtual void update(void) override
    {
        audio_block_t *b = receiveReadOnly(0);
        if (b) { transmit(b); release(b); }
    }
private:
    audio_block_t *inputQueueArray[1];
};

/* Reverb FDN (Feedback Delay Network) de 4 lineas, ligera.
 *   - Entrada: L+R sumados a mono (2 allpass cortos de difusion).
 *   - Nucleo: 4 lineas de retardo (largos primos entre si) realimentadas
 *     por una matriz Hadamard 4x4 ortogonal (sin perdidas), con ganancia
 *     por linea calculada a partir del RT60 y filtros damping por linea.
 *   - Salida estereo: dos combinaciones ortogonales de las 4 lineas
 *     (L = +-+-, R = ++--), sin coste de CPU/RAM extra.
 *   - Float (FPU de Teensy 4.x). RAM: ~43 KB con las 4 lineas al maximo.
 *   - Wet/dry interno: el dry es cada canal de entrada (L con L, R con R),
 *     no la suma mono, y ahorra mixers y conexiones externas.
 *
 * Interfaz unificada (0.0 - 1.0):
 *   size()   - tiempo de cola (RT60 ~0.2 s .. ~12 s, curva exponencial)
 *   hidamp() - perdida de agudos en la cola
 *   lodamp() - perdida de graves en la cola
 * Propios del FDN:
 *   mix()    - dry/wet (0 = solo dry, 1 = solo wet; por defecto 1)
 *   room()   - escala de los retardos (tamano de la sala, 0.5x .. 2x)
 *   mod()    - profundidad de la modulacion (quita el sonido metalico)
 */
class AudioEffectReverbFDN : public AudioEffectReverbBase
{
public:
    // maxScale: la sala más grande que admite ROOM (de 0.5x a maxScale). Fija el tamaño de los buffers
    // (~22 KB por cada 1.0): la del mixer usa 2.0 (~43 KB) y el FX de pista 1.0, la mitad de RAM2
    AudioEffectReverbFDN(float maxScale = 2.0f);

    ~AudioEffectReverbFDN();

    // false si alguna reserva del constructor falló (sin RAM2): la reverb no puede funcionar
    bool ready() const override;

    virtual void update(void) override
    {
        audio_block_t *inL = receiveReadOnly(0);
        audio_block_t *inR = receiveReadOnly(1);
        // sin RAM2 para las líneas: en silencio
        if (!ok_) {
            if (inL) release(inL);
            if (inR) release(inR);
            return;
        }
        // sin return si no hay entrada: la cola de la reverb sigue sonando

        audio_block_t *outL = allocate();
        audio_block_t *outR = allocate();
        if (!outL || !outR) {
            if (inL) release(inL);
            if (inR) release(inR);
            if (outL) release(outL);
            if (outR) release(outR);
            return;
        }

        // el largo de linea se acerca al objetivo por bloque (sin clicks al mover room)
        float curLen[N];
        float step[N];
        for (int i = 0; i < N; i++) {
            float next = curLen_[i] + 0.2f * (tgtLen_[i] - curLen_[i]);
            curLen[i]  = curLen_[i];
            step[i]    = (next - curLen_[i]) * (1.0f / AUDIO_BLOCK_SAMPLES);
            curLen_[i] = next;
        }

        const float lfoInc = 0.35f / AUDIO_SAMPLE_RATE_EXACT;   // ~0.35 Hz, desfasado entre lineas
        const float k = 1.0f / 32768.0f;
        const float wet = wet_, dry = 1.0f - wet_;

        for (int s = 0; s < AUDIO_BLOCK_SAMPLES; s++) {
            float l = inL ? inL->data[s] : 0;
            float r = inR ? inR->data[s] : 0;
            float x = (l + r) * (0.5f * k) + 1e-18f;   // 1e-18: evita denormales

            // difusion de entrada (2 allpass, g = 0.6)
            for (int a = 0; a < 2; a++) {
                int   ri = apIdx_[a] - apLen_[a];
                if (ri < 0) ri += AP_MAX;
                float d = apBuf_[a][ri];
                float v = x - 0.6f * d;
                apBuf_[a][apIdx_[a]] = v;
                x = d + 0.6f * v;
                if (++apIdx_[a] >= AP_MAX) apIdx_[a] = 0;
            }

            // lectura de las 4 lineas (interpolacion lineal + modulacion)
            float d[N];
            for (int i = 0; i < N; i++) {
                lfoPh_[i] += lfoInc;
                if (lfoPh_[i] >= 1.0f) lfoPh_[i] -= 1.0f;
                float tri = lfoPh_[i] < 0.5f ? (4.0f * lfoPh_[i] - 1.0f)
                                             : (3.0f - 4.0f * lfoPh_[i]);
                curLen[i] += step[i];
                float dl = curLen[i] + tri * modDepth_;
                int   di = (int)dl;
                float fr = dl - di;
                int   r0 = w_[i] - di;
                if (r0 < 0) r0 += bufLen_[i];
                int   r1 = r0 - 1;
                if (r1 < 0) r1 += bufLen_[i];
                d[i] = buf_[i][r0] + fr * (buf_[i][r1] - buf_[i][r0]);
            }

            // salida estereo (combinaciones ortogonales)
            outL->data[s] = sat16(dry * l + wet * 16384.0f * ( d[0] - d[1] + d[2] - d[3]));
            outR->data[s] = sat16(dry * r + wet * 16384.0f * ( d[0] + d[1] - d[2] - d[3]));

            // matriz Hadamard 4x4 (x0.5 = ortogonal)
            float m0 = 0.5f * ( d[0] + d[1] + d[2] + d[3]);
            float m1 = 0.5f * ( d[0] - d[1] + d[2] - d[3]);
            float m2 = 0.5f * ( d[0] + d[1] - d[2] - d[3]);
            float m3 = 0.5f * ( d[0] - d[1] - d[2] + d[3]);
            float m[N] = { m0, m1, m2, m3 };

            for (int i = 0; i < N; i++) {
                float v = m[i] * gain_[i];
                lp_[i] += lpCoef_ * (v - lp_[i]);        // damping de agudos
                v = lp_[i];
                hp_[i] += hpCoef_ * (v - hp_[i]);        // seguidor de graves
                v -= hp_[i];                             // damping de graves
                buf_[i][w_[i]] = v + x * 0.5f;
                if (++w_[i] >= bufLen_[i]) w_[i] = 0;
            }
        }

        transmit(outL, 0);
        transmit(outR, 1);
        release(outL);
        release(outR);
        if (inL) release(inL);
        if (inR) release(inR);
    }

    // ---- Interfaz unificada (0.0 - 1.0) ----
    void size(float n) override;
    void hidamp(float n) override;
    void lodamp(float n) override;

    // ---- Propios del FDN (0.0 - 1.0) ----
    void room(float n);
    void mix(float n) { wet_ = constrain(n, 0.0f, 1.0f); }
    void mod(float n)
    {
        n = constrain(n, 0.0f, 1.0f);
        modDepth_ = n * (float)MOD_MAX * 0.5f;  // muestras
    }

private:
    static const int N = 4;
    static const int AP_MAX = 160;
    static const int MOD_MAX = 16;
    float maxScale_;                     // sala más grande, en escala de los largos base (constructor)

    // ganancia por linea para el RT60: g = 10^(-3 * len / (fs * rt60))
    void updateGains();

    static inline int16_t sat16(float v)
    {
        if (v >  32767.0f) return  32767;
        if (v < -32768.0f) return -32768;
        return (int16_t)v;
    }

    float  *buf_[N];
    int     bufLen_[N];
    int     w_[N];
    int     baseLen_[N];
    float   tgtLen_[N];
    float   curLen_[N];
    float   gain_[N];
    float   lp_[N], hp_[N];
    float   lfoPh_[N];
    float   lpCoef_ = 1.0f, hpCoef_ = 0.0f;
    float   rt60_ = 2.0f;
    float   modDepth_ = 0.0f;
    float   wet_ = 1.0f;
    bool    ok_ = false;                 // ready() al terminar el constructor

    float  *apBuf_[2];
    int     apIdx_[2];
    int     apLen_[2];
};

// constructor, destructor y ajustes en flash: no corren en cada bloque (ITCM solo para update).
// Esta cabecera solo se incluye en main.cpp (audioElements.h y voice.h), así que no hace falta inline.

FLASHMEM AudioEffectReverbFDN::AudioEffectReverbFDN(float maxScale)
{
    maxScale_ = constrain(maxScale, 0.5f, 2.0f);
    // largos base (muestras a 44.1 kHz), primos entre si
    static const int base[N] = { 887, 1153, 1481, 1823 };
    for (int i = 0; i < N; i++) {
        baseLen_[i] = base[i];
        bufLen_[i]  = (int)(base[i] * maxScale_) + MOD_MAX + 4;
        buf_[i]     = new float[bufLen_[i]]();   // a cero
        w_[i]       = 0;
        lp_[i]      = 0.0f;
        hp_[i]      = 0.0f;
        lfoPh_[i]   = i * 0.25f;
    }
    for (int i = 0; i < 2; i++) {
        apBuf_[i] = new float[AP_MAX]();
        apIdx_[i] = 0;
    }
    apLen_[0] = 142;
    apLen_[1] = 107;

    room(0.5f);
    size(0.5f);
    hidamp(0.3f);
    lodamp(0.0f);
    mod(0.5f);
    for (int i = 0; i < N; i++) curLen_[i] = tgtLen_[i];
    ok_ = ready();
}

FLASHMEM AudioEffectReverbFDN::~AudioEffectReverbFDN()
{
    AUDIOSTREAM_DESCTRUCTOR;
    SAFE_RELEASE_INPUTS();
    for (int i = 0; i < N; i++) delete[] buf_[i];
    for (int i = 0; i < 2; i++) delete[] apBuf_[i];
}

FLASHMEM bool AudioEffectReverbFDN::ready() const {
    for (int i = 0; i < N; i++) if (!buf_[i]) return false;
    for (int i = 0; i < 2; i++) if (!apBuf_[i]) return false;
    return true;
}

FLASHMEM void AudioEffectReverbFDN::size(float n)
{
    n = constrain(n, 0.0f, 1.0f);
    rt60_ = 0.2f * powf(60.0f, n);          // 0.2 s .. 12 s
    updateGains();
}

FLASHMEM void AudioEffectReverbFDN::hidamp(float n)
{
    n = constrain(n, 0.0f, 1.0f);
    float fc = 18000.0f * (1.0f - n) * (1.0f - n) + 400.0f;   // Hz
    lpCoef_ = 1.0f - expf(-6.2831853f * fc / AUDIO_SAMPLE_RATE_EXACT);
}

FLASHMEM void AudioEffectReverbFDN::lodamp(float n)
{
    n = constrain(n, 0.0f, 1.0f);
    float fc = n * n * 1500.0f;   // 0 = apagado
    hpCoef_ = (fc <= 1.0f) ? 0.0f : 1.0f - expf(-6.2831853f * fc / AUDIO_SAMPLE_RATE_EXACT);
}

FLASHMEM void AudioEffectReverbFDN::room(float n)
{
    n = constrain(n, 0.0f, 1.0f);
    float scale = 0.5f + (maxScale_ - 0.5f) * n;   // 0.5x .. maxScale (el mando entero, sin zona muerta)
    for (int i = 0; i < N; i++) tgtLen_[i] = baseLen_[i] * scale;
    updateGains();
}

FLASHMEM void AudioEffectReverbFDN::updateGains()
{
    for (int i = 0; i < N; i++)
        gain_[i] = powf(10.0f, -3.0f * tgtLen_[i] / (AUDIO_SAMPLE_RATE_EXACT * rt60_));
}

#endif
