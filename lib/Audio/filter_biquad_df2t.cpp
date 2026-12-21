/* Audio Library for Teensy - Biquad Filter (Transposed Direct Form II, float)
 * Based on the original AudioFilterBiquad by Paul Stoffregen
 * Modified to use DF2T topology with float arithmetic for improved
 * numerical stability at low frequencies.
 *
 * Original copyright (c) 2014, Paul Stoffregen, paul@pjrc.com
 * DF2T modification by Tesseract Modular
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
#include "filter_biquad_df2t.h"

#if defined(__ARM_ARCH_7EM__)

void AudioFilterBiquad_DF2T::update(void)
{
	audio_block_t *block;

	block = receiveWritable();
	if (!block) return;

	if (numStages == 0) {
		// No stages configured - pass silence
		// (original filter also passes silence by default)
		transmit(block);
		release(block);
		return;
	}

	int16_t *data = block->data;

	for (uint8_t stage = 0; stage < numStages; stage++) {
		// Load coefficients into local variables for speed
		const float b0 = coef[stage].b0;
		const float b1 = coef[stage].b1;
		const float b2 = coef[stage].b2;
		const float a1 = coef[stage].a1;
		const float a2 = coef[stage].a2;
		float s1 = state[stage].s1;
		float s2 = state[stage].s2;

		for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
			float input = (float)data[i];

			// Transposed Direct Form II
			float output = b0 * input + s1;
			s1 = b1 * input - a1 * output + s2;
			s2 = b2 * input - a2 * output;

			// Saturate to int16 range
			if (output > 32767.0f) output = 32767.0f;
			else if (output < -32768.0f) output = -32768.0f;
			data[i] = (int16_t)(output + 0.5f * (output > 0 ? 1.0f : -1.0f));
		}

		// Save state back
		state[stage].s1 = s1;
		state[stage].s2 = s2;
	}

	transmit(block);
	release(block);
}

#elif defined(KINETISL)

void AudioFilterBiquad_DF2T::update(void)
{
	audio_block_t *block;
	block = receiveReadOnly();
	if (block) release(block);
}

#endif
