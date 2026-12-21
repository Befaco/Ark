#ifndef LFO_PREVIEW_H
#define LFO_PREVIEW_H

#include <Arduino.h>

class LfoPreview {
private:
  // === Posición dentro del ciclo ===
  uint16_t cyclePosition;
  uint16_t cycleLengthTics;
  uint8_t  stepsPerCycle;
  uint8_t  rangeMult;          // Multiplicador de rango (1 = normal, 2..32 = más lento)
  uint16_t cycleCount;

  // === Parámetros ===
  uint8_t  stepOffset;         // Offset de fase, en steps del ciclo base (escala con rangeMult)
  int8_t   amplitude;
  int8_t   amplitudeOffset;

  // === Random ===
  uint32_t baseSeed;

  // === Contador de tics para generatePreview ===
  uint32_t ticCounter;

  void getEffectivePosition(uint16_t &effPos, uint16_t &effCycle) const {
    uint32_t offsetTics = (uint32_t)stepOffset * 6 * rangeMult;
    uint32_t totalPos = cyclePosition + offsetTics;
    effPos = (uint16_t)(totalPos % cycleLengthTics);
    effCycle = cycleCount + (uint16_t)(totalPos / cycleLengthTics);
  }

  int16_t getRandomForCycle(uint16_t cycleNum) const {
    uint32_t h = baseSeed ^ ((uint32_t)cycleNum * 2654435761UL);
    h = h * 1664525UL + 1013904223UL;
    h = h * 1664525UL + 1013904223UL;
    return (int16_t)(h & 0xFFFF) - 32768;
  }

  // ---------------------------------------------------------------
  // Recalcula cycleLengthTics a partir de stepsPerCycle y rangeMult.
  // ---------------------------------------------------------------
  void recalcCycleLength() {
    uint32_t newLen = (uint32_t)stepsPerCycle * 6UL * (uint32_t)rangeMult;
    if (newLen > 65535UL) newLen = 65535UL;   // techo de uint16_t
    cycleLengthTics = (uint16_t)newLen;
  }

public:
  uint8_t waveform;

  LfoPreview() :
    cyclePosition(0),
    cycleLengthTics(6),
    stepsPerCycle(1),
    rangeMult(1),
    cycleCount(0),
    stepOffset(0),
    amplitude(127),
    amplitudeOffset(0),
    baseSeed(0),
    ticCounter(0),
    waveform(LFO_TRIANGLE)
  {}

  void copyFromLfo(const Lfo& src) {
    stepsPerCycle    = src.getStepsPerCycle();
    rangeMult        = src.getRange();           // mantener coherencia con setFrequency
    cycleLengthTics  = src.getCycleLengthTics(); // ya viene con rangeMult aplicado
    stepOffset       = src.getPhaseOffset();
    amplitude        = src.getAmplitude();
    amplitudeOffset  = src.getAmplitudeOffset();
    waveform         = src.getWaveform();
    baseSeed         = src.getBaseSeed();
    // Copiar posición actual para scroll lateral
    cyclePosition    = src.getCyclePosition();
    cycleCount       = src.getCycleCount();
    if (baseSeed == 0) {
      baseSeed = (uint32_t)&src;
    }
  }

  void setFrequency(uint8_t steps) {
    steps++;                       // UI 0-127 -> 1-128
    stepsPerCycle = steps;
    recalcCycleLength();
  }

  void setRange(uint8_t range) {
    range++; // mínimo es 1
    if (range > MAX_LFO_RANGE) range = MAX_LFO_RANGE;
    rangeMult = range;
    recalcCycleLength();
  }

  void setAmplitude(int8_t amp) {
    amplitude = constrain(amp, 0, 127);
  }

  void setAmplitudeOffset(int8_t offset) {
    amplitudeOffset = offset - 127;
  }

  void setPhaseOffset(int8_t offset) {
    stepOffset = constrain(offset, 0, 127);
  }

  void setWaveform(uint8_t wave) {
    waveform = wave;
  }

  uint8_t getRange() const { return rangeMult; }

  void reset() {
    cyclePosition = 0;
    cycleCount = 0;
    ticCounter = 0;
  }

  void update() {
    ticCounter++;
    cyclePosition++;
    if (cyclePosition >= cycleLengthTics) {
      cyclePosition = 0;
      cycleCount++;
    }
  }

  int8_t getValue() {
    uint16_t effPos, effCycle;
    getEffectivePosition(effPos, effCycle);

    int16_t normalizedValue = 0;

    if (waveform == LFO_RANDOM || waveform == LFO_SAMPLE_HOLD) {
      if (waveform == LFO_SAMPLE_HOLD) {
        normalizedValue = getRandomForCycle(effCycle);
      } else {
        int16_t val0 = getRandomForCycle(effCycle);
        int16_t val1 = getRandomForCycle(effCycle + 1);
        int32_t diff = (int32_t)val1 - (int32_t)val0;
        // OJO: diff*effPos se calcula en int32. Es seguro mientras
        // cycleLengthTics <= ~32768, es decir rangeMult <= 42.
        // Si algún día subes rangeMult por encima de 42, este producto
        // puede desbordar int32 -> pásalo a int64:
        normalizedValue = val0 + (int16_t)((diff * (int32_t)effPos) / cycleLengthTics);
      }
    } else {
      uint16_t phase = (uint16_t)(((uint32_t)effPos * 65536UL) / cycleLengthTics);

      switch (waveform) {
        case LFO_TRIANGLE:
          if (phase < 32768) {
            normalizedValue = ((int32_t)phase * 2) - 32768;
          } else {
            normalizedValue = 32767 - ((int32_t)(phase - 32768) * 2);
          }
          break;
        case LFO_SAW:
          normalizedValue = (int32_t)phase - 32768;
          break;
        case LFO_RAMP:
          normalizedValue = 32767 - (int32_t)phase;
          break;
        case LFO_SQUARE:
          normalizedValue = (phase < 32768) ? 32767 : -32768;
          break;
      }
    }

    int16_t scaledValue = ((normalizedValue * amplitude) >> 15) + amplitudeOffset;
    return constrain(scaledValue, -127, 127);
  }

  void generatePreview(int8_t* buffer, uint16_t bufferSize, uint8_t measures = 2) {
    // Solo resetear ticCounter, NO la posición → scroll lateral
    ticCounter = 0;

    uint32_t totalTics = 96UL * measures;
    uint32_t stepFixed = (totalTics << 8) / bufferSize;
    uint32_t currentTicFixed = 0;

    for (uint16_t i = 0; i < bufferSize; i++) {
      uint32_t targetTic = currentTicFixed >> 8;
      while (ticCounter < targetTic) {
        update();
      }
      buffer[i] = getValue();
      currentTicFixed += stepFixed;
    }
  }
};

#endif // LFO_PREVIEW_H