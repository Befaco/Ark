#ifndef scales_h
#define scales_h 1

#include <Arduino.h>

enum projectScale
{
    NO_SCALE, // unquantized
    MAIN_SCALE,
    AUX_SCALE,
    CHORDS_SCALE,
    CHORD_ROOT_SCALE,
    CHORD_NO_ROOT_SCALE,
    CHORD_BASS_SCALE,   // BASS: fundamental del acorde y su 3.ª nota (normalmente la quinta)
    TEMP_EXPERT_SCALE   // interna (no se guarda en chan[].followProjectScale)
};
const uint8_t NUM_PROJECT_SCALES = TEMP_EXPERT_SCALE + 1;
static_assert(sizeof(projectScale) / sizeof(projectScale[0]) == NUM_PROJECT_SCALES, "projectScale (seqData.h) debe tener NUM_PROJECT_SCALES");

enum chordsSystem
{
    CHORD_TRACK_FROM_1ST_TRACK,
    CHORD_TRACK_DEF,
    CHORD_TRACK_EXPERT,
    CHORD_TRACK_INPUT
};

enum myScales
{
    MAYOR_SCALE,
    MINOR_SCALE
};

const int MAX_SCALES = 29;
const uint16_t SCALE_NOTES_MASK = 0x0FFF; // las 12 notas de myScales[]; una escala sin notas cuelga la cuantización

uint8_t notesOnScale[NUM_PROJECT_SCALES];
uint8_t scaleNotes[NUM_PROJECT_SCALES][12];
uint16_t lastChordRoot = 13; // 13 para forzar el inicio
const uint8_t NO_CHORD = 255;
uint8_t lastChordType = NO_CHORD;
uint8_t key;
uint8_t mainScale;

uint16_t myScales[MAX_SCALES + 1] = 
{
    0b0000111111111111, // chromatic (mirror de 0b1111111111110000)
    0b0000101010110101, // mayor (mirror de 0b1010110101010000)
    0b0000010110101101, // minor (mirror de 0b1011010110100000)
    0b0000011010101101, // dorian (mirror de 0b1011010101100000)
    0b0000010110101011, // frigio (mirror de 0b1101010110100000)
    0b0000101011010101, // lidio (mirror de 0b1010101101010000)
    0b0000011010110101, // mixolidio (mirror de 0b1010110101100000)
    0b0000010101101011, // locrio (mirror de 0b1101011010100000)
    0b0000100110101101, // minor armonic (mirror de 0b1011010110010000)
    0b0000101010101101, // minor melodic (mirror de 0b1011010101010000)
    0b0000010010101001, // pentatonic (mirror de 0b1001010100100000)
    0b0000010011101001, // minor pentatonic, blues (mirror de 0b1001011100100000)
    0b0000100010010101, // pentatonica subra (mirror de 0b1010100100010000)
    0b0000010110110101, // mayor b6 b7, charukeshi (mirror de 0b1010110110100000)
    0b0000110011101001, // invento mio? (mirror de 0b1001011100110000)
    0b0000010010110011, // shakti joy (mirror de 0b1100110100100000)
    0b0000100110110011, // Byzantine
    0b0000011011011011, // dism simetric (mirror de 0b1101101101100000)
    0b0000010101010101, // tonos enteros (mirror de 0b1010101010100000)
    0b0000000000000001, // octave (mirror de 0b1000000000000000)

    0b0000111111111111, // u1
    0b0000111111111111, // u2
    0b0000111111111111, // u3
    0b0000111111111111, // u4
    0b0000111111111111, // u5
    0b0000111111111111, // u6
    0b0000111111111111, // u7
    0b0000111111111111, // u8
    0b0000111111111111, // u9
    0b0000111111111111  // u10
};

PROGMEM 
const char scaleName[MAX_SCALES + 1][15] =
{
    "Chromatic",
    "Major",
    "Minor",
    "Dorian",
    "Phrygian",
    "Lydian",
    "Mixolydian",
    "Locrian",
    "Min.Harmonic",
    "Min.Melodic",
    "Pentatonic",
    "Blues",
    "Hamsadhvani", // subra
    "Charukeshi",
    "Unknown",
    "Shakti",
    "Byzantine",
    "Diminished", // tritone
    "Whole tone",
    "Octaves",
    "User 1",
    "User 2",
    "User 3",
    "User 4",
    "User 5",
    "User 6",
    "User 7",
    "User 8",
    "User 9",
    "User 10"
};

