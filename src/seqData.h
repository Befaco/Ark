#include <Arduino.h>
#ifndef seqData_h
#define seqData_h 1

#define bitSet64(value, bit) ((value) |= (1ULL << (bit)))
#define bitClear64(value, bit) ((value) &= ~(1ULL << (bit)))
#define bitWrite64(value, bit, bitvalue) (bitvalue ? bitSet64(value, bit) : bitClear64(value, bit))

#define bitSwap(value, bit) (bitWrite64(value, bit, !bitRead(value, bit)))

#define GETMASK(index, size) (((1 << (size)) - 1) << (index))
#define READFROM(data, index, size) (((data) & GETMASK((index), (size))) >> (index))
#define WRITETO(data, index, size, value) ((data) = ((data) & (~GETMASK((index), (size)))) | ((value) << (index)))

// ORGANIZACIÓN DE LAS VARIABLES DE PATRONES ETC
const uint8_t MAX_STEPS = 64;
const uint8_t MAX_TRACKS = 16;
const uint8_t MAX_PATTERNS = 64;    // 64;
const uint8_t STEP_ON_BIT = 7;      // bit de CHANCE que indica que es step esta ON
const uint8_t STEP_ERASED_BIT = 7;  // bit de DOT: golpe del euclidiano borrado en este step
const uint8_t DOT_GRID_MASK = 0x3F; // bits de DOT del microGrid (6 microsteps)
// prj.fv bit 6 (PROJECT CONFIG > Euclidean): 0 = el euclidiano escribe en el patrón (como siempre),
// 1 = máscara (no destructivo): se suma a los steps del usuario al reproducir
const uint8_t EUCL_MASK_BIT = 6;
#define euclMaskMode() (bitRead(prj.fv, EUCL_MASK_BIT))
const int MAX_PROJECT_NAME_LENGTH = 15;

const int MAX_MOD_LANES = 12;
const int CV_REC_LANES = 6; // CV Recorder: lanes 0-5 (uno por microstep), el resto libres para plocks
const int MAX_MOD_LANES_old = 6;

struct Lanes 
{
    uint8_t lanes[MAX_MOD_LANES];
};

struct tukraStep
{
    uint8_t lanes[MAX_MOD_LANES];
    uint8_t dot; // 6 bits for microTime, 
    uint8_t note;
    uint8_t vel;
    uint8_t leng;
    // para estos primeros 3 bits de PROB y 5 bits de RANGE
    uint8_t noteProb; 
    uint8_t velProb;
    uint8_t lengProb;
    // el step, roll y slide "ON" lo tomamos del nChance, rChance y sChance, last bit
    uint8_t nChance;    // NOTE ON CHANCE
    uint8_t rChance;    // roll chance
    uint8_t sChance;    // slide chance
};

struct midiDelayParams
{
    uint8_t minMicroSteps = 6; // quantize to grid
    uint8_t repeats = 3; // 255 = repeat for ever
    uint8_t microSteps = 6; // delay length
    int8_t microStepOffset = 0;
    int8_t noteOffset = 0; 
    int8_t velOffset = -10; 
    bool bypass = true;
};

struct midiArp
{
    uint8_t lfoMode = 0; // bypass
    uint8_t lfoToNote; // 0 to 100%
    uint8_t minSemitones = 1;  // 1 to ?
    uint8_t lfoToVelocity;
    uint8_t lfoToLength;
};

struct tukraTrack // track & pattern variables
{
    struct tukraStep step[MAX_STEPS];
    struct midiDelayParams del;
    struct midiArp arp;
    uint8_t paramId[MAX_MOD_LANES];
    uint8_t laneMode[MAX_MOD_LANES];
    uint8_t size;
    uint8_t div;
    uint8_t playMode;
    uint8_t euclDens;
    uint8_t euclRot;
};

struct masterTrack // nuevo para 1.78!!
{
    uint16_t chordTrack[MAX_STEPS]; // 7 bits para root, 1 step_on_bit, 8 para chord type
    Lanes step[MAX_STEPS];
    uint8_t paramId[MAX_MOD_LANES];
    uint8_t laneMode[MAX_MOD_LANES];
    uint16_t triplets;      // 1 bit por cada 4 steps
    uint8_t size;
    uint8_t div;
    uint8_t masterReset;
};

struct tukraPattern // nuevo ajuste para 1.78
{
    struct tukraTrack trk[MAX_TRACKS];
    masterTrack master;
};

EXTMEM
tukraPattern pat[MAX_PATTERNS + 1];

// Euclidiano no destructivo: el ritmo se calcula aparte y se suma (OR) a los
// steps del usuario al reproducir; no se escribe en el patrón. FREEZE TRACK lo fija.
// Devuelve un bit por step (bit s = step s). Mismo cálculo que el euclidiano de siempre.
FLASHMEM uint64_t euclPattern(uint8_t pulses, uint8_t rot, uint8_t size)
{
    uint64_t result = 0;
    uint32_t bucket = 0;
    for(int k = 0; k <= size + 1; k++)
    {
        bucket += pulses;
        if(bucket > size)
        {
            bucket -= (size + 1);
            bitSet64(result, k);
        }
    }
    for(int i = 0; i < (rot + 1); i++)
    {
        const bool h = bitRead(result, size);
        result <<= 1;
        bitWrite64(result, 0, h);
    }
    return result;
}


