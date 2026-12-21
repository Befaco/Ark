/* Audio Library for Teensy
 * Resonator - Physical modeling resonator (FX)
 * El DSP está en InternalResonator (synth_modalvoice.cpp); aquí solo la conversión del bloque.
 */

#include "effect_resonator.h"

void AudioEffectResonator::Init(float position, int resolution)
{
    resonator_.Init(resolution);
    resonator_.SetPosition(position);
}

void AudioEffectResonator::update(void)
{
    audio_block_t *block = receiveWritable();

    if(!block) {
        // sin entrada: si la cola ya está apagada no hay nada que hacer
        if(resonator_.Silent()) return;
        block = allocate();
        if(!block) return;
        memset(block->data, 0, sizeof(block->data));
    }

    resonator_.RecalculateParams();

    float in[AUDIO_BLOCK_SAMPLES];
    float out[AUDIO_BLOCK_SAMPLES];
    for(int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) {
        in[i] = (float)block->data[i] * (1.0f / 32768.0f);
    }

    resonator_.Process(in, out);

    for(int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) {
        int32_t val = (int32_t)(out[i] * 32768.0f);
        if(val > 32767) val = 32767;
        else if(val < -32768) val = -32768;
        block->data[i] = (int16_t)val;
    }

    transmit(block);
    release(block);
}