// constructor de escalas (key + scale)
void makeScale(uint8_t scaleIndex = 1, uint8_t key_ = prj.key, uint8_t scale_ = prj.scale) 
{
    notesOnScale[scaleIndex] = 0;
    for(byte i = 0; i < 12; i++)
    {
        bool bitVal = bitRead(myScales[scale_], i); // Leemos directamente desde bit 0 al 11
        int8_t pos = i + key_;
        if(bitVal == true)
        {
            scaleNotes[scaleIndex][notesOnScale[scaleIndex]] = pos;
            notesOnScale[scaleIndex]++;
        }
        if(pos > 11)
        {
            pos -= 12;
        }
        bitWrite(projectScale[scaleIndex], pos, bitVal);
    }
    // paramLocks de key y scale
    if(scaleIndex == MAIN_SCALE) 
    {
        key = key_;
        mainScale = scale_;
    }

    lastChordRoot = 13; // 13 para forzar el inicio
}

// cuantizador midi
uint8_t quantize(int8_t note, uint16_t scale)
{
    if ((scale & SCALE_NOTES_MASK) == 0
        ) {
        // Serial.println("ojo! scale == 0");
        return note;
    }

    bool checkUp_ = false;
    int up_ = note;
    int down_ = note;
    while(!bitRead(scale, note % 12))
    {
        if(!checkUp_)
        {
            down_--;
            if (down_ < 0) 
            {
                down_ += 12;
            }
            note = down_;
            checkUp_ = true;
        }
        else
        {
            up_++;
            if (up_ > 127) 
            {
                up_ -= 12;
            }
            note = up_;
            checkUp_ = false;
        }    
    }  
    // aplicar resultado  // note = constrain(note, 0, 127);
    return note;
}


void makeChordMain(uint16_t note_)
{
    if(note_ == lastChordRoot) return;
    lastChordRoot = note_;
    uint8_t root = READFROM(note_, 0, 7);
    const uint8_t chordMode = READFROM(note_, 8, 8);
    lastChordType = chordMode;
    const uint16_t scale = projectScale[MAIN_SCALE];
    projectScale[CHORDS_SCALE] = 0;
    notesOnScale[CHORDS_SCALE] = chordList[chordMode].noteCount;
    
    if(chordMode <= CHORD_AUTO_4)
    {

        scaleNotes[CHORDS_SCALE][0] = quantize(root, scale);
        bitSet(projectScale[CHORDS_SCALE], scaleNotes[CHORDS_SCALE][0] % 12);
        scaleNotes[CHORDS_SCALE][1] = quantize(root + 4, scale);
        bitSet(projectScale[CHORDS_SCALE], scaleNotes[CHORDS_SCALE][1] % 12);
        scaleNotes[CHORDS_SCALE][2] = quantize(root + 7, scale);
        bitSet(projectScale[CHORDS_SCALE], scaleNotes[CHORDS_SCALE][2] % 12);
        if(chordMode == CHORD_AUTO_4)
        {
            scaleNotes[CHORDS_SCALE][3] = quantize(root + 11, scale);
            bitSet(projectScale[CHORDS_SCALE], scaleNotes[CHORDS_SCALE][3] % 12);
        }
    }

    else
    for(int i = 0; i < notesOnScale[CHORDS_SCALE]; i++)
    {
        scaleNotes[CHORDS_SCALE][i] = chordList[chordMode].notes[i] + root;
        bitSet(projectScale[CHORDS_SCALE], scaleNotes[CHORDS_SCALE][i] % 12);
    }
#ifdef ARK_DEBUG
    // Serial.print("number of notes: ");
    // Serial.println(notesOnScale[CHORDS_SCALE]);
    // Serial.print("note 1: ");
    // Serial.println(scaleNotes[CHORDS_SCALE][0]);
    // Serial.print("note 2: ");
    // Serial.println(scaleNotes[CHORDS_SCALE][1]);
    // Serial.print("note 3: ");
    // Serial.println(scaleNotes[CHORDS_SCALE][2]);
    // Serial.print("note 4: ");
    // Serial.println(scaleNotes[CHORDS_SCALE][3]);
#endif
    
}

