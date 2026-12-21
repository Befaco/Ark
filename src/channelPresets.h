#ifndef channel_presets_h
#define channel_presets_h 1
#include <SD.h>
#include <SPI.h>

struct ChannelPresetHeader {
    uint8_t presetFirmwareVersion;
    uint8_t presetOriginalTrack;
    uint8_t presetDeviceType;    // guardamos el device type en el header en vez de en la carpeta
};

// char channelPathBuffer[64];


// ---------------------------------------------------------------------------
// Crea /CHANNELS si no existe
// ---------------------------------------------------------------------------
FLASHMEM
bool createChannelDirectoryStructure() {
    if (!SD.exists("/CHANNELS")) {
        if (!SD.mkdir("/CHANNELS")) {
            #ifdef ARK_DEBUG
            Serial.println("Error: No se pudo crear directorio CHANNELS");
            #endif
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Guarda preset del canal seleccionado como /CHANNELS/<presetName>.CHN
// ---------------------------------------------------------------------------
FLASHMEM
bool saveChannelPreset(const char* presetName) {

    char channelPathBuffer[64];

    snprintf(channelPathBuffer, sizeof(channelPathBuffer),
             "/CHANNELS/%s.CHN", presetName);

    // FILE_WRITE añade al final: sin borrar el anterior, el preset guardado dos veces no se podría cargar
    if (SD.exists(channelPathBuffer) && !SD.remove(channelPathBuffer)) return false;

    File presetFile = SD.open(channelPathBuffer, FILE_WRITE);
    if (!presetFile) {
        #ifdef ARK_DEBUG
        Serial.print("Error: No se pudo crear el archivo ");
        Serial.println(channelPathBuffer);
        #endif
        return false;
    }

    ChannelPresetHeader header;
    header.presetFirmwareVersion = firmwareVersion;
    header.presetOriginalTrack   = selTrack;
    header.presetDeviceType      = chan[selTrack].device;  // antes estaba implícito en la carpeta
    presetFile.write((uint8_t*)&header, sizeof(ChannelPresetHeader));
    presetFile.write((uint8_t*)&chan[selTrack], sizeof(tukraChannel));
    presetFile.close();

    #ifdef ARK_DEBUG
    Serial.print("Canal guardado: ");
    Serial.println(channelPathBuffer);
    #endif
    return true;
}



// ---------------------------------------------------------------------------
// Reasigna fuentes de modulación si el canal destino ≠ canal original
// ---------------------------------------------------------------------------
FLASHMEM
void remapChannelModSources(uint8_t originalTrack) {
    if (originalTrack == selTrack) return;

    for (int p = 0; p < MAX_MOD_PARAMS; p++) {
        uint8_t src = chan[selTrack].mod.p[p].source;

        auto remap = [&](uint8_t base) {
            if (src == base + originalTrack) {
                chan[selTrack].mod.p[p].source = base + selTrack;
            }
        };

        if      (src >= LFO_1           && src <= LFO_16)           remap(LFO_1);
        else if (src >= TRACK_NOTE_1    && src <= TRACK_NOTE_16)    remap(TRACK_NOTE_1);
        else if (src >= TRACK_VELOCITY_1 && src <= TRACK_VELOCITY_16) remap(TRACK_VELOCITY_1);
    }
}

// ---------------------------------------------------------------------------
// Carga preset desde path completo
// ---------------------------------------------------------------------------
FLASHMEM
bool loadChannelPreset(const char* filePath) {
    File presetFile = SD.open(filePath, FILE_READ);
    if (!presetFile) {
        #ifdef ARK_DEBUG
        Serial.print("Error: No se pudo abrir el archivo ");
        Serial.println(filePath);
        #endif
        return false;
    }

    // hasta la 1.09, guardar con el mismo nombre añadía otra copia al final: vale la última
    const uint32_t expectedSize = sizeof(ChannelPresetHeader) + sizeof(tukraChannel);
    const uint32_t fileSize = presetFile.size();
    if (fileSize == 0 || fileSize % expectedSize != 0 || !presetFile.seek(fileSize - expectedSize)) {
        #ifdef ARK_DEBUG
        Serial.print("Error: Preset corrupto. Esperado: ");
        Serial.print(expectedSize);
        Serial.print(", actual: ");
        Serial.println(fileSize);
        #endif
        presetFile.close();
        return false;
    }

    ChannelPresetHeader header;
    presetFile.read((uint8_t*)&header, sizeof(ChannelPresetHeader));

    if (deviceInfo[selTrack] & IS_DEVICE) {
        clearDeviceLanes();
        clearDevFxLanes();
    }

    freeTrackOuts(selTrack); // las salidas que tenía el track quedan libres
    presetFile.read((uint8_t*)&chan[selTrack], sizeof(tukraChannel));
    presetFile.close();

    // Resolver conflictos de salida: con otro track o con un bus (MIX, SUB, AUX) de la matriz
    if (chan[selTrack].deviceOut != 0) {
        for (int t = 0; t < MAX_TRACKS; t++) {
            if (t != selTrack && chan[t].deviceOut == chan[selTrack].deviceOut)
                chan[selTrack].deviceOut = 0;
        }
        const uint8_t d = chan[selTrack].deviceOut;
        if (d >= 1 && d <= 8 && (prj.trackOuts[d - 1] != 0 || busAtOut(d - 1) < NUM_ROUTE_BUSES))
            chan[selTrack].deviceOut = 0;
    }

    setTtriggOut(true);

    // como antes: un preset en SUB va al mixer si SUB está apagado
    if (chan[selTrack].deviceOut == 9 && !busOn(BUS_SUB))
        chan[selTrack].deviceOut = 0;

    remapChannelModSources(header.presetOriginalTrack);
    deviceConstructor(selTrack, false, false);
    // CV Recorder: reservar sus lanes 0-5 (como al añadirlo desde la UI)
    if(chan[selTrack].device == CV_RECORDER) prepareCvRecorderLanes(selTrack);

    trackSource[selTrack] = (chan[selTrack].monitor & 1)? chan[selTrack].trackInput : selTrack;

    for (int i = TRKSCN_MIX_VOL; i < TRKSCN_LFO_PHASE; i++)
        updateScene(i, selTrack);

    #ifdef ARK_DEBUG
    Serial.print("Canal cargado: ");   Serial.println(chan[selTrack].devPresetName);
    Serial.print("Device type: ");     Serial.println(header.presetDeviceType);
    Serial.print("Track original: ");  Serial.print(header.presetOriginalTrack);
    Serial.print(", Firmware: ");      Serial.println(header.presetFirmwareVersion);
    #endif

    return true;
}


FLASHMEM
bool loadChannelPresetByIndex(uint8_t index) {
    File dir = SD.open("/CHANNELS");
    if (!dir) return false;

    uint8_t realIndex = index + 1;  // uiSelect es 0-based
    uint8_t idx = 1;
    while (true) {
        File entry = dir.openNextFile();
        if (!entry) { dir.close(); return false; }

        // nombres que no caben y archivos ocultos (los "._" de macOS) no son presets del Ark
        char fileName[32];
        const char* entryName = entry.name();
        const int len = strlen(entryName);
        if (len >= (int)sizeof(fileName) || entryName[0] == '.') {
            entry.close();
            continue;
        }
        strcpy(fileName, entryName);
        entry.close();

        if (len > 4 && strcmp(fileName + len - 4, ".CHN") == 0) {
            // if (idx == index) {
            if (idx == realIndex) {
                dir.close();
                char filePath[64];
                snprintf(filePath, sizeof(filePath), "/CHANNELS/%s", fileName);
                return loadChannelPreset(filePath);
            }
            idx++;
        }
    }
}

// ---------------------------------------------------------------------------
// Lista presets de /CHANNELS, opcionalmente resaltando el seleccionado
// ---------------------------------------------------------------------------
FLASHMEM void listChannelPresets(uint8_t highlightIndex = 0) {
    const uint8_t PAGE_SIZE = 6;
    uint8_t realIndex = highlightIndex + 1;

    // Inicializar array a vacío
    char presetNames[PAGE_SIZE][32];
    memset(presetNames, 0, sizeof(presetNames));
    uint8_t totalPresets = 0;

    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.setCursor(80, 30, true);
    tft.print("LOAD PRESET");
    tft.setCursor(0, 43, false);
    tft.setFont(Arial_10);

    File dir = SD.open("/CHANNELS");
    if (!dir) {
        tft.print("Couldn't open folder");
        return;
    }

    // Recorremos hasta realIndex + (PAGE_SIZE - 1) para tener contexto
    // pero solo necesitamos llegar hasta realIndex
    uint8_t stopAt = max(realIndex, (uint8_t)PAGE_SIZE);

    while (totalPresets < stopAt) {
        File entry = dir.openNextFile();
        if (!entry) break;

        // nombres que no caben y archivos ocultos (los "._" de macOS) no son presets del Ark
        char fileName[32];
        const char* entryName = entry.name();
        const int len = strlen(entryName);
        if (len >= (int)sizeof(fileName) || entryName[0] == '.') {
            entry.close();
            continue;
        }
        strcpy(fileName, entryName);
        entry.close();

        if (len > 4 && strcmp(fileName + len - 4, ".CHN") == 0) {
            fileName[len - 4] = '\0';
            totalPresets++;

            // Shift y guarda
            for (uint8_t i = 0; i < PAGE_SIZE - 1; i++)
                memcpy(presetNames[i], presetNames[i + 1], 32);
            strncpy(presetNames[PAGE_SIZE - 1], fileName, 31);
            presetNames[PAGE_SIZE - 1][31] = '\0';
        }
    }
    dir.close();

    if (totalPresets == 0) {
        tft.setTextColor(LightGrey);
        tft.setCursor(80, 60, true);
        tft.print("No presets found");
        return;
    }

    // Ajustar uiSelect si se pasó
    if (totalPresets > 0 && uiSelect >= totalPresets) {
        uiSelect = totalPresets - 1;
        realIndex = uiSelect + 1;
    }

    // Pintar: si hay menos de PAGE_SIZE presets, el seleccionado
    // no está siempre al final del array
    uint8_t windowCount = min(totalPresets, (uint8_t)PAGE_SIZE);
    // posición del seleccionado dentro de la ventana visible
    uint8_t selectedSlot = PAGE_SIZE - 1 - (min(totalPresets, stopAt) - realIndex);

    for (uint8_t i = PAGE_SIZE - windowCount; i < PAGE_SIZE; i++) {
        tft.setTextColor(i == selectedSlot ? Orange : White);
        tft.print("- ");
        tft.println(presetNames[i]);
    }
}

#endif