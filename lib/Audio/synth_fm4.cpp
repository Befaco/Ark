/* 4 operator FM voice: see synth_fm4.h */

#include <Arduino.h>
#include "synth_fm4.h"

extern "C" {
extern const int16_t AudioWaveformSine[257];
}

namespace {

// routing, one bit per path: "43" = operator 4 modulates operator 3
enum : uint8_t { M43 = 1, M42 = 2, M41 = 4, M32 = 8, M31 = 16, M21 = 32 };
// where the ratio of operators 2, 3 and 4 comes from
enum : uint8_t { ONE, TWO, RA, RB };

struct Algorithm {
	uint8_t mods;      // M43..M21
	uint8_t carriers;  // bit 0 = operator 1 ... bit 3 = operator 4
	uint8_t src[3];    // operators 2, 3, 4
	uint8_t index;     // top of the modulation index, 128 = full: the chains need less
};

const Algorithm algorithms[AudioSynthFM4::ALGORITHMS] PROGMEM = {
	{M43 | M32 | M21,  0b0001, {RA, RB, RB}, 64},    // 4>3>2>1
	{M42 | M32 | M21,  0b0001, {RA, RA, RB}, 77},    // (4+3)>2>1
	{M41 | M32 | M21,  0b0001, {RA, RA, RB}, 77},    // (4 + 3>2)>1
	{M43 | M31 | M21,  0b0001, {RA, RB, RB}, 77},    // (4>3 + 2)>1
	{M43 | M21,        0b0101, {RA, ONE, RB}, 128},  // 4>3, 2>1
	{M43 | M42 | M41,  0b0111, {RB, TWO, RA}, 128},  // 4>(1,2,3)
	{M43,              0b0111, {RA, RB, RA}, 128},   // 4>3, 2, 1
	{0,                0b1111, {RA, RB, TWO}, 128},  // 1, 2, 3, 4
};

// radians -> phase offset per unit of a modulator sample (1 cycle = 2^32, full scale = 2^15)
constexpr float RAD_TO_DEPTH = 131072.0f / 6.2831853f;
// above this modulator frequency the index goes down with the note, against aliasing
constexpr float ALIAS_HZ = 2000.0f;

inline int32_t sine(uint32_t ph) __attribute__((always_inline));
inline int32_t sine(uint32_t ph)
{
	const uint32_t i = ph >> 24;
	const int32_t f = (ph >> 8) & 0xFFFF;
	return (AudioWaveformSine[i] * (0x10000 - f) + AudioWaveformSine[i + 1] * f) >> 16;
}

// output level of every sound, 128 = as it comes: [0] VCA, [1] low pass gate; waveform * 8 + algorithm.
// Measured on a computer: everything goes towards 5 dB under a full scale sine, and no further up
// than the worst peak of that sound allows (no clipping)
const uint8_t levels[2][AudioSynthFM4::WAVES * AudioSynthFM4::ALGORITHMS] PROGMEM = {
	{
		 73,  66,  88,  70,  89, 128,  89, 117,   // SIN
		128, 123, 122, 130, 151, 187, 171, 187,   // HALF
		 73,  71,  72,  70,  74, 137,  93, 110,   // SQR
		109, 128, 128, 118, 128, 128, 128, 128,   // ALT
	}, {
		101, 102, 102, 103, 115, 116, 134, 140,   // SIN
		168, 166, 168, 170, 182, 184, 217, 224,   // HALF
		126, 127, 126, 126, 128, 132, 131, 150,   // SQR
		102, 103, 106, 102, 111, 127, 137, 154,   // ALT
	}
};

// DC of a half sine, full scale / pi
constexpr int32_t HALF_DC = 10430;

// the waveforms, from the sine table: no more tables and no memory per voice
template <uint8_t W>
inline int32_t osc(uint32_t ph) __attribute__((always_inline));
template <uint8_t W>
inline int32_t osc(uint32_t ph)
{
	const int32_t firstHalf = ~((int32_t)ph >> 31);   // all-ones in the first half of the cycle
	if (W == AudioSynthFM4::HALF) return (sine(ph) & firstHalf) - HALF_DC;
	if (W == AudioSynthFM4::ALT) return sine(ph << 1) & firstHalf;
	if (W == AudioSynthFM4::SQR) {
		const int32_t v = sine(ph) * 3;
		return v > 24000 ? 24000 : (v < -24000 ? -24000 : v);
	}
	return sine(ph);
}

// low pass gate: cutoff range, damping (1 / Q) and input level, which leaves room for the resonance
constexpr float LPG_MIN_HZ = 60.0f;
constexpr float LPG_MAX_HZ = 5500.0f;
// the cutoff follows the note by half (half an octave per octave), unchanged at middle C
constexpr float LPG_TRACK_HZ = 261.63f;
constexpr float LPG_TOP_HZ = 15000.0f;
constexpr float LPG_DAMP = 0.85f;
constexpr float LPG_LEVEL = 0.55f;

} // namespace

