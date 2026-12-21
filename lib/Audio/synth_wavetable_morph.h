/* Wavetable oscillator with morphing, for the Ark's WAVETABLE device.
 * Plays a table of waves of 256 int16 samples (wave after wave, as wavetables.h loads them) and
 * crossfades sample by sample between the two waves around the position: one phase accumulator,
 * so there is nothing to keep in sync.
 * Position, 15 bits (0..32767 = first wave .. last wave, the crossfades in between spread evenly):
 * position() sets where it starts (no glide) and input 1 is added sample by sample, like the
 * other audio objects' control inputs (positive goes up the table, negative down); the sum is
 * kept inside the table. For a glide, glide the input (an AudioSynthWaveformDc, for example).
 * Input 0: frequency modulation, as AudioSynthWaveformModulated (frequencyModulation()).
 * pulseWidth() squeezes the whole wave into the first part of each cycle and leaves the rest
 * silent (PWM with the shape of the table inside the pulse). The width glides (~10 ms) and is
 * ramped sample by sample, so moving it does not click.
 * Phase and FM code taken from AudioSynthWaveformModulated (synth_waveform.cpp).
 */

#ifndef synth_wavetable_morph_h_
#define synth_wavetable_morph_h_

#include <Arduino.h>
#include <AudioStream.h>

class AudioSynthWavetableMorph : public AudioStream
{
public:
	static const uint16_t WAVE_SIZE = 256;

	AudioSynthWavetableMorph(void) : AudioStream(2, inputQueueArray) {}
	~AudioSynthWavetableMorph() {
		AUDIOSTREAM_DESCTRUCTOR;
		SAFE_RELEASE_INPUTS();}

	void frequency(float freq) {
		if (freq < 0.0f) freq = 0.0f;
		else if (freq > AUDIO_SAMPLE_RATE_EXACT / 2.0f) freq = AUDIO_SAMPLE_RATE_EXACT / 2.0f;
		phase_increment = freq * (4294967296.0f / AUDIO_SAMPLE_RATE_EXACT);
		if (phase_increment > 0x7FFE0000u) phase_increment = 0x7FFE0000;
	}
	void amplitude(float n) {	// 0 to 1.0
		n = constrain(n, 0.0f, 1.0f);
		magnitude = n * 65536.0f;
	}
	void frequencyModulation(float octaves) {
		octaves = constrain(octaves, 0.1f, 12.0f);
		modulation_factor = octaves * 4096.0f;
	}
	// nullptr = silence
	void table(const int16_t *data, uint8_t waves) {
		__disable_irq();
		table_data = data;
		table_waves = data ? waves : 0;
		__enable_irq();
	}
	// where the position starts: 0.0 = first wave, 1.0 = last wave (no glide)
	void position(float p) {
		pos_base = constrain(p, 0.0f, 1.0f) * 32767.0f;
	}

	// 1.0 = the wave as it is (off) .. 0.05 = the wave in 5% of the cycle, silence after it
	void pulseWidth(float w) {
		pwm_target = constrain(w, 0.05f, 1.0f);
	}

	virtual void update(void);

	// for the display: the position that sounds, 0..32767 (from the last update)
	int16_t lastPosition() const { return last_pos; }

private:
	audio_block_t *inputQueueArray[2];
	uint32_t phase_accumulator = 0;
	uint32_t phase_increment = 0;
	uint32_t modulation_factor = 32768;
	int32_t magnitude = 0;
	const int16_t *table_data = nullptr;
	uint8_t table_waves = 0;
	volatile int16_t pos_base = 0;      // position(), 0..32767
	volatile int16_t last_pos = 0;
	volatile float pwm_target = 1.0f;   // width asked for
	float pwm_width = 1.0f;             // width that sounds (after its glide)
};

#endif
