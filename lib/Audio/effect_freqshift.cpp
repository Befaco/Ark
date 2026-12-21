/* AudioEffectFreqShift (ARK) - see effect_freqshift.h */

#include "effect_freqshift.h"

extern const int16_t AudioWaveformSine[257];

// Olli Niemitalo's 90-degree phase difference network, squared coefficients (a^2)
static const float coefA[4] = {
    0.6923878f * 0.6923878f,
    0.9360654322959f * 0.9360654322959f,
    0.9882295226860f * 0.9882295226860f,
    0.9987488452737f * 0.9987488452737f
};
static const float coefB[4] = {
    0.4021921162426f * 0.4021921162426f,
    0.8561710882420f * 0.8561710882420f,
    0.9722909545651f * 0.9722909545651f,
    0.9952884791278f * 0.9952884791278f
};

// y[n] = a^2 * (x[n] + y[n-2]) - x[n-2]
static inline float allpassChain(float x, const float *c, float *s)
{
    for (int k = 0; k < 4; k++, s += 4)
    {
        const float y = c[k] * (x + s[3]) - s[1];
        s[1] = s[0]; s[0] = x;
        s[3] = s[2]; s[2] = y;
        x = y;
    }
    return x;
}

// sine table lookup, phase 0..2^32 = one cycle, result -1..1
static inline float sineLookup(uint32_t ph)
{
    const uint32_t i = ph >> 24;
    const int32_t frac = (ph >> 8) & 0xFFFF;
    const int32_t v1 = AudioWaveformSine[i];
    const int32_t v2 = AudioWaveformSine[i + 1];
    return (float)(v1 * 65536 + (v2 - v1) * frac) * (1.0f / (32767.0f * 65536.0f));
}

void AudioEffectFreqShift::update(void)
{
    audio_block_t *block = receiveWritable(0);
    if (!block) return;

    // slew: a new SHIFT is reached with a linear ramp over this block (64 samples)
    const int32_t target = phaseInc;
    int32_t inc = curInc;
    const int32_t step = (target - inc) / AUDIO_BLOCK_SAMPLES;   // 0 if SHIFT did not change
    const float f = fb, w = wet, d = dry;
    float last = lastOut;
    uint32_t ph = phase;
    int16_t *p = block->data;

    for (int n = 0; n < AUDIO_BLOCK_SAMPLES; n++)
    {
        const float in = p[n] * (1.0f / 32768.0f);
        const float x = in + f * last + 1e-18f; // the offset avoids denormals in silence

        const float a = allpassChain(x, coefA, chainA);
        const float I = delayA;
        delayA = a;
        const float Q = allpassChain(x, coefB, chainB);

        const float out = I * sineLookup(ph + 0x40000000u) + Q * sineLookup(ph);
        inc += step;
        ph += (uint32_t)inc;
        last = out;

        int32_t s = (int32_t)((d * in + w * out) * 32767.0f);
        if (s > 32767) s = 32767;
        else if (s < -32768) s = -32768;
        p[n] = s;
    }

    phase = ph;
    curInc = target;   // drops the rounding remainder of step
    lastOut = last;
    transmit(block);
    release(block);
}
