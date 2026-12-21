#ifndef sd_functions_h
#define sd_functions_h 1
#include <Arduino.h>
#include "sampleManagerUsb.h"
#include <SD.h>
using namespace newdigate; // for AudioEventResponder


FLASHMEM
void loadScales()
{ 
  if(SD.exists("SCALES"))
  {
    File dataFile;
    
    dataFile = SD.open("SCALES/SCL.DAT", FILE_READ);
    // hasta la 1.09, cada guardado añadía otra copia al final: vale la última
    const uint32_t fileSize = dataFile.size();
    if (fileSize >= sizeof(myScales)) dataFile.seek(fileSize - fileSize % sizeof(myScales) - sizeof(myScales));
    dataFile.read((uint8_t *)&myScales, sizeof(myScales));
    dataFile.close();

    // una escala sin notas (archivo corrupto o guardado antes de la protección) pasa a cromática
    for(int i = 0; i <= MAX_SCALES; i++)
    {
      if((myScales[i] & SCALE_NOTES_MASK) == 0) myScales[i] = SCALE_NOTES_MASK;
    }
  }
}

FLASHMEM
void saveScales()
{
  // AudioEventResponder::disableResponse();
  // Crear el directorio SCALES si no existe
  if(!SD.exists("SCALES"))
  {
    SD.mkdir("SCALES");
  }
  
  // FILE_WRITE añade al final: sin borrar el anterior, al arrancar se cargaría el primer guardado
  if(SD.exists("SCALES/SCL.DAT")) SD.remove("SCALES/SCL.DAT");
  File dataFile = SD.open("SCALES/SCL.DAT", FILE_WRITE);
  if(dataFile)
  {
    dataFile.write((uint8_t *)&myScales, sizeof(myScales));
    dataFile.close();
  }
  // AudioEventResponder::enableResponse();
  printMsg("Scales saved", false);
  // Opcional: podrías agregar manejo de error si dataFile es null
}

FLASHMEM
void getTrackContent(uint8_t t)
{
  // funcion para obtener el contenido de los patrones
  for(int p = 0; p < MAX_PATTERNS; p++)
  {
    bitClear(pattContent[p], t);
    // modo máscara: el euclidiano con pulsos también cuenta como contenido (no escribe steps)
    if(euclMaskMode() && pat[p].trk[t].euclDens > 1)
    {
        bitSet(pattContent[p], t);
        continue;
    }
    for(int s = 0; s <= pat[p].trk[t].size; s++)
    {
      if(bitRead(pat[p].trk[t].step[s].nChance, STEP_ON_BIT) == true)
      {
        bitSet(pattContent[p], t);
        break;
      }
    }
  }
}

FLASHMEM
void setTrack(uint8_t t)
{
  // resincroniza todo lo que depende de chan[t] pero NO vive en chan[t]:
  // pattContent, lfoSys (el LFO que realmente suena), trackSource y trkScn
  // (mixer/slideTime/lfo -> los de device/fx ya los deja bien deviceConstructor).
  // NO reconstruye ni conecta el device: eso lo decide cada caller
  // (deviceConstructor en setProject/duplicateTrack, swap de punteros en moveTrack).
  getTrackContent(t);

  lfoSys.getLfo(t).setFrequency(chan[t].lfoFreq);
  lfoSys.getLfo(t).setWaveform(chan[t].lfoWave);
  lfoSys.getLfo(t).setAmplitude(chan[t].lfoAmp);
  lfoSys.getLfo(t).setAmplitudeOffset(chan[t].lfoOffset);
  lfoSys.getLfo(t).setPhaseOffset(chan[t].lfoPhase);
  lfoSys.getLfo(t).setRange(chan[t].lfoRange);

  if(chan[t].monitor & 1)
  {
    trackSource[t] = chan[t].trackInput;
  }
  else
  {
    trackSource[t] = t; // monitor desactivado, usar fuente interna
  }

  for(int p = TRKSCN_DEV_1; p <= TRKSCN_LFO_RESET; p++)
  {
    updateScene(p, t);
  }
  fillFlags(getActPatt(t), t);
}

