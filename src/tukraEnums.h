#ifndef TUKRA_ENUMS_H
#define TUKRA_ENUMS_H 1
#include <Arduino.h>


enum masterReset // aka pattern reset
{
    MASTER_RESET_OFF,
    MASTER_RESET_ONCE,
    MASTER_RESET_ON
};

enum liveRecord
{
    LIVE_RECORD_OFF,
    LIVE_RECORD_ARM,
    LIVE_RECORD_ON
};

enum lameMode
{
    OFF_LANE,
    THIS_PATTERN_LANE,
    THIS_STEPS_LANE,
    LOW_RES_LANE,
    HIGH_RES_LANE,
};

enum masterMixerActive
{
    MASTER_MIXER_OFF,
    // a aprtir de aqui las salidas 7 y 8 estan ocupadas
    MASTER_MIXER_ON,
    // a aprtir de aqui las salidas 5 y 6 estan ocupadas también
    MASTER_MIXER_GROUP,
    MASTER_MIXER_SEND1,
    MASTER_MIXER_SEND2,
};

// Matriz de ruteo (sustituye a Mixer Mode). Buses con destino propio, en el orden de los buses del
// masterMixer (bus 0 master, 1 envío de reverb, 2 envío de delay, 3 grupo) y de ext.mixOuts:
enum routeBus : uint8_t { BUS_MIX, BUS_AUX1, BUS_AUX2, BUS_SUB, NUM_ROUTE_BUSES };

enum parameters // esto es para el motor de modulacion, FALTAN MUCHOS PARÁMETROS:
{
// track & pattern level
    EUCL_NUM_PARAM,
    EUCL_ROT_PARAM,
    PLAY_MODE_PARAM,
    SIZE_PARAM,
    CLOCK_DIV_PARAM,
// device level
    DEV_1_PARAM,
    DEV_2_PARAM,
    DEV_3_PARAM,
    DEV_4_PARAM,
    DEV_5_PARAM,
    DEV_6_PARAM,
    DEV_7_PARAM,
    DEV_8_PARAM,

    DEV_FX_1_PARAM, 
    DEV_FX_2_PARAM, 
    DEV_FX_3_PARAM, 
    DEV_FX_4_PARAM, 

    MIXER_VOL_PARAM,
    MIXER_PAN_PARAM,
    MIXER_SEND1_PARAM,
    MIXER_SEND2_PARAM,
// track & project level:
    SLIDE_TIME_PARAM,
// lfo params........
    LFO_FREQUENCY_PARAM,
    LFO_WAVEFORM_PARAM,
    LFO_AMPLITUDE_PARAM,
    LFO_OFFSET_PARAM,
    LFO_PHASE_PARAM,
// repeats
    REPEATS_BYPASS_PARAM,
    REPEATS_REPEATS_PARAM,
    REPEATS_LENGTH_PARAM,
    REPEATS_NO_MICROSTEPS_PARAM,
    REPEATS_LENGTH_OFFSET_PARAM,
    REPEATS_VEL_OFFSET_PARAM,
    REPEATS_NOTE_OFFSET_PARAM,
// lfo params........
    LFO_RANGE_PARAM,
    LFO_RESET_PARAM,
// arp
// monitor
// etc...
    CV_REC_PARAM = 58, 
// project level:
    PROJECT_TEMPO_PARAM = LFO_PHASE_PARAM + 33,
    SHUFFLE_AMOUNT_PARAM,
    PROJECT_KEY_PARAM,
    PROJECT_SCALE_PARAM,
    
// fx params..........
    REVERB_TIME_PL,
    REVERB_PREDELAY_PL,
    REVERB_LP_PL,
    DELAY_TO_REVERB_PL,

    DELAY_TIME_PL,
    DELAY_FEEDBACK_PL,
    DELAY_HP_PL,
    DELAY_LP_PL,

    LINK_SCENE_PARAM,
    
// note level params, aqui porque no se si le voy a poner mod y mas...
    NOTE_PARAM = DELAY_LP_PL + 33,
    VELOCITY_PARAM,
    LENGTH_PARAM,
    

