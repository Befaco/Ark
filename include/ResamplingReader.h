#ifndef SIMPLE_PLAYBACK_RESAMPLING_READER_H
#define SIMPLE_PLAYBACK_RESAMPLING_READER_H

#include <Arduino.h>
#include <SD.h>
#include <cstdint>
#include "loop_type.h"
#include "interpolation.h"

namespace newdigate {

template<class TArray>
class ResamplingReader {
public:
    ResamplingReader() {}
    virtual ~ResamplingReader() {}

    virtual File open(char *filename) = 0;
    virtual TArray* createSourceBuffer() = 0;
    virtual TArray* createSourceBuffer(File& file) 
    { 
        (void)file; // parámetro no usado intencionalmente
        return nullptr; }
    virtual int16_t getSourceBufferValue(long index) = 0;
    virtual void close(void) = 0;

    void begin(void)
    {
        if (_interpolationType != ResampleInterpolationType::resampleinterpolation_none)
            initializeInterpolationPoints();
        _playing = false;
        _crossfade = 0.0;
        if (_play_start == play_start::play_start_sample)
            _bufferPosition1 = _header_offset;
        else
            _bufferPosition1 = _loop_start;
        _file_size = 0;
    }

    // ----------------------------------------------------------------
    // playRaw from memory array
    // ----------------------------------------------------------------
    bool playRaw(TArray *array, uint32_t length, uint16_t numChannels)
    {
        _sourceBuffer = array;
        stop();
        _header_offset = 0;
        _file_size = length * 2;
        _loop_start = 0;
        _loop_finish = length;
        _file_samples = length;
        setNumChannels(numChannels);
        reset();
        _playing = true;
        return true;
    }

    bool playRaw(TArray *array, uint16_t numChannels) {
        return playRaw(array, false, numChannels);
    }

    // ----------------------------------------------------------------
    // play from SD file (raw only, no WAV)
    // ----------------------------------------------------------------
    bool play(const char *filename, uint16_t numChannels)
    {
        // Check if we're replaying the same file
        bool sameFile = (_filename != nullptr 
                      && _sourceBuffer != nullptr
                      && strcmp(_filename, filename) == 0);

        if (sameFile) {
            // Same file: skip close/open, just reset and reload buffers
            _playing = false;
            setNumChannels(numChannels);

            if (looptype_none == _loopType) {
                _loop_start = 0;
                _loop_finish = _file_samples;
            }
            setLoopType(_loopType);
            setLoopStart(_loop_start);
            setLoopFinish(_loop_finish);
            reset();

            if (_playbackRate >= 0.0f)
                preLoadBuffers(_bufferPosition1, _bufferInPSRAM);
            else
                preLoadBuffers(_bufferPosition1, _bufferInPSRAM, false);

            _playing = true;
            return true;
        }

        // Different file: full close/open cycle
        close();
        setNumChannels(numChannels);

        _filename = new char[strlen(filename)+1] {0};
        memcpy(_filename, filename, strlen(filename) + 1);

        File file = open(_filename);

        if (!file) {
            #ifdef ARK_DEBUG
            Serial.printf("Not able to open file: %s\n", _filename);
            #endif
            
            if (_filename) delete [] _filename;
            _filename = nullptr;
            return false;
        }

        _file_size = file.size();
        _header_offset = 0;
        _file_samples = _file_size / 2;
        _file_samples /= _numChannels;

        if (looptype_none == _loopType) {
            _loop_start = 0;
            _loop_finish = _file_samples;
        }

        _sourceBuffer = createSourceBuffer(file);
        setLoopType(_loopType);
        setLoopStart(_loop_start);
        setLoopFinish(_loop_finish);
        reset();

        if (_playbackRate >= 0.0f)
            preLoadBuffers(_bufferPosition1, _bufferInPSRAM);
        else
            preLoadBuffers(_bufferPosition1, _bufferInPSRAM, false);

        _playing = true;
        return true;
    }

    size_t preLoadBuffers(int firstSample, bool bufferInPSRAM, bool forwards = true)
    {
        return _sourceBuffer->preLoadBuffers(firstSample, bufferInPSRAM, forwards);
    }