FLASHMEM void destroyer()
{
    backupSystem.clearAllBackups();
    
    for(int t = 0; t < MAX_TRACKS; t++)
    { 
        #ifdef ARK_DEBUG
        // char label[64];
        // snprintf(label, sizeof(label), "destroy %s %s", 
        //     deviceName[chan[t].device], 
        //     devFxName[chan[t].devFx]);
        // printMemoryStatus(label);
        #endif
        
        if (NULL != waves[t])
        {
          delete waves[t];
          waves[t] = NULL;
        }
        if (NULL != wavesFx[t])
        {
            delete wavesFx[t];
            wavesFx[t] = NULL;
        }
        deviceInfo[t] = 0;
        fxInfo[t] = 0;
    }

}

// LP.BP.HP del SYNTH303 antes de la 1.08: 0 LP, 1 BP, 2 HP. Ahora es continuo 0..127 (64 = BP)
inline uint8_t fix303FilterType(uint8_t v) { return v == 0 ? 0 : (v == 1 ? 64 : 127); }

// storedVersion: FIRM.VER del proyecto cargado. Los de la serie 1.7x (170-179) son anteriores
// a la renumeración a 1.00
FLASHMEM void checkProjectIntegrity(uint8_t storedVersion)
{
  const bool old303Filter = storedVersion < 108 || storedVersion >= 170;

  // bucle de canales
  for(int t = 0; t < MAX_TRACKS; t++)
  {
    // lanes del CV Recorder: solo los 0-5 (uno por microstep), el resto libres para plocks.
    // En otro device no debe quedar ninguno (antes clearDeviceLanes no los borraba)
    for(int p = 0; p < MAX_PATTERNS; p++)
    {
      for(int l = 0; l < MAX_MOD_LANES; l++)
      {
        if(pat[p].trk[t].paramId[l] != CV_REC_PARAM) continue;
        if(chan[t].device == CV_RECORDER && l < CV_REC_LANES) continue;
        #ifdef ARK_DEBUG
        Serial.printf("\n>>CV REC LANE FIX! patt %d track %d lane %d", p, t, l);
        #endif
        pat[p].trk[t].laneMode[l] = OFF_LANE;
        pat[p].trk[t].paramId[l] = NO_PARAM;
        for(int s = 0; s < MAX_STEPS; s++) pat[p].trk[t].step[s].lanes[l] = USE_STORED_VALUE;
      }
    }

    if(chan[t].device != NO_DEVICE)
    {
      if(old303Filter && chan[t].device == SYNTH303)
      {
        const uint8_t fp = Synth303::filtertype;
        for(int s = 0; s < MAX_SCENES; s++)
          chan[t].scn[s].deviceParams[fp] = fix303FilterType(chan[t].scn[s].deviceParams[fp]);
        for(int p = 0; p < MAX_PATTERNS; p++)
        {
          for(int l = 0; l < MAX_MOD_LANES; l++)
          {
            if(pat[p].trk[t].paramId[l] != DEV_1_PARAM + fp) continue;
            for(int stp = 0; stp < MAX_STEPS; stp++)
            {
              uint8_t &val = pat[p].trk[t].step[stp].lanes[l];
              if(val != USE_STORED_VALUE) val = fix303FilterType(val);
            }
          }
        }
      }

      uint8_t max_value;
      // bucle de device param
      for(int p = 0; p < 8; p++)
      {
        max_value = deviceMaxVar[chan[t].device][p];
        for(int s = 0; s < MAX_SCENES; s++)
        {
          if(chan[t].scn[s].deviceParams[p] > max_value)
          {
            #ifdef ARK_DEBUG
            Serial.print("\n>>DEVICE PARAM FIX!");
            #endif
            chan[t].scn[s].deviceParams[p] = max_value;
          }
        }
      }

      if(chan[t].devFx != NO_DEVICE)
      {
        for(int p = 0; p < 4; p++)
        {
          max_value = devFxMaxVar[chan[t].devFx][p];
          for(int s = 0; s < MAX_SCENES; s++)
          {
            if(chan[t].scn[s].fxParams[p] > max_value)
            {
              #ifdef ARK_DEBUG
              Serial.print("\n>>DEV FX PARAM FIX!");
              #endif
              chan[t].scn[s].fxParams[p] = max_value;
            }
          }
        }
      }

      // plocks de parámetros de device y fx: sin modulación, calcMod no los recorta
      for(int p = 0; p < MAX_PATTERNS; p++)
      {
        for(int l = 0; l < MAX_MOD_LANES; l++)
        {
          const uint8_t param = pat[p].trk[t].paramId[l];
          if(param >= DEV_1_PARAM && param <= DEV_8_PARAM)
          {
            max_value = deviceMaxVar[chan[t].device][param - DEV_1_PARAM];
          }
          else if(param >= DEV_FX_1_PARAM && param <= DEV_FX_4_PARAM && chan[t].devFx != NO_DEVICE)
          {
            max_value = devFxMaxVar[chan[t].devFx][param - DEV_FX_1_PARAM];
          }
          else continue;

          for(int stp = 0; stp < MAX_STEPS; stp++)
          {
            const uint8_t val = pat[p].trk[t].step[stp].lanes[l];
            if(val != USE_STORED_VALUE && val > max_value)
            {
              #ifdef ARK_DEBUG
              Serial.printf("\n>>PLOCK FIX! patt %d track %d lane %d step %d: %d -> %d", p, t, l, stp, val, max_value);
              #endif
              pat[p].trk[t].step[stp].lanes[l] = max_value;
            }
          }
        }
      }

      if(chan[t].device == SAMPLE_PLAYER_MELODIC || chan[t].device == SLICER || chan[t].device == GRANULAR_SYNTH || chan[t].device == POLY_GRAINS)
      {
          for(int i = 0; i < 16; i++)
          {
              // rectificar samples fuera del rango:
              uint16_t id = chan[t].samples[i];
              uint8_t bank = id >> 7;
              uint8_t sample = id & 0x7F;
              
              bool valid = (bank < MAX_SAMPLE_BANKS) 
                        && (sample < maxWav[bank]) 
                        && audioTable[bank][sample].valid;
              
              if(!valid) {
                  #ifdef ARK_DEBUG
                  Serial.printf("[FIX] track %d slot %d: invalid id=%d (bank=%d sample=%d) -> 0\n",
                                t, i, id, bank, sample);
                  Serial.flush();
                  #endif
                  chan[t].samples[i] = 0;
              }
          }
      }
    }
  }
}

