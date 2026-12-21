/* Audio Library for Teensy
 * Enhanced Stereo Mixer with floating point processing and Multiple Aux Buses
 */
#ifndef FLOATMIXERSTEREO_H_
#define FLOATMIXERSTEREO_H_

#include "Arduino.h"
#include "AudioStream.h"
#include <arm_math.h>

#if !defined(SAFE_RELEASE_INPUTS)
#define SAFE_RELEASE_INPUTS(...)
#endif

// Constantes para el procesamiento de audio
#define FLOAT_UNITYGAIN 1.0f
#define MAX_FLOAT_GAIN 32767.0f
#define MAX_PAN 1.0f
#define EPSILON 0.00001f

// Constantes para el limitador (más agresivo)
// #define LIMITER_ATTACK_RATE 0.5f      // Era 0.25f - más rápido aún
// #define LIMITER_RELEASE_RATE 0.0004f // 0.0002f   
#define LIMITER_ATTACK_RATE  0.0113f   // ~2 ms
#define LIMITER_RELEASE_RATE 0.0002f   // ~113 ms
#define LIMITER_OUTPUT_GAIN 1.0f        // Sin ganancia extra (era 1.1f)

// Número de buses aux (además del master)
#define NUM_AUX_BUSES 3
#define TOTAL_BUSES (1 + NUM_AUX_BUSES)  // Master + Aux1 + Aux2 + subMix
#define TOTAL_OUTPUTS (TOTAL_BUSES * 2)  // 4 salidas estéreo
#define SUBMIX_BUS NUM_AUX_BUSES         // el último bus es el sub-mix

// Modo de paneo: comentar para usar ley de paneo clásica (PAN_LAW)
#define PAN_LINEAR_MODE

// Modo de limitador: comentar para usar el limitador con envolvente (attack/release)
// #define LIMITER_SOFT_MODE

// Slew: los cambios de ganancia (fader, pan, sends, master volume, pre-gain del limitador)
// se aplican con una rampa lineal a lo largo del bloque. Comentar para cambios a saltos.
#define MIXER_SLEW

// cur: ganancia aplicada en el bloque anterior; target: la pedida. Al terminar, cur = target.

// dst += src * ganancia (rampa si ha cambiado)
static inline void mixGain(float* dst, const float* src, float& cur, const float target)
{
#ifdef MIXER_SLEW
    if (cur != target) {
        float g = cur;
        const float step = (target - g) * (1.0f / AUDIO_BLOCK_SAMPLES);
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            g += step;
            dst[i] += src[i] * g;
        }
        cur = target;
        return;
    }
#endif
    cur = target;
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) dst[i] += src[i] * target;
}

// bufL, bufR *= ganancia (rampa si ha cambiado; a 1.0 sin cambio no hace nada)
static inline void scaleGain(float* bufL, float* bufR, float& cur, const float target)
{
#ifdef MIXER_SLEW
    if (cur != target) {
        float g = cur;
        const float step = (target - g) * (1.0f / AUDIO_BLOCK_SAMPLES);
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            g += step;
            bufL[i] *= g;
            bufR[i] *= g;
        }
        cur = target;
        return;
    }
#endif
    cur = target;
    if (target == 1.0f) return;
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        bufL[i] *= target;
        bufR[i] *= target;
    }
}

// Macro SLOPE (como la de stmlib)
// #define SLOPE(out, in, positive, negative) \
//     { \
//         float error = (in) - (out); \
//         (out) += (error > 0 ? positive : negative) * error; \
//     }

class FloatMixerBase : public AudioStream
{
public:
    FloatMixerBase(unsigned char ninputs, audio_block_t** iq) :
        AudioStream(ninputs, iq),  // Solo entradas
        num_inputs(ninputs), inputQueueArray(iq),
        limiterEnabled(false), limiterPreGain(1.0f),
        limiterPeak(1.0f),  // Threshold más bajo
        compressorEnabled(false),
        masterVolume(1.0f)
    {
        // Buffers de procesamiento temporal para todos los buses
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            tempBufferL[bus] = (float*)malloc(AUDIO_BLOCK_SAMPLES * sizeof(float));
            tempBufferR[bus] = (float*)malloc(AUDIO_BLOCK_SAMPLES * sizeof(float));
        }
        