// state variable low pass (trapezoidal, stable at any cutoff). The cutoff goes with the square of
// the envelope: it falls fast at first and leaves a long dull tail, as a vactrol does
void AudioSynthFM4::lowPassGate(int16_t *left, int16_t *right, float in)
{
	const float env = amp_env->getGain();
	const float open = 0.35f + 0.65f * (magnitude * (1.0f / 65536.0f));   // softer notes, duller
	const float track = sqrtf(freq_now * (1.0f / LPG_TRACK_HZ));
	float hz = LPG_MIN_HZ + (LPG_MAX_HZ - LPG_MIN_HZ) * env * env * open * track;
	if (hz > LPG_TOP_HZ) hz = LPG_TOP_HZ;
	const float g = tanf(hz * (3.14159265f / AUDIO_SAMPLE_RATE_EXACT));
	const float t1 = 1.0f / (1.0f + g * (g + LPG_DAMP));
	const float t2 = g * t1;
	const float t3 = g * t2;
	if (k1 == 0.0f) { k1 = t1; k2 = t2; k3 = t3; }   // from silence: no ramp
	const float s1 = (t1 - k1) * (1.0f / AUDIO_BLOCK_SAMPLES);
	const float s2 = (t2 - k2) * (1.0f / AUDIO_BLOCK_SAMPLES);
	const float s3 = (t3 - k3) * (1.0f / AUDIO_BLOCK_SAMPLES);
	int16_t *const data[2] = {left, right};
	for (uint8_t c = 0; c < 2; c++) {   // same cutoff, a filter state each
		int16_t *const d = data[c];
		float a1 = k1, a2 = k2, a3 = k3, z1 = side[c].lp1, z2 = side[c].lp2;
		for (uint32_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
			a1 += s1; a2 += s2; a3 += s3;
			const float v3 = d[i] * in - z2;
			const float v1 = a1 * z1 + a2 * v3;
			const float v2 = z2 + a2 * z1 + a3 * v3;
			z1 = 2.0f * v1 - z1;
			z2 = 2.0f * v2 - z2;
			d[i] = v2 > 32767.0f ? 32767 : (v2 < -32767.0f ? -32767 : (int16_t)v2);
		}
		side[c].lp1 = z1; side[c].lp2 = z2;
	}
	k1 = t1; k2 = t2; k3 = t3;
}

template <uint8_t W>
void AudioSynthFM4::render(int16_t *out, Side &s, const Render &p)
{
	uint32_t p1 = s.phase[0], p2 = s.phase[1], p3 = s.phase[2], p4 = s.phase[3];
	int32_t y1 = s.fb1, y2 = s.fb2;
	int32_t d = p.depth, g = p.gain;
	for (uint32_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
		d += p.step;
		const int32_t o4 = osc<W>(p4 + (uint32_t)((y1 + y2) >> 1) * (uint32_t)p.fbDepth);
		y2 = y1;
		y1 = o4;
		const int32_t o3 = osc<W>(p3 + (uint32_t)(o4 & p.m43) * (uint32_t)d);
		const int32_t o2 = osc<W>(p2 + (uint32_t)((o4 & p.m42) + (o3 & p.m32)) * (uint32_t)d);
		const int32_t o1 = osc<W>(p1 + (uint32_t)((o4 & p.m41) + (o3 & p.m31) + (o2 & p.m21)) * (uint32_t)d);
		const int32_t mix = (o1 & p.c1) + (o2 & p.c2) + (o3 & p.c3) + (o4 & p.c4);
		g += p.gainStep;
		out[i] = (g * mix) >> 16;   // gain * carriers <= 65536: fits
		p1 += p.inc[0];
		p2 += p.inc[1];
		p3 += p.inc[2];
		p4 += p.inc[3];
	}
	s.phase[0] = p1; s.phase[1] = p2; s.phase[2] = p3; s.phase[3] = p4;
	s.fb1 = y1; s.fb2 = y2;
}