// variables intermedias para usar con lanes etc:
uint8_t trkScn[MAX_TRACKS][24]; // 18 parámetros con los LFO... 24 con fx
// este se encarga de almacenar cuales trkScn están en uso por lanes
uint32_t trkScnLaned[MAX_TRACKS];
uint16_t mstTrkScnLaned;

struct tukraScene
{
    uint8_t deviceParams[8];
    uint8_t fxParams[4];
    uint8_t mixerVol;
    uint8_t mixerPan;
    uint8_t mixerFx1;
    uint8_t mixerFx2;
};

const int MAX_MOD_PARAMS = MIXER_SEND2_PARAM + 1; // ponemos +1 para q incluya el send delay tb

struct modData
{
    uint8_t source;
    int8_t amount;
};

struct modTrackData
{
    struct modData p[MAX_MOD_PARAMS]; // antes con + 1
    uint16_t contModControl; // modulacion continua
};

const uint8_t MAX_SCENES = 16;
const uint8_t MASTER_TRACK = MAX_TRACKS;

struct tukraChannel // track&project variables
{
    tukraScene scn[MAX_SCENES];
    struct modTrackData mod;
    char devPresetName[MAX_PROJECT_NAME_LENGTH] = "DEFAULT";
    uint8_t metaFxSlot;   // slot de preset del FX (antes, relleno)
    uint16_t samples[16]; // para el melodicSampler, 16 samples por track
    uint8_t trackInput; // input source: 0 = internal, 1 = midi, 2 = trigger, 3 = cv
    uint8_t mixOut; // guarda el preset de meta o wavetable
    uint8_t midiChannel;
    uint8_t trigOut;
    uint8_t device;
    uint8_t devFx;
    uint8_t deviceOut; // 0 es no conectado
    uint8_t slideTime;
    uint8_t lfoFreq;
    uint8_t lfoWave;
    uint8_t lfoAmp;
    uint8_t lfoOffset;
    uint8_t lfoPhase;
    uint8_t lfoRange;
    uint8_t lfoReset;
    uint8_t followProjectScale; // off/scale/chord/aux scale
    uint8_t monitor;
    uint8_t gain;
};

DMAMEM
tukraChannel chan[MAX_TRACKS];
// para el sistema automático de monitor:
uint8_t trackSource[MAX_TRACKS];
// esto dentro del projecto o como configuracion general??
const uint8_t MAX_CLOCK_IN_SETTINGS = 3;
const uint8_t MAX_CLOCK_OUT_SETTINGS = 9;
const uint8_t clockSettings[4] = {6, 3, 2, 1}; // {1, 2, 3, 6}; 
const uint16_t clockSettingsOut[10] = {1, 2, 3, 6, 12, 24, 48, 96, 192, 384}; 
uint8_t clockInSettings = 1; // reloj de entrada: 1 (semicrorchea), 2, 3, 6 -> seis es 24ppq
uint16_t clockOutSettings = 1; // reloj de entrada: 1 (semicrorchea), 2, 3, 6 -> seis es 24ppq

struct tukraProject // cambiar nombre y tal...1.76
{
    float tempo; // = 120.0f;
    char name[16] = "NEW PROJECT";
    uint8_t fxParams[MAX_FX_PARAMS];
    uint8_t trackOuts[8] ={0, 0, 0, 0, 0, 0, 0, 0};
    uint16_t swingTracks = 0; // deberían ser todos
    uint16_t muteMem;
    uint8_t actPart;
    uint8_t swingAmount; // y si lo hacemos bipolar?
    uint8_t key;
    uint8_t scale; // mainScale
    uint8_t scale2; // aux scale...
    // reverb & delay settings
    uint8_t limiterGain;
    uint8_t compThreshold;
    uint8_t compRatio;
    uint8_t compAtack;
    uint8_t compDecay;
    // incluir estas variables en tukraProject:
    uint8_t clockInSelect = 0;
    uint8_t clockOutSelect = 0;
    uint8_t resetOutSettings = RESET_ONCE; // o REST_PATTERN
    uint8_t resetInSettings = RESET_PATTERN; // 
    uint8_t fv = 1; 

    // bit 0: SLIDE_MODE_303;  
    // bit 1: DELAY MODE
    // bit 2: INVERT FX
    // bit 3: REVERB SC
    // bit 4: REVERB PLATE
    // bit 5: DELAY MODE (steps/seconds)
    // bit 6: EUCLIDEAN MODE (destructive/additive)
    // bit 6: ...free...

