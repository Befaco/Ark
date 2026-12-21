#ifndef eeprom_manager_h
#define eeprom_manager_h 1

#include <EEPROM.h>

// ─────────────────────────────────────────────────────────────────────────────
// EEPROM memory map
//
//  0x00 (0)  : secNumber        (4 bytes) — magic number, confirms EEPROM is initialized
//  0x04 (4)  : data block start (ADDRESS_INIT)
//              ...variables...
//              checksum         (1 byte, at end of data block)
//  0x40 (64) : lastProject      (1 byte)
//  0x44 (68) : versionMagic     (4 bytes) — confirms version system is present
//  0x48 (72) : storedFwVersion  (1 byte)  — firmware version that last saved this EEPROM
//  0x4C (76) : uiTheme          (1 byte)  — fuera del bloque para no mover la calibración (desde la 103)
//  0x4D (77) : euclDefaultMask  (1 byte)  — euclidiano de los proyectos nuevos: 1 = Mask; otro valor = Normal (desde la 106)
//  0x4E (78) : midiEdit         (1 byte)  — GLOBAL CONFIG > MIDI Edit (PerformEdit); fuera de rango (0xFF virgen) = NOTE
//  Los ajustes fuera del bloque se inicializan por versión de firmware: ver migrateEeprom()
// ─────────────────────────────────────────────────────────────────────────────

// Magic numbers
const uint32_t secNumber            = 0x123ABCDE;
const uint32_t VERSION_MAGIC_NUMBER = 0xFEED0161;

// Addresses
const uint32_t ADDRESS_INIT               = sizeof(secNumber); // 4
const uint32_t LAST_SAVED_PROJECT_ADDRESS = 64;
const uint32_t VERSION_MAGIC_ADDRESS      = 68;
const uint32_t FIRMWARE_VERSION_ADDRESS   = 72;
const uint32_t UI_THEME_ADDRESS           = 76;
const uint32_t EUCL_DEFAULT_ADDRESS       = 77;
const uint32_t MIDI_EDIT_ADDRESS          = 78;

// ─────────────────────────────────────────────────────────────────────────────
// Variables globales — valores por defecto
// ─────────────────────────────────────────────────────────────────────────────

int16_t calibZero[8]     = {38,     38,     38,     38,     38,     38,     38,     38    };
int16_t calibPlusFive[8] = {-17100, -17100, -17100, -17100, -17100, -17100, -17100, -17100};
int16_t cvInOffset[6] = {0, 0, 0, 0, 0, 0};

int newSampleRate = 44100;

bool    globalEdit        = false;

bool    quantizeRecord    = true;  // cuantizar grabación al grid (sustituye a loadLastProject, que ya no se usaba)
// GLOBAL CONFIG > MIDI Perform: puerto y canal del teclado maestro (ver performNote, UI.h). 0 = OFF; 1-48 = puerto
// (enum MidiPort: TRS, HOST, DEV) x 16 + canal. Ocupa el byte del antiguo useMidiToEdit (bool sin uso, a 1 en las
// unidades de la 108 y anteriores: ver migrateEeprom)
uint8_t midiPerform       = 0;
const uint8_t MIDI_PERFORM_MAX = 48;
// GLOBAL CONFIG > MIDI Edit: qué escriben las notas de MIDI Perform en los steps seleccionados (MIDI_EDIT_ADDRESS)
enum PerformEdit : uint8_t { PERFORM_EDIT_OFF, PERFORM_EDIT_NOTE, PERFORM_EDIT_VEL };
uint8_t midiEdit          = PERFORM_EDIT_NOTE;
// GLOBAL CONFIG > Track Follow: al cambiar de track, el grid vuelve al banco A y sigue al play head (como siempre).
// OFF: se queda en el banco que se estaba editando. Ocupa el byte del antiguo compactAudioArray (sin uso, a 1 en
// todas las unidades: ON sin migración)
bool    followOnTrackChange = true;
bool    midiThru          = false;
bool    synchMutes         = false;
int8_t  ledBright         = 64;
uint8_t lastProject       = 0;
uint8_t accidentalMode    = 0;
// GLOBAL CONFIG > Chords MIDI In: 1-16 = canal en cualquier puerto (lo de siempre); 17-80 = puerto (enum MidiPort,
// MIDI file incluido) x 16 + canal. Ver chordInMatch (scales.h)
uint8_t chordsMidiChannel = 1;
const uint8_t CHORDS_MIDI_IN_MAX = 80;   // 16 + 4 puertos (TRS, HOST, DEV, MIDI file) x 16; comprobado en scales.h
int8_t  chordsLiveOffset  = 4;

