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
 * The DSP is plaits/dsp/oscillator/vosim_oscillator.h: two sine waves sync'd to and
 * multiplied by a carrier. Good for vocal / formant sounds.
 * Differences with Plaits: parameters are set with setters (no interpolation inside the
 * block), sinf() instead of the sine table, and an output amplitude.
 */

#ifndef synth_vosim_h_
#define synth_vosim_h_

#include <Arduino.h>
#include <AudioStream.h>
#include <Audio.h>

class AudioSynthVosim : public AudioStream
{
  public:
    AudioSynthVosim() : AudioStream(0, NULL) {
        Init();
    }

    ~AudioSynthVosim() {AUDIOSTREAM_DESCTRUCTOR;}

    virtual void update(void);

    void Init();

    // carrier and formant frequencies in Hz
    void frequency(float freq);
    void formant1(float freq);
    void formant2(float freq);

    // carrier shape, works best from -1 to 1
    void shape(float shape);

    // output amplitude, 0..1
    void amplitude(float amp);

  private:
    // Plaits: kMaxFrequency (frequencies are normalised to the sample rate)
    static constexpr float kMaxFrequency = 0.25f;

    // Oscillator state.
    float carrier_phase_;
    float formant_1_phase_;
    float formant_2_phase_;

    float carrier_frequency_;
    float formant_1_frequency_;
    float formant_2_frequency_;
    float carrier_shape_;
    float amplitude_;
};

#endif
