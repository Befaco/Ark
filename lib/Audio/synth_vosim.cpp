/* Based on code from Mutable Instruments Plaits and stmlib.
 * Copyright (c) 2014-2016 Emilie Gillet.
 * Teensy / ARK adaptation: Befaco and the ARK contributors.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

/* VOSIM oscillator for the Teensy Audio Library.
 * The DSP loop is plaits/dsp/oscillator/vosim_oscillator.h (VOSIMOscillator::Render).
 */

#include "synth_vosim.h"
#include <math.h>

// Plaits: Sine() reads a table; here sinf() (same values as always in the ARK)
static inline float Sine(float phase)
{
    return sinf(6.28318530717958647692f * phase);
}

// frequency in Hz -> normalised to the sample rate, between 0 and kMaxFrequency
static inline float NormalizedFrequency(float hz, float max)
{
    const float f = hz / AUDIO_SAMPLE_RATE_EXACT;
    return f < 0.0f ? 0.0f : (f > max ? max : f);
}

void AudioSynthVosim::Init()
{
    carrier_phase_ = 0.0f;
    formant_1_phase_ = 0.0f;
    formant_2_phase_ = 0.0f;

    frequency(105.0f);
    formant1(1390.0f);
    formant2(817.0f);
    shape(0.5f);
    amplitude(1.0f);
}

void AudioSynthVosim::frequency(float freq) { carrier_frequency_ = NormalizedFrequency(freq, kMaxFrequency); }
void AudioSynthVosim::formant1(float freq)  { formant_1_frequency_ = NormalizedFrequency(freq, kMaxFrequency); }
void AudioSynthVosim::formant2(float freq)  { formant_2_frequency_ = NormalizedFrequency(freq, kMaxFrequency); }
void AudioSynthVosim::shape(float shape)    { carrier_shape_ = shape; }
void AudioSynthVosim::amplitude(float amp)  { amplitude_ = amp < 0.0f ? 0.0f : (amp > 1.0f ? 1.0f : amp); }

void AudioSynthVosim::update(void)
{
    audio_block_t *block = allocate();
    if (!block) return;

    const float f0 = carrier_frequency_;
    const float f1 = formant_1_frequency_;
    const float f2 = formant_2_frequency_;

    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        carrier_phase_ += f0;
        if (carrier_phase_ >= 1.0f) {
            carrier_phase_ -= 1.0f;
            float reset_time = carrier_phase_ / f0;
            formant_1_phase_ = reset_time * f1;
            formant_2_phase_ = reset_time * f2;
        } else {
            formant_1_phase_ += f1;
            if (formant_1_phase_ >= 1.0f) {
                formant_1_phase_ -= 1.0f;
            }
            formant_2_phase_ += f2;
            if (formant_2_phase_ >= 1.0f) {
                formant_2_phase_ -= 1.0f;
            }
        }

        float carrier = Sine(carrier_phase_ * 0.5f + 0.25f) + 1.0f;
        float reset_phase = 0.75f - 0.25f * carrier_shape_;
        float reset_amplitude = Sine(reset_phase);
        float formant_0 = Sine(formant_1_phase_ + reset_phase) - reset_amplitude;
        float formant_1 = Sine(formant_2_phase_ + reset_phase) - reset_amplitude;
        float out = (carrier * (formant_0 + formant_1) * 0.25f + reset_amplitude) * amplitude_;

        // to int16 with clipping
        int32_t val = (int32_t)(out * 32768.0f);
        if (val > 32767) val = 32767;
        else if (val < -32768) val = -32768;
        block->data[i] = (int16_t)val;
    }

    transmit(block);
    release(block);
}
