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
 *
 * Voz modal sencilla: golpe/raspado -> LPF -> banco de resonadores (SVF).
 * Todos los coeficientes se calculan por bloque y solo cuando cambia algún parámetro;
 * por muestra solo queda la recursión de los filtros.
 */

#ifndef synth_modalvoice_h_
#define synth_modalvoice_h_

#include <Arduino.h>
#include <AudioStream.h>
#include <Audio.h>

// Banco de resonadores
class InternalResonator
{
  public:
    void Init(int resolution);
    // suma en out[] la salida de todos los modos para un bloque (out se sobrescribe)
    void Process(const float* in, float* out);
    // true si ningún modo activo tiene energía audible
    bool Silent() const;
    void SetFreq(float freq);
    void SetStructure(float structure);
    void SetBrightness(float brightness);
    void SetDamping(float damping);
    void SetResolution(int resolution);
    // punto de excitación 0..1: da la amplitud (igual) de todos los modos. Init() deja la de MODAL
    void SetPosition(float position);
    void RecalculateParams();

  private:
    static constexpr int kMaxNumModes = 24;

    int resolution_;
    float frequency_, brightness_, structure_, damping_;
    float amplitude_;        // amplitud de cada modo, sale de la posición
    bool params_dirty_;

    // por modo: coeficientes del SVF ya calculados, ganancia y estado.
    // gain_ a 0 = modo apagado (no se procesa)
    float g_[kMaxNumModes];
    float r_plus_g_[kMaxNumModes];
    float h_[kMaxNumModes];
    float gain_[kMaxNumModes];
    float state_1_[kMaxNumModes];
    float state_2_[kMaxNumModes];
};

// Sintetizador Modal Voice principal
class AudioSynthModalVoice : public AudioStream
{
  public:
    AudioSynthModalVoice() : AudioStream(0, NULL) {
        Init();
    }

    ~AudioSynthModalVoice() {AUDIOSTREAM_DESCTRUCTOR;}

    virtual void update(void);

    // arranca con la calidad al mínimo (4 modos); quien lo use la sube con setResolution()
    void Init(int resolution = 4);

    void noteOn();
    void noteOff();
    void sustain(bool on) { scrape(on ? 1.0f : 0.0f); }
    void scrape(float amount);      // 0 = solo golpe, >0 = cantidad de raspado (dust) mientras la puerta está abierta
    void frequency(float freq);
    void accent(float accent);
    void structure(float structure);
    void brightness(float brightness);
    void damping(float damping);
    void setResolution(int resolution);

  private:
    bool trig_;
    bool gate_;              // nota sonando: el dust solo suena con la puerta abierta
    bool exciter_params_dirty_;
    float scrape_;           // 0..1
    float dust_level_;       // nivel del dust suavizado (sin clics al abrir/cerrar puerta)
    float dust_target_;      // nivel objetivo del dust
    float dust_density_;
    uint32_t dust_state_;
    float f0_, brightness_, damping_, accent_;
    float trigger_amplitude_;

    // filtro paso bajo del excitador: coeficientes ya calculados y estado
    float exc_g_, exc_r_plus_g_, exc_h_;
    float exc_state_1_, exc_state_2_;

    InternalResonator resonator_;

    void RecalculateExciterParams();
};

#endif
