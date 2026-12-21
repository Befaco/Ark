// =============================================================================
//  MidiThingSysEx.h  --  Befaco MIDI Thing / MidiThingy SysEx client for ARK
// -----------------------------------------------------------------------------
//  Protocol-only layer. No TFT, no encoders, no MIDI library dependency:
//  you inject a send callback and feed it incoming SysEx buffers.
//
//  RAM policy (Teensy 4.x):
//    - every function is FLASHMEM   -> code stays in flash, not ITCM/RAM1
//    - every const table is PROGMEM -> stays in flash (on T4 const[] would
//                                     otherwise land in .text -> ITCM -> RAM1)
//    - TX scratch buffer is DMAMEM  -> RAM2 (OCRAM), free real estate
//    - zero dynamic allocation, zero String
//
//  RAM1 cost of a Client instance: ~96 bytes (12 ports x 6 B + identity + misc)
// =============================================================================
#pragma once

#include <Arduino.h>
#include <stdint.h>
#include "MidiThingParams.h"

// --- portability shims (RP2040 / Daisy don't define these) -------------------
#ifndef FLASHMEM
  #define FLASHMEM
#endif
#ifndef PROGMEM
  #define PROGMEM
#endif
#ifndef DMAMEM
  #define DMAMEM
#endif

namespace MidiThing {

// -----------------------------------------------------------------------------
//  Constants
// -----------------------------------------------------------------------------
enum : uint8_t {
    SYSEX_START = 0xF0,
    SYSEX_END   = 0xF7,
    MFG_ID      = 0x7D,   // "educational purpose" manufacturer ID
    NON_RT_ID   = 0x7E    // Universal Non-Realtime
};

/// moduleID, lower 3 bits of the Device byte (THING_mode in Definitions.h)
enum ModuleID : uint8_t {
    MOD_MIDITHING_V2_B4 = 2,
    MOD_MIDITHINGY      = 3,
    MOD_MIDITHINGY_RP   = 4
};

/// 3-bit Type field (upper bits of TypeAndNumber)
enum SysExType : uint8_t {
    TYPE_GENERAL = 0,
    TYPE_PORT    = 1,
    TYPE_MIDICH  = 2,
    TYPE_VOICE   = 3
};

/// Parameter byte when Type == TYPE_GENERAL (enum generaCommandslParameters)
enum GenCmd : uint8_t {
    GEN_SET_DEF_CONFIG   = 0,
    GEN_REQ_CONFIG       = 1,
    GEN_SAVE_TO_SLOT     = 2,
    GEN_LOAD_FROM_SLOT   = 3,
    GEN_SET_LEARN_MODE   = 4,
    GEN_MERGE_MIDI       = 5,   // deprecated
    GEN_SERDEV_OPTS      = 6,
    GEN_USBDEV_OPTS      = 7,
    GEN_USBHOST1_OPTS    = 8,
    GEN_USBHOST2_OPTS    = 9,
    GEN_USBHOST3_OPTS    = 10,
    GEN_USBHOST4_OPTS    = 11,
    GEN_SERDEV_OUT_OPTS  = 12,  // RP2350 only
    GEN_SERDEV_IN_OPTS   = 13,  // RP2350 only
    GEN_USE_MIDI_CLOCK   = 14,
    GEN_CLOCK_PERIOD     = 15,
    GEN_USB_DEV_NUMBER   = 16,
    GEN_WIPE_SAVES       = 17
};

/// "ttt" selector inside the genComReqConfig data byte
enum ReqScope : uint8_t {
    REQ_FULL   = 0,
    REQ_PORT   = 1,
    REQ_MIDICH = 2,
    REQ_VOICE  = 3
};

constexpr uint8_t  NUM_PORTS        = 12;
constexpr uint8_t  NUM_SAVE_SLOTS   = 10;   // SAVESLOTS in EEPROMManager.h
constexpr uint8_t  NUM_DEF_CONFIGS  = 7;    // numDefPortCfg in IOPortCfg.h
constexpr uint8_t  MAX_USB_DEV_NUM  = 7;

/// TypeNumber used for the "all ports in one batch" message (any value > NUM_PORTS;
/// the reference implementation / doc example uses 21 -> TypeAndNumber 0x35).
constexpr uint8_t  PORT_BATCH_NUM   = 21;

/// Parameter byte that carries a full 6-byte port status block (doc: `2n 03 07 ...`).
/// It is literally PORTFUNCTION (= 3) from Config_PortID_t: the status block is the
/// "set function" message, which is why individual param messages exclude
/// PORTFUNCTION and PORTMIDICHAN -- both already travel inside it.
constexpr uint8_t  PORT_PARAM_STATUS = PORTFUNCTION;

/// Voice config for a given MIDI channel lives at TYPE_MIDICH, number = 17 + ch
constexpr uint8_t  MIDICH_VOICE_OFFSET = 17;

/// Largest raw payload we ever build: 12 ports x 6 bytes
constexpr uint16_t MAX_RAW_PAYLOAD  = NUM_PORTS * 6;           // 72
constexpr uint16_t MAX_ENC_PAYLOAD  = MAX_RAW_PAYLOAD + (MAX_RAW_PAYLOAD + 6) / 7; // 83
constexpr uint16_t TX_BUF_SIZE      = 6 + MAX_ENC_PAYLOAD + 1; // F0 7D dev tn par len ... F7

// -----------------------------------------------------------------------------
//  Bit helpers (constexpr -> fully inlined, no flash cost)
// -----------------------------------------------------------------------------
constexpr uint8_t deviceByte(uint8_t usbDevNumber, uint8_t moduleID) {
    return static_cast<uint8_t>(((usbDevNumber & 0x07) << 4) | 0x08 | (moduleID & 0x07));
}
constexpr uint8_t typeAndNumber(uint8_t type, uint8_t number) {
    return static_cast<uint8_t>(((type & 0x07) << 5) | (number & 0x1F));
}
constexpr uint16_t encodedLen(uint16_t rawLen) {
    return rawLen + (rawLen + 6) / 7;
}

// -----------------------------------------------------------------------------
//  7-bit MIDI encoding (MSB-block: 1 MSB byte + up to 7 masked data bytes)
// -----------------------------------------------------------------------------
uint16_t encode7(const uint8_t* src, uint16_t rawLen, uint8_t* dst);
uint16_t decode7(const uint8_t* src, uint16_t encLen, uint8_t* dst, uint16_t dstMax);

// -----------------------------------------------------------------------------
//  Device state mirrors
// -----------------------------------------------------------------------------
/// Exactly the 6 bytes the module uses per port in the batch message.
/// Mirrors IOPort::setMIDIFunc(uint8_t fun, uint8_t chan, int32_t param, ...).
struct __attribute__((packed)) PortCfg {
    uint8_t function;   ///< PortFunction enum (MidiThingParams.h)
    uint8_t channel;    ///< MIDI channel 1..16 (0 = none)
    int32_t funcParam;  ///< PORTFUNCPARAMETER, little-endian on the wire
};
static_assert(sizeof(PortCfg) == 6, "PortCfg must stay 6 bytes");

struct Identity {
    uint8_t devNumber;  ///< seChannel, 0..7
    uint8_t moduleID;   ///< fam1 = THING_mode
    uint8_t saveVersion;///< fam2
    uint8_t chipID[6];  ///< 7-bit masked unique ID
    bool    valid;
};

/// Callback used to push a complete SysEx frame (including F0 ... F7) to the wire.
typedef void (*SendFn)(const uint8_t* data, uint16_t len);

/// Optional notification when the device answers.
enum RxEvent : uint8_t { RX_IDENTITY, RX_PORT_BATCH, RX_PORT_STATUS, RX_PARAM };
typedef void (*RxFn)(RxEvent ev, uint8_t number, uint8_t param);

/// Last decoded single-parameter message (RX_PARAM). Valid inside the RxFn
/// callback and until the next handleSysEx() call. `value` is the first
/// 4 decoded bytes as little-endian int32 (shorter payloads zero-extended).
struct LastParam {
    uint8_t type;    ///< SysExType of the message
    uint8_t number;  ///< port / midi ch / voice number
    uint8_t param;   ///< parameter or GenCmd
    uint8_t len;     ///< decoded payload length actually received
    int32_t value;
};

// -----------------------------------------------------------------------------
//  Client
// -----------------------------------------------------------------------------
class Client {
public:
    void begin(SendFn sender, uint8_t moduleID = MOD_MIDITHINGY_RP, uint8_t usbDevNumber = 0);