    NO_PARAM = 255
};

enum trkScn
{
    TRKSCN_DEV_1,
    TRKSCN_DEV_2,
    TRKSCN_DEV_3,
    TRKSCN_DEV_4,
    TRKSCN_DEV_5,
    TRKSCN_DEV_6,
    TRKSCN_DEV_7,
    TRKSCN_DEV_8,
    
    TRKSCN_DEV_FX_1,
    TRKSCN_DEV_FX_2,
    TRKSCN_DEV_FX_3,
    TRKSCN_DEV_FX_4,
// mixer
    TRKSCN_MIX_VOL,
    TRKSCN_MIX_PAN,
    TRKSCN_MIX_FX1,
    TRKSCN_MIX_FX2,
    TRKSCN_SLIDE_TIME,
// lfo
    TRKSCN_LFO_FREQ,
    TRKSCN_LFO_WAVE,
    TRKSCN_LFO_AMP,
    TRKSCN_LFO_OFFSET,
    TRKSCN_LFO_PHASE,

    TRKSCN_LFO_RANGE,
    TRKSCN_LFO_RESET,

    // TRKSCN_SCENE = 127,
    
};


PROGMEM // para usar con trkScn como 'trckScn[track][parTrkScn[param]]'
const uint8_t parTrkScn[] =
{
// track & pattern level
    31, // EUCL_NUM_PARAM,
    31, // EUCL_ROT_PARAM,
    31, // PLAY_MODE_PARAM,
    31, // SIZE_PARAM,
    31, // CLOCK_DIV_PARAM,
// device level
    TRKSCN_DEV_1, // DEV_1_PARAM,
    TRKSCN_DEV_2, // DEV_2_PARAM,
    TRKSCN_DEV_3, // DEV_3_PARAM,
    TRKSCN_DEV_4, // DEV_4_PARAM,
    TRKSCN_DEV_5, // DEV_5_PARAM,
    TRKSCN_DEV_6, // DEV_6_PARAM,
    TRKSCN_DEV_7, // DEV_7_PARAM,
    TRKSCN_DEV_8,// DEV_8_PARAM,
// device fx
    TRKSCN_DEV_FX_1, // DEV_FX_1_PARAM, 
    TRKSCN_DEV_FX_2, // DEV_FX_2_PARAM, 
    TRKSCN_DEV_FX_3, // DEV_FX_3_PARAM, 
    TRKSCN_DEV_FX_4, // DEV_FX_4_PARAM, 
// mixer
    TRKSCN_MIX_VOL, // MIXER_VOL_PARAM
    TRKSCN_MIX_PAN, // MIXER_PAN_PARAM
    TRKSCN_MIX_FX1, // MIXER_SEND1_PARAM
    TRKSCN_MIX_FX2, // MIXER_SEND2_PARAM
// track & project level:
    TRKSCN_SLIDE_TIME, // SLIDE_TIME_PARAM,
// lfo params........
    TRKSCN_LFO_FREQ, // LFO_FREQUENCY_PARAM
    TRKSCN_LFO_WAVE, // LFO_WAVEFORM_PARAM
    TRKSCN_LFO_AMP, // LFO_AMPLITUDE_PARAM
    TRKSCN_LFO_OFFSET, // LFO_OFFSET_PARAM
    TRKSCN_LFO_PHASE, // LFO_PHASE_PARAM
// repeats
    31, // REPEATS_BYPASS_PARAM,
    31, // REPEATS_REPEATS_PARAM,
    31, // REPEATS_LENGTH_PARAM,
    31, // REPEATS_NO_MICROSTEPS_PARAM,
    31, // REPEATS_LENGTH_OFFSET_PARAM,
    31, // REPEATS_VEL_OFFSET_PARAM,
    31, // REPEATS_NOTE_OFFSET_PARAM,
// lfo params........
    TRKSCN_LFO_RANGE, // LFO_RANGE_PARAM
    TRKSCN_LFO_RESET, // LFO_RESET_PARAM
// arp
// monitor
// etc...
};

