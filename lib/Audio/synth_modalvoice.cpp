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

/* Audio Library for Teensy
 * Modal Voice Synthesizer
 * Based on plaits/dsp/physical_modelling/modal_voice.cc and resonator.cc (Emilie Gillet).
 */

#include "synth_modalvoice.h"
#include <math.h>

// aproximación de tan(pi * f) de stmlib (OnePole::tan<FREQUENCY_FAST>). Solo se llama al recalcular coeficientes (nunca por muestra);
// se deja tal cual (con sus cuentas en double) para que los coeficientes salgan idénticos a los de siempre
static inline float fasttan(float f)
{
    constexpr float kPiPow3 = M_PI * M_PI * M_PI;
    constexpr float kPiPow5 = kPiPow3 * M_PI * M_PI;
    const float a = 3.260e-01 * kPiPow3;
    const float b = 1.823e-01 * kPiPow5;
    float f2 = f * f;
    return f * (M_PI + f2 * (a + b * f2));
}

// ============= InternalResonator =============

static constexpr float kModePosition = 0.015f;   // punto de excitación de MODAL: da la amplitud (igual) de todos los modos
static constexpr float kSilence = 1e-6f;         // estado de un modo por debajo del cual ya no se oye (-120 dB)

void InternalResonator::Init(int resolution)
{
    frequency_ = 440.0f / AUDIO_SAMPLE_RATE_EXACT;
    structure_ = 0.5f;
    brightness_ = 0.5f;
    damping_ = 0.5f;
    amplitude_ = cosf(kModePosition * (float)(2.0f * M_PI)) * 0.25f;

    resolution_ = min(resolution, kMaxNumModes);

    for(int i = 0; i < kMaxNumModes; ++i) {
        g_[i] = r_plus_g_[i] = h_[i] = 0.0f;
        gain_[i] = 0.0f;     // apagado hasta que RecalculateParams() lo calcule
        state_1_[i] = state_2_[i] = 0.0f;
    }

    params_dirty_ = true;
}

static float NthHarmonicCompensation(int n, float stiffness)
{
    float stretch_factor = 1.0f;
    for(int i = 0; i < n - 1; ++i) {
        stretch_factor += stiffness;
        if(stiffness < 0.0f) {
            stiffness *= 0.93f;
        } else {
            stiffness *= 0.98f;
        }
    }
    return 1.0f / stretch_factor;
}

// stiffness (desafinación de los parciales) según STRUCTURE. Plaits saca esta curva de una tabla
// (plaits/resources/lookup_tables.py); el Ark siempre la ha usado con el tramo 0,3..0,9 lineal
// en vez de exponencial, y se deja así para que los proyectos suenen igual
static float Stiffness(float structure)
{
    if(structure < 0.25f) return (structure - 0.25f) * 0.25f;
    if(structure < 0.3f) return 0.0f;
    if(structure < 0.9f) return (structure - 0.3f) * (1.0f / 0.6f);
    float x = (structure - 0.9f) * 10.0f;
    x *= x;
    return 1.5f - cosf(x * M_PI) * 0.5f;
}

void InternalResonator::RecalculateParams()
{
    if (!params_dirty_) return;

    float stiffness = Stiffness(structure_);
    const float f0 = frequency_ * NthHarmonicCompensation(3, stiffness);

    const float q_sqrt = powf(2.0f, damping_ * 79.7f * (1.0f / 12.0f));
    float q = 500.0f * q_sqrt * q_sqrt;

    float brightness = brightness_;
    brightness *= 1.0f - structure_ * 0.3f;
    brightness *= 1.0f - damping_ * 0.3f;
    const float q_loss = brightness * (2.0f - brightness) * 0.85f + 0.15f;

    float harmonic = f0;
    float stretch_factor = 1.0f;

    for(int i = 0; i < resolution_; ++i) {
        const float mode_frequency = harmonic * stretch_factor;

        if(mode_frequency >= 0.499f) {
            // por encima de Nyquist: antes se dejaba a 0.499 con ganancia 0.002 (inaudible); ahora no se procesa
            gain_[i] = 0.0f;
        } else {
            const float g = fasttan(mode_frequency);
            const float r = 1.0f / (1.0f + mode_frequency * q);
            g_[i] = g;
            h_[i] = 1.0f / (1.0f + r * g + g * g);
            r_plus_g_[i] = r + g;
            gain_[i] = amplitude_ * (1.0f - mode_frequency * 2.0f);
        }

        stretch_factor += stiffness;
        if(stiffness < 0.0f) {
            stiffness *= 0.93f;
        } else {
            stiffness *= 0.98f;
        }
        harmonic += f0;
        q *= q_loss;
    }

    params_dirty_ = false;
}

