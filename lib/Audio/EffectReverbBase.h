#ifndef effect_reverb_base_h_
#define effect_reverb_base_h_

#include "Arduino.h"
#include "AudioStream.h"

/* Clase base para las reverbs del ARK.
 * Interfaz unificada, todos los parametros en 0.0 - 1.0:
 *   size()   - tiempo de cola
 *   hidamp() - perdida de agudos en la cola
 *   lodamp() - perdida de graves en la cola
 * Uso:
 *   AudioEffectReverbBase *reverb = new AudioEffectPlateReverb();
 *   reverb->size(0.7f);
 */
class AudioEffectReverbBase : public AudioStream
{
public:
    AudioEffectReverbBase() : AudioStream(2, inputQueueArray) {}
    virtual ~AudioEffectReverbBase() {}   // virtual: delete por puntero base llama al destructor de la hija

    virtual void size(float n) = 0;
    virtual void hidamp(float n) = 0;
    virtual void lodamp(float n) = 0;

    // false si no hubo memoria para algún buffer interno: no se puede usar
    virtual bool ready() const { return true; }

protected:
    audio_block_t *inputQueueArray[2];
};

/* Opcion "sin reverb": no reserva buffers, CPU minima, salida en silencio.
 * Recibe y libera los bloques de entrada para no dejarlos huerfanos. */
class AudioEffectReverbNone : public AudioEffectReverbBase
{
public:
    AudioEffectReverbNone() {}
    ~AudioEffectReverbNone() { AUDIOSTREAM_DESCTRUCTOR; SAFE_RELEASE_INPUTS(); }

    virtual void update(void) override
    {
        audio_block_t *b;
        b = receiveReadOnly(0); if (b) release(b);
        b = receiveReadOnly(1); if (b) release(b);
        // no transmite nada: los destinos reciben silencio
    }

    void size(float)   override {}
    void hidamp(float) override {}
    void lodamp(float) override {}
};

#endif