// para gestionar acciones complejas como el track source 
// y en realidad el clear trigger y tal
enum trackActivity
{
    ACT_QUIET,
    ACT_NOTE_ON_TRIGG,
    ACT_NOTE_ON_GATE,
    ACT_NOTE_OFF,
    ACT_NOTE_OFF_NOTE_ON_TRIGG,
    ACT_NOTE_OFF_NOTE_ON_GATE,
};

enum partPlayModes
{
    PART_PLAY_LOOP,
    PART_PLAY_LOOP_LAST,
    PART_PLAY_NEXT,
    PART_PLAY_STOP,
};

enum mainMenuID
{
    ROOT_MENU, // ??
    CONFIG_MENU,
        GLOBAL_MENU,
            OPTIONS,
                LOAD_LAST_PROJECT,
                SYNCH_MUTES,
                FOLLOW_ON_TRACK_CHANGE,
                CHECK_SAMPLES_FOLDER,
                MIDI_TRS_THRU,
                MIDI_PERFORM,
                MIDI_PERFORM_EDIT,
                CHORDS_MIDI_CHANNEL,
                CHORDS_LIVE_OFFSET,
                CONTROLLER_LED_BRIGHTNESS,
                ACCIDENTALS_DISPLAY,
                CPU_OVERCLOCK,
                QUANTIZE_RECORD_TO_GRID,
                EUCLID_DEFAULT,
                UI_THEME,
                SAVE_OPTIONS,
            SAMPLE_LIBRARY,    
                SAMPLES_ON_MICROSD,
                IMPORT_SAMPLES, // usb
                UPDATE_SAMPLES, // sd
                ADD_SAMPLES_USB, 
            MAKE_BACKUP,
            RESTORE_BACKUP,
            COMPUTER_LINK,
            FIRMWARE_VERSION,
            AUDIO_USAGE,
            MIDI_MONITOR,
        TEST_AND_CALIBRATION,
            CV_OUT_CALIBRATION,
            CV_IN_CALIBRATION,
            CV_IN_CALIBRATION_2,
            SCALE_EDITOR,
            SCALE_EDITOR_2,  // para la escala secundaria
            GLOBAL_PITCH,
            SD_CARD_TESTER,
            SD_CARD_TESTER_2,
            MIDI_THING_CONFIGURATOR,
            AUTOTEST_MENU,
        
    PROJECT_MENU,

        LOAD_PROJECT,
        SAVE_PROJECT,
        CLEAR_PROJECT,
        LOAD_TEMPLATE,
        ERASE_PROJECT,
        PROJECT_NAME,
        CHORDS_TRACK,
        SEQUENCER_MENU,
            PATTERN_SELECT_MENU,
            PART_SELECT_MENU, // edit!
            PART_PLAY_MODE,
            PART_SELECT_MENU_NO_EDIT,
            LINK_TO_SCENE,
        
        PROJECT_KEY,
        PROJECT_SCALE,
        CHORDS_MODE, // sistema para generar acordes
        PROJECT_SCALE_2, // escala auxiliar
        PROJECT_CONFIG,
        SLIDE_MODE,
        EUCLID_MODE,
        DELAY_MODE,
        DELAY_CONTROL_MODE,
        REVERB_MODE,
        INVERT_FX_PAN,
        