    int8_t chordSystem = 1; // CHORD_TRACK_DEF;
    int8_t masterMixerActive;
    bool enableLimiter;    
    bool compOn;
    uint8_t masterVol = 127;
    uint8_t revReturn = 127;
    uint8_t delReturn = 127;
    uint8_t delToRev = 0;
};

struct extrArk
{
    uint8_t macro[4]; // valores guardados de los macros
    uint8_t CROuts[2]; // clock & reset out: 0 su jack, 1-16 salida de gate, 17 jack R, 18 jack C, 255 ninguna
    uint8_t mixOuts[8]; // salidas o config de los buses master, reverb, delay y group (routeBus):
    // [bus * 2] destino (MixOuts): 0 off, 1-8 salidas físicas, 9 al master, 10 al group
    // [bus * 2 + 1] su R: 0 (mono) o 1-8; solo con una salida física
    uint8_t comp2[4]; // compresor del master: [0] seco 0-100 (0 = todo comprimido, MIX = 100 - esto), [1] sidechain
    // (0 OFF, 1-16 track, COMP_SC_SUB sub-mix), [2] make up (0 AUTO, 1-49 = 0-24 dB), [3] HP del detector (0 OFF, 1-9 = 30-500 Hz, compScHpTable)
    uint8_t extra[8][4]; // looper/re-sampler settings, mod mixers, MIDI processors
};

enum MixOuts
{
    MIXOUT_OFF,
    MIXOUT_OUT_1,
    MIXOUT_OUT_8 = 8,
    MIXOUT_MASTER, // al master (interno y estéreo: no hace falta otro para la R)
    MIXOUT_GROUP,

};

tukraProject prj;

struct chord4 // 4 notas y numero de notas...
{
    uint8_t notesOnChord_;
    uint8_t notes_[4];
};
// editor de nombre del projecto
// Conjunto de caracteres permitidos: el primero ('*') es el dado, que genera un nombre aleatorio
// CLEAR y SAVE van en los dos encoders de arriba
const char validChars[] = "*0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ";
const int numValidChars = strlen(validChars);
const int DICE_NAME_INDEX = 0;   // dado: nombre aleatorio
const int SPACE_NAME_INDEX = 11; // espacio, después del 9
int nameNavIndex = -1; // índice de navegación cuando está seleccionado el dado
// CLEAR pulsado: se ve en verde este tiempo (EDIT_NAME_MESSAGE, ver nameClear en UI.h)
const uint16_t NAME_FLASH_MS = 150;
// Función para encontrar la posición de un carácter en el conjunto de caracteres válidos
FLASHMEM
int findCharIndex(char c) {
  for (int i = 0; i < numValidChars; i++) {
    if (validChars[i] == c) {
      return i;
    }
  }
  return SPACE_NAME_INDEX; // si no se encuentra el carácter (ej: '\0'), es un espacio
}

const uint8_t MAX_PARTS = 16;
const uint8_t PART_SIZE = 64; // el tamaño de la parte lo guardamos en la última celda, la 64
const uint8_t PART_PLAY_M = 65; // el tamaño de la parte lo guardamos en la última celda, la 64
uint8_t part[MAX_PARTS + 1][66]; // 16 partes con hasta 64 patrones cada una

enum playMode
{
    PLAY_FORWARD,
    PLAY_BACKWARD,
    PLAY_PENDULUM,
    // PLAY_DRUNK,
    PLAY_RANDOM,
    PLAY_FORWARD_REPEAT,
    PLAY_BACKWARD_REPEAT,
    PLAY_PENDULUM_REPEAT,
    // PLAY_DRUNK_REPEAT,
    PLAY_RANDOM_REPEAT,
};

uint16_t projectScale[8]; // NUM_PROJECT_SCALES (scales.h, que se incluye después)
float tempo; // intermedia!
uint8_t shuffleAmount;

struct midiNote
{
    uint8_t note;
    uint8_t vel;
    uint8_t length;
    bool noteOn = false;
};

struct midiDelay
{
    midiDelayParams del;
    midiDelayParams delUse;
    // delay settings on pattern
    // internal variables
    int16_t modMicroSteps;
    uint8_t note = 60;
    uint8_t vel = 100;
    uint8_t length = 0;
    uint8_t repeatCount;
    uint8_t microStepCount;
    bool gotInput = false;
};

midiDelay echo[MAX_TRACKS];

void inputDelay(midiDelay &echo, uint8_t note, uint8_t velocity, int16_t length) // a new note goes into the delay
{
    echo.delUse = echo.del;
    echo.note = note;
    echo.vel = velocity;
    echo.repeatCount = 0;
    echo.microStepCount = 0;
    echo.modMicroSteps = echo.del.microSteps;
    // echo.modMicroSteps = delPar.microSteps;
    echo.length = length; // sin constrain??
    echo.gotInput = true;
}

#include "voiceTables.h"

