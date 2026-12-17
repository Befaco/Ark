# [Ark](https://www.befaco.org/ark/)

**Ark** is a 16-track sequencer and synthesizer by Tesseract Modular and Befaco. This repository holds its
firmware source code and hardware schematics, and is the place to report bugs and propose improvements.

<p align="center"><img src="docs/images/ark.jpg" width="80%" alt="The Ark: sequencer panel on the left, synth panel with the screen and the jacks on the right"></p>

> **Just want to update your Ark?** You don't need this repository. Use our web updater at
> **[tesseractmodular.com/ARK](https://tesseractmodular.com/ARK/)**: connect the Ark by USB and follow the steps
> (Chrome or Edge).
>
> This repository is for people who want to study the hardware and the source code.

The latest **[Ark User Manual](https://www.befaco.org/docs/Ark/ARK_user_manual.pdf)** is available here.

## Reporting Bugs & Proposing Enhancements

Whether you’ve found a bug in the module or manual, or you have an idea for an improvement:

1. Go to the [Issues](https://github.com/Befaco/Ark/issues) section of this repository and check whether your issue or proposal has already been reported.
2. Create a new issue, providing clear and detailed instructions on how to reproduce the problem. And what you were expecting to see (or user manual claims).
3. Please submit **one request or bug per issue**, and say which firmware version you are running.

## About Ark

Ark is a collaboration between **Tesseract Modular** and **Befaco**.

Loads of hours, loads of fun, and loads of head-scratching went into getting here. Thanks for enjoying our module! ❤️

## Features

- **16 tracks**, each with its own sound device, a device FX and a step sequencer with p-locks, repeats,
  arpeggiator, euclidean mode and per-track length and division.
- **Devices**
  - Drums: Kick, Bass Drum, Snare, Tom, Cymbal, FM Perc.
  - Synths: Acid, Ladder, Supersaw, Pad, Wavetable, Complex, Modal, Pluck, Bells, Raw Osc, Rubber, Noise.
  - Samples: Sampler (from PSRAM), SD Sampler (streamed from the SD card), Slicer, Granular, Polygrains.
  - CV and MIDI: V/Oct, LFO, Envelope, CV Record, MIDI CC, MIDI Chord.
- **Device FX**: Bit Crusher, Comb Filter, Delay Pan, Stereoizer, Cut, LP Gate, Side Chain, Gater, Saturation,
  Reverb, Ring, Folder, Notch Mod, Freq Shift.
- **Modulation**: LFOs, note and velocity of other tracks, continuous modulation and sample & hold on device
  parameters, p-locks on every step.
- **Scales and chords**: two project scales, chord tracks and quantization.
- **Mixer and routing**: mix, sub and aux buses, compressor, routing matrix to the outputs.
- **MIDI and CV**: TRS MIDI, USB device and USB host; CV inputs and outputs.
- **Tools on the unit**: oscilloscope, tuner, MIDI monitor.
- **Projects and presets** on the SD card, track presets, backup and restore to a USB drive.

## Installing the firmware

To update your Ark, use the web updater at **[tesseractmodular.com/ARK](https://tesseractmodular.com/ARK/)**:
connect the Ark by USB and follow the steps on the page (Chrome or Edge).

To load a firmware you built yourself, or a `.hex` from the [Releases](https://github.com/Befaco/Ark/releases)
page, use [Teensy Loader](https://www.pjrc.com/teensy/loader.html).

A failed update does not damage the Ark: if it stops responding, press the program button on the Teensy and
load the firmware again.

## Web tools

All of them run in the browser and talk to the Ark over USB:

| Tool | What it does |
|---|---|
| [Sample Manager](https://tesseractmodular.com/ARK/samples) | Import, rename, reorder and delete samples |
| [File Manager](https://tesseractmodular.com/ARK/files) | Browse the SD card, upload and download files |
| [Wavetable Converter](https://tesseractmodular.com/ARK/wavetables) | Turn WAV files into wavetables for the Wavetable device |

## Hardware

Schematics of the two boards, in PDF:

- [Core board](docs/hardware/ARK_CORE_V1a.pdf)
- [Control board](docs/hardware/ARK_Control_V1.pdf)

## Credits

**Hardware and software**: the Tesseract Modular and Befaco team.

**Ark's sample library**: David Synth, and Ocean Swift Synthesis (wavetables).

**Beta testers**:

- Alberto (Numerico)
- Alex Theakston (Mylar Melodies)
- Andrew Kuttor
- Espinoza
- Fernando Clemente
- Fredrik Larsson (Krumelur)
- Jon Modular
- Juan Antonio Moreno (Ombracle)
- Juan Valverde (Perla)
- Leos Hort (HRTL)
- Pablo Rizo
- Patricia Usero (Puntalaberinto)

**Third-party code**:

- [PJRC](https://www.pjrc.com/) for the Teensy, its core and the Teensy Audio Library.
- [h4yn0nnym0u5e](https://github.com/h4yn0nnym0u5e) for the dynamic-updates core and Audio library.
- [Mutable Instruments](https://github.com/pichenettes/eurorack) (Émilie Gillet) for Plaits and stmlib, the base
  of several devices and FX.

## Licenses

Ark firmware and tools: [PolyForm Noncommercial 1.0.0](LICENSES/PolyForm-Noncommercial-1.0.0.md). Documentation and
hardware schematics: [CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt). See [LICENSE.md](LICENSE.md) for what you can and
cannot do.