    SCENE_MENU,
        SCENE_NUMBER,
        COPY_TO_ALL_SCENES, // copy scene to all scenes
        COPY_TRACK_TO_ALL_SCENES, // copy track to all scenes
        LINK_SCENE_TO_PATTERN,
    TEMPO_MENU,
        PROJECT_TEMPO,
        TAP_TEMPO,
        SHUFFLE_AMOUNT,
        TEMPO_X, // UNIFICADOR DE HALF Y DOUBLE TEMPO...
        SHUFFLED_TRACKS,
        HALF_TEMPO,
        DOUBLE_TEMPO,
    TEMPO_CONFIG_MENU,
        CLOCK_IN_SET,
        CLOCK_OUT_SET,
        RESET_IN_SET,
        RESET_OUT_SET,
    TRACK_MENU,// track level settings & variables
        EUCLIDEAN,
        ROTATION,
        PLAY_MODE,
        SIZE,
        CLOCK_DIV,
        // pattern level
        MASTER_RESET,
        FILL_TRACK,
        FILL_PATTERN,
        REPEATS_MENU,
            REPEATS_BYPASS,
            REPEATS_REPEATS,
            REPEATS_LENGTH,
            REPEATS_NO_MICROSTEPS,
            REPEATS_LENGTH_OFFSET,
            REPEATS_VEL_OFFSET,
            REPEATS_NOTE_OFFSET,
        MUTE_MENU,
        SOLO_MENU,
        FILL_MENU,
        FREEZE_TRACK,
    ISO_MODE,
    STEP_MENU_JON,
    STEP_MENU,
        // step level variables
        TRIPLETS,
        STEP_ON,
        STEP_CHANCE,
        NOTE,
            NOTE_PROB,
            NOTE_RANGE,
        LENGTH,
            LENGTH_PROB,
            LENGTH_RANGE,
        VELOCITY,
            VEL_PROB,
            VEL_RANGE,
        SLIDE_ON,
        SLIDE_CHANCE,
        ROLL_ON,
        ROLL_CHANCE,

        MICRO_GRID,
        DEF_ROLL,
    TRACK_CONFIG_MENU,
        // project level variables
        DEVICE_SETTINGS,
            DEVICE_ADD,
            DEVICE_OUT,
            SAMPLE_LOADER,
                SAMPLES_ON_MICROSD_2,
            META_PRESET_LOAD, // DEVICE CONFIG > Meta Preset (metadevice)
            META_FX_PRESET_LOAD, // DEVICE CONFIG > Meta FX Preset (metadevice as FX)
            WAVETABLE_LOAD, // DEVICE CONFIG > Wavetable (WAVETABLE device)
            LOAD_DEVICE,
                LOAD_DEVICE_2,
            SAVE_DEVICE,
                DEVICE_NAME,
            DEVICE_FX_ADD,
        SLIDE_TIME,
        TRACK_GAIN,
        FOLLOW_PROJECT_SCALE,
        CONNECT_TO_MIDI,
        CONNECT_TO_TRIGGER,
        MONITOR_MENU,
        TRACK_SOURCE,
        TRACK_SOURCE_INDEX,
        TRACK_MONITOR_MODE,
        TRACK_MONITOR,
        MOVE_TRACK,
        DUPLICATE_TRACK,

    LFO_MENU,
        LFO_FREQUENCY,
        LFO_WAVEFORM,
        LFO_AMPLITUDE,
        LFO_OFFSET,
        LFO_PHASE,
        LFO_RANGE,
        LFO_RESET,
        LFO_ARP_MODE, // BYPASS
        LFO_TO_NOTE,
        LFO_TO_NOTE_INTERVAL,
        LFO_TO_VELOCITY,
        LFO_TO_LENGTH,
    MACRO_MENU,
    MOD_MENU,
        MOD_PARAM,
        MOD_SOURCE,
        MOD_SOURCE_INDEX,
        MOD_AMOUNT,
    MOD_LIST,
   
    MOD_LANE_LIST,
    SET_MOD_LANE_VAL, 
        MOD_LANE_NUMBER,
        MOD_LANE_TYPE,
        MOD_LANE_PARAM,
        MOD_LANE_VAL,
        MOD_LANE_CLEAR,
        MOD_LANE_CLEAR_THIS_PATT,
        MOD_LANE_CLEAR_ALL_PATT,

    MIXER_MENU,
    MIXER_CONFIG,
        ENABLE_MIXER,
        ENABLE_COMP,
        ENABLE_LIMITER,
        LIMITER_GAIN,

    FX_SEND_MENU,
        
        COMP_THRESHOLD,
        COMP_RATIO,
        COMP_ATTACK,
        COMP_DECAY,
        COMP_MIX,       // wet/dry (compresión paralela), solo en la página del master
        COMP_SC,        // sidechain: pista que dispara el compresor, solo en la página del master
        COMP_MAKEUP,    // make up: AUTO o 0-24 dB, solo en la página del master
        COMP_SC_HP,     // HP del detector del compresor (sidechain o el propio master), solo en la página del master
        
