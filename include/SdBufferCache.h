#ifndef SIMPLE_PLAYBACK_SD_BUFFER_CACHE_H
#define SIMPLE_PLAYBACK_SD_BUFFER_CACHE_H

#include <Arduino.h>
#include <SD.h>
#include <algorithm>
#include "loop_type.h"

namespace newdigate {

class indexedbuffer
{
public:
    void allocate(uint16_t samples, bool usePSRAM = false)
    {
        bufInPSRAM = usePSRAM;
        if (usePSRAM)
            buffer = (int16_t*) extmem_malloc(samples * sizeof *buffer);
        else
            buffer = new int16_t[samples];
        status = '.';
    }

    void free()
    {
        if (buffer == nullptr) return;
        if (bufInPSRAM)
            extmem_free(buffer);
        else
            delete [] buffer;
        buffer = nullptr;
    }

    void reset()
    {
        index = 0;
        buffer_size = 0;
        status = '.';
    }

    uint32_t index = 0;
    int16_t buffer_size = 0;
    char status = '.';
    bool bufInPSRAM = false;
    int16_t *buffer = nullptr;
};


constexpr bool isPowerOf2(size_t value) {
    return !(value == 0) && !(value & (value - 1));
}


template<size_t BUFFER_SIZE, size_t MAX_NUM_BUFFERS>
class SdBufferCache
{
    enum bufferAction_e { nopBuffer, moveBuffer, reverseBuffer };
public:
    enum { constructed = '.', loaded = 'l', unused = 'u', read = 'r' };
    static_assert(isPowerOf2(BUFFER_SIZE), "BUFFER_SIZE must be a power of 2");

    static constexpr size_t element_size = sizeof(int16_t);
    size_t buffer_to_index_shift;
    size_t buffer_mask;
    int fails;
    float prevPlaybackRate;

    SdBufferCache(const char *filename, SDClass &sd, File& file) :
        buffer_to_index_shift(log2(BUFFER_SIZE)),
        buffer_mask(~(BUFFER_SIZE - 1)),
        fails(0),
        prevPlaybackRate(0.0f),
        _sd(sd),
        _numBuffers(0)
    {
        _filename = new char[strlen(filename)+1] {0};
        memcpy(_filename, filename, strlen(filename));
        _file = file;
    }

    virtual ~SdBufferCache() {
        close();
        freeBuffers();
    }

    size_t getBufferSize(void) { return (size_t) fails; }
    size_t getBufferCount(void) { return MAX_NUM_BUFFERS; }

    // ----------------------------------------------------------------
    // triggerReload - reload unused buffers from SD
    // Called via EventResponder from runPolled(), not from interrupt
    // ----------------------------------------------------------------
    void triggerReload(float playbackRate)
    {
        float pbr = playbackRate;

        if (loop_type::looptype_pingpong == _loop_type
         && ((playbackRate >= 0.0f && prevPlaybackRate <  0.0f)
          || (playbackRate <  0.0f && prevPlaybackRate >= 0.0f)))
        {
            playbackRate = prevPlaybackRate;
        }

        while (_numBuffers > 0 && unused == _buffers[0].status)
        {
            int nextIdx = 0;
            bool doLoad = true;
            bufferAction_e bufferAction = moveBuffer;

            indexedbuffer* reload = &_buffers[0];

            if (playbackRate >= 0.0f)
            {
                nextIdx = findMaxBuffer()->index + 1;
                switch (_loop_type)
                {
                    case loop_type::looptype_none:
                        break;

                    case loop_type::looptype_repeat:
                        if (nextIdx > _loop_finish_blocks) {
                            int nextLast = _buffers[_numBuffers - 1].index;
                            if (nextLast + 1 == nextIdx)
                                nextIdx = _loop_start_blocks;
                            else
                                nextIdx = nextLast + 1;
                        }
                        break;

                    case loop_type::looptype_pingpong:
                        if (nextIdx > _loop_finish_blocks) {
                            bufferAction = nopBuffer;
                            if (read == _buffers[_numBuffers - 1].status)
                                bufferAction = reverseBuffer;
                            doLoad = false;
                        }
                        break;
                }
            }
            else
            {
                nextIdx = findMinBuffer()->index - 1;
                switch (_loop_type)
                {
                    case loop_type::looptype_none:
                        if (nextIdx < 0)
                            doLoad = false;
                        break;

                    case loop_type::looptype_repeat:
                        if (nextIdx < _loop_start_blocks) {
                            int nextLast = _buffers[_numBuffers - 1].index;
                            if (nextLast - 1 == nextIdx)
                                nextIdx = _loop_finish_blocks;
                            else
                                nextIdx = nextLast - 1;
                        }
                        break;

                    case loop_type::looptype_pingpong:
                        if (nextIdx < _loop_start_blocks) {
                            bufferAction = nopBuffer;
                            if (read == _buffers[_numBuffers - 1].status)
                                bufferAction = reverseBuffer;
                            doLoad = false;
                        }
                        break;
                }
            }
            nextIdx <<= buffer_to_index_shift;

            if (doLoad)
                loadBuffer(reload, nextIdx);

            {
                bool intEnabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;
                AudioNoInterrupts();
                switch (bufferAction)
                {
                    case reverseBuffer:
                        std::reverse(_buffers, _buffers + _numBuffers);
                        prevPlaybackRate = -prevPlaybackRate;
                        break;

                    case moveBuffer:
                        rotateLeft();
                        break;

                    default:
                        break;
                }
                if (intEnabled)
                    AudioInterrupts();
            }

            if (nopBuffer == bufferAction)
                break;
        }
        resetStatus();
        if (0.0f == prevPlaybackRate)
            prevPlaybackRate = pbr;
    }

