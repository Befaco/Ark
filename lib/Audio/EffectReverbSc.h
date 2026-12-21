#ifndef effect_reverbsc_h_
#define effect_reverbsc_h_

#include "EffectReverbBase.h"
#include "utility/dspinst.h"

class AudioEffectReverbSc : public AudioEffectReverbBase
{
public:
    AudioEffectReverbSc();

    ~AudioEffectReverbSc();

    virtual void update(void) override;

    bool ready() const override;

    // ---- Interfaz unificada (0.0 - 1.0), mapea a las funciones originales ----
    // void size(float n) override {
    //     feedback(constrain(n, 0.0f, 1.0f));
    // }

    void size(float n) override;
    void hidamp(float n) override;
    void lodamp(float n) override;

    // ---- Funciones originales (Hz) ----
    void feedback(float fb) {
        if (fb >= 0.0f && fb <= 1.0f) {
            feedback_ = fb;
        }
    }

    void lowpass(float freq) {
        if (freq > 0.0f && freq < 22050.0f) {
            lpfreq_ = freq;
            dampening_ = expf(-2.0f * 3.14159f * freq / AUDIO_SAMPLE_RATE_EXACT);
        }
    }

    // High-pass damping: frequencies below 'freq' decay faster in the reverb tail.
    // Range: 0 Hz (disabled) to ~1000 Hz. Typical useful range: 50-400 Hz.
    void highpass(float freq) {
        if (freq <= 0.0f) {
            hp_coeff_ = 0.0f;  // Disabled
        } else {
            if (freq > 4000.0f) freq = 4000.0f;
            float rc = 1.0f / (2.0f * 3.14159f * freq);
            float dt = 1.0f / AUDIO_SAMPLE_RATE_EXACT;
            hp_coeff_ = rc / (rc + dt);
        }
    }

private:
    // Schroeder reverb parameters
    static const int MAX_DELAY = 2048;
    float feedback_;
    float lpfreq_;
    float dampening_;
    float hp_coeff_;

    // Comb filters (8 total, 4 per channel) - buffers dinamicos
    int16_t *comb_delay_[8];
    int comb_lengths_[8];
    int comb_idx_[8];
    float comb_filter_[8];   // LP filter state
    float comb_hp_[8];       // HP filter output state
    float comb_hp_prev_[8];  // HP filter previous input state

    // Allpass filters (4 total, 2 per channel) - buffers dinamicos
    int16_t *allpass_delay_[4];
    int allpass_lengths_[4];
    int allpass_idx_[4];

    // Helper functions
    inline int16_t comb_process(int ch, int16_t input);
    inline int16_t allpass_process(int ch, int16_t input);
    inline int16_t float_to_int16(float val);
    inline float int16_to_float(int16_t val);
};

#endif
