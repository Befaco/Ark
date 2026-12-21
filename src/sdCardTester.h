// SdCardTester.h
// microSD benchmark for ARK, as free FLASHMEM functions (code lives in flash,
// not ITCM). No persistent RAM: results are returned by value, the scratch
// buffer is transient (or you pass your own).
//
// It measures the real runtime cost of the SimplePlayback player: a buffer
// reload = seek + read of (bufferSamples * 2) bytes, compared to the budget
// to consume one buffer at playback rate 1.0. runMulti() reproduces several
// players hitting the card at once (the polyphonic case).
//
// Include AFTER PlaySdResmp.h to inherit the buffer config; else 1024 / 3.

#ifndef ARK_SD_CARD_TESTER_H
#define ARK_SD_CARD_TESTER_H

#include <Arduino.h>
#include <SD.h>

#ifndef RESAMPLE_BUFFER_SAMPLE_SIZE
#define RESAMPLE_BUFFER_SAMPLE_SIZE 1024
#endif
#ifndef RESAMPLE_BUFFER_COUNT
#define RESAMPLE_BUFFER_COUNT 3
#endif

namespace newdigate {
namespace sdtest {

static constexpr uint16_t MAX_STREAMS = 64;

struct TestResult {
    bool     valid       = false;
    uint16_t bufferSamples = 0;
    uint16_t numBuffers    = 0;
    float    writeKBps   = 0.0f;
    uint32_t seqMinUs    = 0xFFFFFFFFUL;
    uint32_t seqMaxUs    = 0;
    uint32_t seqAvgUs    = 0;
    uint32_t rndMinUs    = 0xFFFFFFFFUL;
    uint32_t rndMaxUs    = 0;
    uint32_t rndAvgUs    = 0;
    uint32_t numSeq      = 0;
    uint32_t numRandom   = 0;
    uint32_t budgetUs    = 0;
    float    sustainAvg  = 0.0f;
    float    sustainSafe = 0.0f;
    float    cushionRate = 0.0f;
    uint32_t slowReads   = 0;
};

struct MultiResult {
    bool     valid        = false;
    uint16_t bufferSamples= 0;
    uint16_t numBuffers   = 0;
    uint32_t numStreams   = 0;
    uint32_t budgetUs     = 0;
    uint32_t readMinUs    = 0xFFFFFFFFUL;
    uint32_t readMaxUs    = 0;
    uint32_t readAvgUs    = 0;
    uint32_t windowMinUs  = 0xFFFFFFFFUL;
    uint32_t windowMaxUs  = 0;
    uint32_t windowAvgUs  = 0;
    uint32_t numWindows   = 0;
    uint32_t windowsOver  = 0;
    float    maxVoicesAvg = 0.0f;
    float    maxVoicesSafe= 0.0f;
    bool     fits         = false;
};

// Single-stream (best case = one voice). Pass scratch (>= bufferSamples int16)
// to avoid any heap; nullptr allocates and frees a temp buffer internally.
TestResult runSingle(SDClass& sd,
                     uint16_t    bufferSamples  = RESAMPLE_BUFFER_SAMPLE_SIZE,
                     uint16_t    numBuffers     = RESAMPLE_BUFFER_COUNT,
                     const char* testFile       = "SDTEST.RAW",
                     uint32_t    fileSizeBytes  = 4UL * 1024 * 1024,
                     uint32_t    numRandomReads = 200,
                     bool        removeAfter    = true,
                     int16_t*    scratch        = nullptr);

// N concurrent streams sharing the card (the polyphonic case).
MultiResult runMulti(SDClass& sd, uint16_t numStreams,
                     uint16_t    bufferSamples = RESAMPLE_BUFFER_SAMPLE_SIZE,
                     uint16_t    numBuffers    = RESAMPLE_BUFFER_COUNT,
                     const char* testFile      = "SDTEST.RAW",
                     uint32_t    fileSizeBytes = 8UL * 1024 * 1024,
                     uint32_t    numWindows    = 200,
                     bool        createFile    = true,
                     bool        removeAfter   = true,
                     int16_t*    scratch       = nullptr);

// Build the file once and raise the voice count until a window blows the
// budget; returns the max voices that still fit @ rate 1.0 (worst case).
uint16_t findMaxVoices(SDClass& sd, uint16_t maxToTry = 16,
                       uint16_t    bufferSamples = RESAMPLE_BUFFER_SAMPLE_SIZE,
                       uint16_t    numBuffers    = RESAMPLE_BUFFER_COUNT,
                       const char* testFile      = "SDTEST.RAW",
                       uint32_t    fileSizeBytes = 8UL * 1024 * 1024,
                       uint32_t    numWindows    = 150,
                       Print&      out           = Serial);

void printSingle(const TestResult& r, Print& out = Serial);
void printMulti (const MultiResult& m, Print& out = Serial);

} // namespace sdtest
} // namespace newdigate

#endif