FLASHMEM
uint16_t makeChordScaleOnly(uint8_t root, uint8_t chordMode)
{
    const uint16_t scale = projectScale[MAIN_SCALE];
    uint16_t result = 0;
    uint8_t notesOnScale_ = chordList[chordMode].noteCount;
    
    if(chordMode <= CHORD_AUTO_4)
    {
        bitSet(result, quantize(root, scale) % 12);
        bitSet(result, quantize(root + 4, scale) % 12);
        bitSet(result, quantize(root + 7, scale) % 12);
        if(chordMode == CHORD_AUTO_4)
        {
            bitSet(result, quantize(root + 11, scale) % 12);
        }
    }
    else for(int i = 0; i < notesOnScale_; i++)
    {
        bitSet(result, (chordList[chordMode].notes[i] + root) % 12);
    }

    return result;
    
}

void makeChordDerived()
{
    // rehacemos esto para prevenir cosas con escalas con pocas notas o similar:
    // estas escalas solo se usan para cuantizar, no hace falta generar acordes
    projectScale[CHORD_ROOT_SCALE] = 1 << (scaleNotes[CHORDS_SCALE][0] % 12);
    projectScale[CHORD_NO_ROOT_SCALE] = projectScale[CHORDS_SCALE];
    
    // mejora con con __builtin_popcount()
    if(__builtin_popcount(projectScale[CHORD_NO_ROOT_SCALE]) > 1)
    bitClear(projectScale[CHORD_NO_ROOT_SCALE], scaleNotes[CHORDS_SCALE][0] % 12);

    // BASS: la fundamental y la 3.ª nota del acorde (se salta la 2.ª): normalmente fundamental y quinta.
    // Con menos de 3 notas, solo la fundamental
    projectScale[CHORD_BASS_SCALE] = projectScale[CHORD_ROOT_SCALE];
    if(notesOnScale[CHORDS_SCALE] >= 3) bitSet(projectScale[CHORD_BASS_SCALE], scaleNotes[CHORDS_SCALE][2] % 12);
}

void makeChord(uint16_t note_)
{
    makeChordMain(note_);
    makeChordDerived();
}

// pista de acordes a partir de un acorde ya hecho (el del device de acordes del track 1 en
// CHORD_TRACK_FROM_1ST_TRACK). Va primera la nota más grave del acorde, porque las escalas derivadas toman
// la primera como fundamental: sin inversión es la fundamental del acorde; con inversión (makeChord sube
// una octava las primeras notas), el bajo: en la primera inversión de do mayor, mi. El resto sigue en el
// orden del acorde (do mayor, 1ª inversión: [do5, mi4, sol4] -> mi4, sol4, do5)
void makeChordFromNotes(const chord4& chord)
{
    const uint8_t n = chord.notesOnChord_ < 1 ? 1 : (chord.notesOnChord_ > 4 ? 4 : chord.notesOnChord_);
    uint8_t first = 0;
    for(int i = 1; i < n; i++) if(chord.notes_[i] < chord.notes_[first]) first = i;
    projectScale[CHORDS_SCALE] = 0;
    notesOnScale[CHORDS_SCALE] = n;
    for(int i = 0; i < n; i++)
    {
        const uint8_t note = chord.notes_[(first + i) % n];
        scaleNotes[CHORDS_SCALE][i] = note;
        bitSet(projectScale[CHORDS_SCALE], note % 12);
    }
    lastChordRoot = 0xFFFF; // la próxima nota sin device de acordes vuelve a calcular el Auto 3
    makeChordDerived();
}
// GLOBAL CONFIG > Chords MIDI In: ¿la nota llega por el puerto y canal de la pista de acordes? (chordsMidiChannel:
// 1-16 = canal en cualquier puerto; 17-80 = puerto x 16 + canal, MIDI file incluido)
static_assert(CHORDS_MIDI_IN_MAX == 16 + (PORT_MIDI_FILE + 1) * 16, "CHORDS_MIDI_IN_MAX: puertos de enum MidiPort");
inline bool chordInMatch(uint8_t port, uint8_t channel)
{
    if(chordsMidiChannel <= 16) return channel == chordsMidiChannel;
    const uint8_t sel = chordsMidiChannel - 17;
    return port == sel / 16 && channel == (sel % 16) + 1;
}

