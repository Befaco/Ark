/* Audio Library for Teensy 3.X
 * Copyright (c) 2014, Paul Stoffregen, paul@pjrc.com
 *
 * Development of this audio library was funded by PJRC.COM, LLC by sales of
 * Teensy and Audio Adaptor boards.  Please support PJRC's efforts to develop
 * open source software by purchasing Teensy or other PJRC products.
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

#include <Arduino.h>
#include "extmem.h"
#include "effect_delay_xfade_ext.h"


void AudioEffectDelayXfadeExt::update(void)
{
	audio_block_t *block;
	uint32_t channel, read_offset_old, read_offset_new;

	// grab incoming data and put it into the memory
	block = receiveReadOnly();
	if (memory_type >= AUDIO_MEMORY_UNDEFINED
	 || !initialisationDone) 
	{
		if (nullptr != block)
			release(block);
		return;
	}
	
	if (block) 
	{
		writeWrap(head_offset, AUDIO_BLOCK_SAMPLES, block->data);
		release(block);
	} 
	else 
	{
		zero(head_offset, AUDIO_BLOCK_SAMPLES);
	}
	head_offset += AUDIO_BLOCK_SAMPLES;
	if (head_offset >= memory_length)
		head_offset -= memory_length;

	// transmit the delayed outputs
	for (channel = 0; channel < CHANNEL_COUNT; channel++)
	{
		if (!(activemask & (1<<channel))) continue;

		block = allocate();
		if (!block) continue;
		
		// Un tiempo nuevo solo empieza cuando no hay crossfade en marcha:
		// si llegan varios durante uno, al terminar se aplica el último
		if (xfade_counter[channel] == 0 && target_delay_length[channel] != delay_length[channel])
		{
			new_delay_length[channel] = target_delay_length[channel];
			xfade_counter[channel] = xfade_samples;
		}

		read_offset_old = head_offset - delay_length[channel];
		if (delay_length[channel] > head_offset)
			read_offset_old += memory_length;

		if (xfade_counter[channel] > 0)
		{
			read_offset_new = head_offset - new_delay_length[channel];
			if (new_delay_length[channel] > head_offset)
				read_offset_new += memory_length;

			// Un bloque de cada posición; lo que quede tras el crossfade ya es la posición nueva
			int16_t old_data[AUDIO_BLOCK_SAMPLES];
			readWrap(read_offset_old, AUDIO_BLOCK_SAMPLES, old_data);
			readWrap(read_offset_new, AUDIO_BLOCK_SAMPLES, block->data);

			// Mezcla en Q16: fade out de la posición antigua, fade in de la nueva
			const uint32_t step = 65536 / xfade_samples;
			uint32_t counter = xfade_counter[channel];
			const uint32_t count = counter < AUDIO_BLOCK_SAMPLES ? counter : AUDIO_BLOCK_SAMPLES;
			for (uint32_t i = 0; i < count; i++, counter--)
			{
				const int32_t oldGain = counter * step;
				block->data[i] = (old_data[i] * oldGain + block->data[i] * (65536 - oldGain)) >> 16;
			}
			xfade_counter[channel] = counter;

			// Si terminó el crossfade, cambiar definitivamente
			if (counter == 0)
				delay_length[channel] = new_delay_length[channel];
		}
		else
		{
			readWrap(read_offset_old, AUDIO_BLOCK_SAMPLES, block->data);
		}
		
		transmit(block, channel);
		release(block);
	}
}