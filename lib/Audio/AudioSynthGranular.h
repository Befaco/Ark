// AudioSynthGranular.h  -- rev 5 (sin scanner, envolvente integrada)
// Motor granular para Teensy Audio Library.
// Un solo AudioStream, pool fijo de granos, scheduler con resolución de sample.
// Salida estéreo (canal 0 = L, canal 1 = R).
//
// Cambios sobre rev 3:
//   - ventana segmentada: el recorrido del grano dentro del bloque se parte en
//     subida / meseta / bajada. Fuera el branch de 3 vias por sample; el tramo
//     de meseta pierde ademas la tabla y la interpolacion de ventana enteras.
//   - fase de ventana incremental (wp += wInc) en vez de derivarla de age
//   - __restrict en src y en los acumuladores, variables de grano const
//   - clamps de rate restaurados (se fueron con el bloque de pitch random)
//   - getGrainView() para el dibujo en el TFT, con snapshot seguro
//
// Cambios sobre rev 4:
//   - envolvente exponencial A/R dentro del objeto: ahorra env y env2, y
//     para el motor cuando la envolvente se apaga de verdad.
//   - coste por sample: una suma. El bucle de salida ya multiplicaba por
//     norm; ahora ese factor se interpola a lo largo del bloque.
//   - la ganancia de velocity queda COMENTADA: la siguen dando amp/amp2.
//     Para reactivarla, descomentar las 3 lineas marcadas con VELGAIN.

#ifndef AUDIO_SYNTH_GRANULAR_H
#define AUDIO_SYNTH_GRANULAR_H

#include <Arduino.h>
#include <AudioStream.h>
#include <math.h>

#ifndef GRANULAR_MAX_GRAINS
#define GRANULAR_MAX_GRAINS 16
#endif

#define GRANULAR_WIN_SIZE   256

// desafinación aleatoria por grano (setDetune; PolyGrains la usa en el final de DENSITY, tipo chorus).
// Desactivada: quitar el _ para activarla
#define _GRANULAR_DETUNE
// #define GRANULAR_PITCH_LUT  256

class AudioSynthGranular : public AudioStream
{
public:
    AudioSynthGranular() : AudioStream(0, NULL)
    {
        buildTables();
        _activeGrains = 0;
        recalcDensity();
        setTexture(127);
    }

    // ------------------------------------------------------------------
    //  Fuente
    // ------------------------------------------------------------------
    void setSource(const int16_t *buffer, uint32_t frames, uint8_t channels)
    {
        __disable_irq();
        _activeGrains = 0;
        _grainCountLP = 0.0f;
        _phasor       = 0.0f;
        _onsetCount   = 0.0f;
        _src       = buffer;
        _srcFrames = frames;
        _stride    = (channels >= 2) ? 2 : 1;
        __enable_irq();
        recalcSpray();
    }

    // ------------------------------------------------------------------
    //  Nota
    // ------------------------------------------------------------------
    // 1 a 4 afinaciones. Con varias, cada grano toma una distinta:
    //   regular   -> en orden 1,2,3,4,1,2...
    //   aleatorio -> al azar entre las dadas
    // La amplitud la dan amp/amp2 (VELGAIN, ver abajo, ya no recibe vel).
    void noteOn(float r1) { _rates[0] = r1; startNote(1); }
    void noteOn(float r1, float r2)
    { _rates[0] = r1; _rates[1] = r2; startNote(2); }
    void noteOn(float r1, float r2, float r3)
    { _rates[0] = r1; _rates[1] = r2; _rates[2] = r3; startNote(3); }
    void noteOn(float r1, float r2, float r3, float r4)
    { _rates[0] = r1; _rates[1] = r2; _rates[2] = r3; _rates[3] = r4; startNote(4); }

private:
    void startNote(uint8_t n)
    {
        _numRates = n;
        _rateIdx  = 0;
        // _velGain = volumeTable[vel];                    // VELGAIN 1/3
        _envState = ENV_ATTACK;
        _playing  = true;
        
        // reset de fase + grano inmediato, alineado con la nota
        __disable_irq();
        _phasor     = 0.0f;
        _onsetCount = 0.0f;
        spawnGrain(0);
        __enable_irq();
    }

public:
    void noteOff(void) { if (_envState != ENV_IDLE) _envState = ENV_RELEASE; }

