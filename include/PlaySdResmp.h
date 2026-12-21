#ifndef SIMPLE_PLAYBACK_PLAY_SD_RESMP_H
#define SIMPLE_PLAYBACK_PLAY_SD_RESMP_H

#include "Arduino.h"
#include "Audio.h"
#include "SD.h"
#include "loop_type.h"
#include "AudioEventResponder.h"
#include "SdBufferCache.h"
#include "ResamplingReader.h"

// #define RESAMPLE_BUFFER_SAMPLE_SIZE 2048
// #define RESAMPLE_BUFFER_COUNT       7
// estos son los mejores valores dado que con ellos el retrigger de muestras  es menor de 1,4 ml, 
#define RESAMPLE_BUFFER_SAMPLE_SIZE 1024
#define RESAMPLE_BUFFER_COUNT       3

namespace newdigate {

// ----------------------------------------------------------------
// SD file reader - concrete ResamplingReader for SD card playback
// ----------------------------------------------------------------
class SdReader : public ResamplingReader< SdBufferCache<RESAMPLE_BUFFER_SAMPLE_SIZE, RESAMPLE_BUFFER_COUNT> > {
    using BufferType = SdBufferCache<RESAMPLE_BUFFER_SAMPLE_SIZE, RESAMPLE_BUFFER_COUNT>;
public:
    SdReader(SDClass &sd = SD) : ResamplingReader(), _sd(sd) {}
    virtual ~SdReader() {
        close();
    }

    int16_t getSourceBufferValue(long index) override {
        return (_sourceBuffer == nullptr) ? 0 : (*_sourceBuffer)[index];
    }

    int available(void) { return _playing; }

    File open(char *filename) override {
        return _sd.open(filename);
    }

    void close(void) override {
        if (_playing) stop();
        if (_sourceBuffer != nullptr) {
            _sourceBuffer->close();
            delete _sourceBuffer;
            _sourceBuffer = nullptr;
        }
        if (_filename != nullptr) {
            delete [] _filename;
            _filename = nullptr;
        }
    }

    BufferType* createSourceBuffer() override {
        File f = open(_filename);
        return new BufferType(_filename, _sd, f);
    }

    BufferType* createSourceBuffer(File& file) override {
        return new BufferType(_filename, _sd, file);
    }

    uint32_t positionMillis(void) {
        if (_file_size == 0) return 0;
        if (!_useDualPlaybackHead) {
            return (uint32_t)(((double)_bufferPosition1 * lengthMillis()) / (double)(_file_size/2));
        } else {
            if (_crossfade < 0.5)
                return (uint32_t)(((double)_bufferPosition1 * lengthMillis()) / (double)(_file_size/2));
            else
                return (uint32_t)(((double)_bufferPosition2 * lengthMillis()) / (double)(_file_size/2));
        }
    }

    uint32_t lengthMillis(void) {
        return ((uint64_t)_file_size * B2M) >> 32;
    }

protected:
    SDClass &_sd;
};

} // namespace newdigate


// ----------------------------------------------------------------
// AudioPlaySdResmp - the AudioStream player object
// ----------------------------------------------------------------
class AudioPlaySdResmp : public AudioStream, public newdigate::AudioEventResponder
{
    enum { evNothing, evReload, evClose };

public:
    // Tukra/ARK (#289, experimental): bloques de audio con hueco (el dato no estaba en los buffers
    // cuando hacía falta y sonó silencio), sumados por todos los SD SAMPLER desde el arranque; se ve
    // en System Info. Solo con SD_PERF_STATS (main.cpp)
#ifdef SD_PERF_STATS
    static inline volatile uint16_t underruns = 0;
#endif

    AudioPlaySdResmp(SDClass &sd = SD) : AudioStream(0, NULL)
    {
        reader = new newdigate::SdReader(sd);
        reader->begin();
    }

    virtual ~AudioPlaySdResmp() {
        AUDIOSTREAM_DESCTRUCTOR;
        stop();
        detach();
        if (reader) reader->close();
        delete reader;
        reader = nullptr;
    }

    static void event_response(EventResponderRef evRef)
    {
        AudioPlaySdResmp* player = (AudioPlaySdResmp*) evRef.getData();
        newdigate::SdReader* r = (newdigate::SdReader*) player->reader;
        int status = evRef.getStatus();

        disableResponse();
        if (nullptr != r) {
            switch (status) {
                case evReload: r->triggerReload(); break;
                case evClose:  r->stop();          break;  // just stop, keep file open
            }
        }
        enableResponse();
    }

    bool playRaw(const char *filename, uint16_t numChannels)
    {
        disableResponse();
        stop();
        if (getForceResponse())
            attachPolled(event_response);
        else
            attach(event_response);
        updateResponse();
        bool result = reader->play(filename, numChannels);
        enableResponse();
        return result;
    }

