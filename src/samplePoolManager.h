#ifndef sample_pool_manager_h
#define sample_pool_manager_h 1

#include <Arduino.h>
#include "SimplePlayback.h"
using namespace newdigate; // for AudioEventResponder

#define PREVIEW_W        158
#define PREVIEW_MIN_SPC  32   // samples/columna mínimos para modo largo
#define PREVIEW_PROBES   64   // lecturas máximas por columna
#define PREVIEW_SCALE    1310

struct SampleSlot {
    int16_t* buffer;
    uint32_t samples;
    uint16_t sampleId;
    uint8_t channels;
    uint8_t refCount;
    bool isOriginal;
    bool isLong;                    // estilo de dibujo
    bool previewReady;
    int8_t preview[PREVIEW_W][2];   // [0]=min, [1]=max
};



class SamplePoolManager {
private:
    
    SampleSlot slots[16];
public:
    SamplePoolManager() {
        for(int i = 0; i < 16; i++) {
            slots[i] = {nullptr, 0, 65535, 1, 0, false};
        }
    }
    
    ~SamplePoolManager() {
        clearAll();
    }
    
    // API para la aplicación externa
    bool loadSample(uint8_t slotIndex, uint16_t sampleId) {
        if(slotIndex >= 16) return false;
        
        uint8_t sampleNum = sampleId & 0x7F;
        uint8_t bankNum = sampleId >> 7;

        #ifdef ARK_DEBUG
        Serial.printf("[SPM] loadSample slot=%d bank=%d sample=%d (id=%d)\n", 
                      slotIndex, bankNum, sampleNum, sampleId);
        Serial.flush();
        #endif

        // Validar que el sample existe y es accesible
        bool sampleValid = (bankNum < MAX_SAMPLE_BANKS) 
                        && (sampleNum < maxWav[bankNum]) 
                        && audioTable[bankNum][sampleNum].valid;

        if(!sampleValid) {
            #ifdef ARK_DEBUG
            Serial.printf("[SPM]   INVALID bank=%d sample=%d (maxWav=%d), fallback 0:0\n", 
                          bankNum, sampleNum, 
                          (bankNum < MAX_SAMPLE_BANKS) ? maxWav[bankNum] : -1);
            Serial.flush();
            #endif
            
            // Fallback: sample 0 del banco 0
            sampleId = 0;
            bankNum = 0;
            sampleNum = 0;
            
            // Si ni siquiera el fallback existe, no cargar nada
            if(maxWav[0] == 0 || !audioTable[0][0].valid) {
                #ifdef ARK_DEBUG
                Serial.println("[SPM]   fallback 0:0 tampoco válido!");
                Serial.flush();
                #endif
                clearSlot(slotIndex);
                return false;
            }
        }

        // 1. Limpiar slot actual
        #ifdef ARK_DEBUG
        // Serial.printf("[SPM]   clearSlot(%d)...\n", slotIndex);
        // Serial.flush();
        #endif
        clearSlot(slotIndex);
        #ifdef ARK_DEBUG
        // Serial.printf("[SPM]   clearSlot(%d) OK\n", slotIndex);
        // Serial.flush();
        #endif
        
        // 2. Buscar si ya existe este sampleId en otro slot
        for(int i = 0; i < 16; i++) {
            if(i != slotIndex && slots[i].sampleId == sampleId && slots[i].buffer != nullptr) {
                // Encontrar el ORIGINAL para incrementar su refCount
                int orig = -1;
                for(int j = 0; j < 16; j++) {
                    if(slots[j].buffer == slots[i].buffer && slots[j].isOriginal) {
                        orig = j;
                        break;
                    }
                }
                
                // Reutilizar buffer existente
                slots[slotIndex].buffer = slots[i].buffer;
                slots[slotIndex].samples = slots[i].samples;
                slots[slotIndex].sampleId = slots[i].sampleId;
                slots[slotIndex].channels = slots[i].channels;
                slots[slotIndex].isOriginal = false;
                
                if (orig >= 0) {
                    slots[orig].refCount++;
                }
                slots[slotIndex].refCount = 0; // las copias no necesitan refCount

                memcpy(slots[slotIndex].preview, slots[i].preview, sizeof(slots[i].preview));
                slots[slotIndex].isLong       = slots[i].isLong;
                slots[slotIndex].previewReady = slots[i].previewReady;

                #ifdef ARK_DEBUG
                // Serial.printf("[SPM]   REUSED from slot %d (orig=%d)\n", i, orig);
                // Serial.flush();
                #endif

                #ifdef SAMPLE_POOL_DEBUG
                Serial.print("Sample reutilizado en slot "); 
                Serial.print(slotIndex); 
                Serial.print(" desde slot "); 
                Serial.println(i);
                #endif
                return true;
            }
        }
        
        // 3. Cargar nuevo sample desde SD
        #ifdef ARK_DEBUG
        // Serial.printf("[SPM]   no reuse, calling loadNewSample...\n");
        // Serial.flush();
        #endif
        bool result = loadNewSample(slotIndex, sampleId);
        #ifdef ARK_DEBUG
        // Serial.printf("[SPM]   loadNewSample returned %s\n", result ? "OK" : "FAIL");
        // Serial.flush();
        #endif
        return result;
    }
    
