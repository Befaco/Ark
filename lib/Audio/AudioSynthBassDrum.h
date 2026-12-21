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

// AudioSynthBassDrum.h
// Bass drum for the Teensy Audio Library, based on plaits/dsp/drums/synthetic_bass_drum.h
// (Emilie Gillet). ARK additions: CLICK level (transient independent of TONE) and a short
// pitch sweep of the click.
// Differences with Plaits kept so the ARK sounds as always: sinf() instead of the sine
// table, powf() instead of SemitonesToRatio, and the click filter (a Chamberlin state
// variable filter set up as the ARK always had it, see ClickFilter).

#ifndef synth_bassdrum_h_
#define synth_bassdrum_h_

#include "Arduino.h"
#include "AudioStream.h"

namespace bassdrum {

constexpr float kTwoPi = 6.283185307f;
constexpr float kOneTwelfth = 0.083333333f;
constexpr float kRandScale = 1.0f / (float)RAND_MAX;

inline float Clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

// stmlib ONE_POLE
inline void OnePole(float& out, float in, float coefficient) { out += coefficient * (in - out); }

// Chamberlin state variable filter, low-pass output. The ARK always set it up with
// frequency 0.999 and resonance 1.0 (no damping), so the coefficients are computed once.
class ClickFilter {
public:
    void Init() {
        low_ = band_ = 0.0f;
        const float freq = 0.999f;
        const float res = 1.0f;
        f_ = 2.0f * sinf(M_PI * freq);
        damp_ = fminf(2.0f * (1.0f - powf(res, 0.25f)), fminf(2.0f, 2.0f / f_ - f_ * 0.5f));
    }
    float Process(float in) {
        low_ += f_ * band_;
        const float high = in - low_ - damp_ * band_;
        band_ += f_ * high;
        return low_;
    }
private:
    float f_, damp_;
    float low_, band_;
};

} // namespace bassdrum

// ===== Click generator (Plaits SyntheticBassDrumClick) =====
class SyntheticBassDrumClick {
public:
    SyntheticBassDrumClick() : lp_(0), hp_(0) {}

    void Init() {
        lp_ = 0.0f;
        hp_ = 0.0f;
        filter_.Init();
    }

    float Process(float in) {
        // stmlib SLOPE(lp_, in, 0.5f, 0.1f)
        float error = in - lp_;
        lp_ += (error > 0 ? 0.5f : 0.1f) * error;
        bassdrum::OnePole(hp_, lp_, 0.04f);
        return filter_.Process(lp_ - hp_);
    }

private:
    float lp_, hp_;
    bassdrum::ClickFilter filter_;
};

// ===== Attack noise generator (Plaits SyntheticBassDrumAttackNoise) =====
class SyntheticBassDrumAttackNoise {
public:
    SyntheticBassDrumAttackNoise() : lp_(0), hp_(0) {}

    void Init() {
        lp_ = 0.0f;
        hp_ = 0.0f;
    }

    float Render() {
        float sample = rand() * bassdrum::kRandScale;
        bassdrum::OnePole(lp_, sample, 0.05f);
        bassdrum::OnePole(hp_, lp_, 0.005f);
        return lp_ - hp_;
    }

private:
    float lp_, hp_;
};

// ===== Bass drum AudioStream =====
class AudioSynthBassDrum : public AudioStream {
public:
    AudioSynthBassDrum() : AudioStream(0, NULL),
        trig_(false), sustain_(false),
        accent_(0.2f), new_f0_(0.0f), tone_(0.6f), click_amount_(0.2f), decay_(0.49f),
        dirtiness_(0.3f), fm_envelope_amount_(0.6f), fm_envelope_decay_(0.09f),
        f0_(0.0f), phase_(0.0f), phase_noise_(0.0f),
        fm_(0.0f), fm_lp_(0.0f), click_fm_(0.0f), body_env_(0.0f), body_env_lp_(0.0f),
        transient_env_(0.0f), transient_env_lp_(0.0f),
        sustain_gain_(0.0f), tone_lp_(0.0f),
        body_env_pulse_width_(0), fm_pulse_width_(0) {}