    size_t getBufferSize(void) { return _sourceBuffer ? _sourceBuffer->getBufferSize() : -1; }
    void resetStatus(void) { if (_sourceBuffer) _sourceBuffer->resetStatus(); }
    void getStatus(char* buf) { if (_sourceBuffer) _sourceBuffer->getStatus(buf); }
    void triggerReload(void) { if (_sourceBuffer) _sourceBuffer->triggerReload(_playbackRate); }

    bool play()
    {
        stop();
        reset();
        _playing = true;
        return true;
    }

    void stop(void)
    {
        if (_playing)
            _playing = false;
    }

    bool isPlaying(void) { return _playing; }

    // ----------------------------------------------------------------
    // read - fill output buffers with resampled audio
    // ----------------------------------------------------------------
    unsigned int read(void **buf, uint16_t nsamples) {
        if (!_playing) return 0;

        int16_t *index[_numChannels];
        unsigned int count = 0;

        for (int channel = 0; channel < _numChannels; channel++)
            index[channel] = (int16_t*)buf[channel];

        while (count < nsamples)
        {
            if (_useDualPlaybackHead)
                _updateCrossfade();

            for (int channel = 0; channel < _numChannels; channel++)
            {
                bool readOK = false;

                while (!readOK)
                {
                    readOK = readNextValue(index[channel], channel);

                    if (readOK) {
                        if (channel == _numChannels - 1)
                            count++;
                        index[channel]++;
                    }
                    else {
                        _crossfadeState = 0;

                        // Protección anti-cuelgue: con un loop degenerado
                        // (start >= finish, p.ej. ambos marcadores en el mismo
                        // punto) el wrap recolocaría el cabezal sobre el mismo
                        // límite y este while no saldría nunca, colgando el
                        // ISR de audio. En ese caso: silencio el resto del
                        // bloque, cabezal aparcado en loop_start y seguimos
                        // en 'playing' — el audio vuelve solo en cuanto los
                        // marcadores se separen. Coste: una resta y una
                        // comparación, y solo en la rama de wrap.
                        if (_loopType != looptype_none && (_loop_finish - _loop_start) < 1) {
                            for (int ch = 0; ch < _numChannels; ch++)
                                memset(((int16_t*)buf[ch]) + count, 0, (nsamples - count) * sizeof(int16_t));
                            // aparcar según el sentido, de forma que la
                            // comprobación de límites reincida a la primera
                            // (si no, en reversa se cuela 1 sample por bloque)
                            if (_playbackRate >= 0.0)
                                _bufferPosition1 = _samples_to_start(_loop_start);
                            else
                                _bufferPosition1 = _samples_to_start(_loop_start) - _numChannels;
                            _crossfade = 0.0;
                            return nsamples;
                        }

                        switch (_loopType)
                        {
                            case looptype_repeat:
                                if (_playbackRate >= 0.0)
                                    _bufferPosition1 = _samples_to_start(_loop_start);
                                else
                                    _bufferPosition1 = _samples_to_start(_loop_finish - _numChannels);
                                break;

                            case looptype_pingpong:
                                if (_playbackRate >= 0.0)
                                    _bufferPosition1 = _samples_to_start(_loop_finish - _numChannels);
                                else {
                                    // el salto al inicio del sample es semántica
                                    // legacy del modo single-head; con doble
                                    // cabezal el rebote es siempre en loop_start
                                    if (!_useDualPlaybackHead && _play_start == play_start::play_start_sample)
                                        _bufferPosition1 = _header_offset;
                                    else
                                        _bufferPosition1 = _samples_to_start(_loop_start);
                                }
                                _playbackRate = -_playbackRate;
                                break;

                            case looptype_none:
                            default:
                                return count;
                        }
                    }
                }
            }

            // Step buffer positions
            _remainder += _playbackRate;
            auto delta = static_cast<signed int>(_remainder);
            _remainder -= static_cast<double>(delta);
            _bufferPosition1 += (delta * _numChannels);
            if (0 != _crossfadeState) {
                if (_loopType == loop_type::looptype_pingpong)
                    _bufferPosition2 -= (delta * _numChannels);
                else
                    _bufferPosition2 += (delta * _numChannels);
            }
        }
        return count;
    }

private:
    // ----------------------------------------------------------------
    // Crossfade logic for dual playback head
    //
    // Dos cambios clave respecto a la versión anterior:
    //
    // 1) El fade se dispara EN el punto de loop (no antes) y el cabezal 1
    //    sigue leyendo material más allá de loop_finish (post-roll) mientras
    //    el cabezal 2 arranca exactamente en loop_start. Así el periodo del
    //    loop se conserva exacto sea cual sea la duración del crossfade.
    //    Si no hay material tras loop_finish (el loop llega al final del
    //    sample) se usa el comportamiento clásico (fade por dentro), que
    //    acorta el loop pero nunca lee fuera del buffer.
    //
    // 2) El progreso del fade se lleva con un contador propio
    //    (_crossfadePos / _crossfadeLen), independiente de los marcadores.
    //    Mover loop_start / loop_finish durante un fade ya no altera la
    //    envolvente (antes se derivaba de la posición absoluta y saltaba
    //    fuera de [0..1] produciendo clicks).
    // ----------------------------------------------------------------
    void _startCrossfade(int32_t fadeLen) {
        _crossfadeLen = (fadeLen < 1) ? 1 : fadeLen;
        _crossfadePos = 0.0;
        _crossfade = 1.0;           // 100% cabezal 1 al comenzar
        _crossfadeState = 1;
    }

