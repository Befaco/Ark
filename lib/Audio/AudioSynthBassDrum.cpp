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

// AudioSynthBassDrum.cpp
// Render loop of plaits/dsp/drums/synthetic_bass_drum.h (SyntheticBassDrum::Render),
// with the ARK's CLICK level and click pitch sweep.
#include "AudioSynthBassDrum.h"

using namespace bassdrum;

void AudioSynthBassDrum::update(void) {
    audio_block_t *block = allocate();
    if (!block) return;

    const float sr = AUDIO_SAMPLE_RATE_EXACT;

    // the parameters don't change inside the block: coefficients once per block (as Plaits)
    float dirtiness = dirtiness_;
    dirtiness *= fmax(1.0f - 8.0f * new_f0_, 0.0f);

    const float fm_decay =
        1.0f - 1.0f / (0.008f * (1.0f + fm_envelope_decay_ * 4.0f) * sr);

    const float body_env_decay =
        1.0f - 1.0f / (0.02f * sr) *
        powf(2.0f, (-decay_ * 60.0f) * kOneTwelfth);

    const float transient_env_decay = 1.0f - 1.0f / (0.005f * sr);

    const float click_fm_decay = 1.0f - 1.0f / (0.003f * sr);

    const float tone_f = fmin(
        4.0f * new_f0_ * powf(2.0f, (tone_ * 108.0f) * kOneTwelfth), 1.0f);

    // up to 3x the Plaits level (there it is tied to tone, 0..1)
    const float transient_level = click_amount_ * 3.0f;

    sustain_gain_ = accent_ * decay_;

    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        if (trig_) {
            trig_ = false;
            fm_ = 1.0f;
            click_fm_ = click_amount_;
            body_env_ = transient_env_ = 0.3f + 0.7f * accent_;
            body_env_pulse_width_ = sr * 0.001f;
            fm_pulse_width_ = sr * 0.0013f;
        }

        OnePole(phase_noise_, rand() * kRandScale - 0.5f, 0.002f);

        float mix = 0.0f;

        if (sustain_) {
            f0_ = new_f0_;
            phase_ += f0_;
            if (phase_ >= 1.0f) {
                phase_ -= 1.0f;
            }
            float body = DistortedSine(phase_, phase_noise_, dirtiness);
            mix -= TransistorVCA(body, sustain_gain_);
        } else {
            if (fm_pulse_width_) {
                --fm_pulse_width_;
                phase_ = 0.25f;
            } else {
                fm_ *= fm_decay;
                click_fm_ *= click_fm_decay;
                // click at maximum: starts at ~7x f0 and falls in ~3 ms
                float fm = 1.0f + fm_envelope_amount_ * 3.5f * fm_lp_ + click_fm_ * 6.0f;
                f0_ = new_f0_;
                phase_ += fmin(f0_ * fm, 0.5f);
                if (phase_ >= 1.0f) {
                    phase_ -= 1.0f;
                }
            }

            if (body_env_pulse_width_) {
                --body_env_pulse_width_;
            } else {
                body_env_ *= body_env_decay;
                transient_env_ *= transient_env_decay;
            }

            const float envelope_lp_f = 0.1f;
            OnePole(body_env_lp_, body_env_, envelope_lp_f);
            OnePole(transient_env_lp_, transient_env_, envelope_lp_f);
            OnePole(fm_lp_, fm_, envelope_lp_f);

            float body = DistortedSine(phase_, phase_noise_, dirtiness);
            float transient = click_.Process(body_env_pulse_width_ ? 0.0f : 1.0f) +
                              noise_.Render();

            mix -= TransistorVCA(body, body_env_lp_);
            mix -= transient * transient_env_lp_ * transient_level;
        }

        OnePole(tone_lp_, mix, tone_f);

        // float (-1..1) to int16 with saturation
        int32_t val = (int32_t)(tone_lp_ * 32767.0f);
        if (val > 32767) val = 32767;
        else if (val < -32767) val = -32767;
        block->data[i] = (int16_t)val;
    }

    transmit(block, 0);
    release(block);
}