uint8_t  cpuMode = 1;
uint8_t  uiTheme = 0;
bool     uiBold = true;  // textos en negrita; el bit 7 del byte del tema a 1 = sin negrita (a 0, negrita: así un byte sin ese bit da negrita). Por defecto, Classic en negrita
bool     euclDefaultMask = true;  // GLOBAL CONFIG > Euclidean: modo del euclidiano en los proyectos nuevos (prj.fv bit 6)
uint8_t reverbType = 1;
enum reverbType_
{
    REVERB_SC,
    REVERB_PLATE,
    REVERB_FDN,     // en prj.fv: bits 3 y 4 a la vez
    REVERB_OFF
};



// Declaración adelantada
// Tono de una confirmación: las críticas destruyen datos o cortan el audio, las del test solo guían
enum DialogLevel : uint8_t { DIALOG_CALM, DIALOG_CRITICAL, DIALOG_TEST, DIALOG_LINK };
void printMsg(const char *msg, bool yesNo, bool updateBefore = false, DialogLevel level = DIALOG_CALM);

// ─────────────────────────────────────────────────────────────────────────────
// EepromItem — descriptor de variable para lectura/escritura genérica
// ─────────────────────────────────────────────────────────────────────────────
struct EepromItem {
    void*  data;
    size_t size;
};

// ─────────────────────────────────────────────────────────────────────────────
// Layout de EEPROM
// ⚠️ NO reordenar elementos — el orden define el layout físico en EEPROM
// ⚠️ Para añadir variables nuevas, añadir SIEMPRE al final
// ─────────────────────────────────────────────────────────────────────────────

static EepromItem eepromItems[] = {
    {&quantizeRecord,    sizeof(quantizeRecord)},     // antes loadLastProject (mismo tamaño y default)
    {&midiPerform,       sizeof(midiPerform)},       // antes useMidiToEdit (bool sin uso, mismo tamaño)
    {&followOnTrackChange, sizeof(followOnTrackChange)}, // antes compactAudioArray (sin uso, mismo tamaño y default)
    {&midiThru,          sizeof(midiThru)},
    {&ledBright,         sizeof(ledBright)},
    {&calibZero,         sizeof(calibZero)},
    {&calibPlusFive,     sizeof(calibPlusFive)},
    {&accidentalMode,    sizeof(accidentalMode)},
    {&chordsMidiChannel, sizeof(chordsMidiChannel)},
    {&chordsLiveOffset,  sizeof(chordsLiveOffset)},
    {&synchMutes,        sizeof(synchMutes)},
    {&cvInOffset,        sizeof(cvInOffset)},
    {&newSampleRate,     sizeof(newSampleRate)},
    {&cpuMode,           sizeof(cpuMode)},
};