void InternalResonator::Process(const float* in, float* out)
{
    for(int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) out[i] = 0.0f;

    // un modo cada vez sobre todo el bloque: coeficientes y estado se quedan en registros
    for(int m = 0; m < resolution_; ++m) {
        const float gain = gain_[m];
        if(gain == 0.0f) {
            state_1_[m] = state_2_[m] = 0.0f; // apagado: que no arranque luego con un estado viejo
            continue;
        }
        const float g = g_[m];
        const float r_plus_g = r_plus_g_[m];
        const float h = h_[m];
        float state_1 = state_1_[m];
        float state_2 = state_2_[m];

        for(int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) {
            const float hp = (in[i] - r_plus_g * state_1 - state_2) * h;
            const float bp = g * hp + state_1;
            state_1 = g * hp + bp;
            const float lp = g * bp + state_2;
            state_2 = g * bp + lp;
            out[i] += gain * bp;
        }

        state_1_[m] = state_1;
        state_2_[m] = state_2;
    }
}

bool InternalResonator::Silent() const
{
    for(int m = 0; m < resolution_; ++m) {
        if(fabsf(state_1_[m]) + fabsf(state_2_[m]) > kSilence) return false;
    }
    return true;
}

void InternalResonator::SetFreq(float freq)
{
    freq /= AUDIO_SAMPLE_RATE_EXACT;
    if(freq == frequency_) return;
    frequency_ = freq;
    params_dirty_ = true;
}

void InternalResonator::SetStructure(float structure)
{
    structure = constrain(structure, 0.0f, 1.0f);
    if(structure == structure_) return;
    structure_ = structure;
    params_dirty_ = true;
}

void InternalResonator::SetBrightness(float brightness)
{
    brightness = constrain(brightness, 0.0f, 1.0f);
    if(brightness == brightness_) return;
    brightness_ = brightness;
    params_dirty_ = true;
}

void InternalResonator::SetDamping(float damping)
{
    damping = constrain(damping, 0.0f, 1.0f);
    if(damping == damping_) return;
    damping_ = damping;
    params_dirty_ = true;
}

void InternalResonator::SetPosition(float position)
{
    const float amplitude = cosf(position * (float)(2.0f * M_PI)) * 0.25f;
    if(amplitude == amplitude_) return;
    amplitude_ = amplitude;
    params_dirty_ = true;
}

void InternalResonator::SetResolution(int resolution)
{
    resolution = min(resolution, kMaxNumModes);
    // los modos nuevos entran limpios y apagados hasta que RecalculateParams() los calcule
    for(int i = resolution_; i < resolution; ++i) {
        gain_[i] = 0.0f;
        state_1_[i] = state_2_[i] = 0.0f;
    }
    resolution_ = resolution;
    params_dirty_ = true;
}

// ============= AudioSynthModalVoice =============

// SCRAP continuo: scrape_ = 0 solo golpe; > 0 añade dust (raspado) mientras la puerta está abierta.
// El filtro del excitador pasa poco a poco de los ajustes de golpe a los de raspado.
static constexpr float kDustGain = 0.35f;      // nivel del dust a scrape 1 (antes iba a ~2.8 x accent y saturaba)
static constexpr float kDustSlew = 0.002f;     // suavizado del nivel del dust (~11 ms)
static constexpr float kDustOff = 1e-5f;       // nivel por debajo del cual no se genera dust
static constexpr float kExciterSilence = 1e-10f; // estado del filtro del excitador que ya no mueve el resonador

void AudioSynthModalVoice::Init(int resolution)
{
    trig_ = false;
    gate_ = false;
    scrape_ = 0.0f;
    dust_level_ = 0.0f;
    dust_target_ = 0.0f;
    dust_density_ = 0.5f;
    dust_state_ = 0;
    exc_state_1_ = exc_state_2_ = 0.0f;

    resonator_.Init(resolution);

    f0_ = 440.0f / AUDIO_SAMPLE_RATE_EXACT;
    accent_ = 0.3f;
    brightness_ = 0.8f;
    damping_ = 0.6f;
    resonator_.SetStructure(0.6f);

    exciter_params_dirty_ = true;
}

void AudioSynthModalVoice::RecalculateExciterParams()
{
    if (!exciter_params_dirty_) return;

    const float s = scrape_;

    // brillo y damping con el acento
    const float brightness = brightness_ + 0.25f * accent_ * (1.0f - brightness_);
    const float damping = damping_ + 0.25f * accent_ * (1.0f - damping_);
    resonator_.SetBrightness(brightness);
    resonator_.SetDamping(damping);

    // filtro del excitador: golpe (range 60, 2*f0, q 1.5) -> raspado (range 36, 4*f0, q 0.7)
    const float range = 60.0f - 24.0f * s;
    const float f = (2.0f + 2.0f * s) * f0_;
    const float cutoff = min(
        f * powf(2.0f, (1.0f / 12.0f) * ((brightness * (2.0f - brightness) - 0.5f) * range)),
        0.499f);
    const float g = fasttan(cutoff);
    const float r = 1.0f / (1.5f - 0.8f * s);
    exc_g_ = g;
    exc_h_ = 1.0f / (1.0f + r * g + g * g);
    exc_r_plus_g_ = r + g;

    // dust: densidad y nivel crecen con SCRAP
    dust_density_ = 0.0005f + 0.4995f * s * s;
    dust_target_ = s * (4.0f - dust_density_ * 3.0f) * accent_ * kDustGain;

    // golpe al noteOn
    const float attenuation = 1.0f - damping * 0.5f;
    trigger_amplitude_ = (0.12f + 0.08f * accent_) * attenuation;
    trigger_amplitude_ *= powf(2.0f, (1.0f / 12.0f) * (cutoff * cutoff * 24.0f)) / cutoff;

    exciter_params_dirty_ = false;
}

