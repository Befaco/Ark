#pragma once
// -------------------------------------------------------
// AudioSynthAnalogSnare
// Own code, inspired by the snare drums of Mutable Instruments Plaits (Emilie Gillet)
// for the Teensy Audio Library
// -------------------------------------------------------
// Body: two sine oscillators at f0 and f0*1.47 (snare drum modal frequencies)
// Noise: white noise through SVF bandpass (snare wires)
// Exponential decay envelopes + pitch envelope
// -------------------------------------------------------

#include <Arduino.h>
#include <AudioStream.h>
#include <arm_math.h>

class AudioSynthAnalogSnare : public AudioStream
{
public:
    AudioSynthAnalogSnare() : AudioStream(0, NULL)
    {
        phase1_ = 0.0f;
        phase2_ = 0.0f;
        baseFreq_ = 180.0f;
        tone_ = 0.5f;
        snappy_ = 0.5f;
        bodyDecay_ = 0.9997f;
        noiseDecay_ = 0.9994f;
        pitchEnvAmount_ = 0.5f;
        pitchEnvDecay_ = 0.9985f;
        svfF_ = 0.15f;
        bodyEnv_ = 0.0f;
        noiseEnv_ = 0.0f;
        pitchEnv_ = 0.0f;
        svfLp_ = 0.0f;
        svfBp_ = 0.0f;
        noiseState_ = 12345;
    }

    ~AudioSynthAnalogSnare() { AUDIOSTREAM_DESCTRUCTOR; };

    void noteOn(float accent = 1.0f)
    {
        // __disable_irq();
        bodyEnv_ = accent;
        noiseEnv_ = accent;
        pitchEnv_ = accent;
        phase1_ = 0.0f;
        phase2_ = 0.0f;
        svfLp_ = 0.0f;
        svfBp_ = 0.0f;
        // __enable_irq();
    }

    void frequency(float hz)       { baseFreq_ = hz; }
    void setTone(float t)          { tone_ = t; }            // 0.0 - 1.0
    void setSnappy(float s)        { snappy_ = s; }          // 0.0 - 1.0
    void setBodyDecay(float d)     { bodyDecay_ = d; }       // per-sample coefficient
    void setNoiseDecay(float d)    { noiseDecay_ = d; }      // per-sample coefficient
    void setPitchEnvAmount(float a){ pitchEnvAmount_ = a; }  // 0.0 - 1.0
    void setPitchEnvDecay(float d) { pitchEnvDecay_ = d; }   // per-sample coefficient

    // noise filter cutoff: pass frequency in Hz, se precomputa el coeficiente
    void setNoiseFilterFreq(float fc)
    {
        fc = constrain(fc, 100.0f, 18000.0f);
        svfF_ = 2.0f * arm_sin_f32(PI * fc / AUDIO_SAMPLE_RATE_EXACT);
    }

    virtual void update(void) override
    {
        audio_block_t *block = allocate();
        if (!block) return;

        // si no hay envolvente activa, bloque silencioso
        if (bodyEnv_ < 0.0001f && noiseEnv_ < 0.0001f) {
            memset(block->data, 0, AUDIO_BLOCK_SAMPLES * 2);
            transmit(block);
            release(block);
            return;
        }

        // variables locales para rendimiento
        float ph1    = phase1_;
        float ph2    = phase2_;
        float bEnv   = bodyEnv_;
        float nEnv   = noiseEnv_;
        float pEnv   = pitchEnv_;
        float lp     = svfLp_;
        float bp     = svfBp_;
        uint32_t ns   = noiseState_;

        const float invSr       = 1.0f / AUDIO_SAMPLE_RATE_EXACT;
        const float twoPi       = 6.283185307f;
        const float svfF        = svfF_;
        const float svfQ        = 0.5f;
        const float bDecay      = bodyDecay_;
        const float nDecay      = noiseDecay_;
        const float pDecay      = pitchEnvDecay_;
        const float freq        = baseFreq_;

        // precomputed constants for the loop
        const float pitchScale  = pitchEnvAmount_ * 4.0f;
        const float gain1       = 1.0f - tone_ * 0.6f;
        const float gain2       = tone_;
        const float snappyGain  = snappy_ * 2.0f;

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
        {
            // --- Pitch envelope ---
            float freqMod = 1.0f + pEnv * pitchScale;
            pEnv *= pDecay;

            float f1 = freq * freqMod;
            float f2 = f1 * 1.47f;

            // --- Phase accumulators ---
            ph1 += f1 * invSr;
            if (ph1 >= 1.0f) ph1 -= 1.0f;
            ph2 += f2 * invSr;
            if (ph2 >= 1.0f) ph2 -= 1.0f;

            // --- Body: dos osciladores sinusoidales ---
            float osc1 = arm_sin_f32(ph1 * twoPi);
            float osc2 = arm_sin_f32(ph2 * twoPi);
            float body = osc1 * gain1 + osc2 * gain2;
            body *= bEnv;
            bEnv *= bDecay;

            // --- Noise: xorshift32 ---
            ns ^= ns << 13;
            ns ^= ns >> 17;
            ns ^= ns << 5;
            float noise = (float)(int32_t)ns * (1.0f / 2147483648.0f);

            // --- SVF bandpass en el ruido (snare wires) ---
            lp += svfF * bp;
            float hp = noise - lp - svfQ * bp;
            bp += svfF * hp;

            float filtNoise = bp * nEnv * snappyGain;
            nEnv *= nDecay;

            // --- Mix y soft clip ---
            float out = body + filtNoise;

            // soft clip cúbico
            if (out > 1.5f) out = 1.0f;
            else if (out < -1.5f) out = -1.0f;
            else out = out - (out * out * out) / 6.75f;

            block->data[i] = (int16_t)(out * 32000.0f);
        }

        phase1_     = ph1;
        phase2_     = ph2;
        bodyEnv_    = bEnv;
        noiseEnv_   = nEnv;
        pitchEnv_   = pEnv;
        svfLp_      = lp;
        svfBp_      = bp;
        noiseState_ = ns;

        transmit(block);
        release(block);
    }

private:
    float phase1_, phase2_;
    float baseFreq_;
    float tone_;
    float snappy_;
    float bodyDecay_, noiseDecay_;
    float pitchEnvAmount_;
    float pitchEnvDecay_;
    float svfF_;

    float bodyEnv_, noiseEnv_, pitchEnv_;
    float svfLp_, svfBp_;
    uint32_t noiseState_;
};