// =============================================================================
//  MidiThingParams.cpp  --  all tables in flash, all lookups in FLASHMEM
// =============================================================================
#include "MidiThingParams.h"

#ifndef FLASHMEM
  #define FLASHMEM
#endif

namespace MidiThing {

#define S(sym, txt) static const char sym[] PROGMEM = txt;

// --- functions ---------------------------------------------------------------
S(f00, "None")      S(f01, "Note")       S(f02, "Velocity")  S(f03, "Gate")
S(f04, "ADSR")      S(f05, "Osc")        S(f06, "LFO")       S(f07, "DrumTrig")
S(f08, "CC")        S(f09, "RPN")        S(f10, "NRPN")      S(f11, "PrgChange")
S(f12, "PitchBend") S(f13, "KeyPress")   S(f14, "ChPress")   S(f15, "Start/Stop")
S(f16, "Cont/Stop") S(f17, "StartLatch") S(f18, "StartTrig") S(f19, "StopLatch")
S(f20, "StopTrig")  S(f21, "ContLatch")  S(f22, "ContTrig")  S(f23, "Clock")
S(f24, "DigOsc")    S(f25, "ADC In")     S(f26, "Dig In")    S(f27, "DAC Out")
S(f28, "Dig Out")   S(f29, "Other")

static const char* const kFuncNames[] PROGMEM = {
    f00,f01,f02,f03,f04,f05,f06,f07,f08,f09,f10,f11,f12,f13,f14,
    f15,f16,f17,f18,f19,f20,f21,f22,f23,f24,f25,f26,f27,f28,f29
};
static_assert(sizeof(kFuncNames)/sizeof(kFuncNames[0]) == NUM_PORT_FUNCTIONS,
              "function name table out of sync with PortFunction enum");

// --- port types --------------------------------------------------------------
S(t00, "None")       S(t01, "Dig In")     S(t02, "Dig Out")   S(t03, "DAC In")
S(t04, "DAC Out")    S(t05, "MaxDigIn")   S(t06, "MaxDigOut") S(t07, "MaxADC")
S(t08, "MaxDAC")     S(t09, "MaxDACmon")  S(t10, "MaxHiZ")    S(t11, "Ser In")
S(t12, "Ser Out")    S(t13, "I2C In")     S(t14, "I2C Out")

static const char* const kTypeNames[] PROGMEM = {
    t00,t01,t02,t03,t04,t05,t06,t07,t08,t09,t10,t11,t12,t13,t14
};
static_assert(sizeof(kTypeNames)/sizeof(kTypeNames[0]) == LASTPORTTYPE, "type table");

// --- modes -------------------------------------------------------------------
S(m00, "None")  S(m01, "0..10V")  S(m02, "+/-5V")  S(m03, "0..8V")  S(m04, "0..5V")
static const char* const kModeNames[] PROGMEM = { m00, m01, m02, m03, m04 };
static_assert(sizeof(kModeNames)/sizeof(kModeNames[0]) == LASTPORTMODE, "mode table");

// --- parameters --------------------------------------------------------------
S(p00, "-")           S(p01, "Type")       S(p02, "Mode")       S(p03, "Function")
S(p04, "Min Val")     S(p05, "Max Val")    S(p06, "MIDI Chan")  S(p07, "Func Param")
S(p08, "Clip Min")    S(p09, "Clip Max")   S(p10, "Delay")      S(p11, "Pulse ms")
S(p12, "Period")      S(p13, "Clk Div")    S(p14, "Clk Pulse")  S(p15, "Clk Mult")
S(p16, "Glide Time")  S(p17, "Glide Type") S(p18, "-")          S(p19, "Priority")
S(p20, "Voice Sel")   S(p21, "Bend Span")  S(p22, "Merge MIDI") S(p23, "-")
S(p24, "Cal Min")     S(p25, "Cal Max")

static const char* const kParamNames[] PROGMEM = {
    p00,p01,p02,p03,p04,p05,p06,p07,p08,p09,p10,p11,p12,
    p13,p14,p15,p16,p17,p18,p19,p20,p21,p22,p23,p24,p25
};
constexpr uint8_t kNumParams = sizeof(kParamNames)/sizeof(kParamNames[0]);
static_assert(kNumParams == PORTCALMAX + 1, "param name table out of sync");

// Raw payload width per parameter. 0 = not individually sendable.
// VERIFIED against MtCV2SysEx.cpp:
//  - processPortSinglePar() IGNORES PORTTYPE and PORTFUNCPARAMETER ("Do not
//    process TYPE or port function changes") -> width 0. funcParam only
//    travels inside the 6-byte PORTFUNCTION status block.
//  - copyBinNumDataToElem() copies the ELEMENT's own size from the decoded
//    buffer, regardless of how many bytes we sent. Sending fewer bytes than
//    the element size makes the module read garbage; sending more is harmless
//    (extra bytes ignored). Therefore every sendable parameter is 4 bytes LE.
static const uint8_t kParamWidth[kNumParams] PROGMEM = {
/* 00 NOPORTPAR        */ 0,
/* 01 PORTTYPE         */ 0,   // ignored by the module (processPortSinglePar)
/* 02 PORTMODE         */ 4,   // handled: triggers setSelectedPortMode()
/* 03 PORTFUNCTION     */ 0,   // carried in the 6-byte status block
/* 04 PORTMINVAL       */ 4,
/* 05 PORTMAXVAL       */ 4,
/* 06 PORTMIDICHAN     */ 4,   // individually processed (updates voice channel)
/* 07 PORTFUNCPARAMETER*/ 0,   // ignored by the module; use the status block
/* 08 PORTCLIPMINVAL   */ 4,
/* 09 PORTCLIPMAXVAL   */ 4,
/* 10 PORTDELAY        */ 4,
/* 11 PORTPULSETIME    */ 4,
/* 12 PORTPERIOD       */ 4,
/* 13 PORTCLKDIV       */ 4,
/* 14 PORTCLKPULSEWIDTH*/ 4,
/* 15 PORTCLKMULT      */ 4,
/* 16 PORTGLIDETIME    */ 4,   // up to 99990
/* 17 PORTGLIDETYPE    */ 4,
/* 18 LASTPORTPAR      */ 0,
/* 19 MIDICHPRIORITY   */ 4,
/* 20 MIDICHVOICESEL   */ 4,
/* 21 MIDICHBENDSPAN   */ 4,
/* 22 MIDICHMERGEMIDI  */ 4,
/* 23 LASTMIDICHPAR    */ 0,
/* 24 PORTCALMIN       */ 4,
/* 25 PORTCALMAX       */ 4
};

// --- funcParam semantics per function -----------------------------------------
S(q_none,  "-")
S(q_voice, "Voice")
S(q_note,  "Note")
S(q_cc,    "CC #")
S(q_rpn,   "RPN #")
S(q_nrpn,  "NRPN #")
S(q_div,   "Clk Div")
S(q_per,   "Period")

FLASHMEM FuncParamSpec funcParamSpec(uint8_t f) {
    if (isVoiceFunction(f))    return { q_voice, 0, 11    };   // voice index
    switch (f) {
    case MIDIDRUMTRIG:         return { q_note,  0, 127   };   // trigger note
    case MIDIMODECC:           return { q_cc,    0, 127   };
    case MIDIMODERPN:          return { q_rpn,   0, 16383 };
    case MIDIMODENRPN:         return { q_nrpn,  0, 16383 };
    case MIDICLOCK:            return { q_div,   1, 96    };   // -> setMIDIClkDiv(param)
    case FUNCDIGOSC:           return { q_per,   1, 100000};   // us
    default:                   return { q_none,  0, 0     };   // unused
    }
}

// -----------------------------------------------------------------------------
FLASHMEM uint8_t paramWidth(uint8_t param) {
    return (param < kNumParams) ? kParamWidth[param] : 0;
}

FLASHMEM const char* functionName(uint8_t f) {
    return (f < NUM_PORT_FUNCTIONS) ? kFuncNames[f] : f29;
}
FLASHMEM const char* portTypeName(uint8_t t) {
    return (t < LASTPORTTYPE) ? kTypeNames[t] : t00;
}
FLASHMEM const char* portModeName(uint8_t m) {
    return (m < LASTPORTMODE) ? kModeNames[m] : m00;
}
FLASHMEM const char* portParamName(uint8_t p) {
    return (p < kNumParams) ? kParamNames[p] : p00;
}

} // namespace MidiThing