    // corte inmediato (voice stealing, cambio de sample)
    void stop(void)
    {
        _playing  = false;
        _envState = ENV_IDLE;
        _envLevel = 0.0f;
    }

    bool isPlaying(void) { return _playing || _activeGrains > 0; }

    // Tiempos en milisegundos, igual que tu decayTable[].
    // El ataque apunta a 1.2 y corta en 1.0: le falta 1/6 del recorrido.
    void setAttack(float ms)  { _atkCoef = coefFor(ms, 1.0f / 6.0f); }
    // El release corta en -62 dB.
    void setRelease(float ms) { _relCoef = coefFor(ms, 0.0008f); }

    int32_t getActiveGrains(void) { return _activeGrains; }

    // Snapshot para el dibujo en el TFT. Llamar desde el bucle de UI,
    // nunca desde audio. Corta interrupciones menos de medio microsegundo.
    struct GrainView {
        uint8_t pos;   // 0..157, misma escala que wavePreview[]
        uint8_t amp;   // 0..255, valor actual de la ventana
    };

    int getGrainView(GrainView *out, int maxOut)
    {
        if (_srcFrames == 0 || out == nullptr) return 0;
        const float sc = 158.0f / (float)_srcFrames;
        __disable_irq();
        int n = _activeGrains;
        if (n > maxOut) n = maxOut;
        Grain snap[GRANULAR_MAX_GRAINS];
        for (int i = 0; i < n; i++) snap[i] = _grains[i];
        __enable_irq();

        for (int i = 0; i < n; i++) {
            int p = (int)((float)snap[i].posInt * sc);
            if (p < 0) p = 0; else if (p > 157) p = 157;
            out[i].pos = (uint8_t)p;
            float w = windowAt(snap[i].age, snap[i].rampFrames, snap[i].tailStart,
                               snap[i].len, snap[i].rampInc);
            out[i].amp = (uint8_t)(w * 255.0f);
        }
        return n;
    }

    uint8_t getPositionPixel(void) const { return (uint8_t)(_position * 157.0f); }

    // ------------------------------------------------------------------
    //  Parámetros
    // ------------------------------------------------------------------

    // 0..254. Posición del cabezal. Modulable: es el barrido.
    void setPosition(uint8_t val254) { _position = (float)val254 * (1.0f / 254.0f); }

    // Tamaño de grano más grande (SIZE al máximo). Por defecto 200 ms; PolyGrains lo sube.
    // No cuesta RAM ni CPU: los granos leen el sample en su sitio y como mucho suenan
    // GRANULAR_MAX_GRAINS a la vez. Se aplica en el siguiente setGrainSize().
    void setMaxGrainMs(float ms) { _maxGrainMs = (ms < 10.0f) ? 10.0f : ms; }

    // 0..127. Tamaño de grano: 5 ms .. _maxGrainMs (200 ms por defecto), exponencial.
    void setGrainSize(uint8_t val)
    {
        float ms = 5.0f * powf(_maxGrainMs * (1.0f / 5.0f), (float)val * (1.0f / 127.0f));
        _grainFrames = (uint32_t)(ms * (AUDIO_SAMPLE_RATE_EXACT / 1000.0f));
        if (_grainFrames < 16) _grainFrames = 16;
        recalcDensity();
    }

    // 0..126, centro exacto en 63.
    //   < 63  -> onsets regulares    = 63 -> zona muerta    > 63 -> Poisson
    void setDensity(uint8_t val)
    {
        int16_t d = (int16_t)val - 63;
        _deterministic = (d < 0);
        int16_t a = (d < 0) ? -d : d;
        float ov = (a <= 2) ? 0.0f : (float)(a - 2) * (1.0f / 61.0f);
        if (ov > 1.0f) ov = 1.0f;
        _overlap = _densitySquare ? ov * ov : ov * ov * ov;
        recalcDensity();
    }