        REVERB_TIME,
        REVERB_PREDELAY,
        REVERB_LP,
        DELAY_TO_REVERB,

        DELAY_TIME,
        DELAY_FEEDBACK,
        DELAY_HP,
        DELAY_LP,
    DEVICE_MENU,
    TUNER_MENU, // al final: los ids de antes se guardan en los proyectos y no deben moverse
    SCOPE_MENU,
    ROUTING_MATRIX, // matriz de ruteo: sustituye a Gate Out, Device Out y Mixer Mode
    ALL_TRACKS_VIEW, // segunda página de TRACK: matriz de LEDs con las notas de los 16 tracks

    DUMB_MENU = 255
};
static_assert(SCOPE_MENU < DUMB_MENU, "los ids de menu caben en uint8_t");

#define SOURCE_CV_1_ 32 
#define SOURCE_CV_6_ 37 

enum trackSource
{
    SOURCE_TRACK_1,
    SOURCE_TRACK_16 = SOURCE_TRACK_1 + 15,
    SOURCE_MIDI_1,
    SOURCE_MIDI_16 = SOURCE_MIDI_1 + 15,
    // nuevos track sources:
    SOURCE_LFO_1,
    SOURCE_LFO_16 = SOURCE_LFO_1 + 15,
    SOURCE_NOTE_1,
    SOURCE_NOTE_16 = SOURCE_NOTE_1 + 15,
    SOURCE_VELOCITY_1,
    SOURCE_VELOCITY_16 = SOURCE_VELOCITY_1 + 15,

    SOURCE_CV_1,
    SOURCE_CV_6 = SOURCE_CV_1 + 5,

    SOURCE_TRACKOUT_1,
    SOURCE_TRACKOUT_16 = SOURCE_TRACKOUT_1 + 15,
    SOURCE_CONTROLLER_ENC_1,
    SOURCE_CONTROLLER_ENC_4 = SOURCE_CONTROLLER_ENC_1 + 3,
    SOURCE_MIDI_CC_0,
    SOURCE_MIDI_CC_127 = SOURCE_MIDI_CC_0 + 127,
};

enum fxParams
{
    REVERB_TIME_PARAM,
    REVERB_PREDELAY_PARAM,
    REVERB_LP_PARAM,
    DELAY_TO_REVERB_PARAM,
    DELAY_TIME_PARAM,
    DELAY_FEEDBACK_PARAM,
    DELAY_HP_PARAM,
    DELAY_LP_PARAM,
};

const int MAX_FX_PARAMS = DELAY_LP_PARAM + 1;

enum controls
{
    // controller buttons
        BUTT_SHIFT,     
        BUTT_TRACK_SELECT,                      // release!
        BUTT_PATTERN,                           // release!
        BUTT_STEP,                              // release!
        BUTT_FILL,      // FILL                 // release!     
        BUTT_REC,       // REC
        BUTT_MUTE,      //                      // release!
        BUTT_BANK_A,    //                      // release!
        BUTT_BANK_B,    //                      // release!
        BUTT_BANK_C,    //                      // release!
        BUTT_BANK_D,    //                      // release!
        BUTT_SELECT,                            // release???
        BUTT_GRID_1,    // RANDOM LAYER         // release!
        BUTT_GRID_2,    // RANGE LAYER          // release!
        BUTT_GRID_3,    // REPEATS              // release!
        BUTT_GRID_4,    // CLOCK DIV            // release!
        BUTT_GRID_5,    // TRIPLETS             // release!
        BUTT_GRID_6,    // SLIDE                // release!
        BUTT_GRID_7,    // ROLL                 // release!
        BUTT_GRID_8,    // MICROGIRD            // release!
        BUTT_GRID_9,    // FORCE TRIPLETS       // release!
        BUTT_GRID_10,   // FREEZE               // release!
        BUTT_GRID_11,   // FILL TRACK           // release!
        BUTT_GRID_12,   // FILL PATTERN         // release!
        BUTT_GRID_13,   // PART SELECT          // release!
        BUTT_GRID_14,   // EDIT PART            // release!
        BUTT_GRID_15,   // SUSTAIN              // release!
        BUTT_GRID_16,   // CHORD TRACK          // release!
    // controller encoders
        ENC_NOTE,       // EUCLIDEAN  
        ENC_LENGTH,     // SIZE
        ENC_VELOCITY,   // ROTATE
        ENC_CHANCE,     // PLAY_MODE
    // core buttons
        BUTT_TEMPO,     
        BUTT_GLOBAL,    
        BUTT_PROJECT,
        BUTT_TRACK,     
        BUTT_PLAY,
        BUTT_SCENE, 
        BUTT_LFO, 
        BUTT_MOD, 
    // controller encoders
        ENC_CORE_4,
        ENC_CORE_3,
        ENC_VALUE ,
        ENC_SELECT,

