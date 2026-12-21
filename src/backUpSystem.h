#ifndef BACK_UP_SYSTEM_H
#define BACK_UP_SYSTEM_H
#include <Arduino.h>
#include "seqData.h"

// en modLanes.h: aplicar lo que deshace un undo del proyecto o del master track
void applyProjectAfterUndo(uint8_t oldFv, uint8_t oldMixerMode);
void refreshMasterLanesAfterUndo(uint8_t p);

#define MAX_BACKUPS 10

struct deviceOutBackup
{
    uint8_t devOut[MAX_TRACKS];
};

class BackupSystem {
    
private:
    uint8_t backUpLevel;
    bool newBackup;


    struct BackUp {
        uint8_t backUpType;
        uint8_t backUpTrack;
        uint8_t backUpPattern;
        uint8_t backUpPart; // usamos este para tukraScene tb
        void* backUpPointer;
        size_t dataSize;
    };

    BackUp backUpArray[MAX_BACKUPS];

    // Función helper para liberar memoria EXTMEM
    void freeBackupData(BackUp& backup) {
        if (backup.backUpPointer != nullptr) {
            extmem_free(backup.backUpPointer);
            backup.backUpPointer = nullptr;
        }
    }

public:
    BackupSystem() : backUpLevel(0), newBackup(false) {
        // Inicializar array
        for (int i = 0; i < MAX_BACKUPS; i++) {
            backUpArray[i].backUpPointer = nullptr;
            backUpArray[i].dataSize = 0;
        }
    }

    ~BackupSystem() {
        // Limpiar todos los backups al destruir
        clearAllBackups();
    }

    // Función principal para auto-backup inteligente
    bool autoBackup(uint8_t backupType, uint8_t track, uint8_t pattern, uint8_t part_ = 0) {
        // Si no hay backups, crear el primero
        if (backUpLevel == 0) {
            return addBackup(backupType, track, pattern, part_);
        }
        
        // Verificar si el último backup es del mismo contexto
        BackUp& lastBackup = backUpArray[backUpLevel - 1];
        bool backupExist = false;
        switch(backupType)
        {
            case BACKUP_TRACK:
                if(lastBackup.backUpType == backupType && 
                    lastBackup.backUpTrack == track && 
                    lastBackup.backUpPattern == pattern)
                backupExist = true;
                break;
            case BACKUP_PATTERN:
                if(lastBackup.backUpType == backupType && 
                    lastBackup.backUpPattern == pattern)
                backupExist = true;
                break;
            case BACKUP_CHANNEL:
                if(lastBackup.backUpType == backupType && 
                    lastBackup.backUpTrack == track)
                backupExist = true;
                break;
            case BACKUP_SCENE:
                if(lastBackup.backUpType == backupType && 
                    lastBackup.backUpTrack == track && 
                    lastBackup.backUpPart == part_) // part se usa para scene...
                backupExist = true;
                break;
            case BACKUP_PART:
                if(lastBackup.backUpType == backupType &&
                    lastBackup.backUpPart == part_)
                backupExist = true;
                break;
            case BACKUP_PROJECT:
                if(lastBackup.backUpType == backupType) 
                backupExist = true;
                break;
            case BACKUP_OUTPUTS:
                if(lastBackup.backUpType == backupType) 
                backupExist = true;
                break;
            case BACKUP_SCENE_ALL_TRACKS:
                if(lastBackup.backUpType == backupType && 
                    lastBackup.backUpPart == part_) // part se usa para scene...
                backupExist = true;
                break;

            case BACKUP_MASTER_TRACK:
                if(lastBackup.backUpType == backupType && 
                    lastBackup.backUpPattern == pattern) // part se usa para scene...
                backupExist = true;
                break;   
        }
        if (backupExist == true) {
            // Ya existe backup para este contexto, no crear nuevo
            return true;
        }
        
        // Contexto diferente, crear nuevo backup
        return addBackup(backupType, track, pattern, part_);
    }

    bool autoBackupTrack(uint8_t track, uint8_t pattern, uint8_t part_ = 0) {
        // Si no hay backups, crear el primero
        if (backUpLevel == 0) {
            return addBackup(BACKUP_TRACK, track, pattern, part_);
        }
        
        // Verificar si el último backup es del mismo contexto
        BackUp& lastBackup = backUpArray[backUpLevel - 1];
        
        if (lastBackup.backUpType == BACKUP_TRACK && 
            lastBackup.backUpTrack == track && 
            lastBackup.backUpPattern == pattern 
            // && lastBackup.backUpPart == part_ // no necesitamos check la parte
        ) {
            // Ya existe backup para este contexto, no crear nuevo
            return true;
        }
        
        // Contexto diferente, crear nuevo backup
        return addBackup(BACKUP_TRACK, track, pattern, part_);
    }

