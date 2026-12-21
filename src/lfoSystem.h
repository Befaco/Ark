#ifndef LFO_SYSTEM_H
#define LFO_SYSTEM_H

#include <Arduino.h>

enum LfoWaveform {
  LFO_TRIANGLE = 0,
  LFO_SAW = 1,
  LFO_RAMP = 2,
  LFO_SQUARE = 3,
  LFO_RANDOM = 4,
  LFO_SAMPLE_HOLD = 5
};
const int     MAX_LFO_WAVEFORMS = LFO_SAMPLE_HOLD;
const uint8_t MAX_LFO_RANGE     = 32;   // Multiplicador máx de rango (ver aviso en getValue)

class Lfo {
private:
  // === Posición dentro del ciclo ===
  uint16_t cyclePosition;      // 0 a (cycleLengthTics - 1)
  uint16_t cycleLengthTics;    // stepsPerCycle * 6 * rangeMult
  uint8_t  stepsPerCycle;      // Frecuencia en steps (tras ++: 1-128, menos = más rápido)
  uint8_t  rangeMult;          // Multiplicador de rango (1 = normal, 2,3,4... = más lento)
  uint16_t cycleCount;         // Ciclos completados (para random determinista)
  uint32_t localTicOffset;     // Descuadre propio respecto a globalTic (para reset duro)

  // === Parámetros ===
  uint8_t  stepOffset;         // Offset de fase, en steps del ciclo base (escala con rangeMult)
  int8_t   amplitude;
  int8_t   amplitudeOffset;
  uint8_t  waveform;

  // === Random ===
  uint32_t baseSeed;

  // === Puntero al contador global de tics del sistema ===
  const uint32_t* globalTicPtr;

  // ---------------------------------------------------------------
  // Recalcula cycleLengthTics y resincroniza la posición con el tic
  // global, teniendo en cuenta el descuadre propio (localTicOffset).
  // Llamar tras cambiar stepsPerCycle, rangeMult o tras un reset.
  // ---------------------------------------------------------------
  void recalcCycle() {
    uint32_t newLen = (uint32_t)stepsPerCycle * 6UL * (uint32_t)rangeMult;
    if (newLen > 65535UL) newLen = 65535UL;   // techo de uint16_t
    cycleLengthTics = (uint16_t)newLen;

    uint32_t gt = (globalTicPtr != nullptr) ? *globalTicPtr : 0;
    uint32_t effTic = (gt >= localTicOffset) ? (gt - localTicOffset) : 0;  // guarda underflow

    cyclePosition = (uint16_t)(effTic % cycleLengthTics);
    cycleCount    = (uint16_t)(effTic / cycleLengthTics);
  }

  // ---------------------------------------------------------------
  // Calcular posición efectiva (con stepOffset aplicado).
  // Devuelve posición y ciclo ajustados sin tocar el estado real.
  // ---------------------------------------------------------------
  void getEffectivePosition(uint16_t &effPos, uint16_t &effCycle) const {
    uint32_t offsetTics = (uint32_t)stepOffset * 6 * rangeMult;
    uint32_t totalPos = cyclePosition + offsetTics;
    effPos = (uint16_t)(totalPos % cycleLengthTics);
    effCycle = cycleCount + (uint16_t)(totalPos / cycleLengthTics);
  }

  // Fase 0-65535 calculada desde posición efectiva
  // NOT IN USE
  // uint16_t getPhase() const {
  //   uint16_t effPos, effCycle;
  //   getEffectivePosition(effPos, effCycle);
  //   return (uint16_t)(((uint32_t)effPos * 65536UL) / cycleLengthTics);
  // }

  int16_t getRandomForCycle(uint16_t cycleNum) const {
    uint32_t h = baseSeed ^ ((uint32_t)cycleNum * 2654435761UL);
    h = h * 1664525UL + 1013904223UL;
    h = h * 1664525UL + 1013904223UL;
    return (int16_t)(h & 0xFFFF) - 32768;
  }

public:
  Lfo() :
    cyclePosition(0),
    cycleLengthTics(6),
    stepsPerCycle(1),
    rangeMult(1),
    cycleCount(0),
    localTicOffset(0),
    stepOffset(0),
    amplitude(127),
    amplitudeOffset(0),
    waveform(LFO_TRIANGLE),
    baseSeed(0),
    globalTicPtr(nullptr)
  {
    baseSeed = (uint32_t)this;
  }

  // Llamado por LfoSystem::begin() para dar acceso al contador global
  void setGlobalTicPtr(const uint32_t* ptr) {
    globalTicPtr = ptr;
  }

  // ---------------------------------------------------------------
  // Configurar frecuencia (en steps). Resincroniza con el tic global.
  // ---------------------------------------------------------------
  void setFrequency(uint8_t steps) {
    steps++;                       // UI 0-127 -> 1-128
    stepsPerCycle = steps;
    recalcCycle();
  }