    // duración efectiva del crossfade: recortada a medio loop y 0 si no
    // hay crossfade utilizable (también la usa readNextValue para saber
    // si debe aplicar wrap directo sin fade)
    int32_t _effectiveCrossfadeDur(void) {
        const int32_t loopLen = _loop_finish - _loop_start;
        if (loopLen <= 0) return 0;
        int32_t dur = (int32_t)_crossfadeDurationInSamples;
        if (dur > loopLen / 2) dur = loopLen / 2;
        return (dur < 1) ? 0 : dur;
    }

    void _updateCrossfade(void)
    {
        if (_crossfadeState == 0)
        {
            const int32_t dur = _effectiveCrossfadeDur();
            if (dur < 1)
                return;     // sin crossfade: el wrap lo hace read() directamente

            if (_loopType == loop_type::looptype_repeat)
            {
                if (_playbackRate >= 0.0)
                {
                    if (_file_samples - _loop_finish >= dur) {
                        // hay post-roll: fade a partir del punto de loop
                        if (_bufferPosition1 >= int32_t(_samples_to_start(_loop_finish))) {
                            _bufferPosition2 = _samples_to_start(_loop_start);
                            _startCrossfade(dur);
                        }
                    } else {
                        // sin post-roll: fade por dentro (comportamiento clásico)
                        if (_bufferPosition1 >= int32_t(_samples_to_start(_loop_finish - dur))) {
                            _bufferPosition2 = _samples_to_start(_loop_start);
                            _startCrossfade(dur);
                        }
                    }
                }
                else
                {
                    // reproducción inversa: espejo (pre-roll antes de loop_start)
                    if (_loop_start >= dur) {
                        if (_bufferPosition1 <= int32_t(_samples_to_start(_loop_start))) {
                            _bufferPosition2 = _samples_to_start(_loop_finish - 1);
                            _startCrossfade(dur);
                        }
                    } else {
                        if (_bufferPosition1 <= int32_t(_samples_to_start(_loop_start + dur))) {
                            _bufferPosition2 = _samples_to_start(_loop_finish - 1);
                            _startCrossfade(dur);
                        }
                    }
                }
            }
            else if (_loopType == loop_type::looptype_pingpong)
            {
                // el fade se centra en el punto de giro cuando hay material
                // al otro lado; si no, se hace por dentro como antes
                int32_t half = dur / 2;
                if (half < 1) half = 1;

                if (_playbackRate >= 0.0)
                {
                    if (_file_samples - _loop_finish >= half) {
                        if (_bufferPosition1 >= int32_t(_samples_to_start(_loop_finish - half))) {
                            _bufferPosition2 = _samples_to_start(_loop_finish + half);
                            _startCrossfade(2 * half);
                        }
                    } else {
                        if (_bufferPosition1 >= int32_t(_samples_to_start(_loop_finish - dur))) {
                            _bufferPosition2 = _samples_to_start(_loop_finish);
                            _startCrossfade(dur);
                        }
                    }
                }
                else
                {
                    if (_loop_start >= half) {
                        if (_bufferPosition1 <= int32_t(_samples_to_start(_loop_start + half))) {
                            _bufferPosition2 = _samples_to_start(_loop_start - half);
                            _startCrossfade(2 * half);
                        }
                    } else {
                        if (_bufferPosition1 <= int32_t(_samples_to_start(_loop_start + dur))) {
                            _bufferPosition2 = _samples_to_start(_loop_start);
                            _startCrossfade(dur);
                        }
                    }
                }
            }
            return;
        }

        // fade en curso: avanza el contador, independiente de los marcadores
        _crossfadePos += fabs(_playbackRate);
        double cf = 1.0 - (_crossfadePos / (double)_crossfadeLen);

        if (cf <= 0.0) {
            _crossfade = 0.0;
            _bufferPosition1 = _bufferPosition2;
            _crossfadeState = 0;
            if (_loopType == loop_type::looptype_pingpong)
                _playbackRate = -_playbackRate;
        } else {
            _crossfade = (cf > 1.0) ? 1.0 : cf;
        }
    }