        BUTT_MIXER,
        BUTT_DEVICE,
        BUTT_NEXT,
        BUTT_PREV, // = 47,

    // set de mensajes para el super calibrador (supercalifragilístico)
    // ENTRAR EN MODO DE CALIBRADO AUTOMÁTICO:
        ENTER_AUTO_CALIBRATION,
    // PONER LAS SALIDAS DE CV A UN VOLTAJE:
    // DATA BYTE: VOLTAJE (DE -10V A 10V)
        SET_VOLTAGE_CVOUT_1,
        SET_VOLTAGE_CVOUT_2,
        SET_VOLTAGE_CVOUT_3,
        SET_VOLTAGE_CVOUT_4,
        SET_VOLTAGE_CVOUT_5,
        SET_VOLTAGE_CVOUT_6,
        SET_VOLTAGE_CVOUT_7,
        SET_VOLTAGE_CVOUT_8,
    // MODIFICAR EL PUNTO DE CALIBRADO DE 0V
    // el data type indica cuantos unidades debemos subir o bajar ese punto de calibrado:
        SET_CALIB_0V_OUT_1,
        SET_CALIB_0V_OUT_2,
        SET_CALIB_0V_OUT_3,
        SET_CALIB_0V_OUT_4,
        SET_CALIB_0V_OUT_5,
        SET_CALIB_0V_OUT_6,
        SET_CALIB_0V_OUT_7,
        SET_CALIB_0V_OUT_8,
    // MODIFICAR EL PUNTO DE CALIBRADO DE +5V 
    // DATA BYTE = 0 -> DOWN
    // DATA BYTE = 1 -> UP
        SET_CALIB_5V_OUT_1,
        SET_CALIB_5V_OUT_2,
        SET_CALIB_5V_OUT_3,
        SET_CALIB_5V_OUT_4,
        SET_CALIB_5V_OUT_5,
        SET_CALIB_5V_OUT_6,
        SET_CALIB_5V_OUT_7,
        SET_CALIB_5V_OUT_8,
    // MANDAR GATES ON
    // DATA BYTE: CANAL, DE 0 A 7
        SET_GATE_ON,
    // MANDAR GATES OFF
    // DATA BYTE: CANAL, DE 0 A 7
        SET_GATE_OFF,

    // estos mensajes iniciarían un 'autotest' en el ARK
    // al finalizar retornará un mensaje con la misma 'etiqueta'
    // DATA BYTE: 0 -> FALLO, 1 -> CORRECTO
    // AUTOTEST DE MIDI TRS
        MIDI_TRS_TEST,
    // CLOCK AUTOTEST
        CLOCK_TEST,
    // RESET AUTOTEST
        RESET_TEST,
    // calibrar entradas de cv (deben tener 0 v o tierra...)
        CALIBRATE_CV_INPUTS,
    // requerir lectura de cv input
        REQUEST_READ_CV_IN_A,
        REQUEST_READ_CV_IN_F = REQUEST_READ_CV_IN_A + 5,
    // salva en la eeprom los valores calibrados (cv in y cv out)
    // y sale del modo test:
        SAVE_EEPROM,
        RESET_OUT_CALIB_SETTINGS = 86,
        TEST_MICRO_SD = 87,
        CHECK_SAMPLES = 88,