    void resetStatus(void)
    {
        bool intEnabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;
        AudioNoInterrupts();
        for (size_t i = 0; i < _numBuffers; i++)
            _buffers[i].status = loaded;
        if (intEnabled)
            AudioInterrupts();
    }

    void getStatus(char* buf)
    {
        for (size_t i = 0; i < _numBuffers; i++)
            *buf++ = _buffers[i].status;
        *buf = 0;
    }

    indexedbuffer* findMaxBuffer()
    {
        indexedbuffer* rv = &_buffers[0];
        size_t max = rv->index;
        for (size_t i = 1; i < _numBuffers; i++) {
            if (_buffers[i].index > max) {
                max = _buffers[i].index;
                rv = &_buffers[i];
            }
        }
        return rv;
    }

    indexedbuffer* findMinBuffer()
    {
        indexedbuffer* rv = &_buffers[0];
        size_t min = rv->index;
        for (size_t i = 1; i < _numBuffers; i++) {
            if (_buffers[i].index < min) {
                min = _buffers[i].index;
                rv = &_buffers[i];
            }
        }
        return rv;
    }

    size_t loadBuffer(indexedbuffer* buf, int i)
    {
        size_t basePos = i & buffer_mask;
        size_t seekPos = basePos * element_size;

        _file.seek(seekPos);
        size_t bytesRead = _file.read(buf->buffer, BUFFER_SIZE * element_size);

        buf->index = i >> buffer_to_index_shift;
        buf->buffer_size = bytesRead;
        buf->status = loaded;

        return bytesRead;
    }

    size_t preLoadBuffers(int i, bool bufInPSRAM, bool forwards = true, size_t preloadCount = MAX_NUM_BUFFERS)
    {
        size_t total = 0, bytesLoaded;

        // Allocate buffers if not yet done
        if (!_buffersAllocated) {
            _bufInPSRAM = bufInPSRAM;
            for (size_t n = 0; n < MAX_NUM_BUFFERS; n++)
                _buffers[n].allocate(BUFFER_SIZE, bufInPSRAM);
            _buffersAllocated = true;
        }

        // Clamp preload count
        if (preloadCount > MAX_NUM_BUFFERS) preloadCount = MAX_NUM_BUFFERS;
        
        _numBuffers = 0;

        for (size_t bufn = 0; bufn < preloadCount; bufn++)
        {
            bytesLoaded = loadBuffer(&_buffers[bufn], i);
            _numBuffers = bufn + 1;
            total += bytesLoaded;
            if (bytesLoaded < BUFFER_SIZE)
                break;

            if (forwards)
                i += BUFFER_SIZE;
            else
                i -= BUFFER_SIZE;
        }
        return total;
    }

    // ----------------------------------------------------------------
    // operator[] - retrieve a single sample, using buffer cache
    // ----------------------------------------------------------------
    int16_t zero = 0;
    int16_t &operator[](int i) {
        int32_t indexFor_i = i >> buffer_to_index_shift;
        indexedbuffer *match = find_with_index(indexFor_i);

        if (match == nullptr) {
            fails++;
            zero = 0;
            return zero;
        }
        match->status = 'r';
        return match->buffer[i & ~buffer_mask];
    }

    void close() {
        if (_file.available())
            _file.close();

        // Reset buffer states but don't free memory
        for (size_t i = 0; i < _numBuffers; i++)
            _buffers[i].reset();
        _numBuffers = 0;

        if (_filename != nullptr) {
            delete [] _filename;
            _filename = nullptr;
        }
    }

    void setLoopType(loop_type l) { _loop_type = l; }
    void setLoopStart(int32_t l) { _loop_start_blocks = l >> buffer_to_index_shift; }
    void setLoopFinish(int32_t l) { _loop_finish_blocks = l >> buffer_to_index_shift; }

protected:
    File _file;
    char *_filename = nullptr;
    SDClass &_sd;

    loop_type _loop_type = loop_type::looptype_none;
    int32_t _loop_start_blocks = 0;
    int32_t _loop_finish_blocks = 0;

    bool _bufInPSRAM = false;
    bool _buffersAllocated = false;
    indexedbuffer _buffers[MAX_NUM_BUFFERS];
    size_t _numBuffers = 0;

    // Rotate array left: move first element to end
    void rotateLeft()
    {
        if (_numBuffers <= 1) return;
        indexedbuffer temp = _buffers[0];
        for (size_t i = 0; i < _numBuffers - 1; i++)
            _buffers[i] = _buffers[i + 1];
        _buffers[_numBuffers - 1] = temp;
    }

    void freeBuffers()
    {
        for (size_t i = 0; i < MAX_NUM_BUFFERS; i++)
            _buffers[i].free();
        _buffersAllocated = false;
    }

    indexedbuffer* find_with_index(uint32_t i) {
        for (size_t n = 0; n < _numBuffers; n++) {
            if (_buffers[n].index == i && _buffers[n].buffer_size > 0)
                return &_buffers[n];
            if (read != _buffers[n].status)
                _buffers[n].status = unused;
        }
        return nullptr;
    }
};

} // namespace newdigate

#endif