// EXTRA.DAT: lo que no va en prj (extrArk: macros, clock y reset, buses...), un valor por byte.
// Los campos nuevos se añaden siempre al final: se lee lo que traiga el archivo y lo que falte queda por
// defecto (lo que sobre, de un firmware más nuevo, se ignora). Sin el archivo (proyectos antiguos): macros a 0,
// clock y reset por sus jacks y las rutas de los buses salen del Mixer Mode (prj.masterMixerActive).
// Se llama después de leer PRJ.DAT y CHAN.DAT
FLASHMEM
void loadExtra(const char* folder)
{
  resetExtra();

  char path[32];
  sprintf(path, "%s/EXTRA.DAT", folder);
  size_t got = 0;
  if(SD.exists(path))
  {
    File f = SD.open(path, FILE_READ);
    if(f)
    {
      const size_t n = min((size_t)f.size(), sizeof(ext));
      got = (size_t)f.read((uint8_t*)&ext, n) == n ? n : 0;
      f.close();
      if(got == 0) resetExtra(); // lectura a medias: todo por defecto
    }
  }

  for(uint8_t i = 0; i < 4; i++) if(ext.macro[i] > 127) ext.macro[i] = 127;

  // proyectos de la rama anterior a EXTRA.DAT: el nibble alto del clock y del reset y los códigos de bus en
  // trackOuts ya no se usan (en los demás no cambia nada)
  prj.clockOutSelect &= 0x0F;
  prj.clockInSelect &= 0x0F;
  for(uint8_t o = 0; o < 8; o++) if(prj.trackOuts[o] > MAX_TRACKS * 2) prj.trackOuts[o] = 0;

  // las rutas de los buses valen si el archivo llega hasta ellas; si un firmware anterior ha puesto un
  // track en una salida de un bus, gana el track
  extRoutesValid = got >= offsetof(extrArk, mixOuts) + sizeof(ext.mixOuts);
  if(extRoutesValid) busOutsYieldToTracks();
}

// pone todos los macros en su valor por defecto
void resetMacros()
{
  for(uint8_t i = 0; i < 4; i++)
  {
    macros[i].setValue(ext.macro[i]);
    macro[i] = ext.macro[i];
  }
}