    ~AudioSynthBassDrum() {AUDIOSTREAM_DESCTRUCTOR;}

    void begin() {
        SetFreq(100.0f);
        SetSustain(false);
        SetAccent(0.2f);
        SetTone(0.6f);
        SetClick(0.2f);
        SetDecay(0.7f);
        SetDirtiness(0.3f);
        SetFmEnvelopeAmount(0.6f);
        SetFmEnvelopeDecay(0.3f);

        click_.Init();
        noise_.Init();
    }

    void noteOn() { trig_ = true; }

    // parameters 0..1 (frequency in Hz)
    void frequency(float freq) { SetFreq(freq); }
    void SetFreq(float freq) { new_f0_ = bassdrum::Clamp01(freq / AUDIO_SAMPLE_RATE_EXACT); }

    void accent(float accent) { SetAccent(accent); }
    void SetAccent(float accent) { accent_ = bassdrum::Clamp01(accent); }

    void tone(float tone) { SetTone(tone); }
    void SetTone(float tone) { tone_ = bassdrum::Clamp01(tone); }

    // level of the transient (click + attack noise), independent of tone
    void click(float click) { SetClick(click); }
    void SetClick(float click) { click_amount_ = bassdrum::Clamp01(click); }

    void decay(float decay) { SetDecay(decay); }
    void SetDecay(float decay) { decay = bassdrum::Clamp01(decay); decay_ = decay * decay; }

    void dirtiness(float dirtiness) { SetDirtiness(dirtiness); }
    void SetDirtiness(float dirtiness) { dirtiness_ = bassdrum::Clamp01(dirtiness); }

    void pitchMod(float amount) { SetFmEnvelopeAmount(amount); }
    void SetFmEnvelopeAmount(float amount) { fm_envelope_amount_ = bassdrum::Clamp01(amount); }

    void pitchDecay(float decay) { SetFmEnvelopeDecay(decay); }
    void SetFmEnvelopeDecay(float decay) { decay = bassdrum::Clamp01(decay); fm_envelope_decay_ = decay * decay; }

    void sustain(bool sus) { SetSustain(sus); }
    void SetSustain(bool sustain) { sustain_ = sustain; }

    virtual void update(void);

private:
    bool trig_;
    bool sustain_;
    float accent_, new_f0_, tone_, click_amount_, decay_;
    float dirtiness_, fm_envelope_amount_, fm_envelope_decay_;

    float f0_;
    float phase_;
    float phase_noise_;

    float fm_;
    float fm_lp_;
    float click_fm_;    // short pitch sweep of the click (independent of pitchMod)
    float body_env_;
    float body_env_lp_;
    float transient_env_;
    float transient_env_lp_;

    float sustain_gain_;
    float tone_lp_;

    SyntheticBassDrumClick click_;
    SyntheticBassDrumAttackNoise noise_;

    int body_env_pulse_width_;
    int fm_pulse_width_;

    inline float DistortedSine(float phase, float phase_noise, float dirtiness) {
        phase += phase_noise * dirtiness;
        // stmlib MAKE_INTEGRAL_FRACTIONAL(phase)
        int32_t phase_integral = static_cast<int32_t>(phase);
        float phase_fractional = phase - static_cast<float>(phase_integral);
        phase = phase_fractional;
        float triangle = (phase < 0.5f ? phase : 1.0f - phase) * 4.0f - 1.0f;
        float sine = 2.0f * triangle / (1.0f + fabsf(triangle));
        float clean_sine = sinf(bassdrum::kTwoPi * (phase + 0.75f));
        return sine + (1.0f - dirtiness) * (clean_sine - sine);
    }

    inline float TransistorVCA(float s, float gain) {
        s = (s - 0.6f) * gain;
        return 3.0f * s / (2.0f + fabsf(s)) + gain * 0.3f;
    }
};

#endif