    void setModule(uint8_t moduleID)      { _moduleID = moduleID & 0x07; }
    void setUsbDevNumberLocal(uint8_t n)  { _usbDev   = n & 0x07; }
    uint8_t usbDevNumber() const          { return _usbDev; }
    void onRx(RxFn fn)                    { _rx = fn; }

    // --- general commands ----------------------------------------------------
    void setDefaultConfig(uint8_t cfg);          ///< 0..NUM_DEF_CONFIGS-1
    void saveToSlot(uint8_t slot);               ///< 0..NUM_SAVE_SLOTS-1
    void loadFromSlot(uint8_t slot);
    void setLearnMode(uint8_t port);             ///< 0..11
    void setDeviceOptions(GenCmd which, uint8_t options);
    void setUseMidiClock(bool on);
    void setClockPeriodUs(uint32_t microseconds);
    void setUsbDevNumber(uint8_t n);             ///< also updates local mirror
    void wipeSaves();                            ///< no confirmation on device!
    void requestConfig(ReqScope scope = REQ_FULL, uint8_t element = 0, uint8_t param = 0);
    void requestIdentity(uint8_t targetCh = 0x7F);

    // --- ports ---------------------------------------------------------------
    void sendPortStatus(uint8_t port);           ///< one port, full 6-byte block
    void sendAllPortsStatus();                   ///< preferred: single batch message
    void setPortParam(uint8_t port, uint8_t param, const uint8_t* raw, uint8_t rawLen);
    void setPortParam8(uint8_t port, uint8_t param, uint8_t value);
    void setPortParam32(uint8_t port, uint8_t param, int32_t value);
    /// Picks the width from MidiThingParams::paramWidth(). Returns false if the
    /// parameter is not individually sendable (0 width).
    bool setPortParamAuto(uint8_t port, uint8_t param, int32_t value);

