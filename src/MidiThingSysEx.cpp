// =============================================================================
//  MidiThingSysEx.cpp
//  Every definition is FLASHMEM: the whole protocol layer executes from flash.
// =============================================================================
#include "MidiThingSysEx.h"
#include <string.h>

namespace MidiThing {

// Single shared TX scratch buffer, parked in RAM2 (OCRAM) on Teensy 4.
// Not reentrant -- call only from the UI/main context, never from an ISR.
DMAMEM static uint8_t txBuf[TX_BUF_SIZE];

// -----------------------------------------------------------------------------
//  7-bit encoding
// -----------------------------------------------------------------------------
//  Groups of 7 raw bytes -> 8 MIDI bytes: [MSBs][d0&7F]...[d6&7F]
//  Bit k of the MSB byte holds the MSB of the k-th data byte of the group.
//  Verified against the 12-port batch example in SysEx_Details.md (72 -> 83).
FLASHMEM uint16_t encode7(const uint8_t* src, uint16_t rawLen, uint8_t* dst) {
    uint16_t o = 0;
    for (uint16_t i = 0; i < rawLen;) {
        const uint8_t cnt = (rawLen - i > 7) ? 7 : static_cast<uint8_t>(rawLen - i);
        const uint16_t msbIdx = o++;
        dst[msbIdx] = 0;
        for (uint8_t k = 0; k < cnt; ++k) {
            const uint8_t b = src[i + k];
            dst[msbIdx] |= static_cast<uint8_t>((b >> 7) << k);
            dst[o++] = static_cast<uint8_t>(b & 0x7F);
        }
        i += cnt;
    }
    return o;
}

FLASHMEM uint16_t decode7(const uint8_t* src, uint16_t encLen, uint8_t* dst, uint16_t dstMax) {
    uint16_t o = 0;
    for (uint16_t i = 0; i < encLen;) {
        const uint8_t msbs = src[i++];
        uint8_t cnt = (encLen - i > 7) ? 7 : static_cast<uint8_t>(encLen - i);
        for (uint8_t k = 0; k < cnt && o < dstMax; ++k) {
            dst[o++] = static_cast<uint8_t>(src[i + k] | ((msbs >> k) & 0x01) << 7);
        }
        i += cnt;
    }
    return o;
}

// -----------------------------------------------------------------------------
//  Client
// -----------------------------------------------------------------------------
FLASHMEM void Client::begin(SendFn sender, uint8_t moduleID, uint8_t usbDevNumber) {
    _send     = sender;
    _moduleID = moduleID & 0x07;
    _usbDev   = usbDevNumber & 0x07;
    memset(port, 0, sizeof(port));
    memset(&identity, 0, sizeof(identity));
}

FLASHMEM void Client::sendPacket(uint8_t type, uint8_t number, uint8_t param,
                                 const uint8_t* raw, uint16_t rawLen) {
    if (!_send) return;
    if (encodedLen(rawLen) + 7u > TX_BUF_SIZE) return;   // silently drop, never overflow

    uint16_t n = 0;
    txBuf[n++] = SYSEX_START;
    txBuf[n++] = MFG_ID;
    txBuf[n++] = deviceByte(_usbDev, _moduleID);
    txBuf[n++] = typeAndNumber(type, number);
    txBuf[n++] = param & 0x7F;

    const uint16_t lenIdx = n++;                          // filled in below
    const uint16_t enc = encode7(raw, rawLen, &txBuf[n]);
    txBuf[lenIdx] = static_cast<uint8_t>(enc & 0x7F);     // Length = encoded byte count
    n += enc;

    txBuf[n++] = SYSEX_END;
    _send(txBuf, n);
}

// --- general -----------------------------------------------------------------
FLASHMEM void Client::setDefaultConfig(uint8_t cfg) {
    if (cfg >= NUM_DEF_CONFIGS) return;
    sendPacket(TYPE_GENERAL, 0, GEN_SET_DEF_CONFIG, &cfg, 1);
}

FLASHMEM void Client::saveToSlot(uint8_t slot) {
    if (slot >= NUM_SAVE_SLOTS) return;
    sendPacket(TYPE_GENERAL, 0, GEN_SAVE_TO_SLOT, &slot, 1);
}

FLASHMEM void Client::loadFromSlot(uint8_t slot) {
    if (slot >= NUM_SAVE_SLOTS) return;
    sendPacket(TYPE_GENERAL, 0, GEN_LOAD_FROM_SLOT, &slot, 1);
}

FLASHMEM void Client::setLearnMode(uint8_t p) {
    if (p >= NUM_PORTS) return;
    sendPacket(TYPE_GENERAL, 0, GEN_SET_LEARN_MODE, &p, 1);
}

FLASHMEM void Client::setDeviceOptions(GenCmd which, uint8_t options) {
    if (which < GEN_SERDEV_OPTS || which > GEN_SERDEV_IN_OPTS) return;
    sendPacket(TYPE_GENERAL, 0, which, &options, 1);
}

FLASHMEM void Client::setUseMidiClock(bool on) {
    const uint8_t v = on ? 1 : 0;
    sendPacket(TYPE_GENERAL, 0, GEN_USE_MIDI_CLOCK, &v, 1);
}

FLASHMEM void Client::setClockPeriodUs(uint32_t us) {
    // 4 raw bytes -> 5 encoded (matches "Length = 05, n1..n5" in the spec).
    // Byte order assumed little-endian (native ARM). See notes.
    uint8_t raw[4];
    raw[0] = static_cast<uint8_t>(us & 0xFF);
    raw[1] = static_cast<uint8_t>((us >> 8) & 0xFF);
    raw[2] = static_cast<uint8_t>((us >> 16) & 0xFF);
    raw[3] = static_cast<uint8_t>((us >> 24) & 0xFF);
    sendPacket(TYPE_GENERAL, 0, GEN_CLOCK_PERIOD, raw, 4);
}

FLASHMEM void Client::setUsbDevNumber(uint8_t n) {
    if (n > MAX_USB_DEV_NUM) return;
    sendPacket(TYPE_GENERAL, 0, GEN_USB_DEV_NUMBER, &n, 1);
    _usbDev = n;   // subsequent packets must address the new number
}

FLASHMEM void Client::wipeSaves() {
    const uint8_t v = 1;
    sendPacket(TYPE_GENERAL, 0, GEN_WIPE_SAVES, &v, 1);
}

FLASHMEM void Client::requestConfig(ReqScope scope, uint8_t element, uint8_t param) {
    uint8_t raw[2];
    raw[0] = typeAndNumber(static_cast<uint8_t>(scope), element);  // tttnnnnn
    raw[1] = param;
    sendPacket(TYPE_GENERAL, 0, GEN_REQ_CONFIG, raw, 2);
}

FLASHMEM void Client::requestIdentity(uint8_t targetCh) {
    if (!_send) return;
    const uint8_t msg[6] = { SYSEX_START, NON_RT_ID, static_cast<uint8_t>(targetCh & 0x7F),
                             0x06, 0x01, SYSEX_END };
    _send(msg, 6);
}

// --- ports -------------------------------------------------------------------
FLASHMEM void Client::sendPortStatus(uint8_t p) {
    if (p >= NUM_PORTS) return;
    sendPacket(TYPE_PORT, p, PORT_PARAM_STATUS,
               reinterpret_cast<const uint8_t*>(&port[p]), sizeof(PortCfg));
}

FLASHMEM void Client::sendAllPortsStatus() {
    // Parameter byte carries the port count, Length carries the encoded size.
    sendPacket(TYPE_PORT, PORT_BATCH_NUM, NUM_PORTS,
               reinterpret_cast<const uint8_t*>(port), sizeof(port));
}

FLASHMEM void Client::setPortParam(uint8_t p, uint8_t param, const uint8_t* raw, uint8_t rawLen) {
    if (p >= NUM_PORTS) return;
    sendPacket(TYPE_PORT, p, param, raw, rawLen);
}

FLASHMEM void Client::setPortParam8(uint8_t p, uint8_t param, uint8_t value) {
    // Kept for API compatibility; always sends 4 bytes (see pack32 note below).
    setPortParam32(p, param, value);
}

FLASHMEM void Client::setPortParam32(uint8_t p, uint8_t param, int32_t value) {
    // Little-endian, matching the firmware's `*(uint32_t*)mem = ...` serialisation.
    const uint32_t u = static_cast<uint32_t>(value);
    const uint8_t raw[4] = { static_cast<uint8_t>(u & 0xFF),
                             static_cast<uint8_t>((u >> 8) & 0xFF),
                             static_cast<uint8_t>((u >> 16) & 0xFF),
                             static_cast<uint8_t>((u >> 24) & 0xFF) };
    setPortParam(p, param, raw, 4);
}

FLASHMEM bool Client::setPortParamAuto(uint8_t p, uint8_t param, int32_t value) {
    if (paramWidth(param) != 4) return false;  // 0 = status block only / ignored
    setPortParam32(p, param, value);
    return true;
}

// --- MIDI channel / voice -----------------------------------------------------
FLASHMEM void Client::setMidiChParam(uint8_t ch, uint8_t param, const uint8_t* raw, uint8_t rawLen) {
    if (ch > 16) return;
    sendPacket(TYPE_MIDICH, ch, param, raw, rawLen);
}

// The module's copyBinNumDataToElem() reads the element's own size from the
// decoded buffer, so 1-byte payloads can make it read garbage. Always send
// 4 bytes little-endian; elements smaller than that ignore the extra bytes.
FLASHMEM static void pack32(uint8_t out[4], uint32_t u) {
    out[0] = static_cast<uint8_t>(u & 0xFF);
    out[1] = static_cast<uint8_t>((u >> 8) & 0xFF);
    out[2] = static_cast<uint8_t>((u >> 16) & 0xFF);
    out[3] = static_cast<uint8_t>((u >> 24) & 0xFF);
}

FLASHMEM void Client::setMidiChParam8(uint8_t ch, uint8_t param, uint8_t value) {
    uint8_t raw[4]; pack32(raw, value);
    setMidiChParam(ch, param, raw, 4);
}

FLASHMEM void Client::setChVoiceParam8(uint8_t ch, uint8_t param, uint8_t value) {
    if (ch > 16) return;
    uint8_t raw[4]; pack32(raw, value);
    sendPacket(TYPE_MIDICH, static_cast<uint8_t>(MIDICH_VOICE_OFFSET + ch), param, raw, 4);
}

FLASHMEM void Client::setVoiceParam8(uint8_t voice, uint8_t param, uint8_t value) {
    if (voice >= NUM_PORTS) return;
    // VERIFIED (MtCV2SysEx.cpp): processVoiceSinglePar() handles sysexTypeVoice.
    // The "3n" in the spec example is hex for TYPE_PORT|16+n, which the module
    // would misparse as a BATCH message (any port number > 12) -- never use it.
    uint8_t raw[4]; pack32(raw, value);
    sendPacket(TYPE_VOICE, voice, param, raw, 4);
}

// -----------------------------------------------------------------------------
//  Receive
// -----------------------------------------------------------------------------
FLASHMEM bool Client::handleSysEx(const uint8_t* d, uint16_t len) {
    if (len < 5 || d[0] != SYSEX_START || d[len - 1] != SYSEX_END) return false;
    if (d[1] == NON_RT_ID) return parseIdentityReply(d, len);
    if (d[1] == MFG_ID)    return parseMt2Packet(d, len);
    return false;
}

FLASHMEM bool Client::parseIdentityReply(const uint8_t* d, uint16_t len) {
    // F0 7E ch 06 02 7D fam1 fam2 i0 i1 i2 i3 i4 i5 F7  -> 15 bytes
    if (len != 15 || d[3] != 0x06 || d[4] != 0x02 || d[5] != MFG_ID) return false;
    identity.devNumber   = d[2];
    identity.moduleID    = d[6];        // fam1 = THING_mode: the REAL module ID
    identity.saveVersion = d[7];
    memcpy(identity.chipID, &d[8], 6);
    identity.valid = true;
    _moduleID = identity.moduleID & 0x07;   // sync our TX device byte with reality
    if (_rx) _rx(RX_IDENTITY, identity.devNumber, 0);
    return true;
}

FLASHMEM bool Client::parseMt2Packet(const uint8_t* d, uint16_t len) {
    if (len < 7) return false;
    const uint8_t dev = d[2];
    // VERIFIED (MtCV2SysEx.cpp): the module filters incoming messages ONLY by
    // usbDevNumber, and its replies carry its real THING_mode in the low bits
    // (which need not match our ModuleID guess). Filtering on moduleID here
    // silently dropped every reply -- filter on usbDev only.
    if (((dev >> 4) & 0x07) != _usbDev)     return false;   // not addressed to us

    const uint8_t type   = static_cast<uint8_t>((d[3] >> 5) & 0x07);
    const uint8_t number = static_cast<uint8_t>(d[3] & 0x1F);
    const uint8_t param  = d[4];
    const uint8_t encLen = d[5];
    if (6u + encLen + 1u != len) return false;

    if (type == TYPE_PORT) {
        if (number == PORT_BATCH_NUM) {
            uint8_t raw[MAX_RAW_PAYLOAD];
            const uint16_t n = decode7(&d[6], encLen, raw, sizeof(raw));
            const uint8_t count = (param < NUM_PORTS) ? param : NUM_PORTS;
            if (n >= static_cast<uint16_t>(count) * 6u) {
                memcpy(port, raw, static_cast<size_t>(count) * 6u);
                if (_rx) _rx(RX_PORT_BATCH, count, 0);
                return true;
            }
            return false;
        }
        if (number < NUM_PORTS && param == PORT_PARAM_STATUS) {
            uint8_t raw[6];
            if (decode7(&d[6], encLen, raw, 6) == 6) {
                memcpy(&port[number], raw, 6);
                if (_rx) _rx(RX_PORT_STATUS, number, param);
                return true;
            }
            return false;
        }
    }

    // Any other message: decode the payload and expose it via lastParam so the
    // app can mirror general/midi-ch/voice settings (e.g. after REQ_FULL).
    {
        uint8_t raw[8] = {0};
        const uint16_t n = decode7(&d[6], encLen, raw, sizeof(raw));
        lastParam.type   = type;
        lastParam.number = number;
        lastParam.param  = param;
        lastParam.len    = static_cast<uint8_t>(n);
        lastParam.value  = static_cast<int32_t>(
              static_cast<uint32_t>(raw[0])
            | (static_cast<uint32_t>(raw[1]) << 8)
            | (static_cast<uint32_t>(raw[2]) << 16)
            | (static_cast<uint32_t>(raw[3]) << 24));
    }
    if (_rx) _rx(RX_PARAM, number, param);
    return true;
}

} // namespace MidiThing
