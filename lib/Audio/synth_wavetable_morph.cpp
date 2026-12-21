/* Wavetable oscillator with morphing: see synth_wavetable_morph.h */

#include <Arduino.h>
#include "synth_wavetable_morph.h"
#include "utility/dspinst.h"

void AudioSynthWavetableMorph::update(void)
{
	audio_block_t *block, *moddata;
	uint32_t phasedata[AUDIO_BLOCK_SAMPLES];
	uint32_t i, ph;
	const uint32_t inc = phase_increment;

	moddata = receiveReadOnly(0);
	audio_block_t *posmod = receiveReadOnly(1);   // position modulation, sample by sample

	// phase of every output sample of this update (as AudioSynthWaveformModulated)
	ph = phase_accumulator;
	if (moddata) {
		// Frequency Modulation
		int16_t *bp = moddata->data;
		for (i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
			int32_t n = (*bp++) * modulation_factor; // n is # of octaves to mod
			int32_t ipart = n >> 27; // 4 integer bits
			n &= 0x7FFFFFF;          // 27 fractional bits
			#ifdef IMPROVE_EXPONENTIAL_ACCURACY
			// exp2 polynomial suggested by Stefan Stenzel on "music-dsp"
			// mail list, Wed, 3 Sep 2014 10:08:55 +0200
			int32_t x = n << 3;
			n = multiply_accumulate_32x32_rshift32_rounded(536870912, x, 1494202713);
			int32_t sq = multiply_32x32_rshift32_rounded(x, x);
			n = multiply_accumulate_32x32_rshift32_rounded(n, sq, 1934101615);
			n = n + (multiply_32x32_rshift32_rounded(sq,
				multiply_32x32_rshift32_rounded(x, 1358044250)) << 1);
			n = n << 1;
			#else
			// exp2 algorithm by Laurent de Soras
			// https://www.musicdsp.org/en/latest/Other/106-fast-exp2-approximation.html
			n = (n + 134217728) << 3;

			n = multiply_32x32_rshift32_rounded(n, n);
			n = multiply_32x32_rshift32_rounded(n, 715827883) << 3;
			n = n + 715827882;
			#endif
			uint32_t scale = n >> (14 - ipart);
			uint64_t phstep = (uint64_t)inc * scale;
			uint32_t phstep_msw = phstep >> 32;
			if (phstep_msw < 0x7FFE) {
				ph += phstep >> 16;
			} else {
				ph += 0x7FFE0000;
			}
			phasedata[i] = ph;
		}
		release(moddata);
	} else {
		for (i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
			phasedata[i] = ph;
			ph += inc;
		}
	}
	phase_accumulator = ph;


	const int16_t *data = table_data;
	const uint8_t waves = table_waves;
	if (magnitude == 0 || !data || !waves || !(block = allocate())) {
		if (posmod) release(posmod);
		return;
	}

	// position: position() plus input 1, sample by sample, inside 0..32767 (15 bits = the whole
	// table). Times the crossfades in the table: wave index above bit 15, crossfade in the 15 below
	const int32_t base = pos_base;
	const int16_t *pm = posmod ? posmod->data : nullptr;
	const int32_t gaps = waves - 1;
	// PWM width: one-pole glide per block (~10 ms), then a linear ramp of the pulse end and of
	// the reading speed inside the block
	const float wFrom = pwm_width;
	float wTo = wFrom + (pwm_target - wFrom) * 0.25f;
	if (fabsf(pwm_target - wTo) < 0.0005f) wTo = pwm_target;
	pwm_width = wTo;
	const bool pwm = wFrom < 1.0f || wTo < 1.0f;
	int64_t pwmLimit = (int64_t)(wFrom * 4294967296.0f);   // phase where the pulse ends
	const int64_t pwmLimitStep = ((int64_t)(wTo * 4294967296.0f) - pwmLimit) / AUDIO_BLOCK_SAMPLES;
	int32_t pwmGain = (int32_t)(65536.0f / wFrom);           // 16.16 reading speed inside it
	const int32_t pwmGainStep = ((int32_t)(65536.0f / wTo) - pwmGain) / (int32_t)AUDIO_BLOCK_SAMPLES;
	for (i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
		int32_t p = base + (pm ? pm[i] : 0);
		if (p > 32767) p = 32767;
		if (p < 0) p = 0;
		const int32_t q = p * gaps;
		const uint32_t w = q >> 15;
		const int32_t xf = q & 0x7FFF;     // crossfade towards wave w + 1, 15 bits

		ph = phasedata[i];
		if (pwm) {
			// PWM: after the pulse, silence; inside it, the whole wave read faster
			const int64_t lim = pwmLimit;
			const uint32_t g = pwmGain;
			pwmLimit += pwmLimitStep;
			pwmGain += pwmGainStep;
			if ((int64_t)ph >= lim) { block->data[i] = 0; continue; }
			// the ramped speed can be a hair over 1 / width: stay inside the wave
			const uint64_t r = ((uint64_t)ph * g) >> 16;
			ph = r > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)r;
		}
		const uint32_t index = ph >> 24;
		const uint32_t index2 = (index + 1) & 255;
		const int32_t s = (ph >> 8) & 0xFFFF;

		const int16_t *wa = data + w * WAVE_SIZE;
		// sample * 65536, interpolated inside the wave
		int32_t a = wa[index] * (0x10000 - s) + wa[index2] * s;
		if (xf) {
			const int16_t *wb = wa + WAVE_SIZE;
			const int32_t b = wb[index] * (0x10000 - s) + wb[index2] * s;
			// crossfade between the two waves (both are sample * 65536: >> 16 to stay in range)
			a = multiply_32x32_rshift32(a, (0x8000 - xf) << 16) + multiply_32x32_rshift32(b, xf << 16);
			a <<= 1;
		}
		block->data[i] = multiply_32x32_rshift32(a, magnitude);
	}
	{	// for the display: the position of the last sample
		int32_t p = base + (pm ? pm[AUDIO_BLOCK_SAMPLES - 1] : 0);
		last_pos = p > 32767 ? 32767 : (p < 0 ? 0 : p);
	}
	if (posmod) release(posmod);

	transmit(block);
	release(block);
}