    // ----------------------------------------------------------------
    // readNextValue - get one sample with interpolation
    // ----------------------------------------------------------------
    bool readNextValue(int16_t *value, uint16_t channel) {
        if (!_useDualPlaybackHead) {
            if (_playbackRate >= 0) {
                if (looptype_none == _loopType) {
                    if (_bufferPosition1 >= int32_t(_samples_to_start(_file_samples)))
                        return false;
                } else {
                    if (_bufferPosition1 >= int32_t(_samples_to_start(_loop_finish)))
                        return false;
                }
            } else if (_playbackRate < 0) {
                if (_play_start == play_start::play_start_sample) {
                    if (_bufferPosition1 < _header_offset)
                        return false;
                } else {
                    if (_bufferPosition1 < int32_t(_samples_to_start(_loop_start)))
                        return false;
                }
            }
        }
        else if (_crossfadeState == 0) {
            if (looptype_none == _loopType) {
                // con doble cabezal pero sin loop, hay que parar en el fin del
                // sample (antes no había ninguna comprobación en este modo)
                if (_playbackRate >= 0) {
                    if (_bufferPosition1 >= int32_t(_samples_to_start(_file_samples)))
                        return false;
                } else {
                    if (_bufferPosition1 < _header_offset)
                        return false;
                }
            }
            else if (_effectiveCrossfadeDur() == 0) {
                // loop activo pero sin crossfade utilizable: aplicar los
                // mismos límites que en modo single-head para que el switch
                // de wrap de read() haga el salto directo al punto de loop
                if (_playbackRate >= 0) {
                    if (_bufferPosition1 >= int32_t(_samples_to_start(_loop_finish)))
                        return false;
                } else {
                    if (_bufferPosition1 < int32_t(_samples_to_start(_loop_start)))
                        return false;
                }
            }
        }

        int16_t result = 0, resx = -1;
        if (!_useDualPlaybackHead || _crossfadeState == 0) {
            resx = _bufferPosition1 + channel;
            result = _getSourceBufferValue(_bufferPosition1, 0, channel);
        } else if (_crossfade == 0.0) {
            result = _getSourceBufferValue(_bufferPosition2, 0, channel);
        } else {
            int result1 = _getSourceBufferValue(_bufferPosition1, 0, channel);
            int result2 = _getSourceBufferValue(_bufferPosition2, 0, channel);
            result = ((1.0 - _crossfade) * result2) + ((_crossfade) * result1);
        }

        // ---- Linear interpolation ----
        if (_interpolationType == ResampleInterpolationType::resampleinterpolation_linear) {
            double abs_remainder = fabs(_remainder);
            if (abs_remainder > 0.0) {
                if (_playbackRate > 0) {
                    if (_remainder - _playbackRate < 0.0) {
                        if (!_useDualPlaybackHead) {
                            if (_numInterpolationPoints[channel] < 2 && _playbackRate > 1.0 && _bufferPosition1 - _numChannels > _header_offset * 2)
                                _interpolationPoints[channel][1].y = _getSourceBufferValue(_bufferPosition1, -1, channel);
                        }
                        _addInterpolationPoint(channel, -resx, result);
                    }
                }
                else if (_playbackRate < 0) {
                    if (_remainder - _playbackRate > 0.0) {
                        if (!_useDualPlaybackHead) {
                            if (_numInterpolationPoints[channel] < 2 && _playbackRate < -1.0)
                                _interpolationPoints[channel][1].y = _getSourceBufferValue(_bufferPosition1, 1, channel);
                        }
                        _addInterpolationPoint(channel, -resx, result);
                    }
                }
                if (_numInterpolationPoints[channel] > 1)
                    result = abs_remainder * _interpolationPoints[channel][1].y + (1.0 - abs_remainder) * _interpolationPoints[channel][0].y;
            } else {
                _addInterpolationPoint(channel, -resx, result);
                result = _interpolationPoints[channel][0].y;
            }
        }
        // ---- Quadratic interpolation ----
        else if (_interpolationType == ResampleInterpolationType::resampleinterpolation_quadratic) {
            double abs_remainder = fabs(_remainder);
            if (true || abs_remainder > 0.0) {
                if (_playbackRate > 0) {
                    if (_remainder - _playbackRate < 0.0) {
                        int numberOfSamplesToUpdate = -floor(_remainder - _playbackRate);
                        if (numberOfSamplesToUpdate > 4) numberOfSamplesToUpdate = 4;
                        for (int i = numberOfSamplesToUpdate; i > 0; i--) {
                            int16_t y = _getSourceBufferValue(_bufferPosition1, 1-i, channel);
                            if (_useDualPlaybackHead && 0 != _crossfadeState)
                                y = y * _crossfade
                                    + _getSourceBufferValue(_bufferPosition2, _loopType == loop_type::looptype_pingpong ? (i-1) : (1-i), channel) * (1.0 - _crossfade);
                            _addInterpolationPoint(channel, _bufferPosition1 + (1-i)*_numChannels + channel, y);
                        }
                    }
                }
                else if (_playbackRate < 0) {
                    if (_remainder - _playbackRate > 0.0) {
                        int numberOfSamplesToUpdate = ceil(_remainder - _playbackRate);
                        if (numberOfSamplesToUpdate > 4) numberOfSamplesToUpdate = 4;
                        for (int i = numberOfSamplesToUpdate; i > 0; i--) {
                            int16_t y = _getSourceBufferValue(_bufferPosition1, i-1, channel);
                            if (_useDualPlaybackHead && 0 != _crossfadeState)
                                y = y * _crossfade
                                    + _getSourceBufferValue(_bufferPosition2, _loopType == loop_type::looptype_pingpong ? (1-i) : (i-1), channel) * (1.0 - _crossfade);
                            _addInterpolationPoint(channel, _bufferPosition1 + (i-1)*_numChannels + channel, y);
                        }
                    }
                }

                if (_numInterpolationPoints[channel] >= 4) {
                    result = fastinterpolate(
                        _interpolationPoints[channel][0].y,
                        _interpolationPoints[channel][1].y,
                        _interpolationPoints[channel][2].y,
                        _interpolationPoints[channel][3].y,
                        1.0 + abs_remainder);
                } else {
                    result = 0;
                }
            } else {
                int numberOfSamplesToUpdate = (_playbackRate < 0.0) ? ceil(_playbackRate) : floor(_playbackRate);
                if (numberOfSamplesToUpdate > 4) numberOfSamplesToUpdate = 4;
                for (int i = numberOfSamplesToUpdate; i > 0; i--)
                    _addInterpolationPoint(channel, -resx, result);

                if (_numInterpolationPoints[channel] < 4) {
                    _numInterpolationPoints[channel]++;
                    result = 0;
                } else {
                    result = _interpolationPoints[channel][1].y;
                }
            }
        }

        *value = result;
        return true;
    }

public:
    void setPlaybackRate(double f) {
        _playbackRate = f;
        if (!_useDualPlaybackHead) {
            if (f < 0.0) {
                if (_bufferPosition1 <= _header_offset) {
                    if (_play_start == play_start::play_start_sample)
                        _bufferPosition1 = _samples_to_start(_file_samples - 1);
                    else
                        _bufferPosition1 = _samples_to_start(_loop_finish - 1);
                }
            } else {
                if (f >= 0.0 && _bufferPosition1 < _header_offset) {
                    if (_play_start == play_start::play_start_sample)
                        _bufferPosition1 = _samples_to_start(0);
                    else
                        _bufferPosition1 = _samples_to_start(_loop_start);
                }
            }
        } else {
            if (_crossfade == 0.0) {
                if (f < 0.0) {
                    if (_bufferPosition1 <= _header_offset) {
                        if (_play_start == play_start::play_start_sample)
                            _bufferPosition1 = _samples_to_start(_file_samples - 1);
                        else
                            _bufferPosition1 = _samples_to_start(_loop_finish - 1);
                    }
                } else {
                    if (f >= 0.0 && _bufferPosition1 < _header_offset)
                        _bufferPosition1 = _header_offset;
                }
            }
        }
    }