    // curva de DENSITY: cúbica por defecto; al cuadrado deja menos zona muerta en el centro
    // (PolyGrains, con granos largos). Se aplica en el siguiente setDensity().
    void setDensitySquare(bool sq) { _densitySquare = sq; }

    // SYNC: los granos salen en los tics del secuenciador (24 PPQN) en vez de en cualquier sample.
    //   regular   -> el periodo de SIZE/DENSITY se ajusta al divisor de 72 más cercano y los
    //                granos caen en los tics 1, 1+k, 1+2k... del ciclo (cuadra con el reloj)
    //   aleatorio -> en cada tic sale un grano con probabilidad = granos esperados por tic
    void setSync(bool s) { _sync = s; }
    // n = tic en un ciclo de 3 negras, 1..72 (0 = nada): 72 lo dividen todas las
    // divisiones, también 18 (3 semicorcheas). Lo consume el siguiente update()
    void tic(uint8_t n) { _tic = n; }

#ifdef GRANULAR_DETUNE
    // Desafinación aleatoria de cada grano, +-cents (0 = afinado). Sutil: tipo chorus
    void setDetune(float cents) { _detuneCents = (cents < 0.0f) ? 0.0f : cents; }
#endif

    // 0..1. Probabilidad de que un grano se lea al revés (0 = todos hacia delante)
    void setReverse(float p) { _reverseProb = (p < 0.0f) ? 0.0f : (p > 1.0f ? 1.0f : p); }

    // 0..127. Dispersión aleatoria de la posición de arranque.
    void setSpray(uint8_t val)
    {
        _sprayNorm = (float)val * (1.0f / 127.0f);
        _sprayNorm *= _sprayNorm;
        recalcSpray();
    }

    // 0..127. Aleatoriedad de afinación por grano, hasta +-12 semitonos.
    // void setPitchRandom(uint8_t val) { _pitchRandNorm = (float)val * (1.0f / 127.0f); }

    // 0..127, split-range estilo Clouds TEXTURE:
    //   0..95   -> flanco de 0.1% del grano (duro) a 50% (Hann pura)
    //   96..127 -> Hann fija, se abre el paneo aleatorio
    void setTexture(uint8_t val)
    {
        if (val < 96) {
            float t = (float)val * (1.0f / 95.0f);
            _rampFrac = 0.5f * powf(0.002f, 1.0f - t);
            _spread   = 0.0f;
        } else {
            _rampFrac = 0.5f;
            _spread   = (float)(val - 96) * (1.0f / 31.0f);
        }
        // La media de una Hann es 0.5 y la de una casi cuadrada 1.0.
        // Se iguala HACIA ARRIBA: Hann -> x2, cuadrada -> x1.
        _shapeComp = 1.0f / (1.0f - _rampFrac);
    }

    // 0..127 -> makeup de x0 a x4. 32 = ganancia unitaria.
    // void setLevel(uint8_t val) { _level = (float)val * (4.0f / 127.0f); }