        // Inicializar compresor con valores por defecto
        initCompressor();
    }
    
    // Definir número de salidas para AudioStream
    virtual unsigned char get_num_outputs(void) { return TOTAL_OUTPUTS; }
    
    ~FloatMixerBase() {
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            free(tempBufferL[bus]);
            free(tempBufferR[bus]);
        }
    }

    float getCompressorEnvelope() { return comp_slope_rec; }

    // Configurar limitador (solo aplica al bus master)
    void setLimiter(bool enable, float preGain = 1.0f, float threshold = 1.0f) {
        limiterEnabled = enable;
        limiterPreGain = preGain;
        limiterThreshold = threshold;
        if (enable) {
            limiterPeak = threshold;
        }
    }

    // Configurar master volume post-dynamics (solo atenuación)
    void setMasterVolume(float vol) {
        if (vol > 1.0f) vol = 1.0f;
        else if (vol < 0.0f) vol = 0.0f;
        masterVolume = vol;
    }
    
    // Configurar compresor (solo aplica al bus master)
    void setCompressor(bool enable) {
        compressorEnabled = enable;
    }
    
    void setCompressorThreshold(float threshold) {
        comp_thresh = threshold;
        recalculateMakeup();
    }
    
    void setCompressorRatio(float ratio) {
        comp_ratio = ratio;
        comp_ratio_mul = ((1.0f - comp_atk_slo2) * ((1.0f / ratio) - 1.0f));
        recalculateMakeup();
    }
    
    void setCompressorAttack(float attack) {
        comp_atk = attack;
        float sample_rate_inv = 1.0f / 44100.0f;  // Asumiendo 44.1kHz
        float sample_rate_inv2 = 2.0f / 44100.0f;
        comp_atk_slo = expf(-(sample_rate_inv / attack));
        comp_atk_slo2 = expf(-(sample_rate_inv2 / attack));
        comp_ratio_mul = ((1.0f - comp_atk_slo2) * ((1.0f / comp_ratio) - 1.0f));
    }
    
    // wet/dry del compresor (compresión paralela): 0 = solo seco, 1 = solo comprimido
    void setCompressorMix(float mix) {
        if (mix > 1.0f) mix = 1.0f;
        else if (mix < 0.0f) mix = 0.0f;
        comp_mix = mix;
    }

    // sidechain: canal de entrada que dispara el detector (pre-fader). 255 = OFF (detecta el master).
    // Un canal estéreo usa también su pareja R (channel + stereoOffset)
    // SC_SUBMIX en vez de un canal: el detector lee el bus del sub-mix (post-fader)
    static constexpr uint8_t SC_SUBMIX = 254;
    void setCompressorSidechain(uint8_t channel, uint8_t stereoOffset = 0) {
        if (channel != scChannel) memset(scHpZ, 0, sizeof(scHpZ));   // sin el pico de la fuente anterior
        scChannel = channel;
        scStereoOffset = stereoOffset;
    }

    // HP del detector (sidechain o el propio master): biquad Butterworth de 12 dB/oct, antes de |x|.
    // hz <= 0 lo apaga. Los coeficientes se calculan aquí (UI), no en el audio
    void setCompressorScHp(float hz) {
        memset(scHpZ, 0, sizeof(scHpZ));
        if (hz <= 0.0f) { scHpOn = false; return; }
        const float w0 = 2.0f * 3.14159265f * hz / 44100.0f;
        const float c = cosf(w0), alpha = sinf(w0) * 0.70710678f;   // sin(w0) / (2 Q), Q = 0.7071
        const float a0inv = 1.0f / (1.0f + alpha);
        scHpB0 = (1.0f + c) * 0.5f * a0inv;
        scHpB1 = -(1.0f + c) * a0inv;
        scHpA1 = -2.0f * c * a0inv;
        scHpA2 = (1.0f - alpha) * a0inv;
        scHpOn = true;
    }

    void setCompressorRelease(float release) {
        comp_rel = release;
        float sample_rate_inv = 1.0f / 44100.0f;
        comp_rel_slo = expf(-(sample_rate_inv / release));
    }
    
    void setCompressorMakeup(float makeup) {
        comp_makeup_auto = false;  // Desactivar auto al ajustar manual
        comp_makeup_gain = makeup;
    }
    
    void setCompressorAutoMakeup(bool enable) {
        comp_makeup_auto = enable;
        if (enable) {
            recalculateMakeup();
        }
    }
    
    // Obtener pico de reducción de ganancia del compresor (se resetea tras leer)
    float getCompressorGainReduction() {
        if (!compressorEnabled) return 1.0f;
        
        float temp = comp_peak_gr;
        comp_peak_gr = 1.0f;  // Resetear para siguiente medición
        return temp;
    }

