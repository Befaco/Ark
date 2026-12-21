// =============================================================================
//  MidiThingUI.cpp  --  model only. Tables in PROGMEM, code in FLASHMEM.
// =============================================================================
#include "MidiThingUI.h"
#include <stdio.h>

namespace MidiThing {

#define MT_STR(sym, txt) static const char sym[] PROGMEM = txt;

// --- global page strings ------------------------------------------------------
MT_STR(s_ports,  "PORTS")       MT_STR(s_defCfg, "DEF CONFIG")
MT_STR(s_save,   "SAVE SLOT")   MT_STR(s_load,   "LOAD SLOT")
MT_STR(s_usbNum, "USB DEV")     MT_STR(s_clkOn,  "MIDI CLOCK")
MT_STR(s_clkPer, "CLK PERIOD")  MT_STR(s_learn,  "LEARN PORT")
MT_STR(s_reqCfg, "READ CONFIG") MT_STR(s_ident,  "IDENTIFY")
MT_STR(s_sendAllCfg, "SEND CONFIG")
MT_STR(s_wipe,   "WIPE SAVES")

// --- shared strings -----------------------------------------------------------
MT_STR(s_titleGlob, "MIDI THING")
MT_STR(s_titlePort, "MT PORTS")
MT_STR(s_go,        ">")
MT_STR(s_back,      "< BACK")
MT_STR(s_on,        "ON")
MT_STR(s_off,       "OFF")
MT_STR(s_dash,      "-")
MT_STR(s_sendCfg,   "SEND CONFIG")
MT_STR(s_fn,        "FUNCTION")
MT_STR(s_ch,        "CHANNEL")

// -----------------------------------------------------------------------------
//  Global page table
// -----------------------------------------------------------------------------
//  accel = false -> the row steps by rawAmount (small enumerations)
//  accel = true  -> the row steps by amount (wide numeric ranges)
enum GItemKind : uint8_t { GI_U8, GI_TOGGLE, GI_U32, GI_ACTION };
enum : uint8_t { ACT_REQ_CONFIG = 200, ACT_IDENTITY = 201, ACT_PORTS = 202, ACT_SEND_CONFIG = 203 };

struct GItem {
    const char* name;
    uint8_t     kind;
    uint8_t     lo;
    uint8_t     hi;
    uint8_t     cmd;
    bool        accel;
};

// Trim this table freely from ARK; the code below adapts to its length.
static const GItem GLOBAL_ITEMS[] PROGMEM = {
    { s_ports,  GI_ACTION,  0, 0,                   ACT_PORTS,          false },
    { s_defCfg, GI_U8,      0, NUM_DEF_CONFIGS - 1, GEN_SET_DEF_CONFIG, false },
    { s_save,   GI_U8,      0, NUM_SAVE_SLOTS - 1,  GEN_SAVE_TO_SLOT,   false },
    { s_load,   GI_U8,      0, NUM_SAVE_SLOTS - 1,  GEN_LOAD_FROM_SLOT, false },
    { s_reqCfg, GI_ACTION,  0, 0,                   ACT_REQ_CONFIG,     false },
    { s_sendAllCfg, GI_ACTION, 0, 0,               ACT_SEND_CONFIG,    false },
    { s_ident,  GI_ACTION,  0, 0,                   ACT_IDENTITY,       false },
};
constexpr uint8_t GLOBAL_COUNT = sizeof(GLOBAL_ITEMS) / sizeof(GLOBAL_ITEMS[0]);
static_assert(GLOBAL_COUNT <= 12, "grow Ui::_gval to match GLOBAL_ITEMS");

// --- port edit page rows -------------------------------------------------------
enum : uint8_t {
    ROW_FUNCTION = 0,
    ROW_CHANNEL,
    ROW_FUNCPARAM,
    ROW_SEND_CFG,
    ROW_EDIT_BACK,        // "< BACK"
    PORT_EDIT_COUNT
};

// --- port select page ---------------------------------------------------------
//  rows 0..NUM_PORTS-1 are the ports; the last row is "< BACK".
constexpr uint8_t PORT_SELECT_COUNT = NUM_PORTS + 1;
constexpr uint8_t ROW_SELECT_BACK   = NUM_PORTS;

constexpr int32_t CLK_MIN  = 50;
constexpr int32_t CLK_MAX  = 1000000;
constexpr int32_t CLK_STEP = 10;   // microseconds per detent

// -----------------------------------------------------------------------------
FLASHMEM static int32_t clamp32(int32_t v, int32_t lo, int32_t hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

// -----------------------------------------------------------------------------
//  Lifecycle
// -----------------------------------------------------------------------------
FLASHMEM void Ui::begin(Client* client) {
    _mt          = client;
    _page        = PAGE_GLOBAL;
    _selPort     = 0;
    _pageChanged = true;
    _portDirty   = false;
}

FLASHMEM void Ui::gotoPage(uint8_t p) {
    _page        = p;
    _pageChanged = true;
}

// -----------------------------------------------------------------------------
//  Model: what to draw
// -----------------------------------------------------------------------------
FLASHMEM const char* Ui::pageTitle() const {
    return (_page == PAGE_GLOBAL) ? s_titleGlob : s_titlePort;
}

FLASHMEM uint8_t Ui::itemCount() const {
    switch (_page) {
    case PAGE_GLOBAL:      return GLOBAL_COUNT;
    case PAGE_PORT_SELECT: return PORT_SELECT_COUNT;
    default:               return static_cast<uint8_t>(PORT_EDIT_COUNT - (hidesFuncParam() ? 1 : 0));
    }
}

FLASHMEM bool Ui::isBackRow(uint8_t i) const {
    if (_page == PAGE_PORT_SELECT) return i == ROW_SELECT_BACK;
    if (_page == PAGE_PORT_EDIT)   return i + 1u == itemCount();   // always last
    return false;
}

FLASHMEM bool Ui::isAction(uint8_t i) const {
    if (isBackRow(i)) return true;
    if (_page == PAGE_GLOBAL) {
        return i < GLOBAL_COUNT && GLOBAL_ITEMS[i].kind == GI_ACTION;
    }
    if (_page == PAGE_PORT_EDIT) {
        const uint8_t r = logicalRow(i);
        return r == ROW_SEND_CFG;
    }
    return false;   // PAGE_PORT_SELECT ports: click opens
}

FLASHMEM const char* Ui::label(uint8_t i) const {
    if (isBackRow(i)) return s_back;

    switch (_page) {
    case PAGE_GLOBAL:
        return (i < GLOBAL_COUNT) ? GLOBAL_ITEMS[i].name : s_dash;

    case PAGE_PORT_SELECT:
        return s_dash;   // ARK composes "PORT nn" itself

    default:
        switch (logicalRow(i)) {
        case ROW_FUNCTION:  return s_fn;
        case ROW_CHANNEL:   return s_ch;
        case ROW_FUNCPARAM: return funcParamSpec(_mt->port[_selPort].function).label;
        case ROW_SEND_CFG:  return s_sendCfg;
        default:            return s_dash;
        }
    }
}

// -----------------------------------------------------------------------------
//  Voices: funcParam of a voice function is the ANCHOR PORT of the voice
//  (the port where the voice was created; members point at it, the anchor
//  points at itself). The web configurator shows the 1-based position of the
//  anchor in the sorted anchor list as the "voice number" -- we do the same.
// -----------------------------------------------------------------------------
// -----------------------------------------------------------------------------
//  Automatic voice management
// -----------------------------------------------------------------------------
//  ARK treats the module as a CV output expander: the user assigns "output N ->
//  <function> of channel X" and never sees a voice. Rule: every voice-function
//  port on the same MIDI channel belongs to ONE voice, anchored at the
//  lowest-numbered of those ports. Ports that must track the same notes have to
//  share a voice (two voices on one channel would make the module split notes
//  between them), so this is the mapping that keeps outputs independent:
//  editing one output never changes another's function or channel.
//
//  Recomputed over the whole mirror after every edit, so the anchor is always
//  derived, never a value the user has to maintain.
FLASHMEM void Ui::normalizeVoices() {
    if (!_mt) return;
    for (uint8_t p = 0; p < NUM_PORTS; ++p) {
        PortCfg& c = _mt->port[p];
        if (!isVoiceFunction(c.function)) continue;
        if (c.channel == 0) c.channel = 1;          // a voice needs a channel
        uint8_t anchor = p;                          // no earlier port on this ch
        for (uint8_t q = 0; q < p; ++q) {
            const PortCfg& o = _mt->port[q];
            if (isVoiceFunction(o.function) && o.channel == c.channel) { anchor = q; break; }
        }
        c.funcParam = anchor;
    }
}

FLASHMEM bool Ui::hidesFuncParam() const {
    if (!_mt) return true;
    const PortCfg& p = _mt->port[_selPort];
    if (isVoiceFunction(p.function)) return true;   // managed automatically
    return !funcHasParam(funcParamSpec(p.function));
}

FLASHMEM uint8_t Ui::logicalRow(uint8_t i) const {
    if (_page != PAGE_PORT_EDIT) return i;
    return (hidesFuncParam() && i >= ROW_FUNCPARAM) ? static_cast<uint8_t>(i + 1) : i;
}

FLASHMEM const char* Ui::value(uint8_t i, char* buf, uint8_t bufLen) const {
    if (!_mt || !bufLen) return s_dash;
    if (isBackRow(i)) return s_dash;
    buf[0] = '\0';

    switch (_page) {

    case PAGE_GLOBAL: {
        if (i >= GLOBAL_COUNT) return s_dash;
        const GItem& it = GLOBAL_ITEMS[i];
        switch (it.kind) {
        case GI_TOGGLE: return _gval[i] ? s_on : s_off;
        case GI_ACTION: return s_go;
        case GI_U32:    snprintf(buf, bufLen, "%luus", static_cast<unsigned long>(_clockUs)); return buf;
        default:        snprintf(buf, bufLen, "%u", _gval[i]);                                return buf;
        }
    }

    case PAGE_PORT_SELECT: {
        if (i >= NUM_PORTS) return s_dash;
        const PortCfg& p = _mt->port[i];
        snprintf(buf, bufLen, "%s/%u", functionName(p.function), p.channel);
        return buf;
    }

    default: {
        const PortCfg& p = _mt->port[_selPort];
        switch (logicalRow(i)) {
        case ROW_FUNCTION: return functionName(p.function);
        case ROW_CHANNEL:
            if (p.channel == 0) return s_dash;
            snprintf(buf, bufLen, "%u", p.channel);
            return buf;
        case ROW_FUNCPARAM: {
            const FuncParamSpec sp = funcParamSpec(p.function);
            if (!funcHasParam(sp)) return s_dash;
            snprintf(buf, bufLen, "%ld", static_cast<long>(p.funcParam));
            return buf;
        }
        default: return s_go;   // SEND rows
        }
    }
    }
}

// -----------------------------------------------------------------------------
//  Right encoder: edits the selected row. No edit mode, no click needed.
// -----------------------------------------------------------------------------
FLASHMEM void Ui::onEncoderR(uint8_t sel, int8_t rawAmount, int8_t amount) {
    if (!_mt || !rawAmount) return;
    if (isBackRow(sel)) return;

    switch (_page) {

    case PAGE_GLOBAL: {
        if (sel >= GLOBAL_COUNT) return;
        const GItem& it = GLOBAL_ITEMS[sel];
        if (it.kind == GI_U32) {
            _clockUs = static_cast<uint32_t>(
                clamp32(static_cast<int32_t>(_clockUs) + amount * CLK_STEP, CLK_MIN, CLK_MAX));
        } else if (it.kind == GI_U8 || it.kind == GI_TOGGLE) {
            const int8_t step = it.accel ? amount : rawAmount;
            _gval[sel] = static_cast<uint8_t>(clamp32(_gval[sel] + step, it.lo, it.hi));
        }
        return;
    }

    case PAGE_PORT_SELECT:
        return;   // click to open a port

    default: {
        PortCfg& p = _mt->port[_selPort];
        switch (logicalRow(sel)) {
        case ROW_FUNCTION: {
            p.function = static_cast<uint8_t>(
                clamp32(p.function + rawAmount, 0, NUM_PORT_FUNCTIONS - 1));
            const FuncParamSpec sp = funcParamSpec(p.function);
            p.funcParam = clamp32(p.funcParam, sp.lo, sp.hi);
            normalizeVoices();
            break;
        }
        case ROW_CHANNEL:
            p.channel = static_cast<uint8_t>(clamp32(p.channel + rawAmount, 0, 16));
            normalizeVoices();
            break;
        case ROW_FUNCPARAM: {
            const FuncParamSpec sp = funcParamSpec(p.function);
            if (!funcHasParam(sp)) return;
            const int8_t step = (sp.hi - sp.lo > 32) ? amount : rawAmount;
            p.funcParam = clamp32(p.funcParam + step, sp.lo, sp.hi);
            break;
        }
        default:
            return;   // SEND / BACK rows
        }
        _portDirty = true;
        return;
    }
    }
}

// -----------------------------------------------------------------------------
//  Push the config to the module. Decides by itself what has to travel:
//  a voice-function port needs the batch (processBatchPortMsg rebuilds every
//  port through initControls, the only clean path for voices), anything else
//  is a single-port message. Always followed by a full read-back.
//  Pass NUM_PORTS to force the batch (global "send everything").
// -----------------------------------------------------------------------------
FLASHMEM void Ui::sendConfig(uint8_t port) {
    if (!_mt) return;
    if (port >= NUM_PORTS || isVoiceFunction(_mt->port[port].function))
        _mt->sendAllPortsStatus();
    else
        _mt->sendPortStatus(port);
    _mt->requestConfig(REQ_FULL, 0, 0);
    _portDirty = false;
}

// -----------------------------------------------------------------------------
//  Left encoder click: enter / fire / back
// -----------------------------------------------------------------------------
FLASHMEM ClickResult Ui::onClick(uint8_t sel) {
    if (!_mt) return CLICK_NONE;

    // Back rows first, on any page that has one.
    if (isBackRow(sel)) {
        if (_page == PAGE_PORT_EDIT)        gotoPage(PAGE_PORT_SELECT);
        else if (_page == PAGE_PORT_SELECT) gotoPage(PAGE_GLOBAL);
        return CLICK_NONE;
    }

    if (_page == PAGE_GLOBAL) {
        if (sel >= GLOBAL_COUNT) return CLICK_NONE;
        return fireGlobal(sel);
    }

    if (_page == PAGE_PORT_SELECT) {
        if (sel < NUM_PORTS) { _selPort = sel; gotoPage(PAGE_PORT_EDIT); }
        return CLICK_NONE;
    }

    // PAGE_PORT_EDIT
    const uint8_t row = logicalRow(sel);
    if (row == ROW_SEND_CFG) {
        sendConfig(_selPort);
        return CLICK_PORT_SENT;
    }
    return CLICK_NONE;   // value rows: edited with the right encoder
}

// -----------------------------------------------------------------------------
//  Actions
// -----------------------------------------------------------------------------
FLASHMEM ClickResult Ui::fireGlobal(uint8_t idx) {
    const GItem& it = GLOBAL_ITEMS[idx];
    const uint8_t v = _gval[idx];

    switch (it.cmd) {
    case ACT_PORTS:          gotoPage(PAGE_PORT_SELECT);         return CLICK_NONE;
    case GEN_SET_DEF_CONFIG: _mt->setDefaultConfig(v);           return CLICK_DEF_LOADED;
    case GEN_SAVE_TO_SLOT:   _mt->saveToSlot(v);                 return CLICK_SAVED;
    case GEN_LOAD_FROM_SLOT: _mt->loadFromSlot(v);               return CLICK_LOADED;
    case GEN_USB_DEV_NUMBER: _mt->setUsbDevNumber(v);            return CLICK_NONE;
    case GEN_USE_MIDI_CLOCK: _mt->setUseMidiClock(v != 0);       return CLICK_NONE;
    case GEN_CLOCK_PERIOD:   _mt->setClockPeriodUs(_clockUs);    return CLICK_NONE;
    case GEN_SET_LEARN_MODE: _mt->setLearnMode(v);               return CLICK_NONE;
    case GEN_WIPE_SAVES:     _mt->wipeSaves();                   return CLICK_NONE;
    case ACT_SEND_CONFIG:    sendConfig(NUM_PORTS);              return CLICK_ALL_SENT;
    case ACT_REQ_CONFIG:     _mt->requestConfig(REQ_FULL, 0, 0); return CLICK_READING;
    case ACT_IDENTITY:       _mt->requestIdentity(0x7F);         return CLICK_IDENTIFYING;
    default:                                                     return CLICK_NONE;
    }
}

// -----------------------------------------------------------------------------
//  RX: mirror device replies (e.g. after READ CONFIG) into the model
// -----------------------------------------------------------------------------
FLASHMEM void Ui::applyRx(RxEvent ev, uint8_t /*number*/, uint8_t /*param*/) {
    if (!_mt) return;

    switch (ev) {
    case RX_PORT_BATCH:
    case RX_PORT_STATUS:
    case RX_IDENTITY:
        // Client already stored the data; we only need a repaint.
        _redraw = true;
        return;
    case RX_PARAM: {
        const LastParam& lp = _mt->lastParam;
        if (lp.type != TYPE_GENERAL) return;   // midi-ch / voice: not shown yet
        // Table-driven: any global row whose cmd matches the received GenCmd
        // gets its working value updated from the device.
        for (uint8_t i = 0; i < GLOBAL_COUNT; ++i) {
            const GItem& it = GLOBAL_ITEMS[i];
            if (it.cmd != lp.param) continue;
            if (it.kind == GI_U32) {
                _clockUs = static_cast<uint32_t>(
                    clamp32(lp.value, CLK_MIN, CLK_MAX));
            } else if (it.kind == GI_U8 || it.kind == GI_TOGGLE) {
                _gval[i] = static_cast<uint8_t>(clamp32(lp.value, it.lo, it.hi));
            }
            _redraw = true;
        }
        return;
    }
    }
}

// -----------------------------------------------------------------------------
FLASHMEM void Ui::tick(uint32_t nowMs) {
    if (!_liveSend || !_portDirty || !_mt) return;
    if (nowMs - _lastSendMs < SEND_THROTTLE_MS) return;
    sendConfig(_selPort);
    _lastSendMs = nowMs;
}

} // namespace MidiThing