FLASHMEM
void setProject(uint8_t storedVersion)
{
  #ifdef ARK_DEBUG
  Serial.println("set project start...");
  #endif

  seq.forceTriplet = false;
  checkProjectIntegrity(storedVersion);

  clockInSettings = clockSettings[prj.clockInSelect];
  clockOutSettings = clockSettingsOut[prj.clockOutSelect];
  makeScale();
  makeScale(AUX_SCALE, prj.key, prj.scale2);
  makeChord(prj.key); // acorde de tonica con 3 voces

  seq.updateShuffledTracks();
  for(int i = 0; i < MAX_FX_PARAMS; i++) // reverb & delay
  {
    applyFxParams(i, prj.fxParams[i]);
  }

  seq.mute = 0;
  seq.solo = 0;

  for(int t = 0; t < MAX_TRACKS; t++)
  {
    masterMixer.setGain(t, 0, 0.0f);
    masterMixer.setGain(t, 1, 0.0f);
    masterMixer.setGain(t, 2, 0.0f);
    masterMixer.setGain(t, 3, 0.0f);
    masterMixer.setGain(t + 20, 0, 0.0f);
    masterMixer.setGain(t + 20, 1, 0.0f);
    masterMixer.setGain(t + 20, 2, 0.0f);
    masterMixer.setGain(t + 20, 3, 0.0f);

    deviceConstructor(t, false, false);

    setTrack(t);
  }

  setTtriggOut(false);
  
  if(bitRead(prj.fv, 3) == true && bitRead(prj.fv, 4) == true)
  reverbType = REVERB_FDN;
  else
  if(bitRead(prj.fv, 3) == true)
  reverbType = REVERB_SC;
  else 
  if(bitRead(prj.fv, 4) == true)
  reverbType = REVERB_PLATE;
  else 
  reverbType = REVERB_OFF;

  connectMasterMixer();

  applyMasterDynamics();

  applyMixerLevels();

  setFxPan();
  setDelayMode();

  
  shuffleAmount = prj.swingAmount; // paramLocks
  seq.resetTempoX(); // también quita el half/double: el proyecto suena a su tempo
  resetMacros();
  setScene(0);
  selectTrack(0);
  seq.selectPart(prj.actPart);
  // lo que se ve al cargar es lo que sonará con play (como hace play()): el primer patrón de la parte
  // guardada (en New Project, el 1). Con multi-pattern (no se guarda en el proyecto) los tracks siguen en el suyo
  {
    const uint8_t firstPatt = part[prj.actPart][0];
    seq.actPatt[MASTER_TRACK] = seq.nextPatt[MASTER_TRACK] = firstPatt;
    fillMasterFlags(firstPatt);
    if(seq.multiPattern == false)
    {
      for(int t = 0; t < MAX_TRACKS; t++)
      {
        seq.actPatt[t] = seq.nextPatt[t] = firstPatt;
        fillFlags(firstPatt, t);
      }
    }
    selPatt = seq.actPatt[selTrack];
  }
  followPlayhead = true;
  selBank = 0;
  selBankPatt = 0;
  selStep = 0;
  selectedSteps = 0;

  seq.recalcMute();
  
  AudioInterrupts();
}

// ─────────────────────────────────────────────────────────────────────────────
// Guardado de proyectos en dos fases (ver saveProject): ficheros del proyecto y recuperación
// ─────────────────────────────────────────────────────────────────────────────
PROGMEM static const char* const PROJECT_FILES[] = {"PAT.DAT", "CHAN.DAT", "PRJ.DAT", "PRTS.DAT", "FIRM.VER", "EXTRA.DAT", "NAME.TXT"};
static const uint8_t PROJECT_FILE_COUNT = sizeof(PROJECT_FILES) / sizeof(PROJECT_FILES[0]);
#define PROJECT_COMMIT_MARKER "COMMIT.TMP"

