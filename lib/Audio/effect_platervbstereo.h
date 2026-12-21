/*  Stereo plate reverb for Teensy 4
 *
 *  Author: Piotr Zapart
 *          www.hexefx.com
 *
 * Copyright (c) 2020 by Piotr Zapart
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/***
 * Algorithm based on plate reverbs developed for SpinSemi FV-1 DSP chip
 * 
 * Allpass + modulated delay line based lush plate reverb
 * 
 * Input parameters are float in range 0.0 to 1.0:
 * 
 * size - reverb time
 * hidamp - hi frequency loss in the reverb tail
 * lodamp - low frequency loss in the reverb tail
 * lowpass - output/master lowpass filter, useful for darkening the reverb sound 
 * diffusion - lower settings will make the reverb tail more "echoey", optimal value 0.65
 * 
 */


#ifndef _EFFECT_PLATERVBSTEREO_H
#define _EFFECT_PLATERVBSTEREO_H

#include <Arduino.h>
#include "Audio.h"
#include "EffectReverbBase.h"
#include "arm_math.h"


// Buffers reservados dinamicamente en el constructor (new -> RAM2/DMAMEM en Teensy 4)
// y liberados en el destructor: la reverb no consume memoria si no se instancia.

/***
 * Loop delay modulation: comment/uncomment to switch sin/cos 
 * modulation for the 1st or 2nd tap, 3rd tap is always modulated
 * more modulation means more chorus type sounding reverb tail
 */
//#define TAP1_MODULATED
#define TAP2_MODULATED

class AudioEffectPlateReverb : public AudioEffectReverbBase
{
public:
    AudioEffectPlateReverb();
    ~AudioEffectPlateReverb();
    virtual void update() override;
    bool ready() const override;
    void lodamp(float n) override;
    void hidamp(float n) override;
    void size(float n) override;


    

    void lowpass(float n)
    {
        n = constrain(n, 0.0, 1.0);
        n = map(n*n*n, 0.0, 1.0, 0.05, 1.0);
        master_lowpass_f = n;
    }
    
    void diffusion(float n)
    {
        n = constrain(n, 0.0, 1.0);
        n = map(n, 0.0, 1.0, 0.005, 0.65);
        __disable_irq();
        in_allp_k = n;
        loop_allp_k = n;  
        __enable_irq();     
    }

    float32_t get_size(void) {return rv_time_k;}

private:
    float32_t *input_blockL;
    float32_t *input_blockR;
    float32_t input_attn;

    float32_t in_allp_k; // input allpass coeff (default 0.6)
    float32_t *in_allp1_bufL;
    float32_t *in_allp2_bufL;
    float32_t *in_allp3_bufL;
    float32_t *in_allp4_bufL;
    static constexpr uint16_t in_allp1_bufL_len = 224;
    static constexpr uint16_t in_allp2_bufL_len = 420;
    static constexpr uint16_t in_allp3_bufL_len = 856;
    static constexpr uint16_t in_allp4_bufL_len = 1089;
    uint16_t in_allp1_idxL;
    uint16_t in_allp2_idxL;
    uint16_t in_allp3_idxL;
    uint16_t in_allp4_idxL;
    float32_t in_allp_out_L;    // L allpass chain output
    float32_t *in_allp1_bufR;
    float32_t *in_allp2_bufR;
    float32_t *in_allp3_bufR;
    float32_t *in_allp4_bufR;
    static constexpr uint16_t in_allp1_bufR_len = 156;
    static constexpr uint16_t in_allp2_bufR_len = 520;
    static constexpr uint16_t in_allp3_bufR_len = 956;
    static constexpr uint16_t in_allp4_bufR_len = 1289;
    uint16_t in_allp1_idxR;
    uint16_t in_allp2_idxR;
    uint16_t in_allp3_idxR;
    uint16_t in_allp4_idxR;
    float32_t in_allp_out_R;    // R allpass chain output
    float32_t *lp_allp1_buf;
    float32_t *lp_allp2_buf;
    float32_t *lp_allp3_buf;
    float32_t *lp_allp4_buf;
    static constexpr uint16_t lp_allp1_buf_len = 2303;
    static constexpr uint16_t lp_allp2_buf_len = 2905;
    static constexpr uint16_t lp_allp3_buf_len = 3175;
    static constexpr uint16_t lp_allp4_buf_len = 2398;
    uint16_t lp_allp1_idx;
    uint16_t lp_allp2_idx;
    uint16_t lp_allp3_idx;
    uint16_t lp_allp4_idx;
    float32_t loop_allp_k;         // loop allpass coeff (default 0.6)
    float32_t lp_allp_out;
    float32_t *lp_dly1_buf;
    float32_t *lp_dly2_buf;
    float32_t *lp_dly3_buf;
    float32_t *lp_dly4_buf;
    static constexpr uint16_t lp_dly1_buf_len = 3423;
    static constexpr uint16_t lp_dly2_buf_len = 4589;
    static constexpr uint16_t lp_dly3_buf_len = 4365;
    static constexpr uint16_t lp_dly4_buf_len = 3698;
    uint16_t lp_dly1_idx;
    uint16_t lp_dly2_idx;
    uint16_t lp_dly3_idx;
    uint16_t lp_dly4_idx;

    const uint16_t lp_dly1_offset_L = 201;
    const uint16_t lp_dly2_offset_L = 145;
    const uint16_t lp_dly3_offset_L = 1897;
    const uint16_t lp_dly4_offset_L = 280;

    const uint16_t lp_dly1_offset_R = 1897;
    const uint16_t lp_dly2_offset_R = 1245;
    const uint16_t lp_dly3_offset_R = 487;
    const uint16_t lp_dly4_offset_R = 780;  

    float32_t lp_hidamp_k;       // loop high band damping coeff
    float32_t lp_lodamp_k;       // loop low baand damping coeff

    float32_t lpf1;             // lowpass filters
    float32_t lpf2;
    float32_t lpf3;
    float32_t lpf4;

    float32_t hpf1;             // highpass filters
    float32_t hpf2;
    float32_t hpf3;
    float32_t hpf4;

    float32_t lp_lowpass_f;      // loop lowpass scaled frequency
    float32_t lp_hipass_f;       // loop highpass scaled frequency 

    float32_t master_lowpass_f;
    float32_t master_lowpass_l;
    float32_t master_lowpass_r;

    const float32_t rv_time_k_max = 0.95;
    float32_t rv_time_k;         // reverb time coeff
    float32_t rv_time_scaler;    // with high lodamp settings lower the max reverb time to avoid clipping

    uint32_t lfo1_phase_acc;     // LFO 1
    uint32_t lfo1_adder;

    uint32_t lfo2_phase_acc;    // LFO 2
    uint32_t lfo2_adder;
};

#endif // _EFFECT_PLATEREV_H