PROGMEM const char paramName[][12]  = // esto es para el motor de modulacion, FALYTAN MUCHOS PARÁMETROS:
{
    // NO_PARAM,
    "EUCLIDEAN",        // EUCL_NUM_PARAM,
    "ROTATION",         // EUCL_ROT_PARAM,
    "PLAY MODE",        // PLAY_MODE_PARAM,
    "TRACK SIZE",       //SIZE_PARAM,
    "CLOCK DIV",        //CLOCK_DIV_PARAM,
    
    "Device 1",            // DEV_1_PARAM,
    "Device 2",            // DEV_2_PARAM,
    "Device 3",            // DEV_3_PARAM,
    "Device 4",            // DEV_4_PARAM,
    "Device 5",            // DEV_5_PARAM,
    "Device 6",            // DEV_6_PARAM,
    "Device 7",            // DEV_7_PARAM,
    "Device 8",            // DEV_8_PARAM,
    
    "Fx 1",            // DEV_FX_1_PARAM,
    "Fx 2",            // DEV_FX_2_PARAM,
    "Fx 3",            // DEV_FX_3_PARAM,
    "Fx 4",            // DEV_FX_4_PARAM,

    "VOLUME",       // MIXER_VOL_PARAM,
    "PAN",          // MIXER_PAN_PARAM,
    "REVERB",       // MIXER_SEND1_PARAM,
    "DELAY",        // MIXER_SEND2_PARAM,

    "SLIDE TIME",   // SLIDE_TIME_PARAM,

    "LFO FREQ",     // LFO_FREQUENCY_PARAM,
    "LFO WAVE",     // LFO_WAVEFORM_PARAM,
    "LFO AMP",      // LFO_AMPLITUDE_PARAM,
    "LFO OFFSET",   // LFO_OFFSET_PARAM,
    "LFO PHASE",    // LFO_PHASE_PARAM,

    "REP.ENABLE", 
    "REP.REPEATS", 
    "REP.DISTAN", 
    "REP.GRID", 
    "REP.DIST.OF", 
    "REP.VEL.OFF", 
    "REP.PTCH.OF", 

    " ",// " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",

    "TEMPO",        // PROJECT_TEMPO_PARAM,
    "SHUFFLE",      // SHUFFLE_AMOUNT_PARAM,
    "KEY",          // PROJECT_KEY_PARAM,
    "SCALE I",      // PROJECT_SCALE_PARAM,

    "REVERB TIME",  //REVERB_TIME_PL,
    "PREDELAY",     // REVERB_PREDELAY_PL,
    "REVERB LP",    // REVERB_LP_PL,
    "DEL>REV",      // DELAY_TO_REVERB_PL,

    "DELAY TIME",   // DELAY_TIME_PL,
    "FEEDBACK",     // DELAY_FEEDBACK_PL,
    "DELAY HP",     // DELAY_HP_PL,
    "DELAY LP",     // DELAY_LP_PL,

    "SCENE",        // LINK_SCENE_PARAM,
    "CV RECORD",    // CV_REC_PARAM,
    
    " ", " ", " ", " ", " ", " ", // " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",

    "Note",         // NOTE_PARAM,
    "Velocity",     // VELOCITY_PARAM,
    "Length",       // LENGTH_PARAM,
    
    " ", " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",
    " ", " ", " ", " ", " ", " ", " ", " ",


};