    void setPlaybackRate(float f) { reader->setPlaybackRate(f); }
    void setLoopType(loop_type t) { reader->setLoopType(t); }
    loop_type getLoopType(void)   { return reader->getLoopType(); }
    void setLoopStart(uint32_t s) { reader->setLoopStart(s); }
    void setLoopFinish(uint32_t f){ reader->setLoopFinish(f); }
    void setUseDualPlaybackHead(bool u) { reader->setUseDualPlaybackHead(u); }
    void setCrossfadeDurationInSamples(unsigned int s) { reader->setCrossfadeDurationInSamples(s); }
    void setPlayStart(play_start start, uint32_t pos = 0) { reader->setPlayStart(start, pos); }
    bool isPlaying(void) { return reader->isPlaying(); }
    bool getBufferInPSRAM(void) { return reader->getBufferInPSRAM(); }
    void setBufferInPSRAM(bool f) { reader->setBufferInPSRAM(f); }

    void enableInterpolation(bool enable) {
        if (enable)
            reader->setInterpolationType(ResampleInterpolationType::resampleinterpolation_quadratic);
        else
            reader->setInterpolationType(ResampleInterpolationType::resampleinterpolation_none);
    }

    void stop() {
        disableResponse();
        clearEvent();
        reader->stop();
        enableResponse();
    }

    // Para y cierra el fichero: la siguiente nota lo vuelve a abrir aunque tenga el mismo nombre.
    // Hace falta cuando los samples de la SD han cambiado (play() reutiliza el fichero abierto si
    // el nombre coincide, y seguiría leyendo uno borrado o sustituido).
    void forgetFile() {
        stop();
        AudioNoInterrupts();   // update() no debe leer el buffer mientras se borra
        reader->close();
        AudioInterrupts();
    }

    size_t getBufferSize(void)   { return reader->getBufferSize(); }
    void getStatus(char* buf)    { reader->getStatus(buf); }
    void triggerReload()         { reader->triggerReload(); }

    uint32_t positionMillis()    { return reader->positionMillis(); }
    uint32_t lengthMillis()      { return reader->lengthMillis(); }
    double getCrossFade()        { return reader->getCrossfade(); }
    int getBufferPosition1()     { return reader->getBufferPosition1(); }
    int getBufferPosition2()     { return reader->getBufferPosition2(); }
    bool getUseDualPlaybackHead(){ return reader->getUseDualPlaybackHead(); }
    int32_t getLoopFinish()      { return reader->getLoopFinish(); }

    void update()
    {
        if (reader == nullptr) return;

        bool gotBlocks = true;
        int _numChannels = reader->getNumChannels();
        if (_numChannels == -1) return;

        unsigned int n;
        audio_block_t *blocks[_numChannels];
        int16_t *data[_numChannels];

        if (!reader->isPlaying()) return;
        // su envolvente ya no suena: deja de leer (ver stopWhenSilent)
        if (silentEnv != nullptr && silentEnv->isSilent()) { reader->stop(); return; }

        for (int i = 0; i < _numChannels; i++) {
            blocks[i] = allocate();
            if (blocks[i] == nullptr)
                gotBlocks = false;
            else
                data[i] = blocks[i]->data;
        }

        if (gotBlocks) {
            if (reader->available()) {
#ifdef SD_PERF_STATS
                // getBufferSize() devuelve los fallos de la caché (muestras que no estaban cargadas)
                size_t fails = reader->getBufferSize();
#endif
                n = reader->read((void**)data, AUDIO_BLOCK_SAMPLES);
#ifdef SD_PERF_STATS
                if (reader->getBufferSize() != fails && underruns < UINT16_MAX)
                    underruns++;
#endif
                for (int channel = 0; channel < _numChannels; channel++) {
                    memset(&blocks[channel]->data[n], 0, (AUDIO_BLOCK_SAMPLES - n) * 2);
                    transmit(blocks[channel], channel);
                }
                if (_numChannels == 1)
                    transmit(blocks[0], 1);

                if (AUDIO_BLOCK_SAMPLES == n)
                    triggerEvent(evReload, this);
                else
                    triggerEvent(evClose, this);
            } else {
                triggerEvent(evClose, this);
            }
        }

        for (int channel = 0; channel < _numChannels; channel++) {
            if (nullptr != blocks[channel])
                release(blocks[channel]);
        }
    }

    // la envolvente que va detrás: cuando no suena, update() para el reproductor. En noteOn, la
    // envolvente tiene que arrancar antes que el reproductor (si no, se pararía en el primer bloque)
    void stopWhenSilent(AudioEffectExpEnvelope *env) { silentEnv = env; }

protected:
    newdigate::SdReader *reader;
    AudioEffectExpEnvelope *silentEnv = nullptr;
};

#endif