        I_AM_UNIVERSAL_TESTER = 125, 
        LED_BRIGHTNESS = 126,
        HELLO_WORLD = 127
};

enum coreLeds
{
    BUTT_PREV_G,
    BUTT_PREV_R,
    BUTT_NEXT_G,
    BUTT_NEXT_R,
    BUTT_DEVICE_G,
    BUTT_DEVICE_R,
    BUTT_MIXER_R,
    BUTT_MIXER_G,
    BUTT_SCENE_G, 
    BUTT_SCENE_R, 
    BUTT_TRACK_G, 
    BUTT_TRACK_R, 
    BUTT_MOD_G, 
    BUTT_MOD_R, 
    BUTT_LFO_R, 
    BUTT_LFO_G, 
    BUTT_PLAY_R,
    BUTT_TEMPO_R, 
    BUTT_PROJECT_R,
    BUTT_GLOBAL_R, 
    BUTT_PLAY_G,
    BUTT_TEMPO_G, 
    BUTT_PROJECT_G,
    BUTT_GLOBAL_G, 
};


enum clockSources
{
    CLOCK_EXTERNAL, // clock in modular de tukra
    CLOCK_INTERNAL,
    CLOCK_MIDI_TRS,
    CLOCK_MIDI_USB_DEV,
    CLOCK_MIDI_USB_HOST,
    CLOCK_UNDEF
};

enum playIng
{
    SEQ_STOP,
    SEQ_PLAY,
    SEQ_PAUSE,
};

enum resetSettings
{
    GATE_ON_PLAY,
    GATE_ON_STOP,
    // los dos siguientes podrían intercambiarse
    RESET_PATTERN,
    RESET_ONCE,
    RESET_CLOCK_DIVIDED
};

enum LFO_REST_MODES
{
    LFO_RESET_FREE, // como era hasta ahora
    LFO_RESET_ONCE, // al cambiar de patrón
    LFO_RESET_PATTERN, // con el master track
    LFO_RESET_TRACK, // con el size de su pista
    LFO_RESET_STEP, // con cada step activo
};

enum todoList
{
    TODO_NOTHING,
    TODO_SAMPLE_RATE,
    TODO_HALF_TEMPO,
    TODO_DOUBLE_TEMPO,
    TODO_SHUFFLED_TRACKS,
    TODO_LFO_1_FRQ,
    TODO_LFO_16_FRQ = TODO_LFO_1_FRQ + 15,
    TODO_LFO_1_RNG, // range
    TODO_LFO_16_RNG = TODO_LFO_1_RNG + 15,
    TODO_LFO_1_PHS,
    TODO_LFO_16_PHS = TODO_LFO_1_PHS + 15,
    TODO_LFO_1_WAV,
    TODO_LFO_16_WAV = TODO_LFO_1_WAV + 15,
};

int todoList;
const byte DISPLAY_OFFSET = 17; 

enum chance 
{
    // 8 capas de probabilidad
    PROB_12,
    PROB_25,
    PROB_37,
    PROB_50,
    PROB_62,
    PROB_75,
    PROB_87,
    PROB_100, // <- DEFAULT VALUE!!
    
    // capas estructurales
    STRCT_LAST_1_2,
    
    STRCT_FIRST_15_16 = STRCT_LAST_1_2 + 76,

    CHOKE_1,
    CHOKE_2,
    CHOKE_3,
    CHOKE_4,
    CHOKE_5,
    CHOKE_6,
    CHOKE_7,
    CHOKE_8,
    CHOKE_9,
    CHOKE_10,
    CHOKE_11,
    CHOKE_12,
    CHOKE_13,
    CHOKE_14,
    CHOKE_15,
    CHOKE_16,
    // OTRO TIPO DE CHANCE CONDICIONAL...¿?
};