    // API para el device
    int16_t* getBuffer(uint8_t slotIndex) {
        return (slotIndex < 16) ? slots[slotIndex].buffer : nullptr;
    }
    
    // esta función devuelve el número total de samples (NO samples por canal)
    uint32_t getSamples(uint8_t slotIndex) {
        return (slotIndex < 16) ? slots[slotIndex].samples : 0;
    }
    
    // NOT IN USE
    uint16_t getSampleId(uint8_t slotIndex) {
        return (slotIndex < 16) ? slots[slotIndex].sampleId : 65535;
    }
    
    uint8_t getChannels(uint8_t slotIndex) {
        return (slotIndex < 16) ? slots[slotIndex].channels : 1;
    }
    
    bool isSlotLoaded(uint8_t slotIndex) {
        return (slotIndex < 16) && (slots[slotIndex].buffer != nullptr);
    }
    
    // NOT IN USE
    bool isStereo(uint8_t slotIndex) {
        return (slotIndex < 16) && (slots[slotIndex].channels == 2);
    }
    
    // Información para UI
    // NOT IN USE
    void getSlotInfo(uint8_t slotIndex, char* info, size_t maxLen) {
        if(slotIndex >= 16 || !slots[slotIndex].buffer) {
            snprintf(info, maxLen, "Slot %d: Empty", slotIndex);
            return;
        }
        
        uint8_t sampleNum = slots[slotIndex].sampleId & 0x7F;
        uint8_t bankNum = slots[slotIndex].sampleId >> 7;
        const char* shared = slots[slotIndex].isOriginal ? "" : " (shared)";
        const char* chType = slots[slotIndex].channels == 2 ? "[ST]" : "[M]";
        
        snprintf(info, maxLen, "Slot %d: Bank %d Sample %d %s%s", 
                slotIndex, bankNum, sampleNum, chType, shared);
    }

private:
    // ===================================================================
    // FUNCIÓN CORREGIDA - FIX DEL BUG DE REFERENCE COUNTING
    // ===================================================================
    void clearSlot(uint8_t slotIndex) {
        if(slots[slotIndex].buffer != nullptr) {
            #ifdef ARK_DEBUG
            // Serial.printf("[SPM]     clearSlot(%d): buf=0x%08X orig=%d ref=%d id=%d\n",
            //               slotIndex, (uint32_t)slots[slotIndex].buffer, 
            //               slots[slotIndex].isOriginal, slots[slotIndex].refCount,
            //               slots[slotIndex].sampleId);
            // Serial.flush();
            #endif

            // Buscar el slot ORIGINAL (el que tiene isOriginal=true)
            int originalSlot = -1;
            for(int i = 0; i < 16; i++) {
                if(slots[i].buffer == slots[slotIndex].buffer && slots[i].isOriginal) {
                    originalSlot = i;
                    break;
                }
            }
            
            #ifdef ARK_DEBUG
            // Serial.printf("[SPM]     originalSlot=%d\n", originalSlot);
            // Serial.flush();
            #endif

            // Decrementar el refCount del slot original
            if(originalSlot >= 0) {
                slots[originalSlot].refCount--;
                #ifdef SAMPLE_POOL_DEBUG
                Serial.print("Slot ");
                Serial.print(slotIndex);
                Serial.print(" limpiado. RefCount ahora: ");
                Serial.println(slots[originalSlot].refCount);
                #endif
                
                // Si llegamos a 0, liberar memoria
                if(slots[originalSlot].refCount == 0) {
                    #ifdef ARK_DEBUG
                    Serial.printf("[SPM]     refCount=0, freeing 0x%08X...\n", 
                                  (uint32_t)slots[originalSlot].buffer);
                    Serial.flush();
                    #endif

                    extmem_free(slots[originalSlot].buffer);
                    PSRAM_RELAX;

                    #ifdef ARK_DEBUG
                    // Serial.println("[SPM]     extmem_free OK");
                    // Serial.flush();
                    #endif

                    #ifdef SAMPLE_POOL_DEBUG
                    Serial.print("Buffer liberado (refCount=0) desde slot ");
                    Serial.println(originalSlot);
                    #endif
                    // Limpiar el slot original para evitar double free en clearAll()
                    if(originalSlot != slotIndex) {
                        slots[originalSlot] = {nullptr, 0, 65535, 1, 0, false};
                    }
                }
                // Si el slot original es el que estamos limpiando, transferir ownership
                else if(originalSlot == slotIndex) {
                    #ifdef ARK_DEBUG
                    // Serial.printf("[SPM]     transferring ownership from slot %d\n", slotIndex);
                    // Serial.flush();
                    #endif

                    // Encontrar el primer slot que use este buffer
                    for(int i = 0; i < 16; i++) {
                        if(i != slotIndex && slots[i].buffer == slots[slotIndex].buffer) {
                            slots[i].isOriginal = true;
                            slots[i].refCount = slots[originalSlot].refCount;
                            #ifdef ARK_DEBUG
                            // Serial.printf("[SPM]     ownership -> slot %d (ref=%d)\n", 
                            //               i, slots[i].refCount);
                            // Serial.flush();
                            #endif

                            #ifdef SAMPLE_POOL_DEBUG
                            Serial.print("Ownership transferido del slot ");
                            Serial.print(slotIndex);
                            Serial.print(" al slot ");
                            Serial.print(i);
                            Serial.print(" (refCount=");
                            Serial.print(slots[i].refCount);
                            Serial.println(")");
                            #endif
                            break;
                        }
                    }
                }
            }
            
            // Limpiar el slot actual
            slots[slotIndex] = {nullptr, 0, 65535, 1, 0, false};
        }
    }
    // ===================================================================
    
