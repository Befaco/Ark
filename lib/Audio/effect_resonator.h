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
 * Resonator - Physical modeling resonator (FX)
 * Based on plaits/dsp/physical_modelling/resonator.cc (Emilie Gillet).
 *
 * Banco de resonadores (SVF) sobre la entrada. Usa el mismo InternalResonator que MODAL
 * (synth_modalvoice), así el código del DSP está una sola vez en RAM.
 * Sin entrada sigue procesando la cola hasta que se apaga; en silencio no procesa ni transmite.
 */

#ifndef effect_resonator_h_
#define effect_resonator_h_

#include <Arduino.h>
#include <AudioStream.h>
#include "synth_modalvoice.h"

class AudioEffectResonator : public AudioStream
{
  public:
    AudioEffectResonator() : AudioStream(1, inputQueueArray)
    {
        Init(0.5f, 16);
    }

    ~AudioEffectResonator() { AUDIOSTREAM_DESCTRUCTOR; SAFE_RELEASE_INPUTS(); }

    virtual void update(void);

    // position: punto de excitación 0..1 (amplitud de los modos); resolution: número de modos (máx. 24)
    void Init(float position, int resolution);
    void frequency(float freq)          { resonator_.SetFreq(freq); }
    void structure(float structure)     { resonator_.SetStructure(structure); }
    void brightness(float brightness)   { resonator_.SetBrightness(brightness); }
    void damping(float damping)         { resonator_.SetDamping(damping); }
    void position(float position)       { resonator_.SetPosition(position); }
    void setResolution(int resolution)  { resonator_.SetResolution(resolution); }

  private:
    audio_block_t *inputQueueArray[1];
    InternalResonator resonator_;
};

#endif