    // ------------------------------------------------------------------
    //  Audio
    // ------------------------------------------------------------------
    void update(void)
    {
        // SYNC: el tic se consume siempre, también en silencio, para que no se dispare
        // tarde uno viejo. La duración del tic se mide aquí (samples entre tics),
        // suavizada porque llega con el jitter de un bloque
        uint8_t tic = 0;
        if (_sync) {
            if (_ticFrames < 8192) _ticFrames += AUDIO_BLOCK_SAMPLES;
            tic = _tic;
            if (tic) {
                _tic = 0;
                if (_ticFrames < 8192) _ticLen += ((float)_ticFrames - _ticLen) * 0.25f; // < 8192: no tras una parada
                _ticFrames = 0;
            }
        }

        if (_src == nullptr || _srcFrames < 8) return;
        if (!_playing && _activeGrains == 0)  return;

        audio_block_t *blockL = allocate();
        if (!blockL) return;
        audio_block_t *blockR = allocate();
        if (!blockR) { release(blockL); return; }

        float accLbuf[AUDIO_BLOCK_SAMPLES];
        float accRbuf[AUDIO_BLOCK_SAMPLES];
        float * __restrict accL = accLbuf;
        float * __restrict accR = accRbuf;
        for (int n = 0; n < AUDIO_BLOCK_SAMPLES; n++) { accL[n] = 0.0f; accR[n] = 0.0f; }

        // ---------- pasada 1: scheduler, resolución de sample ----------
        if (_playing && _overlap > 0.0f) {
            if (_sync) {
                if (tic) {
                    if (_deterministic) {
                        if ((uint8_t)(tic - 1) % ticDivisor(_period / _ticLen) == 0) spawnGrain(0);
                    } else if (_targetGrains > (float)_activeGrains && randf() < _p * _ticLen) {
                        spawnGrain(0);
                    }
                }
            } else if (_deterministic) {
                for (int n = 0; n < AUDIO_BLOCK_SAMPLES; n++) {
                    _phasor += 1.0f;
                    if (_phasor >= _period) { _phasor = 0.0f; spawnGrain(n); }
                }
            } else {
                // sorteo exponencial: mismo proceso de Poisson, un logf por grano
                for (int n = 0; n < AUDIO_BLOCK_SAMPLES; n++) {
                    _onsetCount -= 1.0f;
                    if (_onsetCount <= 0.0f) {
                        if (_targetGrains > (float)_activeGrains) spawnGrain(n);
                        _onsetCount = -logf(randf() + 1e-7f) / _p;
                        if (_onsetCount < 1.0f) _onsetCount = 1.0f;
                    }
                }
            }
        }

        // ---------- pasada 2: grano-mayor, ventana segmentada ----------
        const int16_t * __restrict src = _src;
        int g = 0;
        while (g < _activeGrains) {
            Grain *gr = &_grains[g];

            int32_t  posInt  = gr->posInt;
            float    posFrac = gr->posFrac;
            uint32_t age     = gr->age;
            // rate negativo = grano al revés: la fracción avanza igual y el índice va hacia atrás
            const float    rate    = fabsf(gr->rate);
            const int32_t  d       = (gr->rate < 0.0f) ? -1 : 1;
            const int32_t  d2      = d * 2;   // estéreo: 2 samples por frame
            const uint32_t len     = gr->len;
            const uint32_t ramp    = gr->rampFrames;
            const uint32_t tail    = gr->tailStart;
            const float    rampInc = gr->rampInc;
            const float    gl      = gr->gainL;
            const float    gRt     = gr->gainR;
            int n = gr->startOffset;

            while (n < AUDIO_BLOCK_SAMPLES && age < len) {

                // en que tramo de la ventana estamos y cuantos samples
                // seguidos podemos hacer sin volver a preguntar
                int mode;
                uint32_t segEnd;
                if      (age < ramp) { mode = 0; segEnd = ramp; }   // subida
                else if (age < tail) { mode = 1; segEnd = tail; }   // meseta
                else                 { mode = 2; segEnd = len;  }   // bajada
                if (segEnd > len) segEnd = len;

                int cnt = (int)(segEnd - age);
                const int avail = AUDIO_BLOCK_SAMPLES - n;
                if (cnt > avail) cnt = avail;
                if (cnt <= 0) break;

                if (mode == 1) {
                    // meseta: ventana = 1.0, ni tabla ni interpolacion
                    if (_stride == 1) {
                        for (int k = 0; k < cnt; k++, n++) {
                            const float a = (float)src[posInt];
                            const float b = (float)src[posInt + d];
                            const float sv = a + (b - a) * posFrac;
                            accL[n] += sv * gl;
                            accR[n] += sv * gRt;
                            posFrac += rate;
                            const int32_t st = (int32_t)posFrac;
                            posInt += st * d; posFrac -= (float)st;
                        }
                    } else {
                        for (int k = 0; k < cnt; k++, n++) {
                            const int32_t j = posInt << 1;
                            const float a0 = (float)src[j],     b0 = (float)src[j + d2];
                            const float a1 = (float)src[j + 1], b1 = (float)src[j + 1 + d2];
                            accL[n] += (a0 + (b0 - a0) * posFrac) * gl;
                            accR[n] += (a1 + (b1 - a1) * posFrac) * gRt;
                            posFrac += rate;
                            const int32_t st = (int32_t)posFrac;
                            posInt += st * d; posFrac -= (float)st;
                        }
                    }
                } else {
                    // rampa: la fase de ventana avanza sola, sin recalcularla
                    float wp = (mode == 0) ? (float)age * rampInc
                                           : (float)(len - 1 - age) * rampInc;
                    const float wInc = (mode == 0) ? rampInc : -rampInc;

                    if (_stride == 1) {
                        for (int k = 0; k < cnt; k++, n++) {
                            uint32_t i = (uint32_t)wp;
                            if (i >= GRANULAR_WIN_SIZE) i = GRANULAR_WIN_SIZE - 1;
                            const float w = _rise[i] + (_rise[i + 1] - _rise[i]) * (wp - (float)i);
                            const float a = (float)src[posInt];
                            const float b = (float)src[posInt + d];
                            const float sv = (a + (b - a) * posFrac) * w;
                            accL[n] += sv * gl;
                            accR[n] += sv * gRt;
                            posFrac += rate;
                            const int32_t st = (int32_t)posFrac;
                            posInt += st * d; posFrac -= (float)st;
                            wp += wInc;
                        }
                    } else {
                        for (int k = 0; k < cnt; k++, n++) {
                            uint32_t i = (uint32_t)wp;
                            if (i >= GRANULAR_WIN_SIZE) i = GRANULAR_WIN_SIZE - 1;
                            const float w = _rise[i] + (_rise[i + 1] - _rise[i]) * (wp - (float)i);
                            const int32_t j = posInt << 1;
                            const float a0 = (float)src[j],     b0 = (float)src[j + d2];
                            const float a1 = (float)src[j + 1], b1 = (float)src[j + 1 + d2];
                            accL[n] += (a0 + (b0 - a0) * posFrac) * w * gl;
                            accR[n] += (a1 + (b1 - a1) * posFrac) * w * gRt;
                            posFrac += rate;
                            const int32_t st = (int32_t)posFrac;
                            posInt += st * d; posFrac -= (float)st;
                            wp += wInc;
                        }
                    }
                }
                age += (uint32_t)cnt;
            }

            if (age >= len) {
                _grains[g] = _grains[--_activeGrains];   // muere y se compacta
            } else {
                gr->posInt      = posInt;
                gr->posFrac     = posFrac;
                gr->age         = age;
                gr->startOffset = 0;
                g++;
            }
        }

        // ---------- envolvente ----------
        const float envPrev = _envLevel;
        switch (_envState) {
        case ENV_ATTACK:
            // apunta por encima de 1.0 para que llegue en tiempo finito
            _envLevel += (1.2f - _envLevel) * _atkCoef;
            if (_envLevel >= 1.0f) { _envLevel = 1.0f; _envState = ENV_SUSTAIN; }
            break;
        case ENV_RELEASE:
            _envLevel -= _envLevel * _relCoef;
            if (_envLevel < 0.0008f) {          // ~ -62 dB, se para el motor
                _envLevel = 0.0f;
                _envState = ENV_IDLE;
                _playing  = false;              // deja de sembrar granos
            }
            break;
        default:
            break;
        }

        // ---------- salida ----------
        float norm = (_grainCountLP > 2.0f) ? (1.0f / sqrtf(_grainCountLP - 1.0f)) : 1.0f;
        norm *= _shapeComp;
        // norm *= _shapeComp * _velGain;                  // VELGAIN 2/3

        // el factor se interpola a lo largo del bloque: mismo coste que antes
        float e  = envPrev * norm;
        const float de = (_envLevel - envPrev) * norm * (1.0f / (float)AUDIO_BLOCK_SAMPLES);

        for (int n = 0; n < AUDIO_BLOCK_SAMPLES; n++) {
            blockL->data[n] = clip16(accL[n] * e);
            blockR->data[n] = clip16(accR[n] * e);
            e += de;
        }

        _grainCountLP += 0.025f * ((float)_activeGrains - _grainCountLP);

        transmit(blockL, 0);
        transmit(blockR, 1);
        release(blockL);
        release(blockR);
    }

private:
    struct Grain {
        int32_t  posInt;
        float    posFrac;
        float    rate;
        uint32_t age;
        uint32_t len;
        uint32_t rampFrames;
        uint32_t tailStart;
        float    rampInc;
        float    gainL, gainR;
        uint16_t startOffset;   // sample del bloque en que nace
    };

