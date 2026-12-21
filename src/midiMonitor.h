// Configuración del monitor MIDI
// #include "main.cpp"
#pragma once
#define MIDI_MONITOR_LINES 7   // Líneas visibles en pantalla
#define LINE_HEIGHT 12         // Altura de cada línea con Arial_10

// puertos MIDI de entrada: los usa también seq.handleNote (por qué puerto llega cada nota). PORT_MIDI_FILE = el
// MIDI.mid del proyecto; no es un puerto físico, así que queda fuera de MIDI_PORT_COUNT
enum MidiPort { PORT_TRS, PORT_USB_HOST, PORT_USB_DEV, PORT_MIDI_FILE };

struct MidiMessage {
    MidiPort port;
    midi::MidiType type;
    uint8_t channel;
    uint8_t data1;
    uint8_t data2;
};

// Buffer circular para mensajes
#define MIDI_BUFFER_SIZE 32
MidiMessage midiMessageBuffer[MIDI_BUFFER_SIZE];
uint8_t midiWriteIdx = 0;
uint8_t midiStoredCount = 0;  // Mensajes guardados, hasta llenar el buffer

bool midiMonitorActive = false;
bool midiMonitorStopped = false;  // STOP: la lista queda quieta y no entra nada nuevo
bool midiMonitorCleared = false;  // tras CLEAR la tabla queda vacía, sin aviso

// Colores por tipo de mensaje (ajusta a tus defines)
uint16_t getMidiColor(midi::MidiType type) {
    switch(type) {
        case midi::NoteOn:       // return Green;    // o tu color
        case midi::NoteOff:      return Green; //Red;
        case midi::ControlChange: return Blue;
        case midi::PitchBend:    return Yellow;
        case midi::AfterTouchPoly:
        case midi::AfterTouchChannel: return Orange;
        case midi::ProgramChange: return White;
        case midi::Clock:
        case midi::Start:
        case midi::Stop:
        case midi::Continue:     return Cyan;     // si tienes cyan
        default:                 return White;
    }
}

// Nombre corto del puerto
const char* getPortName(MidiPort port) {
    switch(port) {
        case PORT_TRS:      return "TRS";
        case PORT_USB_HOST: return "HOST";
        case PORT_USB_DEV:  return "DEV";
        case PORT_MIDI_FILE: return "FILE";
        default:            return "???";
    }
}

// Nombre corto del tipo MIDI
const char* getMidiTypeName(midi::MidiType type) {
    switch(type) {
        case midi::NoteOn:       return "NoteOn";
        case midi::NoteOff:      return "NoteOff";
        case midi::ControlChange: return "CC";
        case midi::PitchBend:    return "Bend";
        case midi::ProgramChange: return "PC";
        case midi::AfterTouchPoly: return "PAT";
        case midi::AfterTouchChannel: return "CAT";
        case midi::Clock:        return "Clock";
        case midi::Start:        return "Start";
        case midi::Stop:         return "Stop";
        case midi::Continue:     return "Cont";
        default:                 return "???";
    }
}

// El Clock no entra en la lista: cada puerto por el que llega ocupa una línea fija abajo
const uint16_t MIDI_CLOCK_TIMEOUT_MS = 500;
const uint8_t MIDI_PORT_COUNT = 3;

struct MidiClockState {
    bool active;
    uint32_t lastMs;
    uint32_t beatStartUs;
    uint8_t count;
    float bpm;
    uint16_t shownBpm;
};
MidiClockState midiClocks[MIDI_PORT_COUNT];

static void restartMidiClockBeat(MidiClockState& clock)
{
    clock.count = 0;
    clock.beatStartUs = micros();
    clock.lastMs = millis();
}

static uint8_t activeMidiClocks()
{
    uint8_t active = 0;
    for (const MidiClockState& clock : midiClocks) if (clock.active) active++;
    return active;
}

// Devuelve true si el mensaje era un Clock y ya está atendido
FLASHMEM
static bool takeMidiClock(MidiPort port, midi::MidiType type)
{
    MidiClockState& clock = midiClocks[port];
    if (type == midi::Start && clock.active) restartMidiClockBeat(clock);  // el parpadeo cae en la negra
    if (type != midi::Clock) return false;

    if (!clock.active)
    {
        clock.active = true;
        clock.bpm = 0;
        clock.shownBpm = 0;
        restartMidiClockBeat(clock);
        displayNeedsUpdate = true;
        return true;
    }

    clock.lastMs = millis();
    if (++clock.count == 12) displayNeedsUpdate = true;  // media negra: se apaga
    if (clock.count >= 24)  // una negra
    {
        const uint32_t now = micros();
        const float bpm = 60000000.0f / (float)(now - clock.beatStartUs);
        clock.beatStartUs = now;
        clock.count = 0;
        displayNeedsUpdate = true;  // se enciende
        clock.bpm = (clock.bpm == 0) ? bpm : clock.bpm + (bpm - clock.bpm) * 0.25f;
        clock.shownBpm = (uint16_t)(clock.bpm + 0.5f);
    }
    return true;
}

