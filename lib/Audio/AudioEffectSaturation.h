/* AudioEffectSaturation
 * 
 * Analog-modeled saturation/distortion for Teensy Audio Library.
 * Inspired by SoundToys Decapitator's multi-style approach.
 * 
 * 5 saturation styles modeling different analog circuits:
 *   0 - Tube A:     Soft symmetric tanh saturation (warm, even harmonics)
 *   1 - Tape:       Asymmetric soft clip with gentle compression
 *   2 - Transistor: Hard clip with cubic softening (aggressive, odd harmonics)
 *   3 - Distort:    Diode-style asymmetric hard clip (harsh, even+odd harmonics)
 *   4 - Destroy:    Rectify + triangle wavefolder (extreme)
 * 
 * Uses float math (Teensy 4.x FPU). ~2-3% CPU per instance.
 */

#ifndef effect_saturation_h_
#define effect_saturation_h_

#include <Arduino.h>
#include <AudioStream.h>
#include <arm_math.h>

class AudioEffectSaturation : public AudioStream
{
public:
    AudioEffectSaturation() : AudioStream(1, inputQueueArray) {
        drive = 1.0f;
        style = 0;
        outputGain = 1.0f;
    }

    ~AudioEffectSaturation() { AUDIOSTREAM_DESCTRUCTOR; SAFE_RELEASE_INPUTS(); };

    // drive: 1.0 = unity, up to ~60.0 for extreme
    void setDrive(float d) {
        drive = d;
    }

    // style: 0-4
    void setStyle(uint8_t s) {
        if (s > 4) s = 4;
        style = s;
    }

    // compensate output level (auto-gain or manual)
    void setOutputGain(float g) {
        outputGain = g;
    }

    virtual void update(void) {
        audio_block_t *block = receiveWritable(0);
        if (!block) return;

        // Process based on style
        switch (style) {
            case 0: processTubeA(block);      break;
            case 1: processTape(block);       break;
            case 2: processTransistor(block); break;
            case 3: processTubeB(block);      break;
            case 4: processRectify(block);    break;
            default: processTubeA(block);     break;
        }

        transmit(block);
        release(block);
    }

private:
    audio_block_t *inputQueueArray[1];
    float drive;
    float outputGain;
    uint8_t style;

    // DC blocker state (per-instance)
    float dcX1 = 0.0f, dcY1 = 0.0f;

    // Soft asymmetry state for tape emulation
    float tapeState = 0.0f;

    // --- Helper functions ---

    // Fast tanh approximation (Pade, good for saturation)
    static inline float fastTanh(float x) {
        if (x < -3.0f) return -1.0f;
        if (x >  3.0f) return  1.0f;
        float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // DC blocker: removes DC offset introduced by asymmetric saturation
    inline float dcBlock(float in) {
        // y[n] = x[n] - x[n-1] + R * y[n-1], R = 0.995
        float out = in - dcX1 + 0.995f * dcY1;
        dcX1 = in;
        dcY1 = out;
        return out;
    }

    // Soft clip helper
    static inline float softClip(float x) {
        if (x > 1.0f) return 2.0f / 3.0f;
        if (x < -1.0f) return -2.0f / 3.0f;
        return x - (x * x * x) / 3.0f;
    }

    // --- Style 0: Tube A (warm symmetric tanh) ---
    void processTubeA(audio_block_t *block) {
        // Auto-gain compensation: as drive increases, output drops
        float comp = outputGain / fastTanh(drive);
        if (comp > 4.0f) comp = 4.0f;

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float x = block->data[i] / 32768.0f;
            x *= drive;
            
            // Warm bias: slight even harmonic emphasis
            x = fastTanh(x + 0.1f * x * x) ;
            x *= comp;
            
            x = dcBlock(x);
            
            // Clamp and convert back
            if (x > 0.999f) x = 0.999f;
            if (x < -0.999f) x = -0.999f;
            block->data[i] = (int16_t)(x * 32767.0f);
        }
    }