protected:
    unsigned char num_inputs;
    audio_block_t** inputQueueArray;
    float* tempBufferL[TOTAL_BUSES];  // Buffer L para cada bus
    float* tempBufferR[TOTAL_BUSES];  // Buffer R para cada bus
    
    // Parámetros del limitador (solo bus master)
    bool limiterEnabled;
    float limiterPreGain;
    float limiterPeak;
    float limiterThreshold;
    float limiterPreGainCur = 1.0f;   // pre-gain aplicado en el bloque anterior (slew)

    // Master volume post-dynamics (solo atenuación, 0.0 a 1.0)
    float masterVolume;
    float masterVolumeCur = 1.0f;     // master volume aplicado en el bloque anterior (slew)

    // SUB (bus 3) sumado al master después del compresor y antes del limitador (matriz de ruteo: SUB al MIX)
    bool subToMaster = false;
    
    // Parámetros del compresor (solo bus master)
    bool compressorEnabled;
    bool comp_makeup_auto;  // Makeup automático
    float comp_thresh, comp_ratio, comp_atk, comp_rel, comp_makeup_gain;
    float comp_gain, comp_slope_rec, comp_gain_rec;
    float comp_atk_slo, comp_atk_slo2, comp_rel_slo, comp_ratio_mul;
    float comp_peak_gr;  // Pico de reducción de ganancia (se resetea al leer)
    float comp_mix = 1.0f;          // wet/dry
    uint8_t scChannel = 255;        // canal de sidechain (255 = OFF)
    uint8_t scStereoOffset = 0;     // offset del canal R del sidechain (0 = mono)
    float scBuf[AUDIO_BLOCK_SAMPLES];   // detector del sidechain (|x| máximo de L y R)
    bool scHpOn = false;            // HP del detector (setCompressorScHp)
    float scHpB0 = 1.0f, scHpB1 = 0.0f, scHpA1 = 0.0f, scHpA2 = 0.0f;   // b2 = b0
    float scHpZ[2][2] = {};         // estado (forma directa II transpuesta) de L y R

    // una muestra por el HP del detector; ch: 0 = L, 1 = R
    inline float scHp(float x, int ch) {
        float* z = scHpZ[ch];
        const float y = scHpB0 * x + z[0];
        z[0] = scHpB1 * x - scHpA1 * y + z[1];
        z[1] = scHpB0 * x - scHpA2 * y;
        return y;
    }
    
    // Inicializar compresor con valores por defecto
    void initCompressor() {
        comp_thresh = -12.0f;
        comp_ratio = 4.0f;
        comp_atk = 0.01f;  // 10ms
        comp_rel = 0.1f;   // 100ms
        comp_makeup_auto = true;  // AUTO por defecto
        
        comp_gain = 1.0f;
        comp_slope_rec = 0.1f;
        comp_gain_rec = 0.1f;
        comp_peak_gr = 1.0f;  // Sin reducción inicial
        
        // Calcular coeficientes iniciales
        setCompressorAttack(comp_atk);
        setCompressorRelease(comp_rel);
        setCompressorRatio(comp_ratio);
        
        // Calcular makeup automático inicial
        recalculateMakeup();
        
        // Configurar limitador más agresivo (solo protección)
        // limiterThreshold = .99f;    // 90% = -0.9dB (muy cerca del máximo)
        // limiterPeak = 0.9f;

        // Configurar limitador para llegar a 0dB
        limiterThreshold = 1.0f;    // 100% = 0dB exacto
        limiterPeak = 1.0f;
    }
    
    // Implementación simplificada de fastlog10f
    float fastlog10f(float x) {
        if (x <= 0.0f) return -100.0f;  // Evitar log de 0
        return log10f(x);
    }
    
    // Implementación simplificada de pow10f  
    float pow10f(float x) {
        return powf(10.0f, x);
    }
    
    // Recalcular makeup gain automático (basado en curva)
    void recalculateMakeup() {
        if (comp_makeup_auto) {
            // Fórmula: ganancia perdida teóricamente en el threshold
            comp_makeup_gain = __builtin_fabsf(comp_thresh - comp_thresh / comp_ratio) * 0.5f;
        }
    }
    
    // Procesar compresor en modo estéreo (con seguimiento de pico GR corregido)
    // detector: si no es null, el nivel (ya en |x|) viene del sidechain en vez del propio master.
    // Wet/dry sin buffer del seco: salida = x * (wet * ganancia + dry)
    void applyStereoCompressor(float* bufferL, float* bufferR, int numSamples, const float* detector = nullptr) {
        if (!compressorEnabled) return;
        const float wet = comp_mix;
        const float dry = 1.0f - comp_mix;

        for (int i = 0; i < numSamples; i++) {
            // Usar el máximo de ambos canales para detección (stereo link)
            float inAbs = detector ? detector[i]
                                   : fmaxf(__builtin_fabsf(bufferL[i]), __builtin_fabsf(bufferR[i]));
            
            // Detector de envolvente
            float cur_slo = ((comp_slope_rec > inAbs) ? comp_rel_slo : comp_atk_slo);
            comp_slope_rec = ((comp_slope_rec * cur_slo) + ((1.0f - cur_slo) * inAbs));
            
            // Cálculo de reducción de ganancia
            comp_gain_rec = ((comp_atk_slo2 * comp_gain_rec)
                         + (comp_ratio_mul 
                            * fmaxf(((20.0f * fastlog10f(comp_slope_rec)) - comp_thresh), 0.0f)));
            
            // Conversión a ganancia lineal + makeup
            comp_gain = pow10f(0.05f * (comp_gain_rec + comp_makeup_gain));
            
            // Seguimiento del pico de reducción (solo la parte de reducción, sin makeup)
            if (comp_gain_rec < -0.1f) {  // Solo si hay reducción > 0.1dB
                float current_gr = pow10f(0.05f * comp_gain_rec);  // Solo la reducción
                if (current_gr < comp_peak_gr) {  // Menor valor = mayor reducción
                    comp_peak_gr = current_gr;
                }
            }
            
            // Aplicar la misma ganancia a ambos canales (con el wet/dry)
            const float g = wet * comp_gain + dry;
            bufferL[i] *= g;
            bufferR[i] *= g;
        }
    }
    
     // Función de saturación tipo tanh rápida
    // inline float softLimit(float x) {
    //     if (x < -3.0f) return -1.0f;
    //     if (x > 3.0f) return 1.0f;
    //     float x2 = x * x;
    //     return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    // }

    // Clip suave SOLO del exceso: identidad hasta 0.7·threshold,
    // techo asintótico exactamente en threshold (no en 0.78 como el softLimit viejo)
    inline float clipOver(float x, float t) {
        float ax = __builtin_fabsf(x);
        float knee = 0.7f * t;
        if (ax <= knee) return x;                     // zona limpia, intacta
        float u = (ax - knee) / (t - knee);
        float y = knee + (t - knee) * (u / (1.0f + u)); // satura hacia t
        return (x < 0.0f) ? -y : y;
    }

    // Aplica limitador solo al bus master (bus 0)