    // Función principal para auto-backup inteligente
    bool autoBackupChannel(uint8_t track, uint8_t pattern, uint8_t part_ = 0) {
        // Si no hay backups, crear el primero
        if (backUpLevel == 0) {
            return addBackup(BACKUP_CHANNEL, track, pattern, part_);
        }
        
        // Verificar si el último backup es del mismo contexto
        BackUp& lastBackup = backUpArray[backUpLevel - 1];
        
        if (lastBackup.backUpType == BACKUP_CHANNEL && 
            lastBackup.backUpTrack == track 
            // && lastBackup.backUpPattern == pattern 
            // && lastBackup.backUpPart == part_ // no necesitamos check la parte
        ) {
            // Ya existe backup para este contexto, no crear nuevo
            return true;
        }
        
        // Contexto diferente, crear nuevo backup
        return addBackup(BACKUP_CHANNEL, track, pattern, part_);
    }

    // Función para forzar backup manual (cuando sea necesario)
    // NOT IN USE
    bool forceBackup(uint8_t type, uint8_t track, uint8_t pattern, uint8_t part_ = 0) {
        return addBackup(type, track, pattern, part_);
    }

    bool addBackup(uint8_t type, uint8_t track, uint8_t pattern, uint8_t part_) {
        // Si el array está lleno, eliminar el más antiguo
        if (backUpLevel >= MAX_BACKUPS) {
            freeBackupData(backUpArray[0]);
            
            // Mover todos los elementos una posición hacia adelante
            for (int i = 0; i < MAX_BACKUPS - 1; i++) {
                backUpArray[i] = backUpArray[i + 1];
            }
            backUpLevel = MAX_BACKUPS - 1;
        }

        BackUp& newBackup = backUpArray[backUpLevel];
        newBackup.backUpType = type;
        newBackup.backUpTrack = track;
        newBackup.backUpPattern = pattern;
        newBackup.backUpPart = part_;
        newBackup.backUpPointer = nullptr;

        // Crear copia específicamente en EXTMEM según el tipo
        switch (type) {
            case BACKUP_TRACK: {
                if (pattern < MAX_PATTERNS && track < MAX_TRACKS) {
                    tukraTrack* backUpTrack = (tukraTrack*)extmem_malloc(sizeof(tukraTrack));
                    if (backUpTrack != nullptr) {
                        *backUpTrack = pat[pattern].trk[track];  // Copia desde EXTMEM a EXTMEM
                        newBackup.backUpPointer = backUpTrack;
                        newBackup.dataSize = sizeof(tukraTrack);
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_TRACK");
                        #endif

                        return false;
                    }
                }
                break;
            }
            
            case BACKUP_PATTERN: {
                if (pattern < MAX_PATTERNS) {
                    tukraPattern* backUpPattern = (tukraPattern*)extmem_malloc(sizeof(tukraPattern));
                    if (backUpPattern != nullptr) {
                        *backUpPattern = pat[pattern];  // Copia desde EXTMEM a EXTMEM
                        newBackup.backUpPointer = backUpPattern;
                        newBackup.dataSize = sizeof(tukraPattern);
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_PATTERN");
                        #endif

                        return false;
                    }
                }
                break;
            }
            
            case BACKUP_CHANNEL: {
                if (track < MAX_TRACKS) {
                    tukraChannel* backUpChannel = (tukraChannel*)extmem_malloc(sizeof(tukraChannel));
                    if (backUpChannel != nullptr) {
                        *backUpChannel = chan[track];  // Copia desde EXTMEM a EXTMEM
                        newBackup.backUpPointer = backUpChannel;
                        newBackup.dataSize = sizeof(tukraChannel);
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_CHANNEL");
                        #endif

                        return false;
                    }
                }
                break;
            }
            
            case BACKUP_SCENE: {
                if (track < MAX_TRACKS) {
                    tukraScene* backUpScene = (tukraScene*)extmem_malloc(sizeof(tukraScene));
                    if (backUpScene != nullptr) {
                        *backUpScene = chan[track].scn[newBackup.backUpPart];  // Copia desde EXTMEM a EXTMEM
                        newBackup.backUpPointer = backUpScene;
                        newBackup.dataSize = sizeof(tukraScene);
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_SCENE");
                        #endif

                        return false;
                    }
                }
                break;
            }
            
            case BACKUP_PART: {
                
                // En lugar de copiar todo el struct, solo copias la parte específica
                uint8_t* backUpPart = (uint8_t*)extmem_malloc(65 * sizeof(uint8_t));
                if (backUpPart != nullptr) {
                    memcpy(backUpPart, part[newBackup.backUpPart], 65 * sizeof(uint8_t));
                    newBackup.backUpPointer = backUpPart;
                    newBackup.dataSize = 65 * sizeof(uint8_t);    
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_PART");
                        #endif

                        return false;
                    }
                // }
                break;
            }

            case BACKUP_PROJECT: {
                if (track < MAX_TRACKS) {
                    tukraProject* backUpProject = (tukraProject*)extmem_malloc(sizeof(tukraProject));
                    if (backUpProject != nullptr) {
                        *backUpProject = prj;  // Copia desde EXTMEM a EXTMEM
                        newBackup.backUpPointer = backUpProject;
                        newBackup.dataSize = sizeof(tukraProject);
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_PROJECT");
                        #endif

                        return false;
                    }
                }
                break;
            }
            case BACKUP_MASTER_TRACK: {
                if (pattern < MAX_PATTERNS) {
                    masterTrack* backUpMasterTrk = (masterTrack*)extmem_malloc(sizeof(masterTrack));
                    if (backUpMasterTrk != nullptr) {
                        *backUpMasterTrk = pat[pattern].master;  // Copia desde EXTMEM a EXTMEM
                        newBackup.backUpPointer = backUpMasterTrk;
                        newBackup.dataSize = sizeof(masterTrack);
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_MASTER_TRACK");
                        #endif

                        return false;
                    }
                }
                break;
            }

            case BACKUP_OUTPUTS: {
                if(deviceOutBackup* backUpOuts = (deviceOutBackup*)extmem_malloc(sizeof(deviceOutBackup)))
                {
                    if(backUpOuts != nullptr)
                    {
                        for(int i = 0; i < MAX_TRACKS; i++)
                        {
                            backUpOuts->devOut[i] = chan[i].deviceOut; 
                        }
                        newBackup.backUpPointer = backUpOuts;
                        newBackup.dataSize = sizeof(deviceOutBackup);
                    }
                } else {
                    #ifdef ARK_DEBUG
                    Serial.println("Error: No se pudo allocar EXTMEM para BACKUP_OUTPUTS");
                    #endif

                    return false;
                }
                break;
            }
            
            case BACKUP_SCENE_ALL_TRACKS: {
                if (track < MAX_TRACKS) {
                    // Alocar memoria para 16 escenas de golpe
                    tukraScene* backUpScene = (tukraScene*)extmem_malloc(16 * sizeof(tukraScene));
                    if (backUpScene != nullptr) {
                        // Copiar las 16 escenas
                        for (int i = 0; i < 16; i++) {
                            backUpScene[i] = chan[i].scn[newBackup.backUpPart];  // Copia cada escena
                        }
                        newBackup.backUpPointer = backUpScene;  // Guardas el puntero al inicio
                        newBackup.dataSize = 16 * sizeof(tukraScene);
                    } else {
                        #ifdef ARK_DEBUG
                        Serial.println("Error: No se pudo allocar EXTMEM para 16 BACKUP_SCENE");
                        #endif

                        return false;
                    }
                }
                break;
            }
            
            
            default:
                #ifdef ARK_DEBUG
                Serial.println("Error: Tipo de backup no válido");
                #endif

                return false;
        }

        if (newBackup.backUpPointer != nullptr) {
            backUpLevel++;
            this->newBackup = true;
            return true;
        }
        
        return false;
    }