// Deja la carpeta de un proyecto en un estado coherente tras un corte durante el guardado.
//  - con COMMIT.TMP: la fase 1 acabó bien y quedan .TMP por renombrar -> se termina (rollforward).
//  - sin COMMIT.TMP: la fase 1 no acabó -> los .TMP sobran y se borran; los originales están intactos.
// Es idempotente: si se vuelve a cortar la corriente aquí, la siguiente llamada continúa donde quedó.
// Devuelve false si no ha podido terminar.
FLASHMEM
bool recoverProjectFolder(const char* folder)
{
  char markerPath[40];
  char filepath[40];
  char tmpPath[48];
  bool ok = true;

  sprintf(markerPath, "%s/" PROJECT_COMMIT_MARKER, folder);
  const bool committed = SD.exists(markerPath);

  for (uint8_t i = 0; i < PROJECT_FILE_COUNT; i++)
  {
    sprintf(filepath, "%s/%s", folder, PROJECT_FILES[i]);
    sprintf(tmpPath, "%s.TMP", filepath);
    if (!SD.exists(tmpPath)) continue;

    if (!committed) { SD.remove(tmpPath); continue; }

    if (SD.exists(filepath) && !SD.remove(filepath)) { ok = false; continue; }
    if (!SD.rename(tmpPath, filepath)) ok = false;
  }

  if (committed && ok) SD.remove(markerPath);
  return ok;
}

FLASHMEM bool checkProjectFolder(uint8_t p)
{
  char folder[20];
  bool result = true;
  // Usar sprintf en lugar de String para evitar fragmentación de memoria
  sprintf(folder, "PROJECTS/%d", p);
  // AudioEventResponder::disableResponse();
  // Verificar que el directorio existe
  if (!SD.exists(folder)) result = false;
  // AudioEventResponder::enableResponse();
  return result; 
}


FLASHMEM
bool loadProject(byte p1)
{
  if(seq.playIng == true) seq.stop();
  
  char folder[20];
  char filepath[32];
  File dataFile;
  
  // Usar sprintf en lugar de String para evitar fragmentación de memoria
  sprintf(folder, "PROJECTS/%d", p1);
  
  backupSystem.clearAllBackups();
  PSRAM_RELAX;

  destroyer(); // comprobado que con destroyer mejora ;-)
  
  // Array de estructuras para cargar
  struct LoadItem {
    const char* filename;
    void* data;
    size_t size;
  };
  
  LoadItem items[] = {  
    {"PAT.DAT", &pat, sizeof(pat)},
    {"CHAN.DAT", &chan, sizeof(chan)},
    {"PRJ.DAT", &prj, sizeof(prj)},
    {"PRTS.DAT", &part, sizeof(part)} //,
  };

  // AudioEventResponder::disableResponse();

  recoverProjectFolder(folder);   // por si un corte de corriente dejó un guardado a medias
  
  sprintf(filepath, "%s/%s", folder, "FIRM.VER");
  dataFile = SD.open(filepath, FILE_READ);
  const uint8_t storedFirmwareVersion = (uint8_t)dataFile.read();
  dataFile.close();

  // Cargar cada elemento
  for (uint8_t i = 0; i < sizeof(items)/sizeof(items[0]); i++)
  {
    sprintf(filepath, "%s/%s", folder, items[i].filename);
    
    // Verificar que el archivo existe
    if (!SD.exists(filepath)) {
      // AudioEventResponder::enableResponse();
      return false;
    }

    // Abrir, leer y cerrar
    dataFile = SD.open(filepath, FILE_READ);
    if (!dataFile) {
      // AudioEventResponder::enableResponse();
      return false;
    }

    // Verificar tamaño de archivo
    if (dataFile.size() != items[i].size) {
      #ifdef ARK_DEBUG
      Serial.printf("file size error: %s - expected: %d bytes, found: %d bytes\n",
                    items[i].filename, items[i].size, dataFile.size());
      #endif

      dataFile.close();
      // AudioEventResponder::enableResponse();

      return false;
    }

    // Leer datos
    if (dataFile.read((uint8_t *)items[i].data, items[i].size) != items[i].size) {
      dataFile.close();
      // AudioEventResponder::enableResponse();
      return false;
    }

    dataFile.close();
  }

  // MIDI file:
  sprintf(filepath, "%s/%s", folder, "MIDI.mid");
  seq.loadMidiFile(filepath);

  loadExtra(folder);

  // AudioEventResponder::enableResponse();

  setProject(storedFirmwareVersion);

  lastProject = p1;
  return true;
}