    // ------------------------------------------------------------------
    // solo la usa getGrainView; el bucle de audio lleva la ventana segmentada
    static inline float windowAt(uint32_t age, uint32_t ramp, uint32_t tail,
                                 uint32_t len, float rampInc)
    {
        float t;
        if (age < ramp)        t = (float)age * rampInc;
        else if (age >= tail)  t = (float)(len - 1 - age) * rampInc;
        else                   return 1.0f;
        uint32_t i = (uint32_t)t;
        if (i >= GRANULAR_WIN_SIZE) i = GRANULAR_WIN_SIZE - 1;
        return _rise[i] + (_rise[i + 1] - _rise[i]) * (t - (float)i);
    }

    // ------------------------------------------------------------------
    void spawnGrain(int offset)
    {
        if (_activeGrains >= GRANULAR_MAX_GRAINS) return;
        Grain *gr = &_grains[_activeGrains];

        // afinación del grano (tabla, sin powf)
        float rate;
        if (_numRates == 1) {
            rate = _rates[0];
        } else if (_deterministic) {
            rate = _rates[_rateIdx];
            if (++_rateIdx >= _numRates) _rateIdx = 0;
        } else {
            uint8_t i = (uint8_t)(randf() * (float)_numRates);
            if (i >= _numRates) i = _numRates - 1;
            rate = _rates[i];
        }
        // if (_pitchRandNorm > 0.0f) {
        //     float u = (randf() * 2.0f - 1.0f) * _pitchRandNorm;   // -1 .. +1
        //     int idx = (int)((u + 1.0f) * (0.5f * (GRANULAR_PITCH_LUT - 1)));
        //     rate *= _pitchLut[idx];
        // }
#ifdef GRANULAR_DETUNE
        // desafinación aleatoria por grano (chorus): +-_detuneCents; para pocos cents
        // 2^(c/1200) ~ 1 + c * ln2/1200, sin exp2f
        if (_detuneCents > 0.0f)
            rate *= 1.0f + (randf() * 2.0f - 1.0f) * _detuneCents * 0.000577623f;
#endif
        if (rate < 0.03f) rate = 0.03f;
        if (rate > 32.0f) rate = 32.0f;

        // longitud: si no cabe en el sample, se acorta (antes no sonaba nada)
        uint32_t len    = _grainFrames;
        uint32_t needed = (uint32_t)((float)len * rate) + 2;
        if (needed + 4 >= _srcFrames) {
            len = (uint32_t)((float)(_srcFrames - 6) / rate);
            if (len < 32) return;
            needed = (uint32_t)((float)len * rate) + 2;
        }
        uint32_t usable = _srcFrames - needed - 2;

        // posición + spray
        float pos = _position;
        if (_sprayFrames > 0.0f)
            pos += (randf() * 2.0f - 1.0f) * _sprayFrames / (float)_srcFrames;
        if (pos < 0.0f) pos = 0.0f;
        if (pos > 1.0f) pos = 1.0f;

        gr->posInt  = (int32_t)(pos * (float)usable);
        // al revés: el mismo tramo leído hacia atrás, desde su final (rate negativo)
        if (_reverseProb > 0.0f && randf() < _reverseProb) {
            gr->posInt += (int32_t)needed - 1;
            rate = -rate;
        }
        gr->posFrac = 0.0f;
        gr->rate    = rate;
        gr->age     = 0;
        gr->len     = len;

        uint32_t rf = (uint32_t)(_rampFrac * (float)len);
        if (rf < 2) rf = 2;
        if (rf > len / 2) rf = len / 2;
        gr->rampFrames = rf;
        gr->tailStart  = len - rf;
        gr->rampInc    = (float)GRANULAR_WIN_SIZE / (float)rf;

        float pan = 0.5f + _spread * (randf() - 0.5f);
        if (pan < 0.5f) { gr->gainL = 1.0f; gr->gainR = 2.0f * pan; }
        else            { gr->gainR = 1.0f; gr->gainL = 2.0f * (1.0f - pan); }

        gr->startOffset = (uint16_t)offset;
        _activeGrains++;
    }

