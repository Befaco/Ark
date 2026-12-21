#pragma once

// envío de midi desde un track, según chan[track].midiChannel:
// 0 = off, 1-16 TRS, 17-32 USB host, 33-48 USB device, 49+ MIDI2 (v8 o superior)

enum midiOutType_ : uint8_t
{
    MIDI_OUT_NOTE_ON,
    MIDI_OUT_NOTE_OFF,
    MIDI_OUT_CC,
};

template <typename Port>
inline void midiOutTo(Port& port, uint8_t type, uint8_t data1, uint8_t data2, uint8_t channel)
{
    switch(type)
    {
        case MIDI_OUT_NOTE_ON:  port.sendNoteOn(data1, data2, channel); break;
        case MIDI_OUT_NOTE_OFF: port.sendNoteOff(data1, data2, channel); break;
        case MIDI_OUT_CC:       port.sendControlChange(data1, data2, channel); break;
    }
}

inline void midiOut(uint8_t track, uint8_t type, uint8_t data1, uint8_t data2)
{
    const uint8_t midiChannel = chan[track].midiChannel;
    if(midiChannel == 0) return;
    const uint8_t channel_ = ((midiChannel - 1) % 16) + 1;

    if(midiChannel < 17) midiOutTo(MIDI, type, data1, data2, channel_);
    else if(midiChannel < 33) midiOutTo(usbHostMidi, type, data1, data2, channel_);
    else if(midiChannel < 49) midiOutTo(usbMIDI, type, data1, data2, channel_);
    // midi extra para versiones v8 o superior
    else midiOutTo(MIDI2, type, data1, data2, channel_);
}

inline void midiOutCC(uint8_t track, uint8_t cc, uint8_t val) { midiOut(track, MIDI_OUT_CC, cc, val); }
// NOT IN USE
// inline void midiOutNoteOn(uint8_t track, uint8_t note, uint8_t vel) { midiOut(track, MIDI_OUT_NOTE_ON, note, vel); }
// NOT IN USE
// inline void midiOutNoteOff(uint8_t track, uint8_t note, uint8_t vel) { midiOut(track, MIDI_OUT_NOTE_OFF, note, vel); }
