#ifndef MIDI_FILE_PLAYER_H
#define MIDI_FILE_PLAYER_H

#include <Arduino.h>
#include <SD.h>

class MidiFilePlayer {

public:

    struct MidiEvent {
        uint32_t deltaTicks;  // Ticks desde el evento anterior
        uint8_t status;       // Status byte MIDI
        uint8_t data1;        // Note/Controller
        uint8_t data2;        // Velocity/Value
        uint8_t channel;
    };

private:
    
    // Buffer en memoria
    MidiEvent* eventBuffer = nullptr;
    uint32_t totalEvents = 0;
    uint32_t currentEvent = 0;
    uint32_t tickAccumulator = 0;
    uint16_t midiPPQ = 96;  // PPQ del archivo MIDI
    float ticksPerStep;     // Conversión a tu resolución
    uint16_t format;        // Format 0, 1 o 2
    uint16_t numTracks;     // Número de pistas
    uint32_t nextEventTick = 0;  // ← NUEVA: tick absoluto del próximo evento
    
    // Estructura para almacenar eventos con tick absoluto (usada durante carga)
    struct TempEvent {
        uint32_t absoluteTick;
        uint8_t status;
        uint8_t data1;
        uint8_t data2;
        uint8_t channel;
    };

    // Reducir eventos a máximo 1 por (canal, tipo, key) por micro-step
    void thinEvents(TempEvent* buffer, uint32_t& eventCount) {
        float microStepSize = ticksPerStep / 6.0f;
        
        const int KEY_CH_DATA = 16 * 128;  // canal × data1 (para CC, NoteOn, NoteOff)
        const int KEY_CH = 16;             // solo canal (para PB, PC)
        
        // Tracking arrays temporales en PSRAM
        int32_t* lastCC      = (int32_t*)extmem_malloc(KEY_CH_DATA * sizeof(int32_t));
        int32_t* lastNoteOn  = (int32_t*)extmem_malloc(KEY_CH_DATA * sizeof(int32_t));
        int32_t* lastNoteOff = (int32_t*)extmem_malloc(KEY_CH_DATA * sizeof(int32_t));
        int32_t* lastPB      = (int32_t*)extmem_malloc(KEY_CH * sizeof(int32_t));
        int32_t* lastPC      = (int32_t*)extmem_malloc(KEY_CH * sizeof(int32_t));
        
        if (!lastCC || !lastNoteOn || !lastNoteOff || !lastPB || !lastPC) {
            if (lastCC)      extmem_free(lastCC);
            if (lastNoteOn)  extmem_free(lastNoteOn);
            if (lastNoteOff) extmem_free(lastNoteOff);
            if (lastPB)      extmem_free(lastPB);
            if (lastPC)      extmem_free(lastPC);
            #ifdef ARK_DEBUG
            Serial.println("Warning: No memory for event thinning, skipping");
            #endif
            return;
        }
        
        // Inicializar a -1 (0xFF en cada byte → 0xFFFFFFFF = -1 en int32_t)
        memset(lastCC,      0xFF, KEY_CH_DATA * sizeof(int32_t));
        memset(lastNoteOn,  0xFF, KEY_CH_DATA * sizeof(int32_t));
        memset(lastNoteOff, 0xFF, KEY_CH_DATA * sizeof(int32_t));
        memset(lastPB,      0xFF, KEY_CH * sizeof(int32_t));
        memset(lastPC,      0xFF, KEY_CH * sizeof(int32_t));
        
        uint32_t currentMicroStep = 0xFFFFFFFF;
        uint32_t removedCount = 0;
        
        for (uint32_t i = 0; i < eventCount; i++) {
            uint32_t microStep = (uint32_t)(buffer[i].absoluteTick / microStepSize);
            
            // Nuevo micro-step → resetear tracking
            if (microStep != currentMicroStep) {
                currentMicroStep = microStep;
                memset(lastCC,      0xFF, KEY_CH_DATA * sizeof(int32_t));
                memset(lastNoteOn,  0xFF, KEY_CH_DATA * sizeof(int32_t));
                memset(lastNoteOff, 0xFF, KEY_CH_DATA * sizeof(int32_t));
                memset(lastPB,      0xFF, KEY_CH * sizeof(int32_t));
                memset(lastPC,      0xFF, KEY_CH * sizeof(int32_t));
            }
            
            uint8_t type = buffer[i].status & 0xF0;
            uint8_t ch   = buffer[i].channel;
            int key;
            
            switch (type) {
                case 0xB0:  // CC → dedup por (canal, cc_number)
                    key = ch * 128 + buffer[i].data1;
                    if (lastCC[key] != -1) {
                        buffer[lastCC[key]].status = 0;  // marcar borrado
                        removedCount++;
                    }
                    lastCC[key] = i;
                    break;
                    
                case 0x90:  // Note On (velocity 0 = Note Off)
                    key = ch * 128 + buffer[i].data1;
                    if (buffer[i].data2 > 0) {
                        if (lastNoteOn[key] != -1) {
                            buffer[lastNoteOn[key]].status = 0;
                            removedCount++;
                        }
                        lastNoteOn[key] = i;
                    } else {
                        if (lastNoteOff[key] != -1) {
                            buffer[lastNoteOff[key]].status = 0;
                            removedCount++;
                        }
                        lastNoteOff[key] = i;
                    }
                    break;
                    
                case 0x80:  // Note Off → dedup por (canal, nota)
                    key = ch * 128 + buffer[i].data1;
                    if (lastNoteOff[key] != -1) {
                        buffer[lastNoteOff[key]].status = 0;
                        removedCount++;
                    }
                    lastNoteOff[key] = i;
                    break;
                    
                case 0xE0:  // Pitch Bend → dedup por canal
                    if (lastPB[ch] != -1) {
                        buffer[lastPB[ch]].status = 0;
                        removedCount++;
                    }
                    lastPB[ch] = i;
                    break;
                    
                case 0xC0:  // Program Change → dedup por canal
                    if (lastPC[ch] != -1) {
                        buffer[lastPC[ch]].status = 0;
                        removedCount++;
                    }
                    lastPC[ch] = i;
                    break;
            }
        }
        
        // Compactar: eliminar eventos marcados (status == 0)
        uint32_t writeIdx = 0;
        for (uint32_t i = 0; i < eventCount; i++) {
            if (buffer[i].status != 0) {
                if (writeIdx != i) {
                    buffer[writeIdx] = buffer[i];
                }
                writeIdx++;
            }
        }
        
#ifdef ARK_DEBUG
        Serial.print("Event thinning: ");
        Serial.print(eventCount);
        Serial.print(" -> ");
        Serial.print(writeIdx);
        Serial.print(" (removed ");
        Serial.print(removedCount);
        Serial.println(")");
#endif
        
        eventCount = writeIdx;
        
        // Liberar tracking arrays
        extmem_free(lastCC);
        extmem_free(lastNoteOn);
        extmem_free(lastNoteOff);
        extmem_free(lastPB);
        extmem_free(lastPC);
    }