PROGMEM const uint8_t maxVal[] =
{
    65, // EUCL_NUM_PARAM,
    63, // EUCL_ROT_PARAM,
    PLAY_RANDOM_REPEAT, // del play mode derivaria en play mode repeat o viceversa la modulacion
    63, // SIZE_PARAM,
    63, // antes 127 CLOCK_DIV_PARAM,

    127, // DEV_1_PARAM,
    127, // DEV_2_PARAM,
    127, // DEV_3_PARAM,
    127, // DEV_4_PARAM,
    127, // DEV_5_PARAM,
    127, // DEV_6_PARAM,
    127, // DEV_7_PARAM,
    127, // DEV_8_PARAM,

    127, // DEV_FX_1_PARAM, 
    127, // DEV_FX_2_PARAM, 
    127, // DEV_FX_3_PARAM, 
    127, // DEV_FX_4_PARAM, 

    127, // MIXER_VOL_PARAM,
    126, // MIXER_PAN_PARAM,
    127, // MIXER_SEND1_PARAM,
    127, // MIXER_SEND2_PARAM,
    
    127, // SLIDE_TIME_PARAM,
    127, //LFO_FREQUENCY_PARAM,
    MAX_LFO_WAVEFORMS, //LFO_WAVEFORM_PARAM,
    127, // LFO_AMPLITUDE_PARAM,
    254, // LFO_OFFSET_PARAM,
    127, // LFO_PHASE_PARAM,

    1, // REPEATS_BYPASS_PARAM,
    254, // REPEATS_REPEATS_PARAM,
    95, // REPEATS_LENGTH_PARAM,
    23, // REPEATS_NO_MICROSTEPS_PARAM,
    192, // REPEATS_LENGTH_OFFSET_PARAM,
    128, // REPEATS_VEL_OFFSET_PARAM,
    120, // REPEATS_NOTE_OFFSET_PARAM,
    
    31, // LFO_RANGE_PARAM, 31 + 1= 32 ;-)
    LFO_RESET_STEP, // LFO_RESET_PARAM, 
    // espacio para nuevos parámetros:
    127, 
    127, 127, 127, 127, 127, 127, 127, 127, 
    127, 127, 127, 127, 127, 127, 127, 127, 
    127, 127, 127, 127, 127, 
    
    180, // CV_REC_PARAM

    254, // PROJECT_TEMPO_PARAM,
    100, // SHUFFLE_AMOUNT_PARAM,
    11, // PROJECT_KEY_PARAM,
    29, // = MAX_SCALES, // PROJECT_SCALE_PARAM,
    
    127, //REVERB_TIME_PL,
    127, // REVERB_PREDELAY_PL,
    127, // REVERB_LP_PL,
    127, // DELAY_TO_REVERB_PL,
    
    127, // DELAY_TIME_PL,
    127, // DELAY_FEEDBACK_PL,
    127, // DELAY_HP_PL,
    127, // DELAY_LP_PL,

    MAX_SCENES - 1, // LINK_SECENE_PARAM
    127, // 
    
    // espacio para nuevos parámetros:
    127, 127, 127, 127, 127, 127,// 127, 127, 
    127, 127, 127, 127, 127, 127, 127, 127, 
    127, 127, 127, 127, 127, 127, 127, 127, 
    127, 127, 127, 127, 127, 127, 127, 127, 
    
    127,// NOTE_PARAM,
    127,// VELOCITY_PARAM,
    192,// LENGTH_PARAM,

    // espacio para nuevos parámetros:
    127, 127, 127, 127, 127, 127, 127, 127, 
    127, 127, 127, 127, 127, 127, 127, 127, 
    127, 127, 127, 127, 127, 127, 127, 127, 
    127, 127, 127, 127, 127, 127, 127, 127, 

    // NO_PARAM = 255
};


PROGMEM
const uint16_t structural[77] = {
    0b01,// "F1 / 2",
    0b10,// "L1 / 2",
    
    0b001,// "F1 / 3",
    0b011,// "F2 / 3",
    
    0b010,// "2 / 3",
    
    0b100,// "L1 / 3",
    0b110,// "L2 / 3",
    
    0b0001,// "F1 / 4",
    0b0011,// "F2 / 4",
    0b0111,// "F3 / 4",
    
    0b0010,// "2 / 4",
    0b0100,// "3 / 4",

    0b1000,// "L1 / 4",
    0b1100,// "L2 / 4",
    0b1110,// "L3 / 4",
    
    0b00001,// "F1 / 5",
    0b00011,// "F2 / 5",
    0b00111,// "F3 / 5",
    0b01111,// "F4 / 5",

    0b00010,// "2 / 5",
    0b00100,// "3 / 5",
    0b01000,// "4 / 5",

    0b10000,// "L1 / 5",
    0b11000,// "L2 / 5",
    0b11100,// "L3 / 5",
    0b11110,// "L4 / 5",
    
    0b000001,// "F1 / 6",
    0b000011,// "F2 / 6",
    0b000111,// "F3 / 6",
    0b001111,// "F4 / 6",
    0b011111,// "F5 / 6",
    
    0b000010,// "2 / 6",
    0b000100,// "3 / 6",
    0b001000,// "4 / 6",
    0b010000,// "5 / 6",
    
    0b100000,// "L1 / 6",
    0b110000,// "L2 / 6",
    0b111000,// "L3 / 6",
    0b111100,// "L4 / 6",
    0b111110,// "L5 / 6",
    
    0b0000001,// "F1 / 7",
    0b0000011,// "F2 / 7",
    0b0000111,// "F3 / 7",
    0b0001111,// "F4 / 7",
    0b0011111,// "F5 / 7",
    0b0111111,// "F6 / 7",

    0b0000010,// "2 / 7",
    0b0000100,// "3 / 7",
    0b0001000,// "4 / 7",
    0b0010000,// "5 / 7",
    0b0100000,// "6 / 7",

    0b1000000,// "L1 / 7",
    0b1100000,// "L2 / 7",
    0b1110000,// "L3 / 7",
    0b1111000,// "L4 / 7",
    0b1111100,// "L5 / 7",
    0b1111110,// "L6 / 7",

    0b00000001,// "F1 / 8",
    0b00000011,// "F2 / 8",
    0b00000111,// "F3 / 8",
    0b00001111,// "F4 / 8",
    0b00011111,// "F5 / 8",
    0b00111111,// "F6 / 8",
    0b01111111,// "F7 / 8",
    
    0b00000010,// "2 / 8",
    0b00000100,// "3 / 8",
    0b00001000,// "4 / 8",
    0b00010000,// "5 / 8",
    0b00100000,// "6 / 8",
    0b01000000,// "7 / 8",

    0b10000000,// "L1 / 8",
    0b11000000,// "L2 / 8",
    0b11100000,// "L3 / 8",
    0b11110000,// "L4 / 8",
    0b11111000,// "L5 / 8",
    0b11111100,// "L6 / 8",
    0b11111110,// "L7 / 8"    
    
};