//     void applyStereoLimiter(float* bufferL, float* bufferR, int numSamples) {
// #ifdef LIMITER_SOFT_MODE
//         // Modo soft: cada sample pasa directamente por softLimit (instantáneo, sin latencia)
//         // Solo actúa por encima del threshold, sin tocar el resto de la señal
//         if (!limiterEnabled) return;
//         for (int i = 0; i < numSamples; i++) {
//             float preL = bufferL[i] * limiterPreGain;
//             float preR = bufferR[i] * limiterPreGain;
//             // Escalar para que softLimit actúe exactamente en el threshold
//             float scale = 1.0f / limiterThreshold;
//             bufferL[i] = softLimit(preL * scale) * limiterThreshold;
//             bufferR[i] = softLimit(preR * scale) * limiterThreshold;
//         }
// #else
//         // Modo envolvente: attack/release (comportamiento más de compresor)
//         if (!limiterEnabled)
//         for (int i = 0; i < numSamples; i++) {
//             bufferL[i] *= limiterPreGain;
//             bufferR[i] *= limiterPreGain;
//         }
//         else
//         for (int i = 0; i < numSamples; i++) {
//             float preL = bufferL[i] * limiterPreGain;
//             float preR = bufferR[i] * limiterPreGain;
//             float currentPeak = fmaxf(__builtin_fabsf(preL), __builtin_fabsf(preR));
//             SLOPE(limiterPeak, currentPeak, LIMITER_ATTACK_RATE, LIMITER_RELEASE_RATE);
//             float gain = (limiterPeak <= limiterThreshold) ? 1.0f : limiterThreshold / limiterPeak;    
//             bufferL[i] = softLimit(preL * gain * LIMITER_OUTPUT_GAIN);
//             bufferR[i] = softLimit(preR * gain * LIMITER_OUTPUT_GAIN);
//         }
// #endif
//     }
    
    // Limitador: ataque instantáneo, release exponencial, transparente bajo el threshold
    // void applyStereoLimiter(float* bufferL, float* bufferR, int numSamples) {
    //     if (!limiterEnabled) return;   // sin limitador no se toca nada (preGain incluido)

    //     for (int i = 0; i < numSamples; i++) {
    //         float preL = bufferL[i] * limiterPreGain;
    //         float preR = bufferR[i] * limiterPreGain;

    //         float peak = fmaxf(__builtin_fabsf(preL), __builtin_fabsf(preR));

    //         // Envolvente: sube al instante, baja con el release
    //         if (peak > limiterPeak) limiterPeak = peak;
    //         else limiterPeak += (peak - limiterPeak) * LIMITER_RELEASE_RATE;

    //         float gain = (limiterPeak > limiterThreshold) ? (limiterThreshold / limiterPeak) : 1.0f;

    //         bufferL[i] = preL * gain;
    //         bufferR[i] = preR * gain;
    //     }
    // }

    void applyStereoLimiter(float* bufferL, float* bufferR, int numSamples) {
    if (!limiterEnabled) return;

    // pre-gain en rampa si ha cambiado (sin MIXER_SLEW, step = 0)
    float g = limiterPreGainCur;
    float step = 0.0f;
#ifdef MIXER_SLEW
    step = (limiterPreGain - g) / numSamples;
#else
    g = limiterPreGain;
#endif
    limiterPreGainCur = limiterPreGain;

    for (int i = 0; i < numSamples; i++) {
        g += step;
        float preL = bufferL[i] * g;
        float preR = bufferR[i] * g;

        float peak = fmaxf(__builtin_fabsf(preL), __builtin_fabsf(preR));
        if (peak > limiterPeak) limiterPeak += (peak - limiterPeak) * LIMITER_ATTACK_RATE;
        else                    limiterPeak += (peak - limiterPeak) * LIMITER_RELEASE_RATE;

        float gain = (limiterPeak > limiterThreshold) ? (limiterThreshold / limiterPeak) : 1.0f;

        bufferL[i] = clipOver(preL * gain, limiterThreshold);
        bufferR[i] = clipOver(preR * gain, limiterThreshold);
    }
}

    void int16ToFloat(const int16_t* input, float* output, int numSamples) {
        q15_t* input_nonconst = (q15_t*)input;
        arm_q15_to_float(input_nonconst, output, numSamples);
    }
    
    void floatToInt16(const float* input, int16_t* output, int numSamples) {
        float* input_nonconst = const_cast<float*>(input);
        arm_float_to_q15(input_nonconst, (q15_t*)output, numSamples);
    }
};