    float playbackRate() { return _playbackRate; }

    void loop(uint32_t numSamples) {
        int bufferPosition = (_crossfade < 1.0) ? _bufferPosition1 : _bufferPosition2;
        _loop_start = bufferPosition / _numChannels;
        _loop_finish = bufferPosition / _numChannels + numSamples;
        _loopType = loop_type::looptype_repeat;
    }

    void setLoopType(loop_type loopType) {
        if (nullptr != _sourceBuffer)
            _sourceBuffer->setLoopType(loopType);
        _loopType = loopType;
    }

    loop_type getLoopType() { return _loopType; }

    int available(void) { return _playing; }

    void reset(void) {
        if (_interpolationType != ResampleInterpolationType::resampleinterpolation_none)
            initializeInterpolationPoints();

        for (size_t i = 0; i < MAX_CHANNELS; i++)
            _numInterpolationPoints[i] = 0;

        if (_playbackRate >= 0.0) {
            switch (_play_start) {
                case play_start::play_start_sample:
                    _bufferPosition1 = _samples_to_start(0);
                    break;
                case play_start::play_start_loop:
                    _bufferPosition1 = _samples_to_start(_loop_start);
                    break;
                case play_start::play_start_arbitrary:
                    _bufferPosition1 = _samples_to_start(_playback_start);
                    break;
            }
        } else {
            switch (_play_start) {
                case play_start::play_start_sample:
                    _bufferPosition1 = _file_size/2 - _numChannels;
                    break;
                case play_start::play_start_loop:
                    _bufferPosition1 = _samples_to_start(_loop_finish - _numChannels);
                    break;
                case play_start::play_start_arbitrary:
                    _bufferPosition1 = _samples_to_start(_playback_start);
                    break;
            }
        }
        _crossfade = 0.0;
        _crossfadeState = 0;
        _crossfadePos = 0.0;
    }

