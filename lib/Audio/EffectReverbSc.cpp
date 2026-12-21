#include "EffectReverbSc.h"
#include "utility/dspinst.h"

// constructor, destructor y ajustes en flash: no corren en cada bloque (ITCM solo para update)
FLASHMEM AudioEffectReverbSc::AudioEffectReverbSc() {
    // Initialize delay line lengths (optimized for 44.1kHz)
    comb_lengths_[0] = 1116;
    comb_lengths_[1] = 1188;
    comb_lengths_[2] = 1277;
    comb_lengths_[3] = 1356;
    comb_lengths_[4] = 1422;
    comb_lengths_[5] = 1491;
    comb_lengths_[6] = 1557;
    comb_lengths_[7] = 1617;

    allpass_lengths_[0] = 556;
    allpass_lengths_[1] = 441;
    allpass_lengths_[2] = 341;
    allpass_lengths_[3] = 225;

    // Initialize parameters
    feedback_ = 0.85f;
    lpfreq_ = 10000.0f;
    dampening_ = 0.5f;
    hp_coeff_ = 0.0f;  // HP disabled by default (freq = 0)

    // Reserva dinamica (new -> RAM2, misma region que DMAMEM en Teensy 4)
    for (int i = 0; i < 8; i++) {
        comb_delay_[i] = new int16_t[MAX_DELAY]();  // () -> a cero
        comb_idx_[i] = 0;
        comb_filter_[i] = 0.0f;
        comb_hp_[i] = 0.0f;
        comb_hp_prev_[i] = 0.0f;
    }
    for (int i = 0; i < 4; i++) {
        allpass_delay_[i] = new int16_t[MAX_DELAY]();
        allpass_idx_[i] = 0;
    }
}

FLASHMEM AudioEffectReverbSc::~AudioEffectReverbSc() {
    AUDIOSTREAM_DESCTRUCTOR;
    SAFE_RELEASE_INPUTS();
    for (int i = 0; i < 8; i++) delete[] comb_delay_[i];
    for (int i = 0; i < 4; i++) delete[] allpass_delay_[i];
}

FLASHMEM bool AudioEffectReverbSc::ready() const {
    for (int i = 0; i < 8; i++) if (!comb_delay_[i]) return false;
    for (int i = 0; i < 4; i++) if (!allpass_delay_[i]) return false;
    return true;
}

FLASHMEM void AudioEffectReverbSc::size(float n) {
    // comentamos esta línea ya que esta protegida la variables ya fuera de la reverb?
    n = constrain(n, 0.0f, 1.0f);
    // feedback 0.70 (n=0) a 0.98 (n=1), cuadrática:
    // mitad del knob ~0.91 (~2 s), resolución fina arriba
    feedback(0.98f - 0.28f * (1.0f - n) * (1.0f - n));
    // feedback(0.98f - 0.28f * (1.0f - n) * (1.0f - n));
}

FLASHMEM void AudioEffectReverbSc::hidamp(float n) {
    n = constrain(n, 0.0f, 1.0f);
    // n=0 -> 20 kHz (sin damping), n=1 -> ~200 Hz; curva cuadratica, ajustar a oido
    lowpass(20000.0f * (1.0f - n) * (1.0f - n) + 200.0f);
}

FLASHMEM void AudioEffectReverbSc::lodamp(float n) {
    n = constrain(n, 0.0f, 1.0f);
    // n=0 -> HP off, n=1 -> 4 kHz; cuadratica para resolucion fina en la zona util (50-400 Hz)
    highpass(n * n * 4000.0f);
}