class FloatMixerStereo : public FloatMixerBase
{
public:
    FloatMixerStereo(unsigned char ninputs) : 
        FloatMixerBase(ninputs, inputQueueArray = (audio_block_t**)malloc(ninputs * sizeof(audio_block_t*)))
    {
        // Inicializar arrays dinámicos de parámetros de mezcla
        gainL = (float**)malloc(TOTAL_BUSES * sizeof(float*));
        gainR = (float**)malloc(TOTAL_BUSES * sizeof(float*));
        gain_values = (float**)malloc(TOTAL_BUSES * sizeof(float*));
        curL = (float**)malloc(TOTAL_BUSES * sizeof(float*));
        curR = (float**)malloc(TOTAL_BUSES * sizeof(float*));
        
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            gainL[bus] = (float*)malloc(num_inputs * sizeof(float));
            gainR[bus] = (float*)malloc(num_inputs * sizeof(float));
            gain_values[bus] = (float*)malloc(num_inputs * sizeof(float));
            curL[bus] = (float*)malloc(num_inputs * sizeof(float));
            curR[bus] = (float*)malloc(num_inputs * sizeof(float));
        }
        
        // Arrays compartidos (solo para el bus master)
        pan_values = (float*)malloc(num_inputs * sizeof(float));
        balancePartner = (int*)malloc(num_inputs * sizeof(int));
        isLeft = (bool*)malloc(num_inputs * sizeof(bool));
        
        // Sistema de medición dinámico
        // N canales + 2*TOTAL_BUSES salidas (L/R por cada bus)
        int totalPeakMeters = num_inputs + (TOTAL_BUSES * 2);
        channelPeak = (float*)malloc(totalPeakMeters * sizeof(float));
        
        // Buffers del bus de pre-escucha (se suman al master DESPUES de las dinamicas)
        previewBufL = (float*)malloc(AUDIO_BLOCK_SAMPLES * sizeof(float));
        previewBufR = (float*)malloc(AUDIO_BLOCK_SAMPLES * sizeof(float));
        previewFirst = 255;   // 255 = pre-escucha no configurada
        
        // Inicializar valores por defecto
        for (int i = 0; i < num_inputs; i++) {
            // Master bus (bus 0) con ganancia 1.0
            gain_values[0][i] = 1.0f;
            // Aux buses (1,2) con ganancia 0.0 por defecto
            for (int bus = 1; bus < TOTAL_BUSES; bus++) {
                gain_values[bus][i] = 0.0f;
            }
            
            pan_values[i] = 0.0f;  // Centro por defecto
            balancePartner[i] = -1;
            isLeft[i] = false;
            
            // Calcular ganancias iniciales para todos los buses
            for (int bus = 0; bus < TOTAL_BUSES; bus++) {
                gainL[bus][i] = gainR[bus][i] = (bus == 0) ? sqrtf(0.5f) : 0.0f;
                curL[bus][i] = gainL[bus][i];
                curR[bus][i] = gainR[bus][i];
            }
        }
        
        // Inicializar medidores de pico
        for (int i = 0; i < totalPeakMeters; i++) {
            channelPeak[i] = 0.0f;
        }
        