// Quita la línea de Clock del puerto que deja de recibirlo
void updateMidiMonitorClock()
{
    if (midiMonitorStopped) return;
    for (MidiClockState& clock : midiClocks)
    {
        if (clock.active && (millis() - clock.lastMs) > MIDI_CLOCK_TIMEOUT_MS)
        {
            clock.active = false;
            displayNeedsUpdate = true;
        }
    }
}

template<typename Transport>
void logMidiMessage(MidiPort port, midi::MidiInterface<Transport>* midi) {
    if (midiMonitorStopped) return;
    if (takeMidiClock(port, (midi::MidiType)midi->getType())) return;
    
    midiMessageBuffer[midiWriteIdx] = {
        port,
        midi->getType(),
        midi->getChannel(),
        midi->getData1(),
        midi->getData2()
    };
    
    midiWriteIdx = (midiWriteIdx + 1) % MIDI_BUFFER_SIZE;
    if (midiStoredCount < MIDI_BUFFER_SIZE) midiStoredCount++;
    displayNeedsUpdate = true;
}

// Para USB Host (MIDIDevice)
FLASHMEM
void logMidiMessage(MidiPort port, MIDIDevice* midi) {
    if (midiMonitorStopped) return;
    if (takeMidiClock(port, (midi::MidiType)midi->getType())) return;
    
    midiMessageBuffer[midiWriteIdx] = {
        port,
        (midi::MidiType)midi->getType(),
        midi->getChannel(),
        midi->getData1(),
        midi->getData2()
    };
    
    midiWriteIdx = (midiWriteIdx + 1) % MIDI_BUFFER_SIZE;
    if (midiStoredCount < MIDI_BUFFER_SIZE) midiStoredCount++;
    displayNeedsUpdate = true;
}

// Para USB Device (usbMIDI)
FLASHMEM
void logMidiMessage(MidiPort port, usb_midi_class* midi) {
    if (midiMonitorStopped) return;
    if (takeMidiClock(port, (midi::MidiType)midi->getType())) return;
    
    midiMessageBuffer[midiWriteIdx] = {
        port,
        (midi::MidiType)midi->getType(),
        midi->getChannel(),
        midi->getData1(),
        midi->getData2()
    };
    
    midiWriteIdx = (midiWriteIdx + 1) % MIDI_BUFFER_SIZE;
    if (midiStoredCount < MIDI_BUFFER_SIZE) midiStoredCount++;
    displayNeedsUpdate = true;
}

// Columnas de la tabla: inicio del texto y borde derecho de los valores
const int16_t MIDI_COL_IN_X = 2;
const int16_t MIDI_COL_CH_RIGHT = 45;
const int16_t MIDI_COL_TYPE_X = 49;
const int16_t MIDI_COL_DATA_RIGHT = 120;
const int16_t MIDI_COL_VAL_RIGHT = 157;
const int16_t MIDI_TITLE_Y = 23;   // centro de los títulos
const int16_t MIDI_ROWS_Y = 31;    // primera línea de mensajes
const int16_t MIDI_ROW_PITCH = 11;
const int16_t MIDI_BUTTONS_Y = 111;

FLASHMEM
static void printMidiRight(const char* text, int16_t right, int16_t y)
{
    tft.setCursor(right - tft.strPixelLen(text), y);
    tft.print(text);
}

// Separa cada mensaje en lo que va en las columnas CH, DATA y VAL
FLASHMEM
static void midiMessageCells(const MidiMessage* msg, char* ch, char* data, char* val)
{
    ch[0] = data[0] = val[0] = 0;
    if ((uint8_t)msg->type >= 0xF0) strcpy(ch, "-");
    else snprintf(ch, 4, "%d", msg->channel);

    switch (msg->type)
    {
        case midi::NoteOn:
        case midi::NoteOff:
        case midi::AfterTouchPoly:
            printNoteToBuffer(data, msg->data1);
            snprintf(val, 8, "%d", msg->data2);
            break;
        case midi::ControlChange:
            snprintf(data, 8, "%d", msg->data1);
            snprintf(val, 8, "%d", msg->data2);
            break;
        case midi::ProgramChange:
        case midi::AfterTouchChannel:
            snprintf(val, 8, "%d", msg->data1);
            break;
        case midi::PitchBend:
            snprintf(val, 8, "%d", ((msg->data2 << 7) | msg->data1) - 8192);
            break;
        case midi::Clock:
        case midi::Start:
        case midi::Stop:
        case midi::Continue:
            break;
        default:
            snprintf(data, 8, "%d", msg->data1);
            snprintf(val, 8, "%d", msg->data2);
            break;
    }
}

// Vacía la lista
FLASHMEM
void clearMidiMonitor()
{
    midiWriteIdx = 0;
    midiStoredCount = 0;
    midiMonitorCleared = true;
}