    bool loadNewSample(uint8_t slotIndex, uint16_t sampleId) {
        uint8_t sampleNum = sampleId & 0x7F;
        uint8_t bankNum = sampleId >> 7;
        
        // Bounds check (redundante con loadSample pero por seguridad)
        if(bankNum >= MAX_SAMPLE_BANKS || sampleNum >= maxWav[bankNum]) {
            #ifdef ARK_DEBUG
            Serial.printf("[SPM]   OUT OF BOUNDS: bank=%d/%d sample=%d/%d\n",
                          bankNum, MAX_SAMPLE_BANKS, sampleNum, maxWav[bankNum]);
            Serial.flush();
            #endif
            return false;
        }

        // Verificar que el sample es válido
        if(!audioTable[bankNum][sampleNum].valid) {
            #ifdef ARK_DEBUG
            // Serial.printf("[SPM]   FAIL: audioTable[%d][%d] not valid\n", bankNum, sampleNum);
            // Serial.flush();
            #endif
            #ifdef SAMPLE_POOL_DEBUG
            Serial.println("ERROR: Sample no válido en tabla");
            #endif
            return false;
        }
        
        // Obtener info desde la tabla
        uint8_t channels = audioTable[bankNum][sampleNum].channels;
        uint32_t samples = audioTable[bankNum][sampleNum].size;  // Ya son samples
        uint32_t fileSize = samples * channels * 2;  // Calcular bytes totales
        
        char filename[50];
        sprintf(filename, "SAMPLES/%d/%s", bankNum + 1, audioTable[bankNum][sampleNum].fileName);
        
        #ifdef ARK_DEBUG
        Serial.printf("[SPM]   file: %s (%lu bytes, %lu samples, ch=%d)\n", 
                      filename, fileSize, samples, channels);
        Serial.flush();
        #endif

        // Abrir archivo
        #ifdef ARK_DEBUG
        // Serial.println("[SPM]   disableResponse...");
        // Serial.flush();
        #endif
        // AudioEventResponder::disableResponse();

        #ifdef ARK_DEBUG
        Serial.println("[SPM]   SD.open...");
        Serial.flush();
        #endif
        File audioFile = SD.open(filename);
        if (!audioFile) {
            #ifdef ARK_DEBUG
            // Serial.printf("[SPM]   FAIL: SD.open(%s) failed\n", filename);
            // Serial.flush();
            #endif
            #ifdef SAMPLE_POOL_DEBUG
            Serial.print("ERROR: No se pudo abrir ");
            Serial.println(filename);
            #endif

            // AudioEventResponder::enableResponse();

            return false;
        }
        
        #ifdef ARK_DEBUG
        // Serial.printf("[SPM]   SD.open OK, file.size=%lu\n", audioFile.size());
        // Serial.flush();
        #endif

        // Verificar tamaño del archivo
        if(audioFile.size() != fileSize) {
            #ifdef ARK_DEBUG
            // Serial.printf("[SPM]   WARNING: size mismatch! expected=%lu actual=%lu\n", 
            //               fileSize, audioFile.size());
            // Serial.flush();
            #endif
            #ifdef SAMPLE_POOL_DEBUG
            Serial.print("WARNING: Tamaño de archivo no coincide. Esperado: ");
            Serial.print(fileSize);
            Serial.print(", Real: ");
            Serial.println(audioFile.size());
            #endif
            // Continuar de todos modos usando el tamaño real
            fileSize = audioFile.size();
            samples = fileSize / (channels * 2);
        }
        
        // Reservar memoria
        #ifdef ARK_DEBUG
        // Serial.printf("[SPM]   extmem_malloc(%lu)...\n", fileSize);
        // Serial.flush();
        #endif

        int16_t* buffer = (int16_t*)extmem_malloc(fileSize);
        PSRAM_RELAX;

        if (!buffer) {
            #ifdef ARK_DEBUG
            Serial.printf("[SPM]   FAIL: extmem_malloc returned NULL (requested %lu bytes)\n", fileSize);
            Serial.flush();
            #endif
            #ifdef SAMPLE_POOL_DEBUG
            Serial.println("ERROR: No hay memoria EXTMEM disponible");
            #endif
            audioFile.close();
            // AudioEventResponder::enableResponse();
            return false;
        }
        
        #ifdef ARK_DEBUG
        Serial.printf("[SPM]   extmem_malloc OK -> 0x%08X\n", (uint32_t)buffer);
        Serial.flush();
        #endif

        // Leer archivo
        #ifdef ARK_DEBUG
        Serial.printf("[SPM]   reading %lu bytes...\n", fileSize);
        Serial.flush();
        #endif

        size_t bytesRead = audioFile.read((uint8_t*)buffer, fileSize);
        
        #ifdef ARK_DEBUG
        Serial.printf("[SPM]   read %lu / %lu bytes\n", bytesRead, fileSize);
        Serial.flush();
        #endif

        audioFile.close();
        // AudioEventResponder::enableResponse();

        if(bytesRead != fileSize) {
            #ifdef ARK_DEBUG
            Serial.printf("[SPM]   FAIL: incomplete read (%lu / %lu)\n", bytesRead, fileSize);
            Serial.flush();
            #endif
            #ifdef SAMPLE_POOL_DEBUG
            Serial.println("ERROR: Lectura incompleta del archivo");
            #endif
            extmem_free(buffer);
            PSRAM_RELAX;
            return false;
        }
        
        // Guardar en slot
        slots[slotIndex] = {buffer, samples, sampleId, channels, 1, true};
        generatePreview(slotIndex);

        #ifdef ARK_DEBUG
        Serial.printf("[SPM]   LOADED slot=%d bank=%d sample=%d %s %lu samples @ 0x%08X\n",
                      slotIndex, bankNum, sampleNum, 
                      channels == 2 ? "[ST]" : "[M]", samples, (uint32_t)buffer);
        Serial.flush();
        #endif

        #ifdef SAMPLE_POOL_DEBUG
        Serial.print("Nuevo sample cargado en slot ");
        Serial.print(slotIndex);
        Serial.print(" - Bank:");
        Serial.print(bankNum);
        Serial.print(" Sample:");
        Serial.print(sampleNum);
        Serial.print(" ");
        Serial.print(channels == 2 ? "[STEREO]" : "[MONO]");
        Serial.print(" ");
        Serial.print(samples);
        Serial.println(" samples");
        #endif
        
        return true;
    }