        // Configurar ley de paneo por defecto
        setPanLaw(0.22f);
    }
    
    ~FloatMixerStereo() {
        SAFE_RELEASE_INPUTS();
        
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            free(gainL[bus]);
            free(gainR[bus]);
            free(gain_values[bus]);
            free(curL[bus]);
            free(curR[bus]);
        }
        free(gainL);
        free(gainR);
        free(gain_values);
        free(curL);
        free(curR);
        
        free(pan_values);
        free(balancePartner);
        free(isLeft);
        free(channelPeak);
        free(previewBufL);
        free(previewBufR);
        free(inputQueueArray);
    }

    // Obtener pico de canal de entrada (índices 0 a num_inputs-1)
    float getChannelPeak(uint8_t channel) {
        if (channel >= num_inputs) return 0.0f;
        float temp = channelPeak[channel];
        channelPeak[channel] = 0.0f;
        return temp;
    }
    
    // Obtener picos de bus de salida (bus 0=master, 1=aux1, 2=aux2)
    float getBusPeakL(uint8_t bus) {
        if (bus >= TOTAL_BUSES) return 0.0f;
        int index = num_inputs + (bus * 2);
        float temp = channelPeak[index];
        channelPeak[index] = 0.0f;
        return temp;
    }
    
    float getBusPeakR(uint8_t bus) {
        if (bus >= TOTAL_BUSES) return 0.0f;
        int index = num_inputs + (bus * 2) + 1;
        float temp = channelPeak[index];
        channelPeak[index] = 0.0f;
        return temp;
    }

    // ===== PRE-ESCUCHA (PREVIEW) =====
    // Declara los dos ultimos canales como bus de pre-escucha estereo.
    // firstCh   -> se pancea duro a la izquierda (master L)
    // firstCh+1 -> se pancea duro a la derecha  (master R)
    // Estos canales NO alimentan los buses aux y se suman al master
    // despues del compresor y del limitador.
    void setPreviewChannels(uint8_t firstCh) {
        if ((unsigned int)(firstCh + 1) >= num_inputs) return;
        previewFirst = firstCh;
        setPan(firstCh,     -1.0f);   // hard left
        setPan(firstCh + 1,  1.0f);   // hard right
        setPreviewVolume(0.8f);       // margen para no saturar el master
    }
    
    // Volumen de la pista estereo de pre-escucha (0.0 a 1.0)
    void setPreviewVolume(float v) {
        if (previewFirst == 255) return;
        if (v > 1.0f) v = 1.0f;
        else if (v < 0.0f) v = 0.0f;
        previewVolume = v;
        setGain(previewFirst,     0, v);
        setGain(previewFirst + 1, 0, v);
    }
    
    float getPreviewVolume() { return previewVolume; }
    bool  isPreviewConfigured() { return previewFirst != 255; }

    // SUB (bus 3) al master: se suma tras el compresor (no lo dispara) y antes del limitador
    void setSubToMaster(bool on) { subToMaster = on; }
    bool getSubToMaster() const { return subToMaster; }
    
    // Numero de pistas "reales", sin contar los canales de pre-escucha
    uint8_t getTrackCount() {
        return (previewFirst == 255) ? num_inputs : previewFirst;
    }

    // Método principal de procesamiento de audio (optimizado)
    virtual void update(void) {
        audio_block_t *in;
        audio_block_t *outputs[TOTAL_OUTPUTS] = {nullptr};
        bool processedAny = false;
        
        // Limpiar todos los buffers temporales
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            memset(tempBufferL[bus], 0, AUDIO_BLOCK_SAMPLES * sizeof(float));
            memset(tempBufferR[bus], 0, AUDIO_BLOCK_SAMPLES * sizeof(float));
        }
        memset(previewBufL, 0, AUDIO_BLOCK_SAMPLES * sizeof(float));
        memset(previewBufR, 0, AUDIO_BLOCK_SAMPLES * sizeof(float));
        const bool scOn = compressorEnabled && scChannel < num_inputs;
        const unsigned int scR = scStereoOffset ? scChannel + scStereoOffset : 255;
        if (scOn) memset(scBuf, 0, AUDIO_BLOCK_SAMPLES * sizeof(float));

        // BUCLE ÚNICO: Procesar todos los canales de entrada
        for (unsigned int channel = 0; channel < num_inputs; channel++) {
            in = receiveReadOnly(channel);
            if (in == NULL) continue;   // sin conexión o sin audio
            
            // pre-escucha: solo su bus (bus 0 de sus ganancias), se guarda aparte porque se suma
            // al master DESPUES del compresor (no lo dispara)
            const bool preview = (channel >= previewFirst);
            const int numBuses = preview ? 1 : TOTAL_BUSES;
            
            // todo a 0 (y sin rampa pendiente): ni conversión ni vúmetro
            bool silent = true;
            for (int bus = 0; bus < numBuses; bus++) {
                if (gainL[bus][channel] != 0.0f || curL[bus][channel] != 0.0f
                    || gainR[bus][channel] != 0.0f || curR[bus][channel] != 0.0f) {
                    silent = false;
                    break;
                }
            }
            // el sidechain lee la entrada pre-fader: aunque su fader esté a 0, ese canal se convierte igual
            const bool scCh = !preview && scOn && (channel == scChannel || channel == scR);
            if (silent && !scCh) {
                release(in);
                continue;
            }

            processedAny = true;
            float tempFloat[AUDIO_BLOCK_SAMPLES];
            int16ToFloat(in->data, tempFloat, AUDIO_BLOCK_SAMPLES);
            release(in);

            if (scCh) {
                const int z = (channel == scChannel) ? 0 : 1;
                for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
                    const float v = __builtin_fabsf(scHpOn ? scHp(tempFloat[i], z) : tempFloat[i]);
                    if (v > scBuf[i]) scBuf[i] = v;
                }
            }
            if (silent) continue;
            
            // pico de entrada
            float peak = channelPeak[channel];
            for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
                float v = __builtin_fabsf(tempFloat[i]);
                if (v > peak) peak = v;
            }
            channelPeak[channel] = peak;
            
            // mezcla por bus y lado; los que están a 0 (sin rampa pendiente) se saltan
            for (int bus = 0; bus < numBuses; bus++) {
                float* dstL = preview ? previewBufL : tempBufferL[bus];
                float* dstR = preview ? previewBufR : tempBufferR[bus];
                const float tL = gainL[bus][channel];
                const float tR = gainR[bus][channel];
                if (tL != 0.0f || curL[bus][channel] != 0.0f) mixGain(dstL, tempFloat, curL[bus][channel], tL);
                if (tR != 0.0f || curR[bus][channel] != 0.0f) mixGain(dstR, tempFloat, curR[bus][channel], tR);
            }
        }
        
        if (!processedAny) return;
        
        // BUCLE SEPARADO: Procesar picos de salida y generar outputs
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            int peakIndexL = num_inputs + (bus * 2);
            int peakIndexR = num_inputs + (bus * 2) + 1;
            
            // Medir picos de salida del bus
            for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
                float peakL = __builtin_fabsf(tempBufferL[bus][i]);
                if (peakL > channelPeak[peakIndexL]) channelPeak[peakIndexL] = peakL;
                
                float peakR = __builtin_fabsf(tempBufferR[bus][i]);
                if (peakR > channelPeak[peakIndexR]) channelPeak[peakIndexR] = peakR;
            }
            
            // Aplicar procesamiento dinámico solo al bus master (bus 0)
            if (bus == 0) {
                // Primero compresor, después limitador
                if (compressorEnabled) {
                    // sidechain del sub-mix: el bus ya está sumado (el bucle de canales ha terminado)
                    const bool scSub = scChannel == SC_SUBMIX;
                    // detector desde el sub-mix, o desde el propio master si lleva HP (sin HP, lo calcula el compresor)
                    const bool scSelf = !scOn && !scSub && scHpOn;
                    if (scSub || scSelf) {
                        const float* srcL = scSub ? tempBufferL[SUBMIX_BUS] : tempBufferL[bus];
                        const float* srcR = scSub ? tempBufferR[SUBMIX_BUS] : tempBufferR[bus];
                        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
                            const float l = scHpOn ? scHp(srcL[i], 0) : srcL[i];
                            const float r = scHpOn ? scHp(srcR[i], 1) : srcR[i];
                            scBuf[i] = fmaxf(__builtin_fabsf(l), __builtin_fabsf(r));
                        }
                    }
                    applyStereoCompressor(tempBufferL[bus], tempBufferR[bus], AUDIO_BLOCK_SAMPLES,
                                          (scOn || scSub || scSelf) ? scBuf : nullptr);
                }

                // SUB al master: después del compresor (no lo dispara), antes del limitador y del master volume.
                // El bus 3 ya está mezclado: el bucle de canales ha terminado
                if (subToMaster) {
                    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
                        tempBufferL[bus][i] += tempBufferL[3][i];
                        tempBufferR[bus][i] += tempBufferR[3][i];
                    }
                }

                // Pre-escucha: entra después del compresor (no lo dispara)
                // pero antes del limitador (que sí la protege del clipping)
                if (previewFirst != 255) {
                    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
                        tempBufferL[bus][i] += previewBufL[i];
                        tempBufferR[bus][i] += previewBufR[i];
                    }
                }

                if (limiterEnabled) {
                    applyStereoLimiter(tempBufferL[bus], tempBufferR[bus], AUDIO_BLOCK_SAMPLES);
                }

                // Sumar la pre-escucha DESPUES de las dinamicas:
                // no dispara el compresor ni el limitador, pero si obedece
                // al master volume.
                // if (previewFirst != 255) {
                //     for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
                //         tempBufferL[bus][i] += previewBufL[i];
                //         tempBufferR[bus][i] += previewBufR[i];
                //     }
                // }

                // Master volume post-dynamics (solo atenuación)
                scaleGain(tempBufferL[bus], tempBufferR[bus], masterVolumeCur, masterVolume);
            }

            // Generar bloques de salida
            int outIndexL = bus * 2;
            int outIndexR = bus * 2 + 1;
            
            outputs[outIndexL] = allocate();
            if (outputs[outIndexL] != NULL) {
                floatToInt16(tempBufferL[bus], outputs[outIndexL]->data, AUDIO_BLOCK_SAMPLES);
                transmit(outputs[outIndexL], outIndexL);
                release(outputs[outIndexL]);
            }
            
            outputs[outIndexR] = allocate();
            if (outputs[outIndexR] != NULL) {
                floatToInt16(tempBufferR[bus], outputs[outIndexR]->data, AUDIO_BLOCK_SAMPLES);
                transmit(outputs[outIndexR], outIndexR);
                release(outputs[outIndexR]);
            }
        }
    }
    
    // ===== MÉTODOS DE CONTROL =====
    
    // Establecer ganancia para un canal en un bus específico
    void setGain(unsigned int channel, uint8_t bus, float newGain) {
        if (channel >= num_inputs || bus >= TOTAL_BUSES) return;
        if (newGain > MAX_FLOAT_GAIN) newGain = MAX_FLOAT_GAIN;
        else if (newGain < 0.0f) newGain = 0.0f;
        
        gain_values[bus][channel] = newGain;
        updateGainAndPan(channel, bus);
    }
    