    // Para parsear MIDI variable length
    // Máximo 4 bytes (formato MIDI); al final del fichero corta en vez de seguir leyendo
    uint32_t readVarLength(File& file) {
        uint32_t value = 0;

        for (int i = 0; i < 4; i++) {
            const int c = file.read();
            if (c < 0) break;
            value = (value << 7) | (c & 0x7F);
            if (!(c & 0x80)) break;
        }

        return value;
    }
    
    // Leer valor big-endian de 32 bits
    uint32_t read32Bit(File& file) {
        uint32_t value = 0;
        for (int i = 0; i < 4; i++) {
            value = (value << 8) | file.read();
        }
        return value;
    }
    
    // Leer valor big-endian de 16 bits
    uint16_t read16Bit(File& file) {
        uint16_t value = (file.read() << 8) | file.read();
        return value;
    }
    
    bool parseMidiHeader(File& file) {
        // Buscar chunk "MThd"
        char header[4];
        file.read((uint8_t*)header, 4);
        if (memcmp(header, "MThd", 4) != 0) {
            #ifdef ARK_DEBUG
            Serial.println("Error: No es un archivo MIDI válido");
            #endif
            return false;
        }
        
        // Leer tamaño del header (siempre 6)
        uint32_t headerSize = read32Bit(file); // unused variable pero necesario
        
        // Leer format, tracks, division
        format = read16Bit(file);
        numTracks = read16Bit(file);
        uint16_t division = read16Bit(file);
        
        // Extraer PPQ (si no es SMPTE)
        if (!(division & 0x8000)) {
            midiPPQ = division;
        } else {
            // SMPTE timing - usar default
            midiPPQ = 96;
        }
#ifdef ARK_DEBUG        
        Serial.print("MIDI Format: ");
        Serial.print(format);
        Serial.print(", Tracks: ");
        Serial.print(numTracks);
        Serial.print(", PPQ: ");
        Serial.println(midiPPQ);
#endif        
        return true;
    }
    