PROGMEM
const uint8_t structuralSize[77] = {
    2, 2,  
    3, 3, 3, 3, 3,  
    4, 4, 4, 4, 4, 4, 4, 4,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,  
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 
};

PROGMEM
const char* const structuralNames[77] = {
    "F1 / 2",
    "L1 / 2",
    
    "F1 / 3",
    "F2 / 3",

    "2 / 3",

    "L1 / 3",
    "L2 / 3",
    
    "F1 / 4",
    "F2 / 4",
    "F3 / 4",

    "2 / 4",
    "3 / 4",

    "L1 / 4",
    "L2 / 4",
    "L3 / 4",

    "F1 / 5",
    "F2 / 5",
    "F3 / 5",
    "F4 / 5",

    "2 / 5",
    "3 / 5",
    "4 / 5",

    "L1 / 5",
    "L2 / 5",
    "L3 / 5",
    "L4 / 5",

    "F1 / 6",
    "F2 / 6",
    "F3 / 6",
    "F4 / 6",
    "F5 / 6",

    "2 / 6",
    "3 / 6",
    "4 / 6",
    "5 / 6",

    "L1 / 6",
    "L2 / 6",
    "L3 / 6",
    "L4 / 6",
    "L5 / 6",

    "F1 / 7",
    "F2 / 7",
    "F3 / 7",
    "F4 / 7",
    "F5 / 7",
    "F6 / 7",

    "2 / 7",
    "3 / 7",
    "4 / 7",
    "5 / 7",
    "6 / 7",

    "L1 / 7",
    "L2 / 7",
    "L3 / 7",
    "L4 / 7",
    "L5 / 7",
    "L6 / 7",
    
    "F1 / 8",
    "F2 / 8",
    "F3 / 8",
    "F4 / 8",
    "F5 / 8",
    "F6 / 8",
    "F7 / 8",
 
    "2 / 8",
    "3 / 8",
    "4 / 8",
    "5 / 8",
    "6 / 8",
    "7 / 8",
 
    "L1 / 8",
    "L2 / 8",
    "L3 / 8",
    "L4 / 8",
    "L5 / 8",
    "L6 / 8",
    "L7 / 8"

    
};

PROGMEM 
const char* const structuralNamesShort[77] = {
    "F1/2",
    "L1/2",
    
    "F1/3",
    "F2/3",

    "2/3",

    "L1/3",
    "L2/3",
    
    "F1/4",
    "F2/4",
    "F3/4",

    "2/4",
    "3/4",

    "L1/4",
    "L2/4",
    "L3/4",

    "F1/5",
    "F2/5",
    "F3/5",
    "F4/5",

    "2/5",
    "3/5",
    "4/5",

    "L1/5",
    "L2/5",
    "L3/5",
    "L4/5",

    "F1/6",
    "F2/6",
    "F3/6",
    "F4/6",
    "F5/6",

    "2/6",
    "3/6",
    "4/6",
    "5/6",

    "L1/6",
    "L2/6",
    "L3/6",
    "L4/6",
    "L5/6",

    "F1/7",
    "F2/7",
    "F3/7",
    "F4/7",
    "F5/7",
    "F6/7",

    "2/7",
    "3/7",
    "4/7",
    "5/7",
    "6/7",

    "L1/7",
    "L2/7",
    "L3/7",
    "L4/7",
    "L5/7",
    "L6/7",
    
    "F1/8",
    "F2/8",
    "F3/8",
    "F4/8",
    "F5/8",
    "F6/8",
    "F7/8",
 
    "2/8",
    "3/8",
    "4/8",
    "5/8",
    "6/8",
    "7/8",
 
    "L1/8",
    "L2/8",
    "L3/8",
    "L4/8",
    "L5/8",
    "L6/8",
    "L7/8"

};

enum modSource
{
    NO_MODSOURCE,

    LFO_1,
    LFO_16 = LFO_1 + 15,
    TRACK_NOTE_1,
    TRACK_NOTE_16 = TRACK_NOTE_1 + 15,
    TRACK_VELOCITY_1,
    TRACK_VELOCITY_16 = TRACK_VELOCITY_1 + 15,

    CV_INPUT_1,
    CV_INPUT_6 = CV_INPUT_1 + 5,
    
    TRACK_OUT_1,
    TRACK_OUT_16 = TRACK_OUT_1 + 15,
    CONTROLLER_ENC_1,
    CONTROLLER_ENC_4 = CONTROLLER_ENC_1 + 3,
    MIDI_CC_0,
    MIDI_CC_127 = MIDI_CC_0 + 127,
    MIDI_LEARN,
};

const uint8_t MAX_MOD_SOURCES = MIDI_LEARN;

struct modData2 // used for default device settings
{
    uint8_t defVal = 0;
    uint8_t source = NO_MODSOURCE;
    int8_t amount = 100; //50;
};