// STOP y RUN
FLASHMEM
void toggleMidiMonitorStop()
{
    midiMonitorStopped = !midiMonitorStopped;
    if (midiMonitorStopped == false) for (MidiClockState& clock : midiClocks) restartMidiClockBeat(clock);
}

// Dibuja el monitor MIDI completo
FLASHMEM
void drawMidiMonitor() {
    // Las líneas de Clock, si las hay, ocupan el sitio de los últimos mensajes
    const uint8_t clockLines = activeMidiClocks();
    const uint8_t lines = MIDI_MONITOR_LINES - clockLines;
    const uint8_t totalMessages = min(midiStoredCount, lines);
    const uint8_t firstIdx = (midiWriteIdx + MIDI_BUFFER_SIZE - totalMessages) % MIDI_BUFFER_SIZE;

    // Líneas a medio brillo, entre el gris oscuro y el fondo
    const uint16_t lineColor = ((DarkGrey >> 1) & 0x7BEF) + ((Black >> 1) & 0x7BEF);

    // Títulos centrados en su columna
    tft.setFont(Arial_8);
    tft.setTextColor(LightGrey);
    const struct { int16_t x; const char* name; } titles[] = {{15, "IN"}, {40, "CH"}, {68, "TYPE"}, {105, "DATA"}, {141, "VAL"}};
    for (const auto& title : titles)
    {
        tft.setCursor(title.x, MIDI_TITLE_Y, true);
        tft.print(title.name);
    }
    tft.drawFastHLine(0, 28, 160, lineColor);

    if (totalMessages == 0 && midiMonitorCleared == false && clockLines == 0)
    {
        tft.setFont(Arial_9);
        tft.setTextColor(LightGrey);
        tft.setCursor(80, 69, true);
        tft.print("NO MIDI MESSAGES");
    }
    else
    {
        for (const int16_t x : {31, 47, 88, 122}) tft.drawFastVLine(x, DISPLAY_OFFSET, MIDI_BUTTONS_Y - DISPLAY_OFFSET, lineColor);
    }

    // Cada mensaje, con el color de su tipo
    for (uint8_t i = 0; i < totalMessages; i++) {
        const MidiMessage* msg = &midiMessageBuffer[(firstIdx + i) % MIDI_BUFFER_SIZE];
        const int16_t y = MIDI_ROWS_Y + i * MIDI_ROW_PITCH;
        char ch[4], data[8], val[8];
        midiMessageCells(msg, ch, data, val);

        tft.setFont(Arial_8);
        tft.setTextColor(getMidiColor(msg->type));
        tft.setCursor(MIDI_COL_IN_X, y);
        tft.print(getPortName(msg->port));
        printMidiRight(ch, MIDI_COL_CH_RIGHT, y);
        tft.setCursor(MIDI_COL_TYPE_X, y);
        tft.print(getMidiTypeName(msg->type));
        printMidiRight(data, MIDI_COL_DATA_RIGHT, y);
        printMidiRight(val, MIDI_COL_VAL_RIGHT, y);
    }

    // Una línea fija por puerto con Clock, parpadeando a negras, con el tempo en cuanto se ha medido una negra
    uint8_t clockRow = lines;
    for (uint8_t port = 0; port < MIDI_PORT_COUNT; port++)
    {
        const MidiClockState& clock = midiClocks[port];
        if (!clock.active) continue;
        const int16_t y = MIDI_ROWS_Y + clockRow * MIDI_ROW_PITCH;
        clockRow++;
        if (clock.count >= 12) continue;

        char bpm[6] = "";
        if (clock.shownBpm > 0) snprintf(bpm, sizeof(bpm), "%u", clock.shownBpm);
        tft.setFont(Arial_8);
        tft.setTextColor(getMidiColor(midi::Clock));
        tft.setCursor(MIDI_COL_IN_X, y);
        tft.print(getPortName((MidiPort)port));
        printMidiRight("-", MIDI_COL_CH_RIGHT, y);
        tft.setCursor(MIDI_COL_TYPE_X, y);
        tft.print(getMidiTypeName(midi::Clock));
        printMidiRight(bpm, MIDI_COL_VAL_RIGHT, y);
    }

    // Botones
    tft.drawFastHLine(0, MIDI_BUTTONS_Y, 160, lineColor);
    tft.drawFastVLine(79, MIDI_BUTTONS_Y + 1, 14, lineColor);
    tft.setFont(Arial_10);
    tft.setTextColor(LightGrey);
    tft.setCursor(40, 119, true);
    tft.print("CLEAR");
    tft.setTextColor(midiMonitorStopped ? Green : Red);
    tft.setCursor(120, 119, true);
    tft.print(midiMonitorStopped ? "RUN" : "STOP");
}

// Activar/desactivar monitor
void setMidiMonitor(bool enabled) {
    midiMonitorActive = enabled;
    midiMonitorStopped = false;
    midiMonitorCleared = false;
    for (MidiClockState& clock : midiClocks) clock.active = false;
    if (enabled) {
        // Reset del buffer
        midiWriteIdx = 0;
        midiStoredCount = 0;
    }
}