// Variable para controlar polifonía
int8_t polyphony = 0;

// Función para manejar Note Off{
void midiScaleNoteOff() // byte channel, byte note, byte velocity) {
{   // Decrementar polifonía
    polyphony--;
    
    // Protección contra errores: si va por debajo de 0, resetear
    if (polyphony < 0) {
        polyphony = 0;
    }
}

// Función auxiliar para insertar una nota manteniendo las 4 primeras ordenadas
void insertNoteSorted(uint8_t note_) {
    // Buscar posición de inserción (entre las primeras 4 o al final)
    int8_t insertPos = -1;
    
    // Encontrar dónde insertar entre las notas existentes
    for(int i = 0; i < min(4, notesOnScale[CHORDS_SCALE]); i++) {
        if(note_ < scaleNotes[CHORDS_SCALE][i]) {
            insertPos = i;
            break;
        }
    }
    
    // Si insertPos sigue siendo -1, la nota va al final
    if(insertPos == -1) {
        scaleNotes[CHORDS_SCALE][notesOnScale[CHORDS_SCALE]] = note_;
    }
    // Si hay que insertar en medio, desplazar las demás
    else if(notesOnScale[CHORDS_SCALE] < 4) {
        // Caso: todavía hay menos de 4 notas, simplemente desplazar
        for(int i = notesOnScale[CHORDS_SCALE]; i > insertPos; i--) {
            scaleNotes[CHORDS_SCALE][i] = scaleNotes[CHORDS_SCALE][i-1];
        }
        scaleNotes[CHORDS_SCALE][insertPos] = note_;
    }
    else {
        // Caso: ya hay 4 o más notas, solo reorganizar las primeras 4
        for(int i = 3; i > insertPos; i--) {
            scaleNotes[CHORDS_SCALE][i] = scaleNotes[CHORDS_SCALE][i-1];
        }
        scaleNotes[CHORDS_SCALE][insertPos] = note_;
    }
    
    notesOnScale[CHORDS_SCALE]++;
}

// Función para manejar Note On
void midiScaleNoteOn(byte channel, byte note_, byte velocity) {
    // Ignorar velocity 0 (que algunos dispositivos usan como Note Off)
    // if (velocity == 0) {
    //     midiScaleNoteOff(channel, note, velocity);
    //     return;
    // }
    (void)channel;  // parámetro no usado intencionalmente
    (void)velocity;  // parámetro no usado intencionalmente
    const uint8_t note = note_ % 12;

    if(prj.chordSystem == CHORD_TRACK_INPUT)
    {
        // Si no hay polifonía, resetear la escala
        if (polyphony == 0) {
            projectScale[CHORDS_SCALE] = 0;   
            notesOnScale[CHORDS_SCALE] = 0;
        }
        
        // Incrementar polifonía
        polyphony++;
        
        if(polyphony > 1 && note_ <  scaleNotes[CHORDS_SCALE][0])
        {
            // asignar esta al bajo/fundamental/root
            const uint8_t tempNote = scaleNotes[CHORDS_SCALE][0];
            scaleNotes[CHORDS_SCALE][0] = note_;
            note_ = tempNote;
        }

        // Si la nota no está ya en la escala, añadirla
        if (!bitRead(projectScale[CHORDS_SCALE], note)) 
        {
            bitSet(projectScale[CHORDS_SCALE], note);
            insertNoteSorted(note_);
        }

        makeChordDerived();
        
        // generar escalas adicionales
        #ifdef ARK_DEBUG
        Serial.print("New note: ");
        Serial.print(note_);
        Serial.print(", notes on scale: ");
        Serial.println(notesOnScale[CHORDS_SCALE]);
        #endif
    }
    else if (selMenu == CHORDS_TRACK && selectedSteps != 0)
    {
        if(polyphony == 0)
        {
            // la primera nota la guardamos como tónica
            projectScale[TEMP_EXPERT_SCALE] = note << 12; // ahora le hacemos bit shift
            scaleNotes[TEMP_EXPERT_SCALE][0] = note_;
        }
        else if (note_ <  scaleNotes[TEMP_EXPERT_SCALE][0])
        {
            // asignar esta al bajo/fundamental/root
            scaleNotes[TEMP_EXPERT_SCALE][0] = note_;
            // escribir el valor de note en los últimos 4 bits:
            projectScale[TEMP_EXPERT_SCALE] = (projectScale[TEMP_EXPERT_SCALE] & 0x0FFF) | (note << 12);
        }

        // Incrementar polifonía
        polyphony++;

        bitSet(projectScale[TEMP_EXPERT_SCALE], note);

        for(int i = 0; i < MAX_STEPS; i++)
        {
            if(bitRead(selectedSteps, i) == true)
            {
                pat[selPatt].master.chordTrack[i] = projectScale[TEMP_EXPERT_SCALE];
            }
        }
    }
}

