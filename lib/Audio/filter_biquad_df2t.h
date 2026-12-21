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

#ifndef filter_biquad_df2t_h_
#define filter_biquad_df2t_h_

#include <Arduino.h>
#include <AudioStream.h>

#define AUDIO_BIQUAD_DF2T_MAX_STAGES 4

class AudioFilterBiquad_DF2T : public AudioStream
{
public:
	AudioFilterBiquad_DF2T(void) : AudioStream(1, inputQueueArray), numStages(0) {
		for (int i = 0; i < AUDIO_BIQUAD_DF2T_MAX_STAGES; i++) {
			// passthrough by default: b0=1, rest=0
			coef[i].b0 = 0.0f;
			coef[i].b1 = 0.0f;
			coef[i].b2 = 0.0f;
			coef[i].a1 = 0.0f;
			coef[i].a2 = 0.0f;
			state[i].s1 = 0.0f;
			state[i].s2 = 0.0f;
		}
	}
	~AudioFilterBiquad_DF2T() {
		AUDIOSTREAM_DESCTRUCTOR;
		SAFE_RELEASE_INPUTS();
	}

	virtual void update(void);

	// Set normalized float coefficients directly (Audio EQ Cookbook convention)
	// b0, b1, b2 = numerator (feedforward)
	// a1, a2     = denominator (feedback), same sign as cookbook (negated internally)
	void setCoefficients(uint32_t stage, const double *coefficients) {
		if (stage >= AUDIO_BIQUAD_DF2T_MAX_STAGES) return;
		__disable_irq();
		coef[stage].b0 = (float)coefficients[0];
		coef[stage].b1 = (float)coefficients[1];
		coef[stage].b2 = (float)coefficients[2];
		coef[stage].a1 = (float)coefficients[3];
		coef[stage].a2 = (float)coefficients[4];
		if (stage >= numStages) numStages = stage + 1;
		__enable_irq();
	}

	// Also accept int coefficients (scaled by 2^30) for compatibility
	void setCoefficients(uint32_t stage, const int *coefficients) {
		double c[5];
		const double INV_SCALE = 1.0 / 1073741824.0; // 1/2^30
		c[0] = coefficients[0] * INV_SCALE;
		c[1] = coefficients[1] * INV_SCALE;
		c[2] = coefficients[2] * INV_SCALE;
		c[3] = coefficients[3] * INV_SCALE;
		c[4] = coefficients[4] * INV_SCALE;
		setCoefficients(stage, c);
	}

	void setCoefficients(uint32_t stage, const float *coefficients) {
		if (stage >= AUDIO_BIQUAD_DF2T_MAX_STAGES) return;
		__disable_irq();
		coef[stage].b0 = coefficients[0];
		coef[stage].b1 = coefficients[1];
		coef[stage].b2 = coefficients[2];
		coef[stage].a1 = coefficients[3];
		coef[stage].a2 = coefficients[4];
		if (stage >= numStages) numStages = stage + 1;
		__enable_irq();
	}
	// ---- Standard filter types (Audio EQ Cookbook) ----

	void setLowpass(uint32_t stage, float frequency, float q = 0.7071f) {
		double w0 = frequency * (2.0 * 3.141592653589793 / AUDIO_SAMPLE_RATE_EXACT);
		double sinW0 = sin(w0);
		double cosW0 = cos(w0);
		double alpha = sinW0 / ((double)q * 2.0);
		double a0 = 1.0 + alpha;
		double inv_a0 = 1.0 / a0;
		double c[5];
		/* b0 */ c[0] = ((1.0 - cosW0) / 2.0) * inv_a0;
		/* b1 */ c[1] = (1.0 - cosW0) * inv_a0;
		/* b2 */ c[2] = c[0];
		/* a1 */ c[3] = (-2.0 * cosW0) * inv_a0;
		/* a2 */ c[4] = (1.0 - alpha) * inv_a0;
		setCoefficients(stage, c);
	}

	void setHighpass(uint32_t stage, float frequency, float q = 0.7071f) {
		double w0 = frequency * (2.0 * 3.141592653589793 / AUDIO_SAMPLE_RATE_EXACT);
		double sinW0 = sin(w0);
		double cosW0 = cos(w0);
		double alpha = sinW0 / ((double)q * 2.0);
		double a0 = 1.0 + alpha;
		double inv_a0 = 1.0 / a0;
		double c[5];
		/* b0 */ c[0] = ((1.0 + cosW0) / 2.0) * inv_a0;
		/* b1 */ c[1] = -(1.0 + cosW0) * inv_a0;
		/* b2 */ c[2] = c[0];
		/* a1 */ c[3] = (-2.0 * cosW0) * inv_a0;
		/* a2 */ c[4] = (1.0 - alpha) * inv_a0;
		setCoefficients(stage, c);
	}

