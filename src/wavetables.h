#ifndef wavetables_h
#define wavetables_h 1

// Wavetables for the WAVETABLE device: WAV files in /WAVETABLES on the SD, loaded into PSRAM.
// File name: NNN<anything>.WAV, NNN = slot 000..255 (e.g. "007 Digital Bells.wav"); the slot
// of each track is chan[t].mixOut.
// Each wave is converted to WAVE_SIZE int16 samples (what AudioSynthWaveformModulated plays in
// WAVEFORM_ARBITRARY) and the whole table is normalized. Wave length: the "clm " chunk of
// Serum/Vital files if present, otherwise 256 if that gives up to MAX_WAVES waves (WaveEdit),
// otherwise 2048 if it divides the file, otherwise 256, otherwise the whole file is one wave. More than MAX_WAVES waves: evenly skipped.
// Tables are shared: tracks with the same slot use the same copy (reference count).

namespace wt
{

const uint16_t WAVE_SIZE = 256;
const uint8_t MAX_WAVES = 64;
const uint16_t MAX_SRC_WAVE = 4096;   // longest wave accepted in the file
const char* const FOLDER = "/WAVETABLES";

struct Table
{
    int16_t* data = nullptr;   // waves * WAVE_SIZE samples, wave after wave
    uint8_t waves = 0;
    uint8_t slot = 0;
    uint8_t refs = 0;
    char name[14] = {};
};

Table tables[MAX_TRACKS + 1];   // loaded tables: one per track, +1 while a track switches (setTable acquires before releasing)

// name shown for a file "NNN<name>.WAV": separators after the number skipped, no extension
FLASHMEM void nameFromFile(const char* fileName, char* out, size_t outLen)
{
    const char* p = fileName + 3;
    while (*p == ' ' || *p == '_' || *p == '-') p++;
    size_t n = 0;
    while (p[n] && p[n] != '.' && n < outLen - 1) { out[n] = p[n]; n++; }
    out[n] = 0;
}

// is it a wavetable file? returns its slot or -1
FLASHMEM int slotOfFile(const char* nm)
{
    const size_t len = strlen(nm);
    if (len < 7 || !isdigit(nm[0]) || !isdigit(nm[1]) || !isdigit(nm[2])) return -1;
    if (strcasecmp(nm + len - 4, ".WAV") != 0) return -1;
    const int s = (nm[0] - '0') * 100 + (nm[1] - '0') * 10 + (nm[2] - '0');
    return s < 256 ? s : -1;
}

// ---------------------------------------------------------------------------------------
// WAV reading

inline uint32_t le32(const uint8_t* b) { return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24); }
inline uint16_t le16(const uint8_t* b) { return b[0] | (b[1] << 8); }

// one sample of the first channel, as int16
inline int16_t sampleToInt16(const uint8_t* b, uint16_t format, uint16_t bits)
{
    if (format == 3) // float
    {
        float f;
        memcpy(&f, b, 4);
        f = constrain(f, -1.0f, 1.0f);
        return (int16_t)(f * 32767.0f);
    }
    if (bits == 8) return (int16_t)((b[0] - 128) << 8);
    // 16, 24 or 32 bits: the two highest bytes
    const uint8_t bytes = bits / 8;
    return (int16_t)(b[bytes - 2] | (b[bytes - 1] << 8));
}