// ---------------------------------------------------------------------------
// acordes de los devices (Chords2, AmbientPad y ChordMidi)

// voicing: octavas que se suman a cada voz, ordenadas de grave a agudo (tras la inversión).
// Cada paso abre más el acorde sin bajar el bajo (Cmaj7: rango 11, 16, 23, 28, 31, 35).
// Con menos de 4 notas las columnas que sobran no hacen nada (como la inversión)
const uint8_t NUM_VOICINGS = 6;
PROGMEM const uint8_t voicingOctaves[NUM_VOICINGS][4] = {
    {0, 0, 0, 0},
    {0, 1, 0, 0},
    {0, 1, 0, 1},
    {0, 2, 1, 0},
    {0, 1, 2, 1},
    {0, 2, 1, 2},
};

// calcula las 4 voces de un acorde en out[] y devuelve cuántas notas tiene de verdad (1-4);
// las voces que sobran repiten la última.
// type: 0 chord track, 1.. chordList. inv: 0-4, sube una octava las inv voces más graves.
FLASHMEM uint8_t makeChord(uint8_t root, uint8_t type, uint8_t inv, uint8_t voicing, uint8_t* out)
{
    int v[4];
    uint8_t count;
    if(type == 0) // chord track
    {
        count = notesOnScale[CHORDS_SCALE];
        int oct = root - (root % 12);
        if(prj.chordSystem == CHORD_TRACK_INPUT) oct -= chordsLiveOffset * 12;
        for(int k = 0; k < 4; k++) v[k] = scaleNotes[CHORDS_SCALE][k] + oct;
    }
    else
    {
        const uint8_t x = type - 1;
        count = chordList[x].noteCount;
        if(x <= CHORD_AUTO_4)
        {
            const int step[4] = {0, 4, 7, 11};
            for(int k = 0; k < 4; k++) v[k] = quantize((int8_t)constrain(root + step[k], 0, 127), projectScale[MAIN_SCALE]);
        }
        else
        {
            for(int k = 0; k < 4; k++) v[k] = root + chordList[x].notes[k];
        }
    }
    for(int k = 0; k < 4; k++) v[k] += 12 * (inv > k);
    const uint8_t used = count < 1 ? 1 : (count > 4 ? 4 : count);

    if(voicing > 0) // ordenar de grave a agudo y abrir
    {
        if(voicing >= NUM_VOICINGS) voicing = NUM_VOICINGS - 1;
        for(int i = 1; i < used; i++)
            for(int j = i; j > 0 && v[j] < v[j - 1]; j--) { const int t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
        for(int k = 0; k < used; k++) v[k] += 12 * voicingOctaves[voicing][k];
    }

    for(int k = used; k < 4; k++) v[k] = v[used - 1];
    for(int k = 0; k < 4; k++) out[k] = (uint8_t)constrain(v[k], 0, 127);
    return used;
}

#endif