void AudioSynthFM4::wiring(uint8_t n, uint8_t &paths, uint8_t &carriers)
{
	paths = algorithms[n < ALGORITHMS ? n : 0].mods;
	carriers = algorithms[n < ALGORITHMS ? n : 0].carriers;
}

void AudioSynthFM4::update(void)
{
	if (!amp_env || amp_env->isSilent()) {
		freq_now = 0.0f;       // the next note starts from scratch
		side[0].lp1 = side[0].lp2 = side[1].lp1 = side[1].lp2 = 0.0f;
		k1 = 0.0f;
		gain_now = -1;
		return;
	}
	audio_block_t *block = allocate();
	if (!block) return;
	audio_block_t *blockR = allocate();
	if (!blockR) { release(block); return; }

	// a change of mode: at once from silence, else this block is the last of the old one
	const uint8_t next = mode_next;
	if (freq_now == 0.0f) { mode_now = next; fade = 0; }
	else if (fade == 0 && next != mode_now) fade = 1;
	const uint8_t alg = mode_now & 7;
	const uint8_t wave = (mode_now >> 3) & 3;
	const bool lpg_on = mode_now & 32;

	if (retrigger) {
		retrigger = false;
		if (freq_now == 0.0f) {   // from silence: same attack every time
			for (Side &s : side) {
				s.phase[0] = s.phase[1] = s.phase[2] = s.phase[3] = 0;
				s.fb1 = s.fb2 = 0;
			}
			depth = 0;
			freq_now = freq_target;
			index_env = 0.0f;
		}
		rising = true;             // a sounding voice goes up from where its index is
	}
	if (freq_now == 0.0f) freq_now = freq_target;
	freq_now += (freq_target - freq_now) * freq_glide;

	const Algorithm &a = algorithms[alg];
	const float src[4] = {1.0f, 2.0f, ratio_a, ratio_b};
	const float r[4] = {1.0f, src[a.src[0]], src[a.src[1]], src[a.src[2]]};
	Render p, pR;
	for (int k = 0; k < 4; k++) {
		float f = freq_now * r[k] * (1.0f + spread_);
		if (f > 20000.0f) f = 20000.0f;
		p.inc[k] = f * (4294967296.0f / AUDIO_SAMPLE_RATE_EXACT);
		f = freq_now * r[k] * (1.0f - spread_);
		if (f > 20000.0f) f = 20000.0f;
		pR.inc[k] = f * (4294967296.0f / AUDIO_SAMPLE_RATE_EXACT);
	}

	// highest modulator, to tame the index on high notes
	float top = 0.0f;
	if (a.mods & (M43 | M42 | M41)) top = r[3];
	if ((a.mods & (M32 | M31)) && r[2] > top) top = r[2];
	if ((a.mods & M21) && r[1] > top) top = r[1];
	top *= freq_now;
	const float tame = top > ALIAS_HZ ? ALIAS_HZ / top : 1.0f;
	const float top4 = freq_now * r[3];
	const int32_t fbDepth = (a.mods ? feedback_max : feedback_solo) * (top4 > ALIAS_HZ ? ALIAS_HZ / top4 : 1.0f) * bright * RAD_TO_DEPTH;

	if (rising) {
		index_env += index_rise;
		if (index_env >= 1.0f) { index_env = 1.0f; rising = false; }
	}
	const int32_t target = index_max * index_env * tame * (a.index * (1.0f / 128.0f)) * bright * RAD_TO_DEPTH;
	if (!rising) index_env *= index_coef;
	if (index_env < 0.0001f) index_env = 0.0f;
	p.depth = depth;
	p.step = (target - depth) / (int32_t)AUDIO_BLOCK_SAMPLES;
	p.fbDepth = fbDepth;
	depth = target;

	p.m43 = -(int32_t)((a.mods & M43) != 0);
	p.m42 = -(int32_t)((a.mods & M42) != 0);
	p.m41 = -(int32_t)((a.mods & M41) != 0);
	p.m32 = -(int32_t)((a.mods & M32) != 0);
	p.m31 = -(int32_t)((a.mods & M31) != 0);
	p.m21 = -(int32_t)((a.mods & M21) != 0);
	p.c1 = -(int32_t)(a.carriers & 1);
	p.c2 = -(int32_t)((a.carriers >> 1) & 1);
	p.c3 = -(int32_t)((a.carriers >> 2) & 1);
	p.c4 = -(int32_t)((a.carriers >> 3) & 1);
	// carriers are averaged and levelled: no algorithm can clip. The low pass gate is levelled
	// inside the filter, so what goes into it always fits in 16 bits
	const uint8_t level = levels[lpg_on][wave * ALGORITHMS + alg];
	p.gain = magnitude / __builtin_popcount(a.carriers);
	if (!lpg_on) p.gain = (p.gain * level) >> 7;
	// a new velocity while it sounds: the gain goes to it over the block (a step clicks)
	if (gain_now < 0) gain_now = p.gain;
	p.gainStep = (p.gain - gain_now) / (int32_t)AUDIO_BLOCK_SAMPLES;
	const int32_t gain_target = p.gain;
	p.gain = gain_now;
	gain_now = gain_target;

	// the rest is the same for both channels
	pR.m43 = p.m43; pR.m42 = p.m42; pR.m41 = p.m41; pR.m32 = p.m32; pR.m31 = p.m31; pR.m21 = p.m21;
	pR.c1 = p.c1; pR.c2 = p.c2; pR.c3 = p.c3; pR.c4 = p.c4;
	pR.depth = p.depth; pR.step = p.step; pR.fbDepth = p.fbDepth; pR.gain = p.gain; pR.gainStep = p.gainStep;
	switch (wave) {
		case HALF: render<HALF>(block->data, side[0], p); render<HALF>(blockR->data, side[1], pR); break;
		case SQR:  render<SQR>(block->data, side[0], p);  render<SQR>(blockR->data, side[1], pR); break;
		case ALT:  render<ALT>(block->data, side[0], p);  render<ALT>(blockR->data, side[1], pR); break;
		default:   render<SIN>(block->data, side[0], p);  render<SIN>(blockR->data, side[1], pR); break;
	}
	if (lpg_on) lowPassGate(block->data, blockR->data, level * (LPG_LEVEL / 128.0f));

	if (fade != 0) {
		constexpr int32_t LENGTH = FADE_BLOCKS * AUDIO_BLOCK_SAMPLES;
		// first sample of this block, counted from the silent end of the ramp
		int32_t x = fade > 0 ? LENGTH - 1 - (fade - 1) * AUDIO_BLOCK_SAMPLES : (FADE_BLOCKS + fade) * AUDIO_BLOCK_SAMPLES;
		const int32_t dx = fade > 0 ? -1 : 1;
		for (uint32_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++, x += dx) {
			const uint32_t t = x * (32768 / LENGTH);                        // 0..1 in Q15
			const uint32_t g = (((t * t) >> 15) * (98304 - 2 * t)) >> 15;   // S curve: no corners
			block->data[i] = (block->data[i] * (int32_t)g) >> 15;
			blockR->data[i] = (blockR->data[i] * (int32_t)g) >> 15;
		}
		if (fade < 0) fade++;
		else if (fade < FADE_BLOCKS) fade++;
		else {                   // silent here: the new mode starts clean
			mode_now = next;
			side[0].lp1 = side[0].lp2 = side[1].lp1 = side[1].lp2 = 0.0f;
			k1 = 0.0f;
			fade = -FADE_BLOCKS;
		}
	}

	transmit(block, 0);
	transmit(blockR, 1);
	release(block);
	release(blockR);
}