    uint32_t _samples_to_start(uint32_t samples) {
        return _header_offset + (samples * _numChannels);
    }

    void setLoopStart(uint32_t loop_start) {
        _loop_start = loop_start;
        if (nullptr != _sourceBuffer)
            _sourceBuffer->setLoopStart(_samples_to_start(_loop_start));
    }

    void setLoopFinish(uint32_t loop_finish) {
        _loop_finish = loop_finish;
        if (nullptr != _sourceBuffer)
            _sourceBuffer->setLoopFinish(_samples_to_start(_loop_finish));
    }

    void setUseDualPlaybackHead(bool useDualPlaybackHead) {
        _useDualPlaybackHead = useDualPlaybackHead;
    }

    void setCrossfadeDurationInSamples(unsigned int crossfadeDurationInSamples) {
        uint32_t loopLength = _loop_finish - _loop_start;
        if (crossfadeDurationInSamples > loopLength / 2)
            crossfadeDurationInSamples = loopLength / 2;
        _crossfadeDurationInSamples = crossfadeDurationInSamples;
    }

    void setInterpolationType(ResampleInterpolationType interpolationType) {
        if (interpolationType != _interpolationType) {
            _interpolationType = interpolationType;
            initializeInterpolationPoints();
        }
    }

    int16_t getNumChannels() { return _numChannels; }

    void setNumChannels(uint16_t numChannels) {
        if (numChannels != _numChannels) {
            _numChannels = numChannels;
            initializeInterpolationPoints();
        }
    }

    void setHeaderSizeInBytes(uint32_t headerSizeInBytes) {
        _header_offset = headerSizeInBytes / 2;
    }

    void setPlayStart(play_start start, uint32_t playback_start) {
        _play_start = start;
        _playback_start = playback_start;
    }

    #define B2M (uint32_t)((double)4294967296000.0 / AUDIO_SAMPLE_RATE_EXACT / 2.0)

    uint32_t positionMillis() {
        return ((uint64_t)_file_size * B2M) >> 32;
    }

    uint32_t lengthMillis() {
        return ((uint64_t)_file_size * B2M) >> 32;
    }