// reads the file into t (data allocated in PSRAM). The SD is already reserved by the caller.
FLASHMEM bool loadFile(File& f, Table& t)
{
    uint8_t hdr[12];
    if (f.read(hdr, 12) != 12 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4)) return false;

    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t clm = 0, dataPos = 0, dataBytes = 0;
    uint8_t ch[8];
    while (f.read(ch, 8) == 8)
    {
        const uint32_t size = le32(ch + 4);
        const uint32_t next = f.position() + size + (size & 1);
        if (!memcmp(ch, "fmt ", 4))
        {
            uint8_t fmt[16];
            if (size < 16 || f.read(fmt, 16) != 16) return false;
            format = le16(fmt);
            channels = le16(fmt + 2);
            bits = le16(fmt + 14);
            if (format == 0xFFFE && size >= 40)   // WAVE_FORMAT_EXTENSIBLE: real format in the GUID
            {
                uint8_t ext[10];
                f.read(ext, 10);
                format = le16(ext + 8);
            }
        }
        else if (!memcmp(ch, "clm ", 4))   // Serum: "<!>2048 ..."
        {
            char txt[17] = {};
            f.read((uint8_t*)txt, min(size, (uint32_t)16));
            if (!strncmp(txt, "<!>", 3)) clm = atoi(txt + 3);
        }
        else if (!memcmp(ch, "data", 4))
        {
            dataPos = f.position();
            dataBytes = size;
        }
        if (dataPos && format) break;
        if (!f.seek(next)) break;
    }

    if (!dataPos || !channels) return false;
    if (!((format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (format == 3 && bits == 32))) return false;

    const uint8_t stride = (bits / 8) * channels;
    const uint32_t total = dataBytes / stride;
    uint32_t waveLen;
    if (clm) waveLen = clm;
    else if (total % 256 == 0 && total / 256 <= MAX_WAVES) waveLen = 256;   // WaveEdit: 64 x 256
    else if (total % 2048 == 0) waveLen = 2048;
    else if (total % 256 == 0) waveLen = 256;
    else waveLen = total;
    if (waveLen < 2 || waveLen > MAX_SRC_WAVE || total < waveLen) return false;

    const uint32_t srcWaves = total / waveLen;
    const uint8_t waves = min(srcWaves, (uint32_t)MAX_WAVES);

    int16_t* data = (int16_t*)extmem_malloc(waves * WAVE_SIZE * sizeof(int16_t));
    int16_t* wave = (int16_t*)extmem_malloc(waveLen * sizeof(int16_t));
    if (!data || !wave)
    {
        if (data) extmem_free(data);
        if (wave) extmem_free(wave);
        return false;
    }

    uint8_t buf[512];
    const uint16_t perBuf = sizeof(buf) / stride;
    int32_t peak = 1;
    for (uint8_t w = 0; w < waves; w++)
    {
        // more waves than fit: skip evenly
        const uint32_t src = (uint32_t)w * srcWaves / waves;
        f.seek(dataPos + src * waveLen * stride);
        for (uint32_t i = 0; i < waveLen; )
        {
            const uint16_t n = min((uint32_t)perBuf, waveLen - i);
            if (f.read(buf, n * stride) != (int)(n * stride)) { extmem_free(data); extmem_free(wave); return false; }
            for (uint16_t k = 0; k < n; k++) wave[i + k] = sampleToInt16(buf + k * stride, format, bits);
            i += n;
        }

        // to WAVE_SIZE samples: average when shrinking, linear interpolation when growing
        int16_t* out = data + w * WAVE_SIZE;
        for (uint16_t j = 0; j < WAVE_SIZE; j++)
        {
            int32_t v;
            if (waveLen >= WAVE_SIZE)
            {
                const uint32_t a = j * waveLen / WAVE_SIZE, b = (j + 1) * waveLen / WAVE_SIZE;
                int32_t sum = 0;
                for (uint32_t k = a; k < b; k++) sum += wave[k];
                v = sum / (int32_t)(b - a);
            }
            else
            {
                const uint32_t pos = j * waveLen * 256 / WAVE_SIZE;   // 8 bits of fraction
                const uint32_t k = pos >> 8, frac = pos & 255;
                v = (wave[k] * (int32_t)(256 - frac) + wave[(k + 1) % waveLen] * (int32_t)frac) >> 8;
            }
            out[j] = v;
            if (abs(v) > peak) peak = abs(v);
        }
    }
    extmem_free(wave);

    // normalized to full scale, same gain for every wave
    for (uint32_t i = 0; i < (uint32_t)waves * WAVE_SIZE; i++) data[i] = data[i] * 32767 / peak;

    t.data = data;
    t.waves = waves;
    return true;
}

// ---------------------------------------------------------------------------------------
// tables in use

// the table of a slot, loaded from the SD if no track has it yet. nullptr if it does not exist
// or cannot be loaded. Every acquire needs its release.
FLASHMEM Table* acquire(uint8_t slot)
{
    for (auto& t : tables)
        if (t.refs && t.slot == slot) { t.refs++; return &t; }

    Table* t = nullptr;
    for (auto& e : tables) if (!e.refs) { t = &e; break; }
    if (!t) return nullptr;

    bool ok = false;
    // AudioEventResponder::disableResponse();
    File dir = SD.open(FOLDER);
    if (dir)
    {
        while (!ok)
        {
            File e = dir.openNextFile();
            if (!e) break;
            if (!e.isDirectory() && slotOfFile(e.name()) == slot)
            {
                ok = loadFile(e, *t);
                if (ok) nameFromFile(e.name(), t->name, sizeof(t->name));
            }
            e.close();
        }
        dir.close();
    }
    // AudioEventResponder::enableResponse();
    if (!ok) return nullptr;

    t->slot = slot;
    t->refs = 1;
    return t;
}

// the caller no longer plays it (call with AudioNoInterrupts or with the oscillators off)
inline void release(Table* t)
{
    if (!t || !t->refs) return;
    if (--t->refs == 0)
    {
        extmem_free(t->data);
        t->data = nullptr;
        t->waves = 0;
    }
}

// ---------------------------------------------------------------------------------------
// menu DEVICE CONFIG > Wavetable: list of the files in the folder

uint8_t* slotList = nullptr;         // existing slots, ascending (PSRAM, allocated on first use)
char (*slotNames)[14] = nullptr;     // name of each slot, indexed by slot number
uint16_t slotCount = 0;

FLASHMEM void scanSlots()
{
    if (!slotList) slotList = (uint8_t*)extmem_malloc(256);
    if (!slotNames) slotNames = (char (*)[14])extmem_malloc(256 * 14);
    slotCount = 0;
    if (!slotList || !slotNames) return;

    bool have[256] = {};
    // AudioEventResponder::disableResponse();
    File dir = SD.open(FOLDER);
    if (dir)
    {
        while (true)
        {
            File e = dir.openNextFile();
            if (!e) break;
            const int s = e.isDirectory() ? -1 : slotOfFile(e.name());
            if (s >= 0 && !have[s])
            {
                have[s] = true;
                nameFromFile(e.name(), slotNames[s], sizeof(slotNames[s]));
            }
            e.close();
        }
        dir.close();
    }
    // AudioEventResponder::enableResponse();

    for (int s = 0; s < 256; s++)
        if (have[s]) slotList[slotCount++] = s;
}

} // namespace wt

#endif