    bool restoreLastBackup() {
        if (backUpLevel == 0) {
            return false; // No hay backups
        }
        
        // Obtener el último backup
        BackUp& lastBackup = backUpArray[backUpLevel - 1];
        
        if (lastBackup.backUpPointer == nullptr) {
            return false;
        }
        
        // Restaurar según el tipo
        bool restored = false;
        switch (lastBackup.backUpType) {
            case BACKUP_TRACK: {
                if (lastBackup.backUpPattern < MAX_PATTERNS && lastBackup.backUpTrack < MAX_TRACKS) {
                    tukraTrack* sourceTrack = static_cast<tukraTrack*>(lastBackup.backUpPointer);
                    pat[lastBackup.backUpPattern].trk[lastBackup.backUpTrack] = *sourceTrack;
                    restored = true;
                }
                break;
            }
            
            case BACKUP_PATTERN: {
                if (lastBackup.backUpPattern < MAX_PATTERNS) {
                    tukraPattern* sourcePattern = static_cast<tukraPattern*>(lastBackup.backUpPointer);
                    pat[lastBackup.backUpPattern] = *sourcePattern;
                    restored = true;
                }
                break;
            }
            
            case BACKUP_MASTER_TRACK: {
                if (lastBackup.backUpPattern < MAX_PATTERNS) {
                    masterTrack* sourceMasterTrack = static_cast<masterTrack*>(lastBackup.backUpPointer);
                    pat[lastBackup.backUpPattern].master = *sourceMasterTrack;
                    refreshMasterLanesAfterUndo(lastBackup.backUpPattern);
                    restored = true;
                }
                break;
            }
            
            case BACKUP_CHANNEL: {
                if (lastBackup.backUpTrack < MAX_TRACKS) {
                    tukraChannel* sourceChannel = static_cast<tukraChannel*>(lastBackup.backUpPointer);
                    chan[lastBackup.backUpTrack] = *sourceChannel;
                    restored = true;
                }
                break;
            }
            
            case BACKUP_SCENE: {
                if (lastBackup.backUpPart < MAX_SCENES && lastBackup.backUpTrack < MAX_TRACKS) {
                    tukraScene* sourceScene = static_cast<tukraScene*>(lastBackup.backUpPointer);
                    chan[lastBackup.backUpTrack].scn[lastBackup.backUpPart] = *sourceScene;
                    // dos posibilidades:
                    // selScene++;
                    // setScene(selScene - 1);
                    // o esta:
                    for(int i = 0; i <= TRKSCN_MIX_FX2; i++)
                    {
                        updateScene(i, lastBackup.backUpTrack);
                    }
                    restored = true;
                }
                break;
            }
            
            case BACKUP_PART: {
                uint8_t* sourcePart = static_cast<uint8_t*>(lastBackup.backUpPointer);
                memcpy(part[lastBackup.backUpPart], sourcePart, lastBackup.dataSize);
                restored = true;
                break;
            }

            case BACKUP_PROJECT: {
                tukraProject* sourceProject = static_cast<tukraProject*>(lastBackup.backUpPointer);
                const uint8_t oldFv = prj.fv, oldMixerMode = prj.masterMixerActive;
                // las salidas de los tracks no se deshacen: chan[].deviceOut no se restaura y quedarían
                // desparejas (las de los buses y el clock/reset van en ext, fuera de prj)
                uint8_t routeOuts[8];
                memcpy(routeOuts, prj.trackOuts, sizeof(routeOuts));
                prj = *sourceProject;
                memcpy(prj.trackOuts, routeOuts, sizeof(routeOuts));
                prj.masterMixerActive = oldMixerMode;
                applyProjectAfterUndo(oldFv, oldMixerMode);
                restored = true;
                break;
            }
            
            case BACKUP_OUTPUTS: {
                    deviceOutBackup* sourceOuts = static_cast<deviceOutBackup*>(lastBackup.backUpPointer);
                    for(int i = 0; i < MAX_TRACKS; i++)
                    {
                        uint8_t newOut = sourceOuts->devOut[i];
                        if(chan[i].deviceOut != newOut)
                        {
                            chan[i].deviceOut = newOut;
                            connectDevice(i);
                        }
                    }
                    restored = true;
                break;
            }

            case BACKUP_SCENE_ALL_TRACKS: {
                    tukraScene* sourceScene = static_cast<tukraScene*>(lastBackup.backUpPointer);
                    for(int i = 0; i < 16; i++)
                    {
                        chan[i].scn[lastBackup.backUpPart] = sourceScene[i];
                        // no se si aqui necesitamos refrescar algo...
                    }
                    selScene++;
                    setScene(selScene - 1);
                    restored = true;
                
                break;
            }
        
            
        }

        // Si se restauró correctamente, liberar y eliminar el backup
        // esto no me convence, si algo falla no podemos volver atras
        if (restored) {
            freeBackupData(lastBackup);
            backUpLevel--;
            lastBackup.backUpPointer = nullptr;
        }
        
        return restored;
    }