void AudioEffectReverbSc::update(void)
{
    audio_block_t *blockL, *blockR;
    audio_block_t *outL, *outR;
    
    // Get input blocks
    blockL = receiveReadOnly(0);
    blockR = receiveReadOnly(1);
    
    if (!blockL && !blockR) return;
    
    // Allocate output blocks
    outL = allocate();
    outR = allocate();
    
    if (!outL || !outR) {
        if (blockL) release(blockL);
        if (blockR) release(blockR);
        if (outL) release(outL);
        if (outR) release(outR);
        return;
    }
    
    // Process each sample in the block
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        int16_t inputL = blockL ? blockL->data[i] : 0;
        int16_t inputR = blockR ? blockR->data[i] : 0;
        
        // Mix inputs for reverb processing
        int16_t mono_input = (inputL >> 1) + (inputR >> 1);
        
        // Process through comb filters (parallel)
        int32_t comb_sum_L = 0, comb_sum_R = 0;
        
        // Left channel comb filters (0-3)
        for (int c = 0; c < 4; c++) {
            comb_sum_L += comb_process(c, mono_input);
        }
        
        // Right channel comb filters (4-7)  
        for (int c = 4; c < 8; c++) {
            comb_sum_R += comb_process(c, mono_input);
        }
        
        // Scale comb output
        int16_t comb_outL = comb_sum_L >> 2;
        int16_t comb_outR = comb_sum_R >> 2;
        
        // Process through allpass filters (series)
        int16_t reverbL = comb_outL;
        int16_t reverbR = comb_outR;
        
        // Left channel allpass chain (0-1)
        reverbL = allpass_process(0, reverbL);
        reverbL = allpass_process(1, reverbL);
        
        // Right channel allpass chain (2-3)
        reverbR = allpass_process(2, reverbR);
        reverbR = allpass_process(3, reverbR);
        
        // Wet output with saturation
        outL->data[i] = saturate16(reverbL);
        outR->data[i] = saturate16(reverbR);
    }
    
    // Transmit output blocks
    transmit(outL, 0);
    transmit(outR, 1);
    
    // Release all blocks
    if (blockL) release(blockL);
    if (blockR) release(blockR);
    release(outL);
    release(outR);
}

inline int16_t AudioEffectReverbSc::comb_process(int ch, int16_t input)
{
    // Get delayed sample
    int16_t delayed = comb_delay_[ch][comb_idx_[ch]];
    
    // Apply low-pass damping
    float filtered = int16_to_float(delayed);
    comb_filter_[ch] = filtered + dampening_ * (comb_filter_[ch] - filtered);
    
    float fb_signal = comb_filter_[ch];
    
    // Apply high-pass damping (if enabled)
    // Graves recirculate with menos energía → decaen más rápido
    if (hp_coeff_ > 0.0f) {
        comb_hp_[ch] = hp_coeff_ * (comb_hp_[ch] + fb_signal - comb_hp_prev_[ch]);
        comb_hp_prev_[ch] = fb_signal;
        fb_signal = comb_hp_[ch];
    }
    
    // Calculate feedback
    int32_t feedback_sample = float_to_int16(fb_signal * feedback_);
    
    // Store new sample in delay line
    int32_t new_sample = input + feedback_sample;
    comb_delay_[ch][comb_idx_[ch]] = saturate16(new_sample);
    
    // Update delay index
    comb_idx_[ch]++;
    if (comb_idx_[ch] >= comb_lengths_[ch]) {
        comb_idx_[ch] = 0;
    }
    
    return delayed;
}

inline int16_t AudioEffectReverbSc::allpass_process(int ch, int16_t input)
{
    // Get delayed sample
    int16_t delayed = allpass_delay_[ch][allpass_idx_[ch]];
    
    // Allpass filter calculation
    int32_t output = -input + delayed;
    int32_t store = input + (delayed >> 1);
    
    allpass_delay_[ch][allpass_idx_[ch]] = saturate16(store);
    
    // Update delay index
    allpass_idx_[ch]++;
    if (allpass_idx_[ch] >= allpass_lengths_[ch]) {
        allpass_idx_[ch] = 0;
    }
    
    return saturate16(output);
}

inline int16_t AudioEffectReverbSc::float_to_int16(float val)
{
    int32_t temp = (int32_t)(val * 32767.0f);
    return saturate16(temp);
}

inline float AudioEffectReverbSc::int16_to_float(int16_t val)
{
    return (float)val / 32767.0f;
}