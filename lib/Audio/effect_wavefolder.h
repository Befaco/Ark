/* Wavefolder effect for Teensy Audio library
 *
 * Copyright (c) 2020, Mark Tillotson
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice, development funding notice, and this permission
 * notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#ifndef effect_wavefolder_h_
#define effect_wavefolder_h_

#include <Arduino.h>     // github.com/PaulStoffregen/cores/blob/master/teensy4/Arduino.h
#include <AudioStream.h> // github.com/PaulStoffregen/cores/blob/master/teensy4/AudioStream.h

// Modes (ARK):
//  WAVEFOLDER_NORMAL   - original triangular folder, bit-exact with the stock object (default)
//  WAVEFOLDER_SYMMETRY - folds bounce between the top (full scale) and a floor set by symmetry():
//                        -1.0 = classic triangle (folds cross into the opposite polarity)
//                         0.0 = folds bounce between full scale and 0, never crossing zero
//                         0.5 = folds bounce between full scale and half scale
//                        ~1.0 = band collapses into a hard clipper
// Input 0 is the signal, input 1 the fold gain (up to x16), in both modes.
#define WAVEFOLDER_NORMAL   0
#define WAVEFOLDER_SYMMETRY 1

class AudioEffectWaveFolder : public AudioStream
{
public:
  AudioEffectWaveFolder() : AudioStream(2, inputQueueArray) { symmetry(0.0f); }
  ~AudioEffectWaveFolder() {
    AUDIOSTREAM_DESCTRUCTOR;
    SAFE_RELEASE_INPUTS();}
  virtual void update() ;

  void mode(uint8_t m) { foldMode = m; }

  // -1.0 .. 1.0, only used in WAVEFOLDER_SYMMETRY mode
  void symmetry(float s) {
    if (s < -1.0f) s = -1.0f;
    else if (s > 1.0f) s = 1.0f;
    int32_t floorLevel = (int32_t)(s * (float)FOLD_TOP);
    uint32_t w = FOLD_TOP - floorLevel;
    if (w < 1) w = 1;
    uint32_t w2 = 2 * w;
    uint32_t r = 0xFFFFFFFFu / w2;
    __disable_irq();
    bandWidth = w;
    bandWidth2 = w2;
    bandRecip = r;
    __enable_irq();
  }

private:
  static const int32_t FOLD_TOP = 32767;
  audio_block_t * inputQueueArray[2] ;
  volatile uint8_t foldMode = WAVEFOLDER_NORMAL;
  uint32_t bandWidth, bandWidth2, bandRecip; // w = top - floor, 2w, 2^32 / 2w
};

#endif