    uint32_t countEvents(File& file) {
        uint32_t count = 0;
        uint8_t runningStatus = 0;
        
        file.seek(0);
        
        // Saltar header
        file.seek(14);
        
        // Procesar cada track
        for (int track = 0; track < numTracks; track++) {
            char chunkType[4];
            file.read((uint8_t*)chunkType, 4);
            
            if (memcmp(chunkType, "MTrk", 4) != 0) {
                #ifdef ARK_DEBUG
                Serial.println("Error: Track chunk no encontrado");
                #endif
                break;
            }
            
            uint32_t trackSize = read32Bit(file);

            // track más largo que el fichero: truncado o corrupto, el proyecto carga sin MIDI
            if (trackSize > file.size() - file.position()) {
                #ifdef ARK_DEBUG
                Serial.println("Error: track mas largo que el archivo MIDI");
                #endif
                return 0;
            }

            uint32_t trackEnd = file.position() + trackSize;

            while (file.position() < trackEnd) {
                // Leer delta time
                readVarLength(file);
                
                // Leer evento
                uint8_t statusByte = file.read();
                
                if (statusByte < 0x80) {
                    // Running status
                    statusByte = runningStatus;
                    file.seek(file.position() - 1);
                } else {
                    runningStatus = statusByte;
                }
                
                uint8_t type = statusByte & 0xF0;
                
                if (type == 0x80 || type == 0x90 || type == 0xA0 || 
                    type == 0xB0 || type == 0xE0) {
                    // Eventos de 2 bytes de datos
                    file.read(); file.read();
                    count++;
                } else if (type == 0xC0 || type == 0xD0) {
                    // Eventos de 1 byte de datos
                    file.read();
                    count++;
                } else if (statusByte == 0xF0 || statusByte == 0xF7) {
                    // SysEx
                    uint32_t length = readVarLength(file);
                    file.seek(file.position() + length);
                } else if (statusByte == 0xFF) {
                    // Meta evento
                    uint8_t metaType = file.read(); // unused var pero necesaria
                    uint32_t length = readVarLength(file);
                    file.seek(file.position() + length);
                }
            }
        }

        #ifdef ARK_DEBUG
        Serial.print("Total eventos contados: ");
        Serial.println(count);
        #endif
        return count;
    }
    
    void parseAndStoreEvents(File& file);


    
public:

    // struct MidiEvent {
    //     uint32_t deltaTicks;  // Ticks desde el evento anterior
    //     uint8_t status;       // Status byte MIDI
    //     uint8_t data1;        // Note/Controller
    //     uint8_t data2;        // Velocity/Value
    //     uint8_t channel;
    // };

    MidiFilePlayer() {
        // Constructor vacío
    }
    
    ~MidiFilePlayer() {
        if (eventBuffer) {
            free(eventBuffer);
            eventBuffer = nullptr;
        }
    }
    
    // En MidiFilePlayer, añadir método público:
    void clear() {
        if (eventBuffer) {
            extmem_free(eventBuffer);
            eventBuffer = nullptr;
        }
        totalEvents = 0;
        currentEvent = 0;
        tickAccumulator = 0;
    }