FLASHMEM
bool loadTemplate(byte p)
{

  if(seq.playIng == true) seq.stop();
  initSeqData();

  char folder[20];
  char filepath[32];
  File dataFile;

  // Usar sprintf en lugar de String para evitar fragmentación de memoria
  sprintf(folder, "PROJECTS/%d", p);

  // Array de estructuras para cargar
  struct LoadItem {
    const char* filename;
    void* data;
    size_t size;
  };

  LoadItem items[] = {
    {"CHAN.DAT", &chan, sizeof(chan)},
    {"PRJ.DAT", &prj, sizeof(prj)}
  };

  sprintf(filepath, "%s/%s", folder, "FIRM.VER");
  dataFile = SD.open(filepath, FILE_READ);
  const uint8_t storedFirmwareVersion = (uint8_t)dataFile.read();
  dataFile.close();

  // Cargar cada elemento
  for (uint8_t i = 0; i < sizeof(items)/sizeof(items[0]); i++)
  {
    sprintf(filepath, "%s/%s", folder, items[i].filename);

    // Verificar que el archivo existe
    if (!SD.exists(filepath)) {
      // AudioEventResponder::enableResponse();
      return false;
    }

    // Abrir, leer y cerrar
    dataFile = SD.open(filepath, FILE_READ);
    if (!dataFile) {
      // AudioEventResponder::enableResponse();
      return false;
    }

    // Verificar tamaño de archivo
    if (dataFile.size() != items[i].size) {
      dataFile.close();
      // AudioEventResponder::enableResponse();
      return false;
    }

    // Leer datos
    if (dataFile.read((uint8_t *)items[i].data, items[i].size) != items[i].size) {
      dataFile.close();
      // AudioEventResponder::enableResponse();
      return false;
    }

    dataFile.close();
  }

  loadExtra(folder);

  // AudioEventResponder::enableResponse();

  setProject(storedFirmwareVersion);

  return true;
}

FLASHMEM
bool deleteProject(byte p)
{
  char folder[20];
  char filepath[32];
  
  sprintf(folder, "PROJECTS/%d", p);
  
  // AudioEventResponder::disableResponse();
  
  // Abrir directorio y borrar todos los archivos dentro
  File dir = SD.open(folder);
  if (!dir)
  {
    // AudioEventResponder::enableResponse();
    return false;
  }
  
  // Recolectar nombres primero (no borrar mientras iteramos)
  char filenames[10][16]; // max 10 archivos, nombres cortos
  uint8_t fileCount = 0;
  
  while (File entry = dir.openNextFile())
  {
    if (!entry.isDirectory() && fileCount < 10)
    {
      strncpy(filenames[fileCount], entry.name(), 15);
      filenames[fileCount][15] = '\0';
      fileCount++;
    }
    entry.close();
  }
  dir.close();
  
  // Ahora borrar cada archivo
  bool success = true;
  for (uint8_t i = 0; i < fileCount; i++)
  {
    sprintf(filepath, "%s/%s", folder, filenames[i]);
    if (!SD.remove(filepath))
    {
      #ifdef ARK_DEBUG
      Serial.printf("Error borrando: %s\n", filepath);
      #endif
      success = false;
    }
  }
  
  // Borrar la carpeta vacía
  if (success)
  {
    success = SD.rmdir(folder);
  }
  
  // AudioEventResponder::enableResponse();
  #ifdef ARK_DEBUG
  Serial.printf("[deleteProject] Proyecto %d %s (%d archivos)\n", 
    p, success ? "borrado" : "ERROR", fileCount);
  #endif
  return success;
}

