# SimplePlayback

Simplified version of `teensy-variable-playback` keeping only what's needed:
- `AudioPlaySdResmp` (playRaw from SD)
- `AudioPlayArrayResmp` (playRaw from memory)

## What's preserved
- Variable playback rate
- Loop types: none, repeat, pingpong
- Dual playback head with crossfade
- Interpolation: none, linear, quadratic
- PSRAM buffer support
- EventResponder-based buffer reload

## What's removed
- WAV file parsing (waveheaderparser)
- LFS (LittleFS) reader
- SerialFlash reader
- spi_interrupt helpers

## Dependency chain comparison

### Before (14+ files, 6 levels deep)
```
AudioPlaySdResmp (playsdresmp.h)
  └─ AudioPlayResmp<> (playresmp.h)
       ├─ AudioStream
       ├─ AudioEventResponder (.h + .cpp)
       └─ ResamplingSdReader (ResamplingSdReader.h)
            └─ ResamplingReader<> (ResamplingReader.h)
                 ├─ waveheaderparser (.h + .cpp)
                 ├─ interpolation (.h + .cpp)
                 └─ IndexableSDFile<> (IndexableSDFile.h)
                      └─ IndexableFile<> (IndexableFile.h)
```

### After (8 files, 2 levels deep)
```
AudioPlaySdResmp (PlaySdResmp.h)
  ├─ AudioEventResponder.h
  └─ SdReader → ResamplingReader<SdBufferCache> (ResamplingReader.h)
                  ├─ interpolation.h
                  ├─ loop_type.h
                  └─ SdBufferCache<> (SdBufferCache.h)

AudioPlayArrayResmp (PlayArrayResmp.h)
  ├─ AudioEventResponder.h
  └─ ArrayReader → ResamplingReader<int16_t> (ResamplingReader.h)
```

## API changes
- `playRaw(filename, numChannels)` — same as before
- `playRaw(data, numSamples, numChannels)` — same as before
- `playWav()` — **removed**
- All other methods (setPlaybackRate, setLoopType, etc.) — unchanged

## Usage
```cpp
#include "SimplePlayback.h"

AudioPlaySdResmp   sdPlayer;
AudioPlayArrayResmp arrayPlayer;

// Play raw file from SD
sdPlayer.playRaw("/samples/kick.raw", 1);
sdPlayer.setPlaybackRate(0.75);
sdPlayer.setLoopType(looptype_repeat);

// Play from memory
arrayPlayer.playRaw(sampleData, sampleLength, 1);
```
