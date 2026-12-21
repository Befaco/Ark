// AudioSampleCapture.h
// Simple audio object that captures the last sample from each audio block

#ifndef audio_sample_capture_h_
#define audio_sample_capture_h_

#include "Arduino.h"
#include "AudioStream.h"

class AudioSampleCapture : public AudioStream
{
public:
    AudioSampleCapture() : AudioStream(1, inputQueueArray), lastSample(0.0f) {}

    ~AudioSampleCapture() { AUDIOSTREAM_DESCTRUCTOR; SAFE_RELEASE_INPUTS(); };

    virtual void update(void);

    // Returns the last sample as int8_t (-127 to +127)
    int8_t getLastSampleInt8(void) const {
        // Convert from int16_t (-32768 to +32767) to int8_t (-127 to +127)
        return (int8_t)(lastSample >> 8);
    }

private:
    audio_block_t *inputQueueArray[1];
    int16_t lastSample;
};

void AudioSampleCapture::update(void)
{
    audio_block_t *block;

    block = receiveReadOnly(0);
    if (block) {
        // Get the last sample from the block (int16_t)
        lastSample = block->data[AUDIO_BLOCK_SAMPLES - 1];
        release(block);
    }
}

#endif