// Función para leer solo el nombre de un proyecto sin cargarlo
bool readProjectName(byte p, char* nameBuffer, size_t bufferSize)
{
  char filepath[32];
  
  // Verificar que el buffer no sea NULL
  if (!nameBuffer || bufferSize < 1) {
    return false;
  }
  
  // Crear ruta directa del archivo NAME.TXT
  sprintf(filepath, "PROJECTS/%d/NAME.TXT", p);
  
  // Intentar abrir directamente - un solo acceso a SD
  // AudioEventResponder::disableResponse();
  File dataFile = SD.open(filepath, FILE_READ);
  if (!dataFile) {
    // ¿guardado cortado después del punto de no retorno? Se completa y se reintenta (solo si existe COMMIT.TMP)
    char markerPath[40];
    sprintf(markerPath, "PROJECTS/%d/" PROJECT_COMMIT_MARKER, p);
    if (SD.exists(markerPath)) {
      sprintf(markerPath, "PROJECTS/%d", p);
      recoverProjectFolder(markerPath);
      dataFile = SD.open(filepath, FILE_READ);
    }
  }
  if (!dataFile) {
    strncpy(nameBuffer, "<empty>", bufferSize - 1);
    nameBuffer[bufferSize - 1] = '\0';
    // AudioEventResponder::enableResponse();
    return false;
  }

  // Leer de forma más eficiente
  int bytesRead = dataFile.read(nameBuffer, bufferSize - 1);
  dataFile.close();
  // AudioEventResponder::enableResponse();
  
  if (bytesRead <= 0) {
    strncpy(nameBuffer, "error", bufferSize - 1);
    nameBuffer[bufferSize - 1] = '\0';
    return false;
  }
  
  // Terminar string y limpiar caracteres de control
  nameBuffer[bytesRead] = '\0';
  
  // Buscar el primer \n o \r y cortar ahí
  for (int i = 0; i < bytesRead; i++) {
    if (nameBuffer[i] == '\n' || nameBuffer[i] == '\r') {
      nameBuffer[i] = '\0';
      break;
    }
  }
  
  return true;
}

FLASHMEM
byte findNextEmptyProject()
{
  char folder[20];

  // Buscar el primer número que no tenga carpeta asociada (1-255)
  for(byte i = 1; i != 0; i++)  // 1 a 255
  {
    sprintf(folder, "PROJECTS/%d", i);
    // AudioEventResponder::disableResponse();
    if(!SD.exists(folder))
    {
      // AudioEventResponder::enableResponse();
      return i; // Devolver el primer número sin carpeta
    }
  }
  // AudioEventResponder::enableResponse();
  return 0; // Si todos están ocupados (caso extremo), 0 = ninguno
}

