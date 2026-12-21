/* Audio Library for Teensy 3.X - DC Generator with Exponential Curves
 * Based on original AudioSynthWaveformDc by Paul Stoffregen
 * Extended to include smooth exponential transitions
 */

#ifndef synth_dc_exp_h_
#define synth_dc_exp_h_
#include <Arduino.h>
#include <Audio.h>
#include "synth_dc.h"  // Include original DC synth

class AudioSynthWaveformDcExp : public AudioSynthWaveformDc
{
public:
    AudioSynthWaveformDcExp() : AudioSynthWaveformDc(),
        exp_state(0),
        exp_start_magnitude(0),
        exp_target(0),
        exp_total_samples(0),
        exp_current_sample(0),
        exp_current_magnitude(0) {}

    ~AudioSynthWaveformDcExp() {
        AUDIOSTREAM_DESCTRUCTOR;
        SAFE_RELEASE_INPUTS();
    }

    // --- IMPORTANT: do NOT "using AudioSynthWaveformDc::amplitude".
    // Every entry point must go through here, otherwise the parent acts on a
    // magnitude that is frozen at whatever it was before our ramp started.

    // Immediate jump
    void amplitude(float n) {
        AudioSynthWaveformDc::amplitude(n);   // parent: magnitude = n, state = 0
        exp_state = 0;                        // ...and our ramp stops overriding it
    }

    // Linear transition (parent's algorithm)
    void amplitude(float n, float milliseconds) {
        syncParent();                                    // parent's magnitude := live value
        AudioSynthWaveformDc::amplitude(n, milliseconds);
    }

    // Exponential transition
    void amplitude(float n, float milliseconds, bool exp) {
        if (!exp || milliseconds <= 0.0f) {
            amplitude(n, milliseconds);
            return;
        }

        if (n > 1.0f) n = 1.0f;
        else if (n < -1.0f) n = -1.0f;

        int32_t c = (int32_t)(milliseconds * (AUDIO_SAMPLE_RATE_EXACT / 1000.0f));
        if (c == 0) { amplitude(n); return; }

        int32_t t = (int32_t)(n * 2147418112.0f);

        __disable_irq();
        int32_t from = currentMagnitude();   // live value, even mid-ramp
        if (t == from) { __enable_irq(); return; }
        exp_target            = t;
        exp_start_magnitude   = from;
        exp_current_magnitude = from;
        exp_total_samples     = c;
        exp_current_sample    = 0;
        exp_state             = 1;
        __enable_irq();
    }

    virtual void update(void);

private:
    uint8_t  exp_state;             // 0 = parent controls output, 1 = our exp ramp
    int32_t  exp_start_magnitude;
    int32_t  exp_target;
    int32_t  exp_total_samples;
    int32_t  exp_current_sample;
    int32_t  exp_current_magnitude; // live output value while transitioning

    int32_t fastExp(float x);

    // Parent's magnitude is private: recover it through read()
    int32_t getMagnitude() {
        return (int32_t)(read() * 2147418112.0f);
    }

    // Real current value: the parent's is frozen while our ramp runs
    int32_t currentMagnitude() {
        return (exp_state == 1) ? exp_current_magnitude : getMagnitude();
    }

    void setMagnitude(int32_t mag) {
        AudioSynthWaveformDc::amplitude((float)mag / 2147418112.0f);
    }

    // Hand the live value back to the parent and stand down
    void syncParent() {
        if (exp_state == 0) return;
        setMagnitude(exp_current_magnitude);
        exp_state = 0;
    }
};

#endif