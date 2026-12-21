/* 4 operator FM voice (phase modulation), for the Ark's FM device.
 * One object: four oscillators wired by one of the 8 classic 4 operator algorithms, the
 * feedback of operator 4 and one attack/decay envelope for the modulation index, shared by all the
 * modulators. The four operators share a waveform, all of them made from the sine table.
 * The amplitude envelope is outside (AudioEffectExpEnvelope): gate() gives it to this object
 * so it does nothing while the voice is silent.
 * lpg() adds a slightly resonant 2 pole low pass whose cutoff follows that envelope: together
 * with the envelope's gain it behaves like a low pass gate.
 * Stereo: the whole voice is rendered twice, a little sharp on the left and a little flat on the
 * right (spread()), so the two channels beat slowly against each other. The modulation index, the
 * gain and the filter cutoff are the same for both: only the phase and the filter state are per side.
 * The setters only store values; everything is applied at the start of the next block, and the
 * index is ramped sample by sample. Sine from AudioWaveformSine (data_waveforms.c).
 */

#ifndef synth_fm4_h_
#define synth_fm4_h_

#include <Arduino.h>
#include <AudioStream.h>
#include "effect_expenvelope.h"

class AudioSynthFM4 : public AudioStream
{
public:
	static const uint8_t ALGORITHMS = 8;
	// SIN: sine; HALF: half sine (DC removed); SQR: soft square (clipped sine);
	// ALT: a sine cycle in the first half, silence in the second
	enum Wave : uint8_t { SIN, HALF, SQR, ALT, WAVES };

	AudioSynthFM4(void) : AudioStream(0, NULL) {}
	~AudioSynthFM4() { AUDIOSTREAM_DESCTRUCTOR; }

	void gate(AudioEffectExpEnvelope *env) { amp_env = env; }
	// algorithm, waveform and low pass gate, set at once. While sounding, a change fades the old
	// sound out and then the new one in, FADE_BLOCKS each (switching at once clicks)
	static const uint8_t FADE_BLOCKS = 8;   // 11.6 ms
	void mode(uint8_t algorithm, uint8_t waveform, bool lpg) {
		mode_next = (algorithm % ALGORITHMS) | ((waveform % WAVES) << 3) | (lpg ? 32 : 0);
	}
	// the two ratios the algorithms use for operators 2 to 4 (operator 1 is the note)
	void ratios(float a, float b) { ratio_a = a; ratio_b = b; }
	// stereo width: each channel this far from the note, as a fraction of the pitch (0 = both the same)
	void spread(float s) { spread_ = s; }
	// modulation index and feedback of operator 4, in radians. solo: the feedback used instead by
	// the algorithms with no modulators, where the index does nothing
	void timbre(float index, float feedback, float solo) {
		index_max = index; feedback_max = feedback; feedback_solo = solo;
	}
	// rise of the index added every block, from the note: 1.0 = at once
	void indexAttack(float perBlock) { index_rise = perBlock; }
	// factor applied to the index every block: 1.0 = it holds
	void indexDecay(float perBlock) { index_coef = perBlock; }
	// glide: part of the distance to the note covered every block, 1.0 = no glide.
	// brightness: factor on the modulation index and the feedback (the velocity brings it down)
	void note(float freq, float amplitude, float glide, float brightness = 1.0f) {
		__disable_irq();
		freq_target = freq;
		freq_glide = glide;
		bright = brightness;
		magnitude = amplitude * 65536.0f;
		retrigger = true;
		__enable_irq();
	}

	virtual void update(void);

	// for the display: the note that sounds (Hz, 0 = silent) and the wiring of an algorithm:
	// paths as bits 0..5 = 43, 42, 41, 32, 31, 21 ("4 modulates 3"), carriers as bits 0..3 = 1..4
	float soundingFreq() const { return freq_now; }
	static void wiring(uint8_t n, uint8_t &paths, uint8_t &carriers);

private:
	// what the sample loop needs, prepared once per block
	struct Render {
		uint32_t inc[4];
		int32_t m43, m42, m41, m32, m31, m21;   // all-ones or zero: one loop for the 8 algorithms
		int32_t c1, c2, c3, c4;                 // carriers, same
		int32_t depth, step, fbDepth, gain, gainStep;   // gain ramps by gainStep every sample
	};
	// what is different in each channel
	struct Side {
		uint32_t phase[4];
		int32_t fb1, fb2;          // last two outputs of operator 4
		float lp1, lp2;            // filter state
	};
	template <uint8_t W> void render(int16_t *out, Side &s, const Render &p);   // one loop per waveform
	void lowPassGate(int16_t *left, int16_t *right, float in);

	AudioEffectExpEnvelope *amp_env = nullptr;
	Side side[2] = {};                 // 0 left (sharp), 1 right (flat)
	int32_t depth = 0;                 // modulation depth of the last sample
	int32_t magnitude = 0;
	int32_t gain_now = -1;             // gain of the last block (-1 = silent: the next one starts at its own)
	float freq_target = 0.0f, freq_now = 0.0f, freq_glide = 1.0f;
	float ratio_a = 1.0f, ratio_b = 1.0f;
	float spread_ = 0.002f;
	float bright = 1.0f;                     // from the velocity: 1.0 = the index as it is
	float index_max = 0.0f, feedback_max = 0.0f, feedback_solo = 0.0f;
	float index_env = 0.0f, index_coef = 1.0f, index_rise = 1.0f;
	bool rising = false;                     // the index is in its attack
	volatile uint8_t mode_next = 0;          // mode() asked for: algorithm | waveform << 3 | lpg << 5
	uint8_t mode_now = 0;                    // the one that sounds
	int8_t fade = 0;                         // 0 none, 1.. blocks of fade out, ..-1 of fade in
	float k1 = 0.0f, k2 = 0.0f, k3 = 0.0f;   // coefficients of the last sample
	volatile bool retrigger = false;
};

#endif
