// =============================================================================
//  MidiThingParams.h  --  port/function/mode enums mirrored from IOPortCfg.h
// -----------------------------------------------------------------------------
//  Kept as a separate header so it can be regenerated when Befaco's firmware
//  changes. Name tables live in flash (PROGMEM); nothing here costs RAM.
// =============================================================================
#pragma once

#include <stdint.h>

#ifndef PROGMEM
  #define PROGMEM
#endif

namespace MidiThing {

// -----------------------------------------------------------------------------
//  enum MIDIMODEFUNCTION_t  (IOPortCfg.h)  -- value stored in PortCfg::function
// -----------------------------------------------------------------------------
enum PortFunction : uint8_t {
    MIDINOFUNCTION = 0,
    MIDIVOICENOTE,      // first voice function
    MIDIVOICEVEL,
    MIDIVOICEGATE,
    MIDIVOICEADSR,
    MIDIVOICEOSC,
    MIDIVOICELFO,       // last voice function
    MIDIDRUMTRIG,
    MIDIMODECC,
    MIDIMODERPN,
    MIDIMODENRPN,
    MIDIPRGCHANGE,
    MIDIPITCHBEND,
    MIDIKEYPRESS,
    MIDICHPRESS,
    MIDISTARTSTOP,      // first real-time function
    MIDICONTSTOP,
    MIDISTARTLATCH,
    MIDISTARTTRIG,
    MIDISTOPLATCH,
    MIDISTOPTRIG,
    MIDICONTLATCH,
    MIDICONTTRIG,
    MIDICLOCK,          // last real-time function
    FUNCDIGOSC,
    GENADCINPUT,
    GENDIGINPUT,
    GENDACOUTPUT,
    GENDIGOUTPUT,
    MIDIOTHERFUNC,
    NUM_PORT_FUNCTIONS
};

/// Same predicates as IOPortCfg's static helpers, usable on the ARK side.
constexpr bool isVoiceFunction(uint8_t f)    { return f >= MIDIVOICENOTE  && f <= MIDIVOICELFO; }
constexpr bool isRealTimeFunction(uint8_t f) { return f >= MIDISTARTSTOP  && f <= MIDICLOCK; }
constexpr bool isLatchFunction(uint8_t f)    { return f == MIDISTARTLATCH || f == MIDICONTLATCH || f == MIDISTOPLATCH; }
constexpr bool isTriggerFunction(uint8_t f)  { return f == MIDISTARTTRIG  || f == MIDICONTTRIG  || f == MIDISTOPTRIG; }

// -----------------------------------------------------------------------------
//  enum PORTTYPE_t  --  odd values are INPUTS, even are outputs
//  (note: the `// Odd are outputs` comment on IOPortCfg::isInput() is backwards;
//   the code `return get(PORTTYPE) % 2;` agrees with the enum comment.)
// -----------------------------------------------------------------------------
enum PortType : uint8_t {
    NOPORTTYPE = 0, DIGINPUT, DIGOUTPUT, DACINPUT, DACOUTPUT,
    MAXDIGINPUT, MAXDIGOUTPUT, MAXADCINPUT, MAXDACOUTPUT, MAXDACOUTMON,
    MAXHIGHIMP, SERIALINPUT, SERIALOUTPPUT, I2CINPUT, I2COUTPUT,
    LASTPORTTYPE
};
constexpr bool isInputType(uint8_t t) { return t & 1; }

// -----------------------------------------------------------------------------
//  enum PORTMODE_t  --  voltage range
// -----------------------------------------------------------------------------
enum PortMode : uint8_t {
    NOPORTMODE = 0, MODE10V, MODEPN5V, MODE8V, MODE5V,
    LASTPORTMODE
};

// -----------------------------------------------------------------------------
//  enum Config_PortID_t  --  goes in the SysEx `Parameter` byte
//  Only the values below 0x80 are reachable over SysEx (7-bit data byte).
//  The `boolCFG0`-based binary options are NOT included: their numeric value
//  comes from cfgDef.h and is very likely >= 0x80. Check before using them.
// -----------------------------------------------------------------------------
enum PortParam : uint8_t {
    NOPORTPAR = 0,
    PORTTYPE,               // 1
    PORTMODE,               // 2
    PORTFUNCTION,           // 3  <- also the "port status block" message
    PORTMINVAL,             // 4
    PORTMAXVAL,             // 5
    PORTMIDICHAN,           // 6
    PORTFUNCPARAMETER,      // 7
    PORTCLIPMINVAL,         // 8
    PORTCLIPMAXVAL,         // 9
    PORTDELAY,              // 10
    PORTPULSETIME,          // 11  ms
    PORTPERIOD,             // 12
    PORTCLKDIV,             // 13
    PORTCLKPULSEWIDTH,      // 14  ms
    PORTCLKMULT,            // 15
    PORTGLIDETIME,          // 16  0..MAXPORTGLIDETIME
    PORTGLIDETYPE,          // 17
    LASTPORTPAR,            // 18
    MIDICHPRIORITY,         // 19
    MIDICHVOICESEL,         // 20
    MIDICHBENDSPAN,         // 21
    MIDICHMERGEMIDI,        // 22
    LASTMIDICHPAR,          // 23
    PORTCALMIN,             // 24
    PORTCALMAX              // 25
};

constexpr uint32_t MAX_PORT_GLIDE_TIME = 99990ul;

// -----------------------------------------------------------------------------
//  Meaning of PortCfg::funcParam, which depends on PortCfg::function
// -----------------------------------------------------------------------------
struct FuncParamSpec {
    const char* label;  ///< flash string, e.g. "CC #", "Voice", "Clk Div"
    int32_t     lo;
    int32_t     hi;     ///< hi == lo  =>  parameter unused for this function
};
/// UNVERIFIED ranges -- the authority is IOPortCfg::getMinMaxLimits().
FuncParamSpec funcParamSpec(uint8_t function);
inline bool funcHasParam(const FuncParamSpec& s) { return s.hi > s.lo; }

/// Raw payload width, in bytes, for each PortParam when sent individually.
/// VERIFIED against MtCV2SysEx.cpp: 4 = int32 little-endian for everything
/// sendable (the module copies the element's own size from the buffer, so
/// sending 4 bytes is always safe); 0 = not individually sendable
/// (PORTFUNCTION/PORTFUNCPARAMETER travel in the 6-byte status block,
/// PORTTYPE is ignored by the module).
uint8_t paramWidth(uint8_t param);

// -----------------------------------------------------------------------------
//  Name lookup (returns pointers into flash; safe to pass to print())
// -----------------------------------------------------------------------------
const char* functionName(uint8_t f);   ///< "Note", "Gate", "Clock", ...
const char* portTypeName(uint8_t t);
const char* portModeName(uint8_t m);
const char* portParamName(uint8_t p);

} // namespace MidiThing