    bool loadMidiFile(const char* filename) {
        clear();
        // 1. Abrir archivo desde SD
        File midiFile = SD.open(filename);
        if (!midiFile) {
            #ifdef ARK_DEBUG
            Serial.print("Error abriendo archivo: ");
            Serial.println(filename);
            #endif
            return false;
        }
        
        #ifdef ARK_DEBUG
        Serial.print("Cargando MIDI file: ");
        Serial.println(filename);
        #endif

        // 2. Parsear header MIDI
        if (!parseMidiHeader(midiFile)) {
            midiFile.close();
            return false;
        }
        
        // 3. Calcular factor de conversión (necesario antes de parseAndStoreEvents para thinning)
        ticksPerStep = (float)midiPPQ / 4.0f;  // Ticks MIDI por semicorchea
#ifdef ARK_DEBUG        
        Serial.print("Conversión: ");
        Serial.print(midiPPQ);
        Serial.print(" PPQ -> ");
        Serial.print(ticksPerStep);
        Serial.println(" ticks por step");
#endif
        
        // 4. Contar eventos totales (primera pasada)
        totalEvents = countEvents(midiFile);
        if (totalEvents == 0) {
            midiFile.close();
            return false;
        }
        
        // 4. Liberar buffer anterior si existe
        if (eventBuffer) {
            free(eventBuffer);
        }
        
        // 5. Allocar buffer - intentar en el área que prefieras
        size_t bufferSize = totalEvents * sizeof(MidiEvent);
        #ifdef ARK_DEBUG
        Serial.print("Allocando ");
        Serial.print(bufferSize);
        Serial.println(" bytes para buffer MIDI");
        #endif

        // Usar new si tienes espacio ahí
        // eventBuffer = new MidiEvent[totalEvents];
        // Para Teensy 4.1 con PSRAM:
        eventBuffer = (MidiEvent*)extmem_malloc(bufferSize);
        
        if (!eventBuffer) {
            #ifdef ARK_DEBUG
            Serial.println("Error: No hay memoria suficiente");
            #endif
            midiFile.close();
            return false;
        }
        
        // 6. Segunda pasada: cargar eventos
        midiFile.seek(0);
        parseAndStoreEvents(midiFile);
        midiFile.close();
        
        reset();
        return true;
    }
    
    void reset() {
        currentEvent = 0;
        tickAccumulator = 0;
        
        // Calcular el tick absoluto del primer evento
        if (totalEvents > 0) {
            nextEventTick = eventBuffer[0].deltaTicks;
        } else {
            nextEventTick = 0xFFFFFFFF;  // Sin eventos
        }
    }
    
    bool isActive() {
        return eventBuffer != nullptr && currentEvent < totalEvents;
    }
    
    // Obtener eventos para el tick actual
    // NOT IN USE
    bool getEventsAtTick(uint32_t targetTick, MidiEvent** events, uint8_t& count) {
        static MidiEvent tempEvents[32];  // Buffer temporal
        count = 0;
        
        while (currentEvent < totalEvents && count < 32) {
            if (tickAccumulator + eventBuffer[currentEvent].deltaTicks <= targetTick) {
                tickAccumulator += eventBuffer[currentEvent].deltaTicks;
                tempEvents[count++] = eventBuffer[currentEvent++];
            } else {
                break;
            }
        }
        
        *events = (count > 0) ? tempEvents : nullptr;
        return currentEvent < totalEvents;
    }

    // Nueva versión OPTIMIZADA de checkNextEvent
    MidiEvent* checkNextEvent(uint32_t currentTick) {
        // if (currentEvent >= totalEvents) return nullptr;// es redundante
        
        // Comparación simple y rápida
        if (nextEventTick <= currentTick) {
            // Hay evento(s) que procesar
            tickAccumulator += eventBuffer[currentEvent].deltaTicks;
            MidiEvent* event = &eventBuffer[currentEvent];
            currentEvent++;
            
            // Calcular el tick del SIGUIENTE evento (solo cuando procesamos uno)
            if (currentEvent < totalEvents) {
                nextEventTick = tickAccumulator + eventBuffer[currentEvent].deltaTicks;
            } else {
                nextEventTick = 0xFFFFFFFF;  // Valor máximo (no hay más eventos)
            }
            
            return event;
        }
        
        return nullptr;  // No hay evento en este tick
    }