// ─────────────────────────────────────────────────────────────────────────────
// Funciones genéricas internas de carga / guardado
// ─────────────────────────────────────────────────────────────────────────────
FLASHMEM
bool loadEepromItems(EepromItem* items, size_t count)
{
    // 1) Primero solo se calcula el checksum: las globales no se tocan si falla.
    uint32_t address = ADDRESS_INIT;
    uint8_t  calculatedChecksum = 0;
    for (size_t i = 0; i < count; i++)
        for (size_t j = 0; j < items[i].size; j++)
            calculatedChecksum += EEPROM.read(address++);

    if (EEPROM.read(address) != calculatedChecksum) return false;

    // 2) Checksum correcto: ahora sí se copia a las globales.
    address = ADDRESS_INIT;
    for (size_t i = 0; i < count; i++) {
        uint8_t* ptr = (uint8_t*)items[i].data;
        for (size_t j = 0; j < items[i].size; j++)
            ptr[j] = EEPROM.read(address++);
    }
    return true;
}

FLASHMEM
void saveEepromItems(EepromItem* items, size_t count)
{
    uint32_t address = ADDRESS_INIT;
    uint8_t  calculatedChecksum = 0;

    EEPROM.put(0, secNumber);

    for (size_t i = 0; i < count; i++) {
        uint8_t* ptr = (uint8_t*)items[i].data;
        for (size_t j = 0; j < items[i].size; j++) {
            EEPROM.write(address++, ptr[j]);
            calculatedChecksum += ptr[j];
        }
    }

    EEPROM.write(address, calculatedChecksum);

    EEPROM.put(VERSION_MAGIC_ADDRESS, VERSION_MAGIC_NUMBER);
    EEPROM.put(FIRMWARE_VERSION_ADDRESS, firmwareVersion);
    EEPROM.write(UI_THEME_ADDRESS, uiTheme | (uiBold ? 0 : 0x80));
    EEPROM.write(EUCL_DEFAULT_ADDRESS, euclDefaultMask ? 1 : 0);
    EEPROM.write(MIDI_EDIT_ADDRESS, midiEdit);
}

// ─────────────────────────────────────────────────────────────────────────────
// API pública
// ─────────────────────────────────────────────────────────────────────────────

#define EEPROM_ITEM_COUNT(arr) (sizeof(arr) / sizeof(EepromItem))

FLASHMEM
bool checkEeprom()
{
    uint32_t test;
    EEPROM.get(0, test);
    return (test == secNumber);
}

FLASHMEM
bool loadEeprom()
{
    bool ok = loadEepromItems(eepromItems, EEPROM_ITEM_COUNT(eepromItems));
    if (ok) {
        // el checksum solo detecta corrupción accidental: se acotan los valores a los mismos rangos que usa la UI
        cpuMode           = constrain(cpuMode, 0, 2);
        ledBright         = constrain(ledBright, 10, 127);
        accidentalMode    = constrain(accidentalMode, 0, 3);
        chordsMidiChannel = constrain(chordsMidiChannel, 1, CHORDS_MIDI_IN_MAX);
        chordsLiveOffset  = constrain(chordsLiveOffset, 0, 6);
        newSampleRate     = constrain(newSampleRate, 23230, 176400);
        if (midiPerform > MIDI_PERFORM_MAX) midiPerform = 0;
        EEPROM.get(LAST_SAVED_PROJECT_ADDRESS, lastProject);
        #ifdef ARK_DEBUG
        Serial.println("EEPROM loaded OK");
        #endif
    } else {
        #ifdef ARK_DEBUG
        Serial.println("EEPROM checksum ERROR — using defaults");
        #endif
    }
    return ok;
}

FLASHMEM
void saveEeprom()
{
    saveEepromItems(eepromItems, EEPROM_ITEM_COUNT(eepromItems));
    globalEdit = false;
    printMsg("Boot settings saved", false);
}

FLASHMEM
void saveLastSavedProject(uint8_t p)
{
    lastProject = p;
    EEPROM.put(LAST_SAVED_PROJECT_ADDRESS, lastProject);
}

