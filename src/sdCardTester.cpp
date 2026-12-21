// SdCardTester.cpp
// All definitions are FLASHMEM: the code stays in external flash and is NOT
// copied to ITCM. Safe because this is a slow, blocking, rarely-used utility.

#include "sdCardTester.h"

#ifndef AUDIO_SAMPLE_RATE_EXACT
#define AUDIO_SAMPLE_RATE_EXACT 44100.0f
#endif

namespace newdigate {
namespace sdtest {

// ----------------------------------------------------------------
// internal helpers (file-local, also in flash)
// ----------------------------------------------------------------
static FLASHMEM uint32_t budgetUsFor(uint16_t bufferSamples) {
    return (uint32_t)((double)bufferSamples * 1000000.0 / (double)AUDIO_SAMPLE_RATE_EXACT);
}

// writes a file of totalBuffers buffers; returns write throughput KB/s, 0 on fail
static FLASHMEM float writeTestFile(SDClass& sd, const char* testFile,
                                    uint32_t totalBuffers,
                                    int16_t* buf, uint16_t bufferSamples) {
    size_t bytesPerBuffer = (size_t)bufferSamples * sizeof(int16_t);
    for (uint16_t i = 0; i < bufferSamples; i++)
        buf[i] = (int16_t)(i * 7);                 // recognizable ramp

    if (sd.exists(testFile)) sd.remove(testFile);
    File f = sd.open(testFile, FILE_WRITE);
    if (!f) return 0.0f;

    uint32_t t0 = millis();
    for (uint32_t b = 0; b < totalBuffers; b++)
        f.write((const uint8_t*)buf, bytesPerBuffer);
    f.flush();
    uint32_t t = millis() - t0;
    f.close();
    if (t == 0) t = 1;
    return ((float)(totalBuffers * bytesPerBuffer) / 1024.0f) / ((float)t / 1000.0f);
}

// ----------------------------------------------------------------
FLASHMEM TestResult runSingle(SDClass& sd, uint16_t bufferSamples, uint16_t numBuffers,
                              const char* testFile, uint32_t fileSizeBytes,
                              uint32_t numRandomReads, bool removeAfter, int16_t* scratch)
{
    TestResult r;
    r.bufferSamples = bufferSamples;
    r.numBuffers    = numBuffers;
    r.budgetUs      = budgetUsFor(bufferSamples);
    size_t bytesPerBuffer = (size_t)bufferSamples * sizeof(int16_t);

    int16_t* buf = scratch ? scratch : new int16_t[bufferSamples];
    if (buf == nullptr) return r;

    uint32_t totalBuffers = fileSizeBytes / bytesPerBuffer;
    if (totalBuffers < (uint32_t)numBuffers + 1) totalBuffers = numBuffers + 1;

    r.writeKBps = writeTestFile(sd, testFile, totalBuffers, buf, bufferSamples);
    if (r.writeKBps <= 0.0f) { if (!scratch) delete [] buf; return r; }

    File f = sd.open(testFile);
    if (!f) { if (!scratch) delete [] buf; return r; }

    // sequential (still seeks every time, exactly like loadBuffer())
    uint64_t seqSum = 0;
    for (uint32_t b = 0; b < totalBuffers; b++) {
        uint32_t t0 = micros();
        f.seek((uint64_t)b * bytesPerBuffer);
        f.read((uint8_t*)buf, bytesPerBuffer);
        uint32_t dt = micros() - t0;
        if (dt < r.seqMinUs) r.seqMinUs = dt;
        if (dt > r.seqMaxUs) r.seqMaxUs = dt;
        seqSum += dt; r.numSeq++;
    }
    if (r.numSeq) r.seqAvgUs = (uint32_t)(seqSum / r.numSeq);

    // random (worst case: loops / reverse jumping around the file)
    uint64_t rndSum = 0;
    randomSeed(micros());
    for (uint32_t k = 0; k < numRandomReads; k++) {
        uint32_t blk = (uint32_t)random((long)totalBuffers);
        uint32_t t0 = micros();
        f.seek((uint64_t)blk * bytesPerBuffer);
        f.read((uint8_t*)buf, bytesPerBuffer);
        uint32_t dt = micros() - t0;
        if (dt < r.rndMinUs) r.rndMinUs = dt;
        if (dt > r.rndMaxUs) r.rndMaxUs = dt;
        if (dt > r.budgetUs) r.slowReads++;
        rndSum += dt; r.numRandom++;
    }
    if (r.numRandom) r.rndAvgUs = (uint32_t)(rndSum / r.numRandom);

    f.close();
    if (removeAfter) sd.remove(testFile);
    if (!scratch) delete [] buf;

    if (r.rndAvgUs == 0) r.rndAvgUs = 1;
    if (r.rndMaxUs == 0) r.rndMaxUs = 1;
    r.sustainAvg  = (float)r.budgetUs / (float)r.rndAvgUs;
    r.sustainSafe = (float)r.budgetUs / (float)r.rndMaxUs;
    r.cushionRate = (float)(r.budgetUs * (numBuffers - 1)) / (float)r.rndMaxUs;
    r.valid = true;
    return r;
}

// ----------------------------------------------------------------
FLASHMEM MultiResult runMulti(SDClass& sd, uint16_t numStreams,
                              uint16_t bufferSamples, uint16_t numBuffers,
                              const char* testFile, uint32_t fileSizeBytes,
                              uint32_t numWindows, bool createFile,
                              bool removeAfter, int16_t* scratch)
{
    MultiResult m;
    m.bufferSamples = bufferSamples;
    m.numBuffers    = numBuffers;
    m.budgetUs      = budgetUsFor(bufferSamples);
    if (numStreams == 0) return m;
    if (numStreams > MAX_STREAMS) numStreams = MAX_STREAMS;
    m.numStreams = numStreams;
    size_t bytesPerBuffer = (size_t)bufferSamples * sizeof(int16_t);

    int16_t* buf = scratch ? scratch : new int16_t[bufferSamples];
    if (buf == nullptr) return m;

    uint32_t totalBuffers = fileSizeBytes / bytesPerBuffer;
    if (totalBuffers < (uint32_t)numStreams * 4) totalBuffers = numStreams * 4;

    if (createFile) {
        if (writeTestFile(sd, testFile, totalBuffers, buf, bufferSamples) <= 0.0f) {
            if (!scratch) delete [] buf; return m;
        }
    }

    File f = sd.open(testFile);
    if (!f) { if (!scratch) delete [] buf; return m; }
    totalBuffers = (uint32_t)(f.size() / bytesPerBuffer);
    if (totalBuffers < (uint32_t)numStreams * 2) {
        f.close(); if (!scratch) delete [] buf; return m;
    }

    // evenly spaced cursors so the N reloads land far apart on the card
    uint32_t cursors[MAX_STREAMS];
    for (uint16_t k = 0; k < numStreams; k++)
        cursors[k] = (uint32_t)(((uint64_t)k * totalBuffers) / numStreams);

    if (numWindows > totalBuffers) numWindows = totalBuffers;  // avoid re-read/cache

    uint64_t readSum = 0, windowSum = 0; uint32_t readCount = 0;
    for (uint32_t w = 0; w < numWindows; w++) {
        uint32_t windowUs = 0;
        for (uint16_t k = 0; k < numStreams; k++) {
            uint32_t t0 = micros();
            f.seek((uint64_t)cursors[k] * bytesPerBuffer);
            f.read((uint8_t*)buf, bytesPerBuffer);
            uint32_t dt = micros() - t0;
            if (dt < m.readMinUs) m.readMinUs = dt;
            if (dt > m.readMaxUs) m.readMaxUs = dt;
            readSum += dt; readCount++; windowUs += dt;
            cursors[k]++; if (cursors[k] >= totalBuffers) cursors[k] = 0;
        }
        if (windowUs < m.windowMinUs) m.windowMinUs = windowUs;
        if (windowUs > m.windowMaxUs) m.windowMaxUs = windowUs;
        if (windowUs > m.budgetUs)    m.windowsOver++;
        windowSum += windowUs; m.numWindows++;
    }

    f.close();
    if (createFile && removeAfter) sd.remove(testFile);
    if (!scratch) delete [] buf;

    if (readCount)    m.readAvgUs   = (uint32_t)(readSum / readCount);
    if (m.numWindows) m.windowAvgUs = (uint32_t)(windowSum / m.numWindows);
    if (m.readAvgUs == 0) m.readAvgUs = 1;
    if (m.readMaxUs == 0) m.readMaxUs = 1;
    m.maxVoicesAvg  = (float)m.budgetUs / (float)m.readAvgUs;
    m.maxVoicesSafe = (float)m.budgetUs / (float)m.readMaxUs;
    m.fits  = (m.windowMaxUs <= m.budgetUs);
    m.valid = true;
    return m;
}

// ----------------------------------------------------------------
FLASHMEM uint16_t findMaxVoices(SDClass& sd, uint16_t maxToTry,
                                uint16_t bufferSamples, uint16_t numBuffers,
                                const char* testFile, uint32_t fileSizeBytes,
                                uint32_t numWindows, Print& out)
{
    size_t bytesPerBuffer = (size_t)bufferSamples * sizeof(int16_t);
    int16_t* buf = new int16_t[bufferSamples];
    if (buf == nullptr) return 0;
    uint32_t totalBuffers = fileSizeBytes / bytesPerBuffer;
    if (writeTestFile(sd, testFile, totalBuffers, buf, bufferSamples) <= 0.0f) {
        delete [] buf; return 0;
    }

    if (maxToTry > MAX_STREAMS) maxToTry = MAX_STREAMS;
    uint16_t lastFit = 0;
    out.println(F("--- voice sweep (worst window vs budget) ---"));
    for (uint16_t n = 1; n <= maxToTry; n++) {
        MultiResult m = runMulti(sd, n, bufferSamples, numBuffers, testFile,
                                 fileSizeBytes, numWindows,
                                 /*createFile*/false, /*removeAfter*/false, buf);
        if (!m.valid) break;
        out.printf("voices %2u: window max %6lu us (budget %lu)  %s\n",
                   (unsigned)n, (unsigned long)m.windowMaxUs,
                   (unsigned long)m.budgetUs, m.fits ? "OK" : "OVER");
        if (m.fits) lastFit = n; else break;
    }
    out.printf("max sustainable voices @1.0x: %u\n", (unsigned)lastFit);
    sd.remove(testFile);
    delete [] buf;
    return lastFit;
}

// ----------------------------------------------------------------
// NOT IN USE
FLASHMEM void printSingle(const TestResult& r, Print& out)
{
    out.println(F("===== microSD test (single stream) ====="));
    out.printf("config: %u buffers x %u samples (%u bytes/buffer)\n",
               (unsigned)r.numBuffers, (unsigned)r.bufferSamples,
               (unsigned)(r.bufferSamples * 2));
    if (!r.valid) { out.println(F("FAILED: could not run test"));
                    out.println(F("=========================================")); return; }
    out.printf("budget @rate 1.0   : %lu us / buffer\n", (unsigned long)r.budgetUs);
    out.printf("write              : %.0f KB/s\n", r.writeKBps);
    out.printf("seq  read us (mn/av/mx): %lu / %lu / %lu\n",
               (unsigned long)r.seqMinUs, (unsigned long)r.seqAvgUs, (unsigned long)r.seqMaxUs);
    out.printf("rnd  read us (mn/av/mx): %lu / %lu / %lu\n",
               (unsigned long)r.rndMinUs, (unsigned long)r.rndAvgUs, (unsigned long)r.rndMaxUs);
    out.printf("slow reads > budget: %lu / %lu\n",
               (unsigned long)r.slowReads, (unsigned long)r.numRandom);
    out.printf("max rate (avg)     : %.2fx\n", r.sustainAvg);
    out.printf("safe rate (worst)  : %.2fx\n", r.sustainSafe);
    out.printf("with %u-buf cushion : %.2fx\n", (unsigned)r.numBuffers, r.cushionRate);
    if (r.sustainSafe >= 1.0f)
        out.println(F("verdict: OK @1.0x, no underrun even worst-case"));
    else if (r.cushionRate >= 1.0f)
        out.println(F("verdict: OK @1.0x relying on buffer cushion"));
    else
        out.println(F("verdict: TOO SLOW for glitch-free 1.0x"));
    out.println(F("=========================================="));
}

// NOT IN USE
FLASHMEM void printMulti(const MultiResult& m, Print& out)
{
    out.println(F("===== microSD test (multi stream) ====="));
    out.printf("config: %u buffers x %u samples (%u bytes/buffer)\n",
               (unsigned)m.numBuffers, (unsigned)m.bufferSamples,
               (unsigned)(m.bufferSamples * 2));
    if (!m.valid) { out.println(F("FAILED: could not run test"));
                    out.println(F("========================================")); return; }
    out.printf("streams            : %lu\n", (unsigned long)m.numStreams);
    out.printf("budget @rate 1.0   : %lu us / buffer\n", (unsigned long)m.budgetUs);
    out.printf("read us (mn/av/mx) : %lu / %lu / %lu  (under contention)\n",
               (unsigned long)m.readMinUs, (unsigned long)m.readAvgUs, (unsigned long)m.readMaxUs);
    out.printf("window us (mn/av/mx): %lu / %lu / %lu  (sum of %lu reloads)\n",
               (unsigned long)m.windowMinUs, (unsigned long)m.windowAvgUs,
               (unsigned long)m.windowMaxUs, (unsigned long)m.numStreams);
    out.printf("windows over budget: %lu / %lu\n",
               (unsigned long)m.windowsOver, (unsigned long)m.numWindows);
    out.printf("max voices @1.0x   : %.1f (avg) / %.1f (worst)\n",
               m.maxVoicesAvg, m.maxVoicesSafe);
    out.printf("verdict: %lu voices @1.0x -> %s\n",
               (unsigned long)m.numStreams, m.fits ? "FITS" : "UNDERRUN");
    out.println(F("========================================"));
}

} // namespace sdtest
} // namespace newdigate