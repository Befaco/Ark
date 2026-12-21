/* Karplus-Strong v2 — basado en Audio Library for Teensy
 * Copyright (c) 2016, Paul Stoffregen, paul@pjrc.com (licencia MIT)
 * Modificado: decay t60 constante en toda la tesitura + control de brillo
 *             + afinacion exacta (allpass fraccional, compensa fase del one-pole)
 *             + release ajustable sin click (noteOff = amortiguar la cuerda)
 * Solo Teensy 4.x (iMXRT1062)
 */

#pragma once
#include <Arduino.h>
#include <AudioStream.h>
#include "utility/dspinst.h"

class AudioSynthKarplusStrong2 : public AudioStream
{
public:
	AudioSynthKarplusStrong2() : AudioStream(0, NULL) {
		state = 0;
		computeCoefs(lastFreq, true, brightness, decayTime);
	}

	~AudioSynthKarplusStrong2() {
		AUDIOSTREAM_DESCTRUCTOR; }

	// t60 en milisegundos (50-60000). Constante en toda la tesitura.
	void setDecayTime(float ms) {
		if (ms < 50.0f)    ms = 50.0f;
		if (ms > 60000.0f) ms = 60000.0f;
		decayTime = ms * 0.001f; // internamente en segundos
		if (state == 2) computeCoefs(lastFreq, false, brightness, decayTime);
	}

	// t60 tras noteOff() en milisegundos (10-10000). 100-200 = palm mute
	void setReleaseTime(float ms) {
		if (ms < 10.0f)    ms = 10.0f;
		if (ms > 10000.0f) ms = 10000.0f;
		releaseTime = ms * 0.001f; // internamente en segundos
	}

	// Brillo de la cuerda: 0.0 = muy apagada, 1.0 = sin filtro (metalica)
	void setBrightness(float br) {
		if (br < 0.02f) br = 0.02f;
		if (br > 1.0f)  br = 1.0f;
		brightness = br;
		if (state == 2) computeCoefs(lastFreq, false, brightness, decayTime);
	}

	void noteOn(float frequency, float velocity) {
		if (velocity > 1.0f) {
			velocity = 1.0f;  // (el original ponia 0.0f: bug)
		} else if (velocity <= 0.0f) {
			noteOff(1.0f);
			return;
		}
		magnitude = velocity * 65535.0f;
		lastFreq = frequency;
		computeCoefs(frequency, true, brightness, decayTime);
		bufferIndex = 0;
		state = 1;
	}

	// Amortigua la cuerda (release ajustable + perdida de agudos), sin click.
	// La voz se apaga sola al caer por debajo de ~-72 dB.
	void noteOff(float velocity) {
		(void)velocity;
		if (state == 2) {
			computeCoefs(lastFreq, false, brightness * releaseDarken, releaseTime);
			state = 3;
		} else if (state != 3) {
			state = 0;
		}
	}

	bool isPlaying(void) { return state != 0; }

	virtual void update(void) {
		audio_block_t *block;

		if (state == 0) return;

		if (state == 1) {
			uint32_t lo = seed;
			for (int i=0; i < bufferLen; i++) {
				lo = pseudorand(lo);
				buffer[i] = signed_multiply_32x16b(magnitude, lo);
			}
			seed = lo;
			lpState = 0;
			apX = 0;
			apY = 0;
			dcX = 0;
			dcY = 0;
			state = 2;
		}

		block = allocate();
		if (!block) {
			state = 0;
			return;
		}

		int16_t *data = block->data;
		int32_t lp  = lpState;
		int32_t apx = apX, apy = apY;
		int32_t dcx = dcX, dcy = dcY;
		int32_t peak = 0;
		const int32_t a = lpA;      // Q15
		const int32_t g = loopGain; // Q15
		const int32_t e = apC;      // Q15, puede ser negativo
		const int32_t r = 32752;    // R = 0.9995 -> DC blocker con fc ~3.5 Hz
		for (int i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
			int32_t in = buffer[bufferIndex];
			// one-pole lowpass (brillo): lp += a*(in - lp), con redondeo
			lp += (a * (in - lp) + 16384) >> 15;
			// allpass 1er orden (delay fraccional): y = e*(x - y1) + x1
			int32_t y = ((e * (lp - apy) + 16384) >> 15) + apx;
			apx = lp;
			apy = y;
			// ganancia de bucle (decay): truncamiento HACIA CERO, no redondeo.
			// El redondeo al mas cercano congela amplitudes < 0.5/(1-g) y la
			// cuerda queda en loop eterno a bajo volumen (limit cycle).
			// Truncar hacia cero garantiza decaer a cero absoluto.
			int32_t t = g * y;
			if (t < 0) t += 32767;
			int32_t out = signed_saturate_rshift(t, 16, 15);
			buffer[bufferIndex] = out; // el bucle realimenta SIN el DC blocker
			// DC blocker solo en la salida: yd = x - x1 + R*yd
			dcy = out - dcx + ((r * dcy + 16384) >> 15);
			dcx = out;
			int32_t o16 = signed_saturate_rshift(dcy, 16, 0);
			*data++ = o16;
			int32_t ao = (o16 < 0) ? -o16 : o16;
			if (ao > peak) peak = ao;
			if (++bufferIndex >= bufferLen) bufferIndex = 0;
		}
		lpState = lp;
		apX = apx;
		apY = apy;
		dcX = dcx;
		dcY = dcy;

		// nota ya inaudible (en sustain o en release): liberar la voz
		if (state >= 2 && peak < 8) state = 0;

		transmit(block);
		release(block);
	}

private:
	static uint32_t pseudorand(uint32_t lo) {
		uint32_t hi;
		hi = multiply_16bx16t(16807, lo); // 16807 * (lo >> 16)
		lo = 16807 * (lo & 0xFFFF);
		lo += (hi & 0x7FFF) << 16;
		lo += hi >> 15;
		lo = (lo & 0x7FFFFFFF) + (lo >> 31);
		return lo;
	}