uint64_t copySelectedSteps;
uint8_t copyProject;
uint8_t copyChannel; // TRACK CONFIG
uint8_t copyPattern;
uint8_t copyPart;
uint8_t copyTrack;
uint8_t copyStep;
uint8_t copyScene;
uint8_t copySlot;

// UI selection  
uint8_t selStep;    // step
uint8_t selTrack;   // track 
uint8_t selPatt;    // patrón
uint8_t selPart = 16;    // parte activa
uint8_t selSampleBank;
uint8_t selParam;
uint8_t selControlParam;
uint8_t selModSource;

enum copyType
{
    COPY_NOTHING,
    COPY_CHANNEL,
    COPY_PATTERN,
    COPY_PART,
    COPY_TRACK,
    COPY_STEP, 
    COPY_THE_SCENE
};


// macros
// manual modulation source controlled by the 4 core encoders
int8_t macro[4]; // valor actual de los macros; el de por defecto es ext.macro (EXTRA.DAT)

// lo que no va en prj (EXTRA.DAT del proyecto), ver extrArk
extrArk ext;
// ext.mixOuts vale (venía en EXTRA.DAT o ya se ha convertido); si no, connectMasterMixer saca las rutas de los
// buses del Mixer Mode antiguo (prj.masterMixerActive)
bool extRoutesValid = false;

// ext por defecto: macros a 0, clock y reset por sus jacks, buses sin convertir
inline void resetExtra()
{
    memset(&ext, 0, sizeof(ext));
    extRoutesValid = false;
}

// other needed variables:
bool midiLearn;
static uint32_t coreLeds;

uint8_t messageOn = 0; //NO_MESSAGE;;
enum messageOn
{
 NO_MESSAGE,
 FAST_MESSAGE,
 NORMAL_MESSAGE,
 YES_NO_MESSAGE,
 BACKUP_MESSAGE,
 PASTE_MESSAGE,
 ALERT_MESSAGE, // se queda en pantalla hasta pulsar un botón
 EDIT_NAME_MESSAGE, // editor de nombres: CLEAR en verde un momento (popUpTimer, messageHoldMs)
 ALL_TRACKS_MESSAGE // ALL TRACKS: pop-up con el parámetro editado; lo pinta drawAllTracks (tft.h)
 // poner aqui cosas como tipo de accion??
};

// Estructura para almacenar información de un archivo de audio
struct AudioFileEntry {
    char fileName[30];   // Nombre del archivo (25 caracteres + 3 para extensión + 1 punto + 1 nulo)
    uint32_t size;
    uint8_t channels; 
    bool valid;          // Indica si el entry es válido (false si el archivo ya no existe)
};

const uint8_t MAX_CHORD_TYPES = 35; //33; 
const uint8_t USE_STORED_VALUE = 255;
// Array para almacenar las entradas de audio (elimina fileNames)
#define MAX_SAMPLE_BANKS 8       // Número máximo de bancos de muestras
#define MAX_SAMPLES_PER_BANK 128  // Máximo de muestras por banco
char sampleBankName[MAX_SAMPLE_BANKS][8] =
{
    "KICK",
    "SNARE",
    "HAT",
    "RIMCLAP",
    "TOM",
    "LOOP",
    "TONAL",
    "LONG",
};
EXTMEM AudioFileEntry audioTable[MAX_SAMPLE_BANKS][MAX_SAMPLES_PER_BANK];

elapsedMillis cpuCheck;
elapsedMillis tftTimer;
elapsedMillis popUpTimer;
const uint16_t MESSAGE_HOLD_DEFAULT = 1000;
const uint16_t MESSAGE_HOLD_LONG = 3000;
uint16_t messageHoldMs = MESSAGE_HOLD_DEFAULT; // tiempo en pantalla del mensaje actual

// aviso en la cabecera (CPU, memoria...): lo pinta printHeader() mientras dura
const uint16_t HEADER_WARNING_MS = 4000;
char headerWarning[20] = "";
elapsedMillis headerWarningTimer;
#ifdef SD_PERF_STATS
uint16_t sdStallCount = 0; // lecturas de la SD atascadas desde el arranque (sdioReadStall, main.cpp); se ve en System Info
#endif