    // periodo en tics -> división más cercana, todas divisores de 72 (en escala logarítmica:
    // los umbrales son las medias geométricas de cada par). Sin PROGMEM: se lee desde
    // update() y la tabla float en PROGMEM choca de sección con tuneTable
    static uint8_t ticDivisor(float ticks)
    {
        static const uint8_t div[9]  = {1, 2, 3, 4, 6, 8, 12, 18, 24};
        static const float   edge[8] = {1.414f, 2.449f, 3.464f, 4.899f, 6.928f, 9.798f, 14.697f, 20.785f};
        uint8_t i = 0;
        while (i < 8 && ticks > edge[i]) i++;
        return div[i];
    }

    // ------------------------------------------------------------------
    void recalcDensity(void)
    {
        // OJO: no tocar _phasor ni _onsetCount aquí. Si el sistema de
        // modulación llama a setDensity cada bloque, resetearlos dejaría
        // el scheduler sin disparar nunca.
        _targetGrains = (float)GRANULAR_MAX_GRAINS * _overlap;
        if (_targetGrains < 0.01f) {
            _period = 1e9f;
            _p      = 1e-9f;
        } else {
            // density fija granos SIMULTÁNEOS, no granos por segundo
            _period = (float)_grainFrames / _targetGrains;
            if (_period < 4.0f) _period = 4.0f;
            _p = _targetGrains / (float)_grainFrames;
        }
        // El sorteo de Poisson (_onsetCount) es un valor absoluto de samples
        // fijado en el momento del sorteo, a diferencia de _phasor que se
        // compara contra _period en vivo. Si el sorteo se hizo con _p casi
        // nulo (zona muerta, entre regular y aleatorio) puede haber quedado
        // un valor absurdo (horas de audio) que _deterministic no consume
        // mientras tanto. Lo recortamos a la nueva media para que un cambio
        // de densidad surta efecto ya, sin resetear la fase a 0.
        if (_onsetCount > _period) _onsetCount = _period;
    }