    // NOT IN USE
    void removeBackup(uint8_t index) {
        if (index >= backUpLevel) return;
        
        freeBackupData(backUpArray[index]);
        
        // Mover elementos hacia adelante para llenar el hueco
        for (int i = index; i < backUpLevel - 1; i++) {
            backUpArray[i] = backUpArray[i + 1];
        }
        
        backUpLevel--;
        backUpArray[backUpLevel].backUpPointer = nullptr;
    }

    void clearAllBackups() {
        for (int i = 0; i < backUpLevel; i++) {
            freeBackupData(backUpArray[i]);
        }
        backUpLevel = 0;
        newBackup = false;
    }

    // NOT IN USE
    // uint8_t getBackupCount() const {
    //     return backUpLevel;
    // }

    // NOT IN USE
    // bool hasNewBackup() const {
    //     return newBackup;
    // }

    // NOT IN USE
    // void clearNewBackupFlag() {
    //     newBackup = false;
    // }

    // Función para obtener info del último backup como const char*
    // void getLastBackupInfo(char* infoBuffer, size_t bufferSize) {
    void getLastBackupInfo() {
        // static char infoBuffer[64]; // Buffer estático para mantener el string
        char infoBuffer[40];
        size_t bufferSize = sizeof(infoBuffer);
        if (backUpLevel == 0) {
            strcpy(infoBuffer, "Nothing to Undo");
            printMsg(infoBuffer, false);
            return;
        }
        
        BackUp& lastBackup = backUpArray[backUpLevel - 1];
        
        // Determinar el tipo de backup
        switch (lastBackup.backUpType) {
            case BACKUP_TRACK:
                snprintf(infoBuffer, bufferSize, "Restore edits on track %d pattern %d?", 
                          lastBackup.backUpTrack + 1, 
                          lastBackup.backUpPattern + 1);
                break;
            case BACKUP_PATTERN:
            case BACKUP_MASTER_TRACK:
                snprintf(infoBuffer, bufferSize, "Restore edits on pattern %d?", 
                        lastBackup.backUpPattern + 1);
                break;
            case BACKUP_CHANNEL:
                snprintf(infoBuffer, bufferSize, "Restore settings on track %d?", 
                        lastBackup.backUpTrack + 1);
                break;
            case BACKUP_SCENE:
                snprintf(infoBuffer, bufferSize, "Restore edits on track %d scene %d?", //); 
                    lastBackup.backUpTrack + 1, lastBackup.backUpPart + 1);
                break;
            case BACKUP_PART:
                snprintf(infoBuffer, bufferSize, "Restore edits on part %d?", 
                    lastBackup.backUpPart + 1); 
                break;
            case BACKUP_PROJECT:
                snprintf(infoBuffer, bufferSize, "Restore edits on project?"); 
                break;
            case BACKUP_OUTPUTS:
                snprintf(infoBuffer, bufferSize, "Restore edits on Device Outputs?"); 
                break;
            case BACKUP_SCENE_ALL_TRACKS:
                snprintf(infoBuffer, bufferSize, "Restore edits on scene %d?", //); 
                    lastBackup.backUpPart + 1);
                break;
        }
        printMsg(infoBuffer, true);
        messageOn = BACKUP_MESSAGE;
    }

    // Función para debug - mostrar info de backups
    // NOT IN USE
    void printBackupInfo() {
        #ifdef ARK_DEBUG
        Serial.print("Backups activos: ");
        Serial.println(backUpLevel);
        
        for (int i = 0; i < backUpLevel; i++) {
            Serial.print("Backup ");
            Serial.print(i);
            Serial.print(" - Tipo: ");
            Serial.print(backUpArray[i].backUpType);
            Serial.print(", Track: ");
            Serial.print(backUpArray[i].backUpTrack);
            Serial.print(", Pattern: ");
            Serial.print(backUpArray[i].backUpPattern);
            Serial.print(", Memoria usada: ");
            Serial.print(backUpArray[i].dataSize);
            Serial.println(" bytes");
        }
        #endif
    }
    
    // Función para obtener memoria total usada por backups
    // NOT IN USE
    // size_t getTotalMemoryUsed() const {
    //     size_t total = 0;
    //     for (int i = 0; i < backUpLevel; i++) {
    //         total += backUpArray[i].dataSize;
    //     }
    //     return total;
    // }
};

// Instancia global del sistema de backups
extern BackupSystem backupSystem;

#endif