    int getBufferPosition1() { return _bufferPosition1; }
    int getBufferPosition2() { return _bufferPosition2; }
    double getCrossfade() { return _crossfade; }
    bool getUseDualPlaybackHead() { return _useDualPlaybackHead; }
    unsigned int getCrossfadeDurationInSamples() { return _crossfadeDurationInSamples; }
    int32_t getLoopStart() { return _loop_start; }
    int32_t getLoopFinish() { return _loop_finish; }

    void setBufferInPSRAM(bool flag) { _bufferInPSRAM = flag; }
    bool getBufferInPSRAM() { return _bufferInPSRAM; }

protected:
    volatile bool _playing = false;
    int32_t _file_size;
    int32_t _header_offset = 0;
    double _playbackRate = 1.0;
    double _remainder = 0.0;
    loop_type _loopType = loop_type::looptype_none;
    play_start _play_start = play_start::play_start_sample;
    int _bufferPosition1 = 0;
    int _bufferPosition2 = 0;
    double _crossfade = 0.0;
    bool _useDualPlaybackHead = false;
    unsigned int _crossfadeDurationInSamples = 256;
    int _crossfadeState = 0;
    double _crossfadePos = 0.0;     // progreso del fade en curso (samples)
    int32_t _crossfadeLen = 1;      // duración efectiva del fade en curso
    int32_t _playback_start = 0;
    int32_t _loop_start = 0;
    int32_t _loop_finish = 0;
    int32_t _file_samples = 0;
    int16_t _numChannels = -1;
    char *_filename = nullptr;
    TArray *_sourceBuffer = nullptr;
    bool _bufferInPSRAM = false;

    ResampleInterpolationType _interpolationType = ResampleInterpolationType::resampleinterpolation_none;
    static const size_t MAX_CHANNELS = 2;
    unsigned int _numInterpolationPoints[MAX_CHANNELS] = {0};
    InterpolationData _interpolationPoints[MAX_CHANNELS][4] = {0};

    void initializeInterpolationPoints(void) {}

    int16_t _getSourceBufferValue(int pos, int offset, uint16_t channel) {
        int32_t idx = pos + offset * _numChannels + channel;
        // clamp defensivo: los cabezales pueden asomarse 1-2 samples fuera
        // de rango por el redondeo del remainder o por marcadores movidos
        // en pleno fade; mejor repetir el sample del borde que leer basura
        const int32_t first = _header_offset;
        const int32_t last  = _header_offset + _file_samples * _numChannels - 1;
        if (idx < first) idx = first;
        else if (idx > last) idx = last;
        return getSourceBufferValue(idx);
    }

    void _addInterpolationPoint(uint16_t channel, uint32_t x, int16_t y)
    {
        switch (_interpolationType)
        {
            default: break;
            case resampleinterpolation_linear:
                _interpolationPoints[channel][0] = _interpolationPoints[channel][1];
                _interpolationPoints[channel][1].x = x;
                _interpolationPoints[channel][1].y = y;
                if (_numInterpolationPoints[channel] < 2) _numInterpolationPoints[channel]++;
                break;
            case resampleinterpolation_quadratic:
                _interpolationPoints[channel][0] = _interpolationPoints[channel][1];
                _interpolationPoints[channel][1] = _interpolationPoints[channel][2];
                _interpolationPoints[channel][2] = _interpolationPoints[channel][3];
                _interpolationPoints[channel][3].x = x;
                _interpolationPoints[channel][3].y = y;
                if (_numInterpolationPoints[channel] < 4) _numInterpolationPoints[channel]++;
                break;
        }
    }
};

// ----------------------------------------------------------------
// Template specializations for in-memory arrays (int16_t)
// No buffer management needed since data is already in RAM
// ----------------------------------------------------------------
template<>
inline void ResamplingReader<short int>::resetStatus(void) {}
template<>
inline void ResamplingReader<short int>::getStatus(char* buf) { strcpy(buf, "int[]"); }
template<>
inline void ResamplingReader<short int>::triggerReload(void) {}
template<>
inline void ResamplingReader<short int>::setLoopType(loop_type loopType) { _loopType = loopType; }
template<>
inline void ResamplingReader<short int>::setLoopStart(uint32_t loop_start) { _loop_start = loop_start; }
template<>
inline void ResamplingReader<short int>::setLoopFinish(uint32_t loop_finish) { _loop_finish = loop_finish; }
template<>
inline size_t ResamplingReader<short int>::preLoadBuffers(int, bool, bool) { return 0; }

} // namespace newdigate

#endif