    // Coeficiente para que en 'ms' se recorra hasta 'ratio' de lo que falta.
    // Asi el tiempo que pides es el tiempo real, no una constante de tiempo
    // (con un polo simple, llegar a -62 dB cuesta unas 7 constantes).
    static float coefFor(float ms, float ratio)
    {
        if (ms < 0.5f) return 1.0f;
        const float nBlocks = ms * (AUDIO_SAMPLE_RATE_EXACT / 1000.0f)
                                 / (float)AUDIO_BLOCK_SAMPLES;
        float c = 1.0f - powf(ratio, 1.0f / nBlocks);
        if (c > 1.0f) c = 1.0f;
        if (c < 0.0f) c = 0.0f;
        return c;
    }

    void recalcSpray(void) { _sprayFrames = _sprayNorm * 0.5f * (float)_srcFrames; }

    void buildTables(void)
    {
        if (_tablesReady) return;
        for (int i = 0; i < GRANULAR_WIN_SIZE + 1; i++) {
            float x = (float)i / (float)GRANULAR_WIN_SIZE;
            _rise[i] = 0.5f * (1.0f - cosf((float)M_PI * x));      // media Hann
        }
        // for (int i = 0; i < GRANULAR_PITCH_LUT; i++) {
        //     float u = (float)i / (float)(GRANULAR_PITCH_LUT - 1) * 2.0f - 1.0f;
        //     _pitchLut[i] = powf(2.0f, u);                          // -12..+12 st
        // }
        _tablesReady = true;
    }