FLASHMEM
bool saveProject(byte p)
{
  seq.flushEuclErased(); // marcas de golpes borrados del euclidiano que ya no valen

  #ifdef ARK_DEBUG
  Serial.printf("[saveProject] Iniciando guardado del proyecto %d\n", p);
  #endif

  char folder[20];
  char filepath[32];
  File dataFile;
  bool success = true;

  // Usar sprintf en lugar de String para evitar fragmentación de memoria
  sprintf(folder, "PROJECTS/%d", p);
  #ifdef ARK_DEBUG
  Serial.printf("[saveProject] Carpeta: %s\n", folder);
  #endif

  // AudioEventResponder::disableResponse();
  // Crear directorio si no existe
  bool folderCreated = false;
  if (!SD.exists(folder))
  {
    #ifdef ARK_DEBUG
    Serial.println("[saveProject] Carpeta no existe, creando...");
    #endif
    if (!SD.mkdir(folder))
    {
      #ifdef ARK_DEBUG
      Serial.println("[saveProject] ERROR: No se pudo crear la carpeta");
      #endif
      // AudioEventResponder::enableResponse();
      return false; // Error al crear directorio
    }
    folderCreated = true;
    #ifdef ARK_DEBUG
    Serial.println("[saveProject] Carpeta creada OK");
    #endif
  }

  // Array de estructuras para guardar
  struct SaveItem {
    const char* filename;
    const void* data;
    size_t size;
  };

  // posición actual de los macros -> EXTRA.DAT (y pasa a ser su valor por defecto)
  for(uint8_t i = 0; i < 4; i++) ext.macro[i] = macros[i].getTarget();
  // las rutas de los buses van en EXTRA.DAT; en PRJ.DAT, para un firmware anterior, el Mixer Mode más parecido
  prj.masterMixerActive = legacyMixerMode();

  // NAME.TXT va el ÚLTIMO: es lo que hace que el slot aparezca como ocupado.
  SaveItem items[] = {
    {"PAT.DAT", &pat, sizeof(pat)},
    {"CHAN.DAT", &chan, sizeof(chan)},
    {"PRJ.DAT", &prj, sizeof(prj)},
    {"PRTS.DAT", &part, sizeof(part)},
    {"FIRM.VER", &firmwareVersion, sizeof(firmwareVersion)},
    {"EXTRA.DAT", &ext, sizeof(ext)},
    {"NAME.TXT", prj.name, strlen(prj.name)}
  };
  const uint8_t itemCount = sizeof(items)/sizeof(items[0]);
  char tmpPath[40];

  // Guardado en dos fases para que un corte no deje un proyecto a medias:
  //  1) cada fichero se escribe entero como NAME.TMP; los originales no se tocan.
  //  2) solo si todo ha ido bien, se sustituye cada original por su .TMP (renombrar es rápido).
  // Si la fase 1 falla o se corta, el proyecto anterior sigue intacto.
  AudioNoInterrupts();
  uint8_t tmpWritten = 0;
  for (uint8_t i = 0; i < itemCount && success; i++)
  {
    sprintf(tmpPath, "%s/%s.TMP", folder, items[i].filename);
    #ifdef ARK_DEBUG
    Serial.printf("[saveProject] [%d] %s (%d bytes)... ", i, tmpPath, items[i].size);
    #endif

    if (SD.exists(tmpPath) && !SD.remove(tmpPath)) {
      #ifdef ARK_DEBUG
      Serial.println("ERROR: No se pudo eliminar el .TMP anterior");
      #endif
      success = false;
      break;
    }

    dataFile = SD.open(tmpPath, FILE_WRITE);
    if (!dataFile) {
      #ifdef ARK_DEBUG
      Serial.println("ERROR: No se pudo abrir para escritura");
      #endif
      success = false;
      break;
    }
    tmpWritten = i + 1;   // existe (aunque sea vacío): hay que limpiarlo si algo falla

    size_t written = (items[i].size > 0) ? dataFile.write((const uint8_t *)items[i].data, items[i].size) : 0;
    dataFile.close();
    if (written != items[i].size) {
      #ifdef ARK_DEBUG
      Serial.printf("ERROR: Escritura incompleta (%d/%d bytes)\n", written, items[i].size);
      #endif
      success = false;
    } else {
      #ifdef ARK_DEBUG
      Serial.println("OK");
      #endif
    }
  }

  if (success)
  {
    // punto de no retorno: con COMMIT.TMP presente, cualquier corte posterior se completa al cargar
    sprintf(filepath, "%s/" PROJECT_COMMIT_MARKER, folder);
    if (SD.exists(filepath)) SD.remove(filepath);
    dataFile = SD.open(filepath, FILE_WRITE);
    if (dataFile) {
      const uint8_t one = 1;
      success = (dataFile.write(&one, 1) == 1);
      dataFile.close();
    } else {
      success = false;
    }
    if (success) success = recoverProjectFolder(folder);   // sustituye cada original por su .TMP
  }
  else
  {
    // fase 1 fallida: se quitan los .TMP y, si la carpeta era nueva, la carpeta, para no dejar un slot fantasma
    for (uint8_t i = 0; i < tmpWritten; i++)
    {
      sprintf(tmpPath, "%s/%s.TMP", folder, items[i].filename);
      SD.remove(tmpPath);
    }
    if (folderCreated) SD.rmdir(folder);
  }

  AudioInterrupts();

  // AudioEventResponder::enableResponse();

  if(success == true)
  {
    #ifdef ARK_DEBUG
    Serial.printf("[saveProject] Proyecto %d guardado exitosamente\n", p);
    #endif
    saveLastSavedProject(p);
  }
  else
  {
    #ifdef ARK_DEBUG
    Serial.printf("[saveProject] Proyecto %d guardado con ERRORES\n", p);
    #endif
  }
  return success;
}


FLASHMEM
void loadSampleBankNames() {
    char filepath[32];
    
    for (int i = 0; i < MAX_SAMPLE_BANKS; i++) {
        sprintf(filepath, "SAMPLES/%d/BANK.TXT", i + 1);
        
        File bankFile = SD.open(filepath);
        if (bankFile) {
            int bytesRead = bankFile.readBytes(sampleBankName[i], 7);
            sampleBankName[i][bytesRead] = '\0';
            
            // Eliminar saltos de línea
            for (int j = 0; j < 7; j++) {
                if (sampleBankName[i][j] == '\n' || sampleBankName[i][j] == '\r') {
                    sampleBankName[i][j] = '\0';
                    break;
                }
            }
            
            bankFile.close();
        }
        // Si no existe el archivo, se queda el nombre por defecto
    }
}
#endif