    void generatePreview(uint8_t slotIndex) {
        SampleSlot& s = slots[slotIndex];
        s.previewReady = false;
        if (!s.buffer || s.samples == 0) return;

        s.isLong = (s.samples / PREVIEW_W) >= PREVIEW_MIN_SPC;

        if (!s.isLong) {
            float d = s.samples / (float)PREVIEW_W;
            for (int i = 0; i < PREVIEW_W; i++) {
                uint32_t idx = (uint32_t)(d * i) * s.channels;
                int8_t v = s.buffer[idx] / PREVIEW_SCALE;
                s.preview[i][0] = v;
                s.preview[i][1] = v;
            }
        } else {
            uint32_t total = s.samples * s.channels;   // índices crudos
            for (int i = 0; i < PREVIEW_W; i++) {
                uint32_t a = (uint32_t)((uint64_t)total * i / PREVIEW_W);
                uint32_t b = (uint32_t)((uint64_t)total * (i + 1) / PREVIEW_W);
                if (b <= a) b = a + 1;
                if (b > total) b = total;

                uint32_t stride = (b - a) / PREVIEW_PROBES;
                if (stride < 1) stride = 1;

                int16_t mn = 32767, mx = -32768;
                for (uint32_t k = a; k < b; k += stride) {
                    int16_t v = s.buffer[k];
                    if (v < mn) mn = v;
                    if (v > mx) mx = v;
                }
                s.preview[i][0] = mn / PREVIEW_SCALE;
                s.preview[i][1] = mx / PREVIEW_SCALE;
            }
        }
        s.previewReady = true;
    }
public:    

    void clearAll() {
        #ifdef ARK_DEBUG
        Serial.println("[SPM] clearAll() start");
        for(int i = 0; i < 16; i++) {
            if(slots[i].buffer) {
                Serial.printf("[SPM]   slot[%d]: buf=0x%08X samples=%lu ch=%d ref=%d orig=%d id=%d\n",
                    i, (uint32_t)slots[i].buffer, slots[i].samples,
                    slots[i].channels, slots[i].refCount, slots[i].isOriginal, slots[i].sampleId);
            }
        }
        Serial.flush();

        Serial.println("vaciando sample pool...");
        #endif

        // Limpiar en orden inverso para que los slots compartidos
        // se limpien antes que los originales
        for(int i = 15; i >= 0; i--) {
            clearSlot(i);
        }

        #ifdef ARK_DEBUG
        Serial.println("sample pool eliminado!");
        #endif
    }

    const int8_t* getPreview(uint8_t slotIndex) {
        if (slotIndex >= 16 || !slots[slotIndex].previewReady) return nullptr;
        return &slots[slotIndex].preview[0][0];
    }
    
    bool isPreviewLong(uint8_t slotIndex) {
        return (slotIndex < 16) && slots[slotIndex].isLong;
    }
};

#endif // sample_pool_manager_h