void AudioSynthModalVoice::noteOn()
{
    // golpe solo con SCRAP a 0; con SCRAP la nota empieza con el raspado
    trig_ = scrape_ == 0.0f;
    gate_ = true;
}

void AudioSynthModalVoice::noteOff()
{
    gate_ = false; // el raspado para; el resonador se apaga solo
}

// los setters solo marcan dirty si el valor cambia: así no se recalcula nada en los bloques
// en los que llega el mismo valor (modulación parada, notas repetidas)

void AudioSynthModalVoice::scrape(float amount)
{
    amount = constrain(amount, 0.0f, 1.0f);
    if (amount == scrape_) return;
    scrape_ = amount;
    exciter_params_dirty_ = true;
}

void AudioSynthModalVoice::frequency(float freq)
{
    resonator_.SetFreq(freq);
    freq = constrain(freq / AUDIO_SAMPLE_RATE_EXACT, 0.0f, 0.25f);
    if (freq == f0_) return;
    f0_ = freq;
    exciter_params_dirty_ = true;
}

void AudioSynthModalVoice::accent(float accent)
{
    accent = constrain(accent, 0.0f, 1.0f);
    if (accent == accent_) return;
    accent_ = accent;
    exciter_params_dirty_ = true;
}

void AudioSynthModalVoice::structure(float structure)
{
    resonator_.SetStructure(structure);
}

void AudioSynthModalVoice::brightness(float brightness)
{
    brightness = constrain(brightness, 0.0f, 1.0f);
    if (brightness == brightness_) return;
    brightness_ = brightness;
    exciter_params_dirty_ = true;
}

void AudioSynthModalVoice::damping(float damping)
{
    damping = constrain(damping, 0.0f, 1.0f);
    if (damping == damping_) return;
    damping_ = damping;
    exciter_params_dirty_ = true;
}

void AudioSynthModalVoice::setResolution(int resolution)
{
    resonator_.SetResolution(resolution);
}

// soft clip solo del exceso: igual hasta 0.7, satura hacia 1.0. Bajo 0.7 cuesta un fabsf y una
// comparación; la división solo en los picos (el de Plaits dividía en cada sample)
static inline float modalSoftClip(float x)
{
    const float ax = fabsf(x);
    if (ax <= 0.7f) return x;
    const float u = (ax - 0.7f) * (1.0f / 0.3f);
    const float y = 0.7f + 0.3f * (u / (1.0f + u));
    return (x < 0.0f) ? -y : y;
}

void AudioSynthModalVoice::update(void)
{
    RecalculateExciterParams();

    // en silencio no se procesa ni se transmite nada: sin golpe pendiente, sin raspado,
    // y con el filtro del excitador y todos los modos ya apagados
    const float dust_target = gate_ ? dust_target_ : 0.0f;
    if (!trig_ && dust_target <= kDustOff && dust_level_ <= kDustOff
        && fabsf(exc_state_1_) + fabsf(exc_state_2_) < kExciterSilence
        && resonator_.Silent()) return;

    audio_block_t *block = allocate();
    if (!block) return;

    resonator_.RecalculateParams();

    float exciter[AUDIO_BLOCK_SAMPLES];
    float out[AUDIO_BLOCK_SAMPLES];

    // excitador: raspado (dust) + golpe, por el paso bajo
    {
        const float g = exc_g_;
        const float r_plus_g = exc_r_plus_g_;
        const float h = exc_h_;
        const float density = dust_density_;
        float state_1 = exc_state_1_;
        float state_2 = exc_state_2_;
        float dust_level = dust_level_;
        uint32_t dust_state = dust_state_;

        // golpe: va en la primera muestra del bloque
        float in = 0.0f;
        if (trig_) {
            trig_ = false;
            in = trigger_amplitude_;
        }

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            // raspado: solo con la puerta abierta, con el nivel suavizado
            dust_level += kDustSlew * (dust_target - dust_level);
            if (dust_level > kDustOff) {
                dust_state = dust_state * 1103515245 + 12345;
                const float rand_val = (float)(dust_state & 0x7FFFFFFF) / 2147483648.0f;
                if (rand_val < density) in += (rand_val / density) * dust_level;
            }

            const float hp = (in - r_plus_g * state_1 - state_2) * h;
            const float bp = g * hp + state_1;
            state_1 = g * hp + bp;
            const float lp = g * bp + state_2;
            state_2 = g * bp + lp;
            exciter[i] = lp;
            in = 0.0f;
        }

        exc_state_1_ = state_1;
        exc_state_2_ = state_2;
        dust_level_ = dust_level;
        dust_state_ = dust_state;
    }

    resonator_.Process(exciter, out);

    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        block->data[i] = (int16_t)(modalSoftClip(out[i] * 0.5f) * 32767.0f);
    }

    transmit(block);
    release(block);
}