    // --- Style 1: Tape (asymmetric compression + saturation) ---
    void processTape(audio_block_t *block) {
        float comp = outputGain * 1.2f / (0.5f + 0.5f * fastTanh(drive * 0.5f));
        if (comp > 4.0f) comp = 4.0f;

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float x = block->data[i] / 32768.0f;
            x *= drive;

            // Tape-style: positive peaks compress more than negative
            // Models magnetic hysteresis loosely
            float sign = (x >= 0.0f) ? 1.0f : -1.0f;
            float absx = fabsf(x);
            
            // Asymmetric: positive side saturates earlier
            float pos_sat = fastTanh(absx * 1.2f);
            float neg_sat = fastTanh(absx * 0.9f);
            x = (sign >= 0.0f) ? pos_sat : -neg_sat;

            // Gentle one-pole LP for "head bump" warmth
            tapeState += 0.15f * (x - tapeState);
            x = x * 0.7f + tapeState * 0.3f;

            x *= comp;
            x = dcBlock(x);

            if (x > 0.999f) x = 0.999f;
            if (x < -0.999f) x = -0.999f;
            block->data[i] = (int16_t)(x * 32767.0f);
        }
    }

    // --- Style 2: Transistor (hard clip, aggressive odd harmonics) ---
    void processTransistor(audio_block_t *block) {
        float comp = outputGain * 0.9f;

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float x = block->data[i] / 32768.0f;
            x *= drive;

            // Cubic soft clip transitioning to hard clip
            if (x > 0.0f) {
                if (x < 0.5f) {
                    x = 2.0f * x;  // linear region
                } else if (x < 1.0f) {
                    // Quadratic knee
                    float t = 2.0f * x - 1.0f;
                    x = 1.0f - t * t * 0.5f;
                } else {
                    x = 1.0f;
                }
            } else {
                float ax = -x;
                if (ax < 0.5f) {
                    x = -2.0f * ax;
                } else if (ax < 1.0f) {
                    float t = 2.0f * ax - 1.0f;
                    x = -(1.0f - t * t * 0.5f);
                } else {
                    x = -1.0f;
                }
            }

            x *= comp;

            if (x > 0.999f) x = 0.999f;
            if (x < -0.999f) x = -0.999f;
            block->data[i] = (int16_t)(x * 32767.0f);
        }
    }

    // --- Style 3: DISTORT (diode-style asymmetric hard clip) ---
    // Hard clip with different thresholds per side (+0.5 / -1.0): odd and even harmonics,
    // clearly harsher than CRUNCH. Output level matched to the other styles.
    void processTubeB(audio_block_t *block) {
        const float pre = drive * 2.0f;
        const float comp = outputGain * 1.2f;

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float x = block->data[i] * (pre / 32768.0f);

            if (x > 0.5f) x = 0.5f;
            else if (x < -1.0f) x = -1.0f;

            x *= comp;
            x = dcBlock(x);

            if (x > 0.999f) x = 0.999f;
            if (x < -0.999f) x = -0.999f;
            block->data[i] = (int16_t)(x * 32767.0f);
        }
    }

    // --- Style 4: DESTROY (rectify + triangle wavefolder) ---
    // The signal (plus a rectified part) is folded back every time it passes +-1:
    // more drive = more folds = more harmonics (it does not converge to a square wave).
    // The folder output is always +-1, so no drive compensation, just a fixed level.
    void processRectify(audio_block_t *block) {
        const float comp = 0.9f;

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float x = block->data[i] / 32768.0f;
            x *= drive;

            x = x * 1.5f + 0.5f * fabsf(x);   // asymmetric: part of the signal rectified

            // triangle fold to [-1, 1]
            float t = (x + 1.0f) * 0.25f;
            t -= floorf(t);
            x = 1.0f - 4.0f * fabsf(t - 0.5f);

            x *= comp;
            x = dcBlock(x);

            if (x > 0.999f) x = 0.999f;
            if (x < -0.999f) x = -0.999f;
            block->data[i] = (int16_t)(x * 32767.0f);
        }
    }
};

#endif