    static inline int16_t clip16(float v)
    {
        if (v >  32767.0f) return  32767;
        if (v < -32768.0f) return -32768;
        return (int16_t)v;
    }

    inline float randf(void)
    {
        _rng ^= _rng << 13;
        _rng ^= _rng >> 17;
        _rng ^= _rng << 5;
        return (float)(_rng >> 8) * (1.0f / 16777216.0f);
    }

    // ------------------------------------------------------------------
    Grain _grains[GRANULAR_MAX_GRAINS];

    const int16_t *_src        = nullptr;
    uint32_t       _srcFrames  = 0;
    uint8_t        _stride     = 1;

    bool   _playing        = false;
    float   _rates[4]      = {1.0f, 1.0f, 1.0f, 1.0f};
    uint8_t _numRates      = 1;
    uint8_t _rateIdx       = 0;

    enum { ENV_IDLE = 0, ENV_ATTACK, ENV_SUSTAIN, ENV_RELEASE };
    uint8_t _envState = ENV_IDLE;
    float   _envLevel = 0.0f;
    float   _atkCoef  = 0.2f;
    float   _relCoef  = 0.05f;
    // float   _velGain = 1.0f;                          // VELGAIN 3/3

    float  _position       = 0.0f;
    uint32_t _grainFrames  = 2048;
    float    _maxGrainMs   = 200.0f;   // SIZE al máximo (setMaxGrainMs)
    float    _reverseProb  = 0.0f;     // probabilidad de grano al revés (setReverse)
#ifdef GRANULAR_DETUNE
    float    _detuneCents  = 0.0f;     // desafinación aleatoria por grano (setDetune)
#endif
    bool     _densitySquare = false;   // curva de DENSITY al cuadrado en vez de cúbica
    float  _overlap        = 0.0f;
    bool   _deterministic  = true;
    float  _sprayNorm      = 0.0f;
    float  _sprayFrames    = 0.0f;
    // float  _pitchRandNorm  = 0.0f;
    float  _rampFrac       = 0.5f;
    float  _shapeComp      = 2.0f;
    float  _spread         = 0.0f;
    // float  _level          = 1.0f;

    float  _targetGrains   = 0.0f;
    float  _period         = 1e9f;
    float  _p              = 1e-9f;
    float  _phasor         = 0.0f;
    float  _onsetCount     = 0.0f;

    bool             _sync      = false;
    volatile uint8_t _tic       = 0;       // tic recibido (1..72), 0 = ya usado
    uint32_t         _ticFrames = 0;       // samples desde el último tic
    float            _ticLen    = 918.75f; // samples por tic, medido (arranca en 120 bpm)

    int32_t _activeGrains  = 0;
    float   _grainCountLP  = 0.0f;

    uint32_t _rng = 0x1234567u;

    static float _rise[GRANULAR_WIN_SIZE + 1];
    // static float _pitchLut[GRANULAR_PITCH_LUT];
    static bool  _tablesReady;
};

float AudioSynthGranular::_rise[GRANULAR_WIN_SIZE + 1];
// float AudioSynthGranular::_pitchLut[GRANULAR_PITCH_LUT];
bool  AudioSynthGranular::_tablesReady = false;

#endif