enum BackUpType {
        BACKUP_STEP,
        BACKUP_TRACK,
        BACKUP_PATTERN,
        BACKUP_CHANNEL,
        BACKUP_SCENE,
        BACKUP_PART,
        BACKUP_PROJECT,
        BACKUP_OUTPUTS, 
        BACKUP_SCENE_ALL_TRACKS,
        BACKUP_MASTER_TRACK
    };

enum chordType
{
    CHORD_AUTO_3,
    CHORD_AUTO_4,
    CHORD_MAJ,
    //...
};

struct Chord {
    const char* shortName;  // "Maj7"
    const char* longName;   // "Major 7th"
    const uint8_t notes[6]; // {0, 4, 7, 11, 0xFF}
    const uint8_t noteCount;
};

PROGMEM
const Chord chordList[] = {
    {"Auto 3",   "Auto 3 voic",         {0},                3},
    {"Auto 4",   "Auto 4 vcs",          {0},                4},
    {"major",    "Major",               {0, 4, 7},          3},
    {"maj7",     "Major 7th",           {0, 4, 7, 11},      4},
    {"7",        "Dom 7th",        {0, 4, 7, 10},      4},
    {"minor",    "Minor",               {0, 3, 7},          3}, 
    {"m7",       "Minor 7th",           {0, 3, 7, 10},      4},
    {"m maj7",   "Min Maj 7th",         {0, 3, 7, 11},      4},
    {"dim",      "Diminished",          {0, 3, 6},          3},
    {"m7b5",     "Half-Dmnshd",         {0, 3, 6, 10},      4},
    {"dim7",     "Dim 7th",             {0, 3, 6, 9},       4},
    {"sus2",     "Sus 2nd",             {0, 2, 7},          3},
    {"7sus2",    "Dom 7 sus2",        {0, 2, 7, 10},      4},
    {"sus4",     "Sus 4th",             {0, 5, 7},          3},
    {"7sus4",    "Dom 7 sus4",        {0, 5, 7, 10},      4},
    {"aug",      "Augmented",           {0, 4, 8},          3},
    {"aug maj7", "Aug Maj 7th",         {0, 4, 8, 11},      4},
    {"aug7",     "Aug 7th",             {0, 4, 8, 10},      4},
    {"5",        "Power Chord",         {0, 7},             2},
    {"add9",     "Maj Add 9th",         {0, 4, 7, 14},      4},
    {"m add9",   "Min Add 9th",         {0, 3, 7, 14},      4},
    {"6",        "Major 6th",           {0, 4, 7, 9},       4},
    {"m6",       "Minor 6th",           {0, 3, 7, 9},       4},
    {"mb6",      "Minor b6th",          {0, 3, 7, 8},       4},
    // 5 notas
    {"maj9",     "Major 9th",           {0, 4, 11, 14, 7},  5}, 
    {"9",        "Dom 9th",             {0, 4, 10, 14, 7},  5},
    {"m9",       "Minor 9th",           {0, 3, 10, 14, 7},  5},
    {"7b9",      "Dom 7th b9",        {0, 4, 10, 13, 7},  5}, // quitar?
    {"7#9",      "Dom 7th #9",        {0, 4, 10, 15, 7},  5},
    {"7(b13)",   "Dom 7th b13",         {0, 4, 10, 20, 7},  5},
    {"6/9",      "Maj 6th 9th",         {0, 4, 9, 14, 7},   5},
    // 6 notas
    {"maj11",    "Major 11th",          {0, 11, 14, 17, 4, 7},    6},
    {"maj9#11",  "Maj 9th #11",       {0, 11, 14, 18, 4, 7},    6},
    {"m11",      "Minor 11th",          {0, 10, 14, 17, 3, 7},    6},
    // fundamental y terceras:
    {"root",     "Root",                {0, 0, 0, 0, 0, 0},    1},
    {"oct",      "Octave",              {0, 12, 0, 0, 0, 0},    2},
    // {"3rd",      "3rd",                 {0, 4, 0, 0, 0, 0},    2},
    // {"11th",     "11th",                {0, 10, 14, 17, 3, 7},    2},
};
#endif