#ifdef TEST_SYSEX
    // lectura para el test por SysEx (routingMatrix.h, comando WIRING)
    float tsxGain(unsigned int channel, uint8_t bus) const { return gain_values[bus][channel]; }
#endif

    // Establecer ganancia master (bus 0)
    void setGain(unsigned int channel, float newGain) {
        setGain(channel, 0, newGain);
    }
    
    // Establecer ganancia aux 1 (bus 1)
    void setGainAux1(unsigned int channel, float newGain) {
        setGain(channel, 1, newGain);
    }
    
    // Establecer ganancia aux 2 (bus 2)
    void setGainAux2(unsigned int channel, float newGain) {
        setGain(channel, 2, newGain);
    }
    
    // Establecer paneo (afecta a todos los buses)
    void setPan(unsigned int channel, float newPan) {
        if (channel >= num_inputs) return;
        if (newPan > MAX_PAN) newPan = MAX_PAN;
        else if (newPan < -MAX_PAN) newPan = -MAX_PAN;
        
        if (balancePartner[channel] >= 0) {
            int partner = balancePartner[channel];
            balancePartner[channel] = -1;
            balancePartner[partner] = -1;
        }
        
        pan_values[channel] = newPan;
        
        // Actualizar paneo en todos los buses
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            updateGainAndPan(channel, bus);
        }
    }
    
    // Establecer balance (afecta a todos los buses)
    void setBalance(unsigned int chLeft, unsigned int chRight, float bal) {
        if (chLeft >= num_inputs || chRight >= num_inputs) return;
        if (bal > MAX_PAN) bal = MAX_PAN;
        else if (bal < -MAX_PAN) bal = -MAX_PAN;
        
        if (balancePartner[chLeft] < 0 && balancePartner[chRight] < 0) {
            balancePartner[chLeft] = chRight;
            balancePartner[chRight] = chLeft;
            isLeft[chLeft] = true;
            isLeft[chRight] = false;
        }
        
        pan_values[chLeft] = bal;
        pan_values[chRight] = -bal;
        
        // Actualizar balance en todos los buses
        for (int bus = 0; bus < TOTAL_BUSES; bus++) {
            updateGainAndPan(chLeft, bus);
            updateGainAndPan(chRight, bus);
        }
    }
    
    void setBalance(unsigned int chLeft, float bal) {
        setBalance(chLeft, chLeft + 1, bal);
    }
    
    // Establecer ley de paneo (solo tiene efecto con PAN_LAW_MODE)
    void setPanLaw(float law) {
        panLaw = law;
        normalise = 1.0f / (1.0f / panLaw + 1.0f);
        normalise = (normalise + 1.0f) / normalise;
        for (unsigned int i = 0; i < num_inputs; i++) {
            for (int bus = 0; bus < TOTAL_BUSES; bus++) {
                updateGainAndPan(i, bus);
            }
        }
    }
    
    // Métodos de conveniencia para el compresor
    // void enableCompressor(bool enable = true) { setCompressor(enable); }
    // void compressorThreshold(float thresh) { setCompressorThreshold(thresh); }
    // void compressorRatio(float ratio) { setCompressorRatio(ratio); }
    // void compressorAttack(float attack) { setCompressorAttack(attack); }
    // void compressorRelease(float release) { setCompressorRelease(release); }
    // void compressorMakeup(float makeup) { setCompressorMakeup(makeup); }
    // void compressorAutoMakeup(bool enable = true) { setCompressorAutoMakeup(enable); }
    
    // Obtener métricas del compresor para GUI
    // float getCompressorGR() { return getCompressorGainReduction(); }  // En dB
    bool isCompressorActive() { return compressorEnabled && (__builtin_fabsf(getCompressorGainReduction()) > 0.1f); }  
    float getCompressorMakeup() { return comp_makeup_gain; }  // Makeup actual (auto o manual)
    bool isCompressorAutoMakeup() { return comp_makeup_auto; }
    
    // Métodos de conveniencia
    void gain(unsigned int channel, float g) { setGain(channel, g); }
    void gainAux1(unsigned int channel, float g) { setGainAux1(channel, g); }
    void gainAux2(unsigned int channel, float g) { setGainAux2(channel, g); }
    void pan(unsigned int channel, float p) { setPan(channel, p); }
    void balance(unsigned int chLeft, unsigned int chRight, float b) { setBalance(chLeft, chRight, b); }
    void balance(unsigned int chLeft, float b) { setBalance(chLeft, b); }
    
    uint8_t getChannels(void) { return num_inputs; }
    uint8_t getBuses(void) { return TOTAL_BUSES; }