	void setBandpass(uint32_t stage, float frequency, float q = 1.0f) {
		double w0 = frequency * (2.0 * 3.141592653589793 / AUDIO_SAMPLE_RATE_EXACT);
		double sinW0 = sin(w0);
		double cosW0 = cos(w0);
		double alpha = sinW0 / ((double)q * 2.0);
		double a0 = 1.0 + alpha;
		double inv_a0 = 1.0 / a0;
		double c[5];
		/* b0 */ c[0] = alpha * inv_a0;
		/* b1 */ c[1] = 0.0;
		/* b2 */ c[2] = -alpha * inv_a0;
		/* a1 */ c[3] = (-2.0 * cosW0) * inv_a0;
		/* a2 */ c[4] = (1.0 - alpha) * inv_a0;
		setCoefficients(stage, c);
	}

	void setNotch(uint32_t stage, float frequency, float q = 1.0f) {
		double w0 = frequency * (2.0 * 3.141592653589793 / AUDIO_SAMPLE_RATE_EXACT);
		double sinW0 = sin(w0);
		double cosW0 = cos(w0);
		double alpha = sinW0 / ((double)q * 2.0);
		double a0 = 1.0 + alpha;
		double inv_a0 = 1.0 / a0;
		double c[5];
		/* b0 */ c[0] = inv_a0;
		/* b1 */ c[1] = (-2.0 * cosW0) * inv_a0;
		/* b2 */ c[2] = inv_a0;
		/* a1 */ c[3] = (-2.0 * cosW0) * inv_a0;
		/* a2 */ c[4] = (1.0 - alpha) * inv_a0;
		setCoefficients(stage, c);
	}

	void setLowShelf(uint32_t stage, float frequency, float gain, float slope = 1.0f) {
		double a = pow(10.0, gain / 40.0);
		double w0 = frequency * (2.0 * 3.141592653589793 / AUDIO_SAMPLE_RATE_EXACT);
		double sinW0 = sin(w0);
		double cosW0 = cos(w0);
		double sinsq = sinW0 * sqrt((pow(a, 2.0) + 1.0) * (1.0 / (double)slope - 1.0) + 2.0 * a);
		double aMinus = (a - 1.0) * cosW0;
		double aPlus  = (a + 1.0) * cosW0;
		double a0 = (a + 1.0) + aMinus + sinsq;
		double inv_a0 = 1.0 / a0;
		double c[5];
		/* b0 */ c[0] = a * ((a + 1.0) - aMinus + sinsq) * inv_a0;
		/* b1 */ c[1] = 2.0 * a * ((a - 1.0) - aPlus) * inv_a0;
		/* b2 */ c[2] = a * ((a + 1.0) - aMinus - sinsq) * inv_a0;
		/* a1 */ c[3] = -2.0 * ((a - 1.0) + aPlus) * inv_a0;
		/* a2 */ c[4] = ((a + 1.0) + aMinus - sinsq) * inv_a0;
		setCoefficients(stage, c);
	}

	void setHighShelf(uint32_t stage, float frequency, float gain, float slope = 1.0f) {
		double a = pow(10.0, gain / 40.0);
		double w0 = frequency * (2.0 * 3.141592653589793 / AUDIO_SAMPLE_RATE_EXACT);
		double sinW0 = sin(w0);
		double cosW0 = cos(w0);
		double sinsq = sinW0 * sqrt((pow(a, 2.0) + 1.0) * (1.0 / (double)slope - 1.0) + 2.0 * a);
		double aMinus = (a - 1.0) * cosW0;
		double aPlus  = (a + 1.0) * cosW0;
		double a0 = (a + 1.0) - aMinus + sinsq;
		double inv_a0 = 1.0 / a0;
		double c[5];
		/* b0 */ c[0] = a * ((a + 1.0) + aMinus + sinsq) * inv_a0;
		/* b1 */ c[1] = -2.0 * a * ((a - 1.0) + aPlus) * inv_a0;
		/* b2 */ c[2] = a * ((a + 1.0) + aMinus - sinsq) * inv_a0;
		/* a1 */ c[3] = 2.0 * ((a - 1.0) - aPlus) * inv_a0;
		/* a2 */ c[4] = ((a + 1.0) - aMinus - sinsq) * inv_a0;
		setCoefficients(stage, c);
	}

	void setPassThru(uint32_t stage) {
		double c[5] = {1.0, 0.0, 0.0, 0.0, 0.0};
		setCoefficients(stage, c);
	}

	void setSilent(uint32_t stage) {
		double c[5] = {0.0, 0.0, 0.0, 0.0, 0.0};
		setCoefficients(stage, c);
	}

	// Clear state (filter memory) for all stages - use to avoid pops on preset change
	void clearState() {
		__disable_irq();
		for (int i = 0; i < AUDIO_BIQUAD_DF2T_MAX_STAGES; i++) {
			state[i].s1 = 0.0f;
			state[i].s2 = 0.0f;
		}
		__enable_irq();
	}

private:
	struct BiquadCoefficients {
		float b0, b1, b2, a1, a2;
	};
	struct BiquadState {
		float s1, s2;
	};

	BiquadCoefficients coef[AUDIO_BIQUAD_DF2T_MAX_STAGES];
	BiquadState state[AUDIO_BIQUAD_DF2T_MAX_STAGES];
	uint8_t numStages;
	audio_block_t *inputQueueArray[1];
};

#endif
