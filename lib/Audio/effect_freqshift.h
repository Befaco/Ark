/* AudioEffectFreqShift (ARK)
 *
 * Frequency shifter: adds the same number of Hz to every frequency of the input.
 *  - Hilbert transform with two chains of 4 allpass sections (Olli Niemitalo's
 *    polyphase IIR coefficients): I and Q, 90 degrees apart over the audio band.
 *  - Quadrature oscillator from the 257-point sine table (linear interpolation).
 *  - out = I*cos + Q*sin: shift up with a positive frequency, down with a negative one.
 *  - Feedback (output back to the input) and dry/wet mix inside the object,
 *    so the FX needs no extra mixers.
 *
 * 1 input, 1 output. Float math, ~150 bytes of state, no buffers.
 */

#ifndef effect_freqshift_h_
#define effect_freqshift_h_

#include <Arduino.h>
#include <AudioStream.h>

class AudioEffectFreqShift : public AudioStream
{
public:
    AudioEffectFreqShift() : AudioStream(1, inputQueueArray) {}
    ~AudioEffectFreqShift() { AUDIOSTREAM_DESCTRUCTOR; SAFE_RELEASE_INPUTS(); }

    // Hz, signed: > 0 shifts up, < 0 shifts down
    void frequency(float hz) {
        if (hz > 10000.0f) hz = 10000.0f;
        else if (hz < -10000.0f) hz = -10000.0f;
        phaseInc = (int32_t)(hz * (4294967296.0f / AUDIO_SAMPLE_RATE_EXACT));
    }

    // 0.0 .. 0.98
    void feedback(float f) {
        if (f < 0.0f) f = 0.0f;
        else if (f > 0.98f) f = 0.98f;
        fb = f;
    }

    // 0.0 = dry, 1.0 = wet
    void mix(float m) {
        if (m < 0.0f) m = 0.0f;
        else if (m > 1.0f) m = 1.0f;
        wet = m;
        dry = 1.0f - m;
    }

    virtual void update(void);

private:
    audio_block_t *inputQueueArray[1];

    volatile int32_t phaseInc = 0;
    int32_t curInc = 0;     // phaseInc reached at the end of the last block (slew over one block)
    uint32_t phase = 0;
    float fb = 0.0f;
    float wet = 1.0f, dry = 0.0f;
    float lastOut = 0.0f;

    // 4 allpass sections per chain, each x[n-1], x[n-2], y[n-1], y[n-2]
    float chainA[16] = {0}, chainB[16] = {0};
    float delayA = 0.0f; // path A is delayed by one sample
};

#endif
