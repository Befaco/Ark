#ifndef SIMPLE_PLAYBACK_PLAY_ARRAY_RESMP_H
#define SIMPLE_PLAYBACK_PLAY_ARRAY_RESMP_H

#include "Arduino.h"
#include "Audio.h"
#include "loop_type.h"
#include "ResamplingReader.h"

namespace newdigate {

// ----------------------------------------------------------------
// Array reader - concrete ResamplingReader for in-memory playback
// ----------------------------------------------------------------
class ArrayReader : public ResamplingReader<int16_t> {
public:
    ArrayReader() : ResamplingReader() {}
    virtual ~ArrayReader() {
        close();
    }

    int16_t getSourceBufferValue(long index) override {
        return _sourceBuffer[index];
    }

    int available(void) { return _playing; }

    int16_t* createSourceBuffer() override {
        return _sourceBuffer;
    }

    void close(void) override {
        if (_playing) stop();
    }

    File open(char *filename) override {
        (void)filename;  // parámetro no usado intencionalmente
        return File();
    }

    uint32_t positionMillis(void) {
        if (_file_size == 0) return 0;
        return (uint32_t)(((double)_bufferPosition1 * lengthMillis()) / (double)(_file_size/2));
    }
};

} // namespace newdigate


// ----------------------------------------------------------------
// AudioPlayArrayResmp - the AudioStream player object
// No EventResponder needed - data is already in memory
// ----------------------------------------------------------------
class AudioPlayArrayResmp : public AudioStream
{
public:
    AudioPlayArrayResmp(void) : AudioStream(0, NULL)
    {
        reader = new newdigate::ArrayReader();
        reader->begin();
    }

    virtual ~AudioPlayArrayResmp() {
        AUDIOSTREAM_DESCTRUCTOR;
        reader->stop();
        delete reader;
        reader = nullptr;
    }

    bool playRaw(int16_t *data, uint32_t numSamples, uint16_t numChannels)
    {
        reader->stop();
        return reader->playRaw(data, numSamples, numChannels);
    }

    bool playRaw(const unsigned int *data, uint32_t numSamples, uint16_t numChannels)
    {
        return playRaw((int16_t *)data, numSamples, numChannels);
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

    void enableInterpolation(bool enable) {
        if (enable)
            reader->setInterpolationType(ResampleInterpolationType::resampleinterpolation_quadratic);
        else
            reader->setInterpolationType(ResampleInterpolationType::resampleinterpolation_none);
    }

    void stop() {
        reader->stop();
    }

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

        int _numChannels = reader->getNumChannels();
        if (_numChannels == -1) return;
        if (!reader->isPlaying()) return;
        // su envolvente ya no suena: deja de leer (ver stopWhenSilent)
        if (silentEnv != nullptr && silentEnv->isSilent()) { reader->stop(); return; }

        bool gotBlocks = true;
        unsigned int n;
        audio_block_t *blocks[_numChannels];
        int16_t *data[_numChannels];

        for (int i = 0; i < _numChannels; i++) {
            blocks[i] = allocate();
            if (blocks[i] == nullptr)
                gotBlocks = false;
            else
                data[i] = blocks[i]->data;
        }

        if (gotBlocks) {
            if (reader->available()) {
                n = reader->read((void**)data, AUDIO_BLOCK_SAMPLES);
                for (int channel = 0; channel < _numChannels; channel++) {
                    memset(&blocks[channel]->data[n], 0, (AUDIO_BLOCK_SAMPLES - n) * 2);
                    transmit(blocks[channel], channel);
                }
                if (_numChannels == 1)
                    transmit(blocks[0], 1);

                if (n < AUDIO_BLOCK_SAMPLES)
                    reader->stop();     // end of data, stop directly
            } else {
                reader->stop();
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
    newdigate::ArrayReader *reader;
    AudioEffectExpEnvelope *silentEnv = nullptr;
};

#endif