  // ---------------------------------------------------------------
  // Configurar rango: multiplica la longitud del ciclo para llegar a
  // frecuencias mucho más lentas. 1 = normal, 2,3,4... (máx MAX_LFO_RANGE).
  // Si tu UI es 0-based, llama con (valor + 1).
  // ---------------------------------------------------------------
  void setRange(uint8_t range) {
    range++; // mínimo es 1
    if (range > MAX_LFO_RANGE) range = MAX_LFO_RANGE;
    rangeMult = range;
    recalcCycle();
  }

  void setAmplitude(int8_t amp) {
    amplitude = constrain(amp, 0, 127);
  }

  void setAmplitudeOffset(int8_t offset) {
    amplitudeOffset = offset - 127;
  }

  void setPhaseOffset(int8_t offset) {
    // Offset en número de steps (0-127)
    stepOffset = constrain(offset, 0, 127);
  }

  void setWaveform(uint8_t wave) {
    waveform = wave;
  }

  // === Getters ===
  uint8_t  getWaveform()        const { return waveform; }
  uint8_t  getStepsPerCycle()   const { return stepsPerCycle; }
  uint8_t  getRange()           const { return rangeMult; }
  uint8_t  getPhaseOffset()     const { return stepOffset; }
  int8_t   getAmplitude()       const { return amplitude; }
  int8_t   getAmplitudeOffset() const { return amplitudeOffset; }
  uint32_t getBaseSeed()        const { return baseSeed; }
  uint16_t getCyclePosition()   const { return cyclePosition; }
  uint16_t getCycleLengthTics() const { return cycleLengthTics; }
  uint16_t getCycleCount()      const { return cycleCount; }
  // NOT IN USE
  // uint16_t getCurrentPhase()    const { return getPhase(); }

  // ---------------------------------------------------------------
  // Reset completo (lo usa LfoSystem en resetAll/begin): fase a 0 y
  // borra el descuadre. Pensado para el reset global, cuando globalTic
  // vuelve a 0.
  // ---------------------------------------------------------------
  void reset() {
    cyclePosition  = 0;
    cycleCount     = 0;
    localTicOffset = 0;
  }

  // ---------------------------------------------------------------
  // Reset 'duro' por-LFO desde el secuenciador: la fase arranca de 0
  // AHORA. El descuadre con globalTic queda guardado en localTicOffset,
  // así el reset se mantiene aunque luego cambies frecuencia o rango.
  // ---------------------------------------------------------------
  void retrigger() {
    uint32_t gt = (globalTicPtr != nullptr) ? *globalTicPtr : 0;
    localTicOffset = gt;
    cyclePosition  = 0;
    cycleCount     = 0;
  }

  // ---------------------------------------------------------------
  void update() {
    cyclePosition++;
    if (cyclePosition >= cycleLengthTics) {
      cyclePosition = 0;
      cycleCount++;
    }
  }

  // ---------------------------------------------------------------
  int8_t getValue() {
    // Calcular posición efectiva (con stepOffset) una sola vez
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
        // AVISO OVERFLOW: diff*effPos se calcula en int32. Es seguro
        // mientras rangeMult <= 42 (cycleLengthTics <= ~32768; el peor
        // caso 65535*32255 cabe en INT32_MAX). Si algún día subes el
        // rango por encima de 42, pasa ESTE producto a 64 bits o se
        // corromperá la interpolación del random:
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

  friend class LfoPreview;
};

// =================================================================
class LfoSystem {
private:
  Lfo lfos[16];
  uint32_t globalTic;          // Contador global de tics desde el último resetAll
  bool skipNextTic;            // Ignorar el primer tic tras reset

public:
  LfoSystem() : globalTic(0), skipNextTic(false) {}

  void begin() {
    globalTic = 0;
    skipNextTic = false;
    for (int i = 0; i < 16; i++) {
      lfos[i].setGlobalTicPtr(&globalTic);
      lfos[i].reset();
    }
  }

  void tick() {
    if (skipNextTic) {
      skipNextTic = false;
      return;
    }
    globalTic++;
    for (int i = 0; i < 16; i++) {
      lfos[i].update();
    }
  }

  // Reset global: vuelve a poner el contador a 0 y resetea los 16 LFOs.
  void resetAll() {
    globalTic = 0;
    skipNextTic = true;
    for (int i = 0; i < 16; i++) {
      lfos[i].reset();
    }
  }

  // Reset 'duro' de un LFO concreto desde el secuenciador.
  void retrigger(uint8_t index) {
    lfos[index % 16].retrigger();
  }

  Lfo& getLfo(uint8_t index) {
    return lfos[index % 16];
  }

  int8_t getValue(uint8_t index) {
    return lfos[index % 16].getValue();
  }
};

#endif // LFO_SYSTEM_H