// ─────────────────────────────────────────────────────────────────────────────
// Ajustes nuevos fuera del bloque: migración por versión de firmware
//
// Cada ajuste que se añade con su propia dirección (fuera de eepromItems, para no mover el checksum
// ni la calibración) se registra aquí con la última versión que NO lo tenía. Si la EEPROM la guardó
// esa versión o una anterior, se escribe su valor por defecto en vez de fiarse de lo que haya en
// esa dirección, y se actualiza la versión guardada.
// ─────────────────────────────────────────────────────────────────────────────

// Versión de firmware que guardó la EEPROM. 0 si es anterior al sistema de versiones (sin VERSION_MAGIC)
// o de la serie 1.6x-1.7x (160-179), anterior a la renumeración a 1.00
FLASHMEM
uint8_t eepromStoredVersion()
{
    uint32_t magic;
    EEPROM.get(VERSION_MAGIC_ADDRESS, magic);
    if (magic != VERSION_MAGIC_NUMBER) return 0;
    const uint8_t v = EEPROM.read(FIRMWARE_VERSION_ADDRESS);
    return v >= 160 ? 0 : v;
}

FLASHMEM
void migrateEeprom()
{
    const uint8_t stored = eepromStoredVersion();
    bool migrated = false;

    // tema de la UI (102 = la 1.02 de la calle, aún sin él): Classic en negrita
    if (stored <= 102) { EEPROM.write(UI_THEME_ADDRESS, 0); migrated = true; }
    // euclidiano de los proyectos nuevos (entró en la 106): Mask (Additive)
    if (stored <= 105) { EEPROM.write(EUCL_DEFAULT_ADDRESS, 1); migrated = true; }
    // MIDI Step Edit (entró en la 109) ocupa el byte de useMidiToEdit, que vale 1 en las unidades anteriores: a OFF.
    // Dentro del bloque: se corrige el checksum (suma de bytes) sin reescribir el resto, así la calibración no se toca
    if (stored <= 108)
    {
        uint32_t addr = ADDRESS_INIT, stepEditAddr = 0;
        for (size_t i = 0; i < EEPROM_ITEM_COUNT(eepromItems); i++)
        {
            if (eepromItems[i].data == &midiPerform) stepEditAddr = addr;
            addr += eepromItems[i].size;
        }
        const uint8_t old = EEPROM.read(stepEditAddr);
        if (old != 0)
        {
            EEPROM.write(addr, EEPROM.read(addr) - old);   // addr = el checksum, al final del bloque
            EEPROM.write(stepEditAddr, 0);
        }
        midiPerform = 0;   // loadEeprom ya había copiado el 1
        migrated = true;
    }
    // nuevos ajustes aquí, con la última versión que no los tenía

    if (migrated) {
        EEPROM.put(VERSION_MAGIC_ADDRESS, VERSION_MAGIC_NUMBER);
        EEPROM.put(FIRMWARE_VERSION_ADDRESS, firmwareVersion);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// initEeprom — llamar desde setup()
// ─────────────────────────────────────────────────────────────────────────────
FLASHMEM
void initEeprom()
{
    // EEPROM virgen — nunca inicializada
    if (!checkEeprom()) {
        #ifdef ARK_DEBUG
        Serial.println("EEPROM not initialized — saving defaults");
        #endif
        saveEeprom();
        return;
    }

    // Carga normal
    loadEeprom();
    migrateEeprom();   // ajustes que no existían en la versión que guardó la EEPROM: a su valor por defecto
    const uint8_t themeByte = EEPROM.read(UI_THEME_ADDRESS);
    uiTheme = themeByte & 0x7F;
    uiBold = (themeByte & 0x80) == 0;
    euclDefaultMask = EEPROM.read(EUCL_DEFAULT_ADDRESS) == 1;
    // MIDI Edit (desde la 109): sin versión, por rango; una 1.0x tiene ahí 0xFF (EEPROM sin escribir) y arranca en NOTE
    midiEdit = EEPROM.read(MIDI_EDIT_ADDRESS);
    if (midiEdit > PERFORM_EDIT_VEL) midiEdit = PERFORM_EDIT_NOTE;
}

#endif