	// a = brillo efectivo, t60 = tiempo de decay efectivo
	// (noteOff() llama con valores de release; el resto, con los nominales)
	void computeCoefs(float freq, bool newNote, float a, float t60) {
		// --- one-pole (brillo) ---
		int32_t qa = (int32_t)(a * 32768.0f);
		if (qa > 32767) qa = 32767;
		lpA = qa;

		// --- ganancia de bucle (decay) ---
		// ganancia por ciclo para caer 60 dB en t60 segundos
		float g = powf(0.001f, 1.0f / (freq * t60));
		// compensar la perdida del one-pole en la fundamental:
		// H(z) = a / (1 - (1-a)z^-1);  |H| = a / sqrt(1 - 2(1-a)cos(w) + (1-a)^2)
		float w = 6.28318531f * freq / AUDIO_SAMPLE_RATE_EXACT;
		float b = 1.0f - a;
		float cosw = cosf(w);
		float mag = a / sqrtf(1.0f - 2.0f*b*cosw + b*b);
		float c = (g / mag) * 32768.0f;
		if (c > 32767.0f) c = 32767.0f; // limite de estabilidad (ganancia DC < 1)
		loopGain = (int32_t)c;

		// --- afinacion exacta ---
		// retardo total del bucle = Nexacto = fs/freq
		// componentes: L (buffer) + Pf (fase del one-pole) + delta (allpass)
		float Nexact = AUDIO_SAMPLE_RATE_EXACT / freq;
		// retardo de fase del one-pole en la fundamental (en samples)
		float Pf = atanf(b * sinf(w) / (1.0f - b * cosw)) / w;
		float rest = Nexact - Pf;
		if (newNote) {
			// elegir L de forma que delta caiga en [0.1, 1.1), zona precisa del allpass
			int L = (int)(rest - 0.1f);
			if (L < 2) L = 2;
			if (L > maxLen) L = maxLen; // por debajo de C1 la afinacion ya no es exacta
			bufferLen = L;
		}
		float delta = rest - bufferLen;
		if (delta < 0.05f) delta = 0.05f; // mantener el allpass estable
		if (delta > 1.5f)  delta = 1.5f;
		apC = (int32_t)(((1.0f - delta) / (1.0f + delta)) * 32768.0f);
	}

	static constexpr int maxLen = 1349; // nota mas grave C1 (32.70 Hz)
	// cuanto se oscurece la cuerda al amortiguarla (0..1, sobre el brillo actual)
	static constexpr float releaseDarken = 0.4f;

	uint8_t  state;       // 0=silencio, 1=arrancar, 2=sonando, 3=release
	uint16_t bufferLen;
	uint16_t bufferIndex;
	int32_t  magnitude;   // nivel de la excitacion
	int32_t  lpA;         // coeficiente del one-pole, Q15
	int32_t  loopGain;    // ganancia de bucle, Q15
	int32_t  apC;         // coeficiente del allpass, Q15 (con signo)
	int32_t  lpState;     // estado del one-pole
	int32_t  apX, apY;    // estados del allpass (x[n-1], y[n-1])
	int32_t  dcX, dcY;    // estados del DC blocker de salida
	float    decayTime   = 3.0f;
	float    releaseTime = 0.15f;
	float    brightness  = 0.5f;
	float    lastFreq    = 110.0f;
	uint32_t seed = 1;    // por instancia (el original lo compartia como static)
	int16_t  buffer[maxLen];
};