uint16_t pattContent[64]; // prueba del contenidos de los patterns
int16_t maxWav[MAX_SAMPLE_BANKS] = {0}; // Contador de muestras por banco
uint16_t contModLanes[MAX_TRACKS]; // para los P.Locks con 'Continue' pero sin modulación
// plocks de lanes THIS_PATTERN_LANE leídos con el track en mute: se aplican al quitar el mute
// (en el primer step sin plock en ese lane). Bit por lane en muteLanePending, valor en muteLaneVal
uint16_t muteLanePending[MAX_TRACKS];
uint8_t muteLaneVal[MAX_TRACKS][MAX_MOD_LANES];
// devices IS_RAW (sin vca): bit a 1 si su salida está cortada con mute__ (ver updateRawMute())
uint16_t rawMuted;
// pistas con una nota tocada en vivo (record(): ISO_MODE, MIDI): un RAW en mute se abre mientras tanto
uint16_t rawLiveHeld;
// mira si el device IS_RAW de la pista t tiene que estar cortado (mute sin fill ni nota en vivo); se llama
// solo cuando cambia algo de eso (definida en UI.h)
void updateRawMute(uint8_t t);
void stopSdOneShots(uint16_t tracks); // audioElements.h: para el SD SAMPLER en one shot (stop y mute)
int8_t trackOutCv[MAX_TRACKS];
#define DEBOUNCE_LIMIT 30
int cvMemory[6];
uint64_t selectedSteps;
uint16_t selectedTracks = 1;
uint16_t coreButtons;
int16_t uiSelect;
int16_t maxModEntry;
uint16_t updateMutes = 0;

uint8_t selMenu; // este es el parámetro o menu padre seleccionado
uint8_t selMenuController; // menu independiente para el controller
uint8_t selMenuControllerOld; // menu back para el controller
uint8_t selScene;
uint8_t selBank = 0;   // A, B, C, D
uint8_t selBankPatt; // selección del banco de patrones independiente de los bancos de sampler y de step ;-)
const int MAX_BUTTONS = BUTT_PREV;
bool buttonRef[MAX_BUTTONS + 1];
bool apply2All = false;
bool apply2AllTracks = false;
bool followPlayhead = true;
bool editContOpt = false; // s&h vs continuous mod
bool masterSelect = false;
bool specialUi; 
bool controlNeedsUpdate = true;
bool showDangerZone = false;

// pasar esto a un header en algun momento...
void setMenu(uint8_t newMenu, bool callBack);
void openDeviceOutMenu();
void routingEnter();
void routingTurn(uint8_t enc, int8_t amount);
void routingClick();
void routingPrevNext(int8_t dir);
void routingFollowTrack();
void routingAnswer(bool yes);
bool routingAskedAgain();
void displayRouting();
void drawRoutingHeader();
bool routingDeviceChosen();
void routingForgetDevice();
void initTrackLanes(uint8_t pat, uint8_t track);
void restoreLaneParams(/* uint8_t p, */ uint8_t t);
void restoreMasterLaneParams(/* uint8_t p */);
void fillFlags(uint8_t p, uint8_t t);
void fillMasterFlags(uint8_t p);
void applyModLanes(uint8_t p, uint8_t t, uint8_t s);
void applyContModLanes(uint8_t t);
void applyMasterModLanes(uint8_t p, uint8_t s);
void initLane(uint8_t lane, uint8_t pat_ = selPatt, uint8_t track = selTrack);
void initMasterLanes(uint8_t pat_);
void selectTrack(int8_t track);
uint8_t getActPatt(uint8_t track);
void getTrackContent(uint8_t t);
void setTrack(uint8_t t);

extern uint8_t firmwareVersion;
void setProject(uint8_t storedVersion = firmwareVersion);   // storedVersion: FIRM.VER del proyecto cargado
void applyMixerLevels();
void setScene(uint8_t newScene);
void updateScene(uint8_t param, uint8_t track = selTrack);
void printNoteToBuffer(char* buffer, uint8_t note, int8_t octShift = 0);   // octShift: osciladores transpuestos (LFO)
void handleNoteOn(midi::Channel channel, byte note, byte velocity);
bool performNote(uint8_t note_, uint8_t vel, bool onOff, bool chordIn); // UI.h: MIDI Perform
void handleNoteOff(midi::Channel channel, byte note, byte velocity);
void connectDevice(uint8_t track_);
void shiftMsg(uint8_t key, const char* item = nullptr);
void printFilledMsg(const char* what);
void flashDialogButton(bool yes);
void printDialogNotice(const char* msg);
void printAddDeviceNotice();
void drawDialogProgressBars(uint8_t itemPercent, uint8_t totalPercent);
void printProgressDialog(const char* title, const char* item, uint8_t itemPercent, uint8_t totalPercent, bool force = true);
int16_t getModEntry();
void findModEntry();
void swapChan(uint8_t t1, uint8_t t2);
void applyMixerParams(uint8_t track, bool onlyIfChanged = false);
void readCoreButt();
void drawParamLine(int16_t x, int16_t y, int16_t w, int16_t val, int16_t maxVal, uint16_t color, uint8_t mode, bool hasMod, int16_t modVal);
void drawParamBar(int16_t x, int16_t y, int16_t w, int16_t h, 
                  int16_t val, int16_t maxVal, uint16_t color, 
                  uint8_t mode = 0, uint8_t radius = 3, uint16_t track = 0);  // track 0: el gris de siempre
void autoTest();
void universalTester();
void mainEdit(uint8_t encId, int8_t rawAmount, int8_t amount, uint8_t menuId);
void printMicroNudgeMsg();
void deviceConstructor(uint8_t track_, bool isNew, bool fxIsNew);
#endif