    float getTicksPerStep() { return ticksPerStep; }
    uint32_t getTotalEvents() { return totalEvents; }
    // NOT IN USE
    uint32_t getCurrentEvent() { return currentEvent; }
};

// Crear una función auxiliar para evitar duplicación de código:
void processMidiFileEvent(MidiFilePlayer::MidiEvent* event) {
    if (!event) return;

    
    uint8_t type = event->status & 0xF0;
    uint8_t channel = (event->status & 0x0F) + 1;
#ifdef ARK_DEBUG
    Serial.print("midi file event, Channel ");
    Serial.println(channel);
#endif
    
    switch(type) {
        case 0x90:  // Note On
            if (event->data2 > 0) {
                handleNoteOn(channel, event->data1, event->data2);
               
#ifdef ARK_DEBUG
                Serial.println(event->data1);
                Serial.print(" note On ");
#endif
            } else {
                // Velocity 0 = Note Off
                handleNoteOff(channel, event->data1, event->data2);
                
            }
            break;
            
        case 0x80:  // Note Off
            handleNoteOff(channel, event->data1, event->data2);
            
            break;
            
        case 0xB0:  // Control Change
            storeCC(channel, event->data1, event->data2);
            
            break;
            
        case 0xE0:  // Pitch Bend
            {
                int pitchValue = (event->data2 << 7) | event->data1;
                
            }
            break;
            
        case 0xC0:  // Program Change
            
            break;
    }
}