private:
    float panLaw;
    float normalise;
    float* channelPeak;  // Array dinámico de medidores
    
    // Bus de pre-escucha (preview)
    float* previewBufL;
    float* previewBufR;
    uint8_t previewFirst;   // indice del canal L de preview; 255 = desactivada
    float previewVolume = 0.8f;
    
    // Arrays 2D para parámetros por bus
    float** gainL;        // [bus][channel]
    float** gainR;        // [bus][channel] 
    float** gain_values;  // [bus][channel]
    float** curL;         // [bus][channel] ganancia aplicada en el bloque anterior (slew)
    float** curR;         // [bus][channel]
    
    // Arrays compartidos (solo para master)
    float* pan_values;
    int* balancePartner;
    bool* isLeft;
    
    // Actualizar ganancias para un canal en un bus específico
    void updateGainAndPan(unsigned int channel, uint8_t bus) {
        if (channel >= num_inputs || bus >= TOTAL_BUSES) return;
        
        float p = pan_values[channel];
        float g = gain_values[bus][channel];
        float pgL, pgR;
        
#ifdef PAN_LINEAR_MODE
        // Lineal: centro = ganancia plena, atenúa el canal contrario
        if (p < 0.0f) {
            pgL = g;
            pgR = g * (1.0f + p);
        } else if (p > 0.0f) {
            pgL = g * (1.0f - p);
            pgR = g;
        } else {
            pgL = pgR = g;
        }
#else
        // PAN_LAW clásico con normalización
        pgL = 1.0f / (-2.0f / (panLaw * (p - 1.0f) + EPSILON) + 1.0f); 
        pgL = g * normalise * pgL / (pgL + 1.0f);
        pgR = 1.0f / (2.0f / (panLaw * (p + 1.0f) + EPSILON) + 1.0f); 
        pgR = g * normalise * pgR / (pgR + 1.0f);
#endif
        
        // Aplicar según modo paneo o balance
        if (balancePartner[channel] < 0 || isLeft[channel]) {
            gainL[bus][channel] = pgL;
            
            if (balancePartner[channel] < 0) {
                gainR[bus][channel] = pgR;
            } else {
                gainR[bus][channel] = 0.0f;
                int partner = balancePartner[channel];
                gainL[bus][partner] = 0.0f;
                gainR[bus][partner] = pgR;
                gain_values[bus][partner] = g;
            }
        }
    }
};

#endif // FLOATMIXERSTEREO_H_