    // --- MIDI channel / voice ------------------------------------------------
    void setMidiChParam(uint8_t ch, uint8_t param, const uint8_t* raw, uint8_t rawLen);
    void setMidiChParam8(uint8_t ch, uint8_t param, uint8_t value);
    void setChVoiceParam8(uint8_t ch, uint8_t param, uint8_t value); ///< TYPE_MIDICH, 17+ch
    /// VERIFIED: voices use TYPE_VOICE (3). Never send TYPE_PORT with 16+n:
    /// the module treats ANY port number > 12 as a batch message.
    void setVoiceParam8(uint8_t voice, uint8_t param, uint8_t value);

    // --- low level -----------------------------------------------------------
    void sendPacket(uint8_t type, uint8_t number, uint8_t param,
                    const uint8_t* raw, uint16_t rawLen);

    // --- receive -------------------------------------------------------------
    /// Feed any complete SysEx frame (F0..F7). Returns true if it was ours.
    bool handleSysEx(const uint8_t* data, uint16_t len);

    // --- state ---------------------------------------------------------------
    PortCfg   port[NUM_PORTS];
    Identity  identity;
    LastParam lastParam;   ///< last RX_PARAM message, decoded (see LastParam)

private:
    bool parseIdentityReply(const uint8_t* d, uint16_t len);
    bool parseMt2Packet(const uint8_t* d, uint16_t len);

    SendFn  _send    = nullptr;
    RxFn    _rx      = nullptr;
    uint8_t _moduleID = MOD_MIDITHINGY_RP;
    uint8_t _usbDev   = 0;
};

} // namespace MidiThing