FLASHMEM
void MidiFilePlayer::parseAndStoreEvents(File& file) {
    // Allocar buffer temporal en PSRAM
    TempEvent* tempBuffer = (TempEvent*)extmem_malloc(totalEvents * sizeof(TempEvent));
    if (!tempBuffer) {
        #ifdef ARK_DEBUG
        Serial.println("Error: No hay memoria para buffer temporal");
        #endif
        return;
    }
    
    uint32_t eventIndex = 0;
    
    // Saltar header
    file.seek(14);
    
    // PRIMERA PASADA: Recolectar TODOS los eventos de TODOS los tracks
    for (int track = 0; track < numTracks; track++) {
        char chunkType[4];
        file.read((uint8_t*)chunkType, 4);
        
        if (memcmp(chunkType, "MTrk", 4) != 0) {
            break;
        }
        
        uint32_t trackSize = read32Bit(file);
        uint32_t trackEnd = file.position() + trackSize;
        uint32_t absoluteTick = 0;  // Resetear para cada track
        uint8_t runningStatus = 0;
        
        while (file.position() < trackEnd && eventIndex < totalEvents) {
            // Leer delta time
            uint32_t deltaTime = readVarLength(file);
            absoluteTick += deltaTime;
            
            // Leer evento
            uint8_t statusByte = file.read();
            
            if (statusByte < 0x80) {
                // Running status
                statusByte = runningStatus;
                file.seek(file.position() - 1);
            } else {
                runningStatus = statusByte;
            }
            
            uint8_t type = statusByte & 0xF0;
            uint8_t channel = statusByte & 0x0F;
            
            // Almacenar eventos MIDI relevantes con absolute tick
            if (type == 0x80 || type == 0x90) {
                // Note Off/On
                uint8_t note = file.read();
                uint8_t velocity = file.read();
                
                tempBuffer[eventIndex].absoluteTick = absoluteTick;
                tempBuffer[eventIndex].status = statusByte;
                tempBuffer[eventIndex].data1 = note;
                tempBuffer[eventIndex].data2 = velocity;
                tempBuffer[eventIndex].channel = channel;
                eventIndex++;
                
            } else if (type == 0xB0) {
                // Control Change
                uint8_t controller = file.read();
                uint8_t value = file.read();
                
                tempBuffer[eventIndex].absoluteTick = absoluteTick;
                tempBuffer[eventIndex].status = statusByte;
                tempBuffer[eventIndex].data1 = controller;
                tempBuffer[eventIndex].data2 = value;
                tempBuffer[eventIndex].channel = channel;
                eventIndex++;
                
            } else if (type == 0xE0) {
                // Pitch Bend
                uint8_t lsb = file.read();
                uint8_t msb = file.read();
                
                tempBuffer[eventIndex].absoluteTick = absoluteTick;
                tempBuffer[eventIndex].status = statusByte;
                tempBuffer[eventIndex].data1 = lsb;
                tempBuffer[eventIndex].data2 = msb;
                tempBuffer[eventIndex].channel = channel;
                eventIndex++;
                
            } else if (type == 0xC0 || type == 0xD0) {
                // Program Change / Channel Aftertouch
                uint8_t data = file.read();
                
                tempBuffer[eventIndex].absoluteTick = absoluteTick;
                tempBuffer[eventIndex].status = statusByte;
                tempBuffer[eventIndex].data1 = data;
                tempBuffer[eventIndex].data2 = 0;
                tempBuffer[eventIndex].channel = channel;
                eventIndex++;
                
            } else if (type == 0xA0) {
                // Polyphonic Aftertouch
                file.read(); file.read();
                
            } else if (statusByte == 0xF0 || statusByte == 0xF7) {
                // SysEx
                uint32_t length = readVarLength(file);
                file.seek(file.position() + length);
                
            } else if (statusByte == 0xFF) {
                // Meta evento
                file.read(); // tipo de meta evento: no se usa ninguno
                uint32_t length = readVarLength(file);
                file.seek(file.position() + length);
            }
        }
    }
    
    totalEvents = eventIndex;
    #ifdef ARK_DEBUG
    Serial.print("Eventos recolectados: ");
    Serial.println(totalEvents);
    #endif

    // el recuento también incluye eventos que aquí no se guardan (aftertouch polifónico)
    if (totalEvents == 0) {
        extmem_free(tempBuffer);
        return;
    }

    // un archivo corrupto puede traer datos >= 128: thinEvents los usa como índice
    for (uint32_t i = 0; i < totalEvents; i++) {
        tempBuffer[i].data1 &= 0x7F;
        tempBuffer[i].data2 &= 0x7F;
    }

    // SEGUNDA PASADA: Ordenar eventos cronológicamente
    // Bubble sort simple (funciona bien para archivos MIDI pequeños/medianos)
    for (uint32_t i = 0; i < totalEvents - 1; i++) {
        for (uint32_t j = 0; j < totalEvents - i - 1; j++) {
            if (tempBuffer[j].absoluteTick > tempBuffer[j + 1].absoluteTick) {
                // Swap
                TempEvent temp = tempBuffer[j];
                tempBuffer[j] = tempBuffer[j + 1];
                tempBuffer[j + 1] = temp;
            }
        }
    }

    #ifdef ARK_DEBUG
    Serial.println("Eventos ordenados cronológicamente");
    #endif

    // THINNING: Reducir a máx 1 evento por (canal, tipo, key) por micro-step
    thinEvents(tempBuffer, totalEvents);
    
    // TERCERA PASADA: Calcular deltaTicks y copiar a eventBuffer
    uint32_t lastTick = 0;
    for (uint32_t i = 0; i < totalEvents; i++) {
        eventBuffer[i].deltaTicks = tempBuffer[i].absoluteTick - lastTick;
        eventBuffer[i].status = tempBuffer[i].status;
        eventBuffer[i].data1 = tempBuffer[i].data1;
        eventBuffer[i].data2 = tempBuffer[i].data2;
        eventBuffer[i].channel = tempBuffer[i].channel;
        lastTick = tempBuffer[i].absoluteTick;
    }
    
    // Liberar buffer temporal
    extmem_free(tempBuffer);

    #ifdef ARK_DEBUG
    Serial.print("Eventos almacenados con deltaTicks correctos: ");
    Serial.println(totalEvents);
    #endif
}
#endif // MIDI_FILE_PLAYER_H