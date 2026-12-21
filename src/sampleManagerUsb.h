#ifndef audio_manager_usb
#define audio_manager_usb 1

// ===================================================================
// RUTAS DE CARPETAS
// ===================================================================
// WAV originales en pendrive USB  → /WAV/{bank}/*.wav
// WAV originales en SD interna    → /WAV/{bank}/*.wav  (backup para edición directa via WebSerial)
// RAW convertidos en SD interna   → /SAMPLES/{bank}/*.raw
// Tabla de audio                  → /SAMPLES/WAVTABLE.DAT
// ===================================================================
#define SAMPLES_FOLDER   "/SAMPLES"          // RAW + tabla
#define WAV_TABLE_FILE   "/SAMPLES/WAVTABLE.DAT"
#define USB_WAV_FOLDER   "/WAV"              // WAVs en el pendrive
#define SD_WAV_FOLDER    "/WAV"              // WAVs originales guardados en SD interna

#include "wavHeaderParser.h"

WavHeaderParser waveParser;
extern char sampleBankName[MAX_SAMPLE_BANKS][8];

// Crea la carpeta /SAMPLES/{bank+1}/ y el archivo BANK.TXT con el nombre del banco
FLASHMEM
bool createSampleBankFolder(int bank) {
  char bankFolder[50];
  sprintf(bankFolder, "%s/%d", SAMPLES_FOLDER, bank + 1);

  if (!SD.exists(bankFolder)) {
    if (!SD.mkdir(bankFolder)) {
      #ifdef ARK_DEBUG
      Serial.print("ERROR: No se pudo crear carpeta: "); Serial.println(bankFolder);
      #endif
      return false;
    }
  }

  // Crear archivo BANK.TXT con el nombre del banco
  char bankTxtPath[60];
  sprintf(bankTxtPath, "%s/BANK.TXT", bankFolder);
  if (!SD.exists(bankTxtPath)) {
    File bankFile = SD.open(bankTxtPath, FILE_WRITE);
    if (bankFile) {
      bankFile.print(sampleBankName[bank]);
      bankFile.close();
    }
  }

  return true;
}


// ===================================================================
// HELPERS INTERNOS
// ===================================================================

// Comprueba si un nombre de fichero tiene extensión .wav (case-insensitive)
static inline bool hasWavExt(const char* filename) {
  int len = strlen(filename);
  return (len > 4 &&
          filename[len-4] == '.' &&
          (filename[len-3] == 'w' || filename[len-3] == 'W') &&
          (filename[len-2] == 'a' || filename[len-2] == 'A') &&
          (filename[len-1] == 'v' || filename[len-1] == 'V'));
}

// Convierte "name.wav" → "name.raw" en el buffer rawFilename (debe ser >= len(filename)+1)
static inline void wavToRawName(const char* wavFilename, char* rawFilename) {
  int len = strlen(wavFilename);
  strncpy(rawFilename, wavFilename, len - 4);
  rawFilename[len - 4] = '\0';
  strcat(rawFilename, ".raw");
}

// Borra todos los archivos WAV de la carpeta /WAV/{bank}/ en la SD interna
FLASHMEM
bool clearSDWavBank(int bank) {
  char bankPath[50];
  sprintf(bankPath, "%s/%d", SD_WAV_FOLDER, bank + 1);

  if (!SD.exists(bankPath)) return true;  // ya está vacía / no existe

  File dir = SD.open(bankPath);
  if (!dir || !dir.isDirectory()) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: No se pudo abrir carpeta WAV/SD para borrar: ");
    Serial.println(bankPath);
    #endif
    return false;
  }

  int deleted = 0;
  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory()) {
      char name[40];
      strncpy(name, entry.name(), 39);
      name[39] = '\0';
      entry.close();

      char fullPath[70];
      sprintf(fullPath, "%s/%s", bankPath, name);
      if (SD.remove(fullPath)) {
        deleted++;
      } else {
        #ifdef ARK_DEBUG
        Serial.print("ERROR al borrar: "); Serial.println(fullPath);
        #endif
      }
    } else {
      entry.close();
    }
  }
  dir.close();
  #ifdef ARK_DEBUG
  Serial.print("SD WAV banco "); Serial.print(bank);
  Serial.print(": "); Serial.print(deleted); Serial.println(" archivos borrados");
  #endif
  return true;
}

// Crea /WAV/{bank}/ en SD si no existe
FLASHMEM
bool ensureSDWavBankFolder(int bank) {
  char bankPath[50];
  sprintf(bankPath, "%s/%d", SD_WAV_FOLDER, bank + 1);
  if (!SD.exists(bankPath)) {
    if (!SD.mkdir(bankPath)) {
      #ifdef ARK_DEBUG
      Serial.print("ERROR: No se pudo crear carpeta SD WAV: "); Serial.println(bankPath);
      #endif
      return false;
    }
  }
  return true;
}

// Copia un único archivo WAV desde el pendrive USB a /WAV/{bank}/ en la SD interna
// ── Barras de progreso de la importación ─────────────────────────────
// TOTAL: pasos hechos, contados antes de empezar (copiar y convertir son un paso cada uno).
// ITEM: bytes del archivo en curso.
int importStepsTotal = 0;
int importStepsDone  = 0;

FLASHMEM
uint8_t importTotalPercent() {
  if (importStepsTotal == 0) return 0;
  return (uint8_t)min(100, importStepsDone * 100 / importStepsTotal);
}

FLASHMEM
void printImportStep(const char* title, const char* filename) {
  char name[40]; // el nombre del sample, sin extensión
  strncpy(name, filename, sizeof(name) - 1);
  name[sizeof(name) - 1] = '\0';
  char* extension = strrchr(name, '.');
  if (extension != nullptr) *extension = '\0';
  printProgressDialog(title, name, 0, importTotalPercent(), false);
}

FLASHMEM
void drawImportBars(uint32_t copied, uint32_t fileSize) {
  const uint8_t itemPercent = fileSize > 0 ? (uint8_t)((uint64_t)copied * 100 / fileSize) : 100;
  drawDialogProgressBars(itemPercent, importTotalPercent());
}

static inline bool isImportableWav(const char* filename) {
  const int len = strlen(filename);
  return len > 4 && len <= 29 && filename[0] != '.' && hasWavExt(filename);
}

// WAVs que importBankFromSD procesará en una carpeta de la SD
FLASHMEM
int countSDWavs(int bank) {
  char path[50];
  sprintf(path, "%s/%d", SD_WAV_FOLDER, bank + 1);
  File dir = SD.open(path);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return 0;
  }
  int count = 0;
  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory() && isImportableWav(entry.name())) count++;
    entry.close();
  }
  dir.close();
  return min(count, MAX_SAMPLES_PER_BANK);
}

// Pasos de un banco al importar desde USB: copiar cada WAV y luego convertir los que queden en la SD
FLASHMEM
int countUSBBankSteps(int bank, bool replaceAll) {
  char path[50];
  sprintf(path, "%s/%d", USB_WAV_FOLDER, bank + 1);
  File dir = myfs.open(path);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return 0;
  }
  int copySteps = 0;
  int newFiles  = 0;
  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory() && isImportableWav(entry.name())) {
      copySteps++;
      char sdPath[70];
      sprintf(sdPath, "%s/%d/%s", SD_WAV_FOLDER, bank + 1, entry.name());
      if (replaceAll || !SD.exists(sdPath)) newFiles++;
    }
    entry.close();
  }
  dir.close();
  const int inSD = (replaceAll ? 0 : countSDWavs(bank)) + newFiles;
  return copySteps + min(inSD, MAX_SAMPLES_PER_BANK);
}

// Samples importados en todos los bancos, para el mensaje final
FLASHMEM
void printImportCompleted() {
  int samples = 0;
  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) samples += maxWav[bank];
  char msg[50];
  sprintf(msg, "%d samples. Import completed", samples);
  printMsg(msg, false);
}

FLASHMEM
bool copyWavFileUSBToSD(int bank, const char* filename) {
  char srcPath[70];
  char dstPath[70];
  sprintf(srcPath, "%s/%d/%s", USB_WAV_FOLDER, bank + 1, filename);
  sprintf(dstPath, "%s/%d/%s", SD_WAV_FOLDER,  bank + 1, filename);

  if (!myfs || !myfs.exists(srcPath)) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: WAV no encontrado en USB: "); Serial.println(srcPath);
    #endif
    return false;
  }

  if (!ensureSDWavBankFolder(bank)) return false;

  // Si ya existe, lo eliminamos antes de sobreescribir
  if (SD.exists(dstPath)) SD.remove(dstPath);

  File src = myfs.open(srcPath, FILE_READ);
  if (!src) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: No se pudo abrir WAV en USB: "); Serial.println(srcPath);
    #endif
    return false;
  }

  File dst = SD.open(dstPath, FILE_WRITE);
  if (!dst) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: No se pudo crear WAV en SD: "); Serial.println(dstPath);
    #endif
    src.close();
    return false;
  }

  const uint32_t BUF = 1024;
  uint8_t buf[BUF];
  uint32_t total = 0;
  const uint32_t fileSize = src.size();

  while (src.available()) {
    int r = src.read(buf, BUF);
    if (r <= 0) break;
    int w = dst.write(buf, r);
    if (w != r) {
      #ifdef ARK_DEBUG
      Serial.println("ERROR: Copia WAV incompleta");
      #endif
      break;
    }
    total += r;
    drawImportBars(total, fileSize);
  }
  src.close();
  dst.close();

  #ifdef ARK_DEBUG
  Serial.print("WAV copiado a SD: "); Serial.print(filename);
  Serial.print(" ("); Serial.print(total); Serial.println(" bytes)");
  #endif
  return (total > 0);
}


// ===================================================================
// CONVERSIÓN WAV → RAW  (fuente: /WAV/{bank}/ de la SD interna)
// ===================================================================
// Función independiente que lee el WAV desde la SD interna (SD_WAV_FOLDER)
// y genera el RAW en SAMPLES_FOLDER. Puede llamarse sola sin pasar por USB.
// ===================================================================
FLASHMEM
bool convertSDWavToRaw(int bank, const char* filename,
                       uint32_t* rawSize = nullptr, uint8_t* channels = nullptr,
                       bool forceOverwrite = false)
{
  // Validación nombre
  if (!filename || strlen(filename) == 0) {
    #ifdef ARK_DEBUG
    Serial.println("ERROR: Nombre de archivo vacío");
    #endif
    return false;
  }
  int len = strlen(filename);
  if (len < 5) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: Nombre demasiado corto: "); Serial.println(filename);
    #endif
    return false;
  }
  if (len > 29) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: Nombre demasiado largo: "); Serial.println(filename);
    #endif
    return false;
  }
  if (!hasWavExt(filename)) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: No es archivo WAV: "); Serial.println(filename);
    #endif
    return false;
  }

  char srcPath[70];
  char dstPath[70];
  char rawFilename[40];
  sprintf(srcPath, "%s/%d/%s", SD_WAV_FOLDER,  bank + 1, filename);
  wavToRawName(filename, rawFilename);
  sprintf(dstPath, "%s/%d/%s", SAMPLES_FOLDER, bank + 1, rawFilename);

  // Si el RAW ya existe y no hay forceOverwrite, devolvemos metadatos del existente
  if (SD.exists(dstPath) && !forceOverwrite) {
    #ifdef ARK_DEBUG
    Serial.print("SKIP: RAW ya existe: "); Serial.println(rawFilename);
    #endif
    if (rawSize != nullptr || channels != nullptr) {
      File ef = SD.open(dstPath, FILE_READ);
      if (ef) {
        uint32_t fileSize = ef.size();
        ef.close();
        if (SD.exists(srcPath)) {
          File wf = SD.open(srcPath, FILE_READ);
          if (wf) {
            tukra_wav_header hdr;
            if (waveParser.readWaveHeader(srcPath, hdr, wf)) {
              if (channels != nullptr) *channels = hdr.num_channels;
              if (rawSize  != nullptr) *rawSize  = fileSize / (hdr.num_channels * 2);
            }
            wf.close();
          }
        }
      } else {
        if (rawSize  != nullptr) *rawSize  = 0;
        if (channels != nullptr) *channels = 1;
      }
    }
    return true;
  }

  // Verificar que el WAV existe en la SD
  if (!SD.exists(srcPath)) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: WAV no encontrado en SD: "); Serial.println(srcPath);
    #endif
    return false;
  }

  // Crear carpeta destino RAW si no existe
  if (!createSampleBankFolder(bank)) return false;

  #ifdef ARK_DEBUG
  Serial.print("Convirtiendo WAV desde SD: "); Serial.println(filename);
  #endif

  File srcFile = SD.open(srcPath, FILE_READ);
  if (!srcFile) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: No se pudo abrir WAV en SD: "); Serial.println(srcPath);
    #endif
    return false;
  }

  tukra_wav_header header;
  tukra_wav_data_header dataHeader;

  if (!waveParser.readWaveHeaderFull(srcPath, header, dataHeader, srcFile)) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: WAV inválido: "); Serial.println(filename);
    #endif
    srcFile.close(); return false;
  }

  if (header.num_channels != 1 && header.num_channels != 2) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: Canales inválidos (debe ser 1 o 2): "); Serial.println(filename);
    #endif
    srcFile.close(); return false;
  }
  if (header.bit_depth != 16) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: Bit depth inválido (debe ser 16): "); Serial.println(filename);
    #endif
    srcFile.close(); return false;
  }
  if (header.sample_rate != 44100) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: Sample rate inválido (debe ser 44100Hz): "); Serial.println(filename);
    #endif
    srcFile.close(); return false;
  }

  #ifdef ARK_DEBUG
  Serial.print("WAV válido: ");
  Serial.print(header.num_channels); Serial.print("ch, ");
  Serial.print(header.bit_depth);    Serial.print("bit, ");
  Serial.print(header.sample_rate);  Serial.println("Hz");
  #endif

  if (channels != nullptr) *channels = header.num_channels;

  File dstFile = SD.open(dstPath, FILE_WRITE);
  if (!dstFile) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: No se pudo crear RAW: "); Serial.println(dstPath);
    #endif
    srcFile.close(); return false;
  }

  srcFile.seek(dataHeader.data_offset);

  const uint32_t BUF = 1024;
  uint8_t copyBuffer[BUF];
  uint32_t bytesRemaining = dataHeader.data_bytes;
  uint32_t totalCopied    = 0;

  while (bytesRemaining > 0 && srcFile.available()) {
    uint32_t toRead = min(BUF, bytesRemaining);
    int r = srcFile.read(copyBuffer, toRead);
    if (r <= 0) break;
    int w = dstFile.write(copyBuffer, r);
    if (w != r) break;
    bytesRemaining -= r;
    totalCopied    += r;
    drawImportBars(totalCopied, dataHeader.data_bytes);
  }

  srcFile.close();
  dstFile.close();

  if (totalCopied != dataHeader.data_bytes) {
    #ifdef ARK_DEBUG
    Serial.println("ERROR: Conversión incompleta");
    #endif
    SD.remove(dstPath);
    return false;
  }

  if (rawSize != nullptr) *rawSize = totalCopied / (header.num_channels * 2);

  #ifdef ARK_DEBUG
  Serial.print("SUCCESS: RAW creado desde SD: ");
  Serial.print(rawFilename); Serial.print(" (");
  Serial.print(totalCopied); Serial.print(" bytes, ");
  Serial.print(header.num_channels);
  Serial.println(header.num_channels == 1 ? "ch mono)" : "ch estéreo)");
  #endif

  return true;
}



// ===================================================================
// FUNCIONES AUXILIARES
// ===================================================================

FLASHMEM
void compactAudioTableArray(int bank) {
  int newIndex = 0;
  for (int i = 0; i < maxWav[bank]; i++) {
    if (audioTable[bank][i].valid) {
      if (newIndex != i)
        memcpy(&audioTable[bank][newIndex], &audioTable[bank][i], sizeof(AudioFileEntry));
      newIndex++;
    }
  }
  maxWav[bank] = newIndex;
}

// ===================================================================
// Comparador para qsort - ordena strings alfabéticamente (case-insensitive)
// ===================================================================
static int compareFilenames(const void* a, const void* b) {
  return strcasecmp((const char*)a, (const char*)b);
}

// ===================================================================
// ESCANEO DE BANCO DESDE SD INTERNA  (/WAV/{bank}/)
// Convierte todos los WAVs presentes en la SD a RAW.
// Puede llamarse de forma independiente (p.ej. tras arrastrar
// archivos via WebSerial) sin necesidad de tener el USB conectado.
// Los archivos se indexan en ORDEN ALFABÉTICO.
// ===================================================================
FLASHMEM
void importBankFromSD(int bank) {
  char bankPath[50];
  sprintf(bankPath, "%s/%d", SD_WAV_FOLDER, bank + 1);

  // Serial.print("=== IMPORTANDO BANCO "); Serial.print(bank);
  // Serial.println(" DESDE SD ===");

  if (!SD.exists(bankPath)) {
    #ifdef ARK_DEBUG
    Serial.print("Carpeta WAV no existe en SD para banco "); Serial.println(bank);
    #endif
    return;
  }

  File root = SD.open(bankPath);
  if (!root || !root.isDirectory()) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR al abrir carpeta SD WAV: "); Serial.println(bankPath);
    #endif
    return;
  }

  // Crear carpeta RAW si no existe
  createSampleBankFolder(bank);

  // ── PASO 1: recopilar todos los nombres WAV válidos ──────────────
  // Array temporal para almacenar nombres (30 chars max por nombre)
  static char wavFileList[MAX_SAMPLES_PER_BANK][30];
  int wavFileCount = 0;

  while (true) {
    File entry = root.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory()) {
      char filename[40];
      strncpy(filename, entry.name(), 39); filename[39] = '\0';
      int len = strlen(filename);
      if (len > 4 && len <= 29 && filename[0] != '.' && hasWavExt(filename)) {
        if (wavFileCount < MAX_SAMPLES_PER_BANK) {
          strncpy(wavFileList[wavFileCount], filename, 29);
          wavFileList[wavFileCount][29] = '\0';
          wavFileCount++;
        }
      }
    }
    entry.close();
  }
  root.close();

  // ── PASO 2: ordenar alfabéticamente ──────────────────────────────
  if (wavFileCount > 1) {
    qsort(wavFileList, wavFileCount, 30, compareFilenames);
    #ifdef ARK_DEBUG
    Serial.print("Archivos WAV ordenados alfabéticamente: "); Serial.println(wavFileCount);
    #endif
  }

  // ── PASO 3: marcar qué archivos hay en /WAV/SD ───────────────────
  bool fileFoundInSD[MAX_SAMPLES_PER_BANK] = {};

  for (int f = 0; f < wavFileCount; f++) {
    char rawFilename[40];
    wavToRawName(wavFileList[f], rawFilename);
    for (int i = 0; i < maxWav[bank]; i++) {
      if (audioTable[bank][i].valid &&
          strcmp(audioTable[bank][i].fileName, rawFilename) == 0) {
        fileFoundInSD[i] = true; break;
      }
    }
  }

  // ── PASO 4: eliminar RAWs que ya no tienen WAV fuente en la SD ───
  int filesDeleted = 0;
  for (int i = 0; i < maxWav[bank]; i++) {
    if (audioTable[bank][i].valid && !fileFoundInSD[i]) {
      char rawPath[70];
      sprintf(rawPath, "%s/%d/%s", SAMPLES_FOLDER, bank + 1, audioTable[bank][i].fileName);
      if (SD.exists(rawPath)) {
        if (SD.remove(rawPath)) {
          #ifdef ARK_DEBUG
          Serial.print("ELIMINADO RAW sin fuente: "); Serial.println(audioTable[bank][i].fileName);
          #endif
        }
      }
      audioTable[bank][i].valid    = false;
      audioTable[bank][i].size     = 0;
      audioTable[bank][i].channels = 1;
      memset(audioTable[bank][i].fileName, 0, sizeof(audioTable[bank][i].fileName));
      filesDeleted++;
    }
  }
  if (filesDeleted > 0) {
    #ifdef ARK_DEBUG
    Serial.print("RAWs eliminados (sin fuente en SD): "); Serial.println(filesDeleted);
    #endif
  }

  // ── PASO 5: identificar huecos en la tabla ───────────────────────
  int holes[MAX_SAMPLES_PER_BANK];
  int holeCount = 0;
  for (int i = 0; i < maxWav[bank]; i++) {
    if (!audioTable[bank][i].valid) holes[holeCount++] = i;
  }

  // ── PASO 6: procesar WAVs en orden alfabético ────────────────────
  int filesProcessed = 0;
  char stepTitle[12];
  sprintf(stepTitle, "Bank %d", bank + 1);

  for (int f = 0; f < wavFileCount; f++, importStepsDone++) {
    const char* filename = wavFileList[f];
    printImportStep(stepTitle, filename);

    char rawFilename[40];
    wavToRawName(filename, rawFilename);

    // ¿Ya existe en tabla?
    int existingIndex = -1;
    bool needsUpdate  = false;
    for (int i = 0; i < maxWav[bank]; i++) {
      if (audioTable[bank][i].valid &&
          strcmp(audioTable[bank][i].fileName, rawFilename) == 0) {
        existingIndex = i; break;
      }
    }

    if (existingIndex >= 0) {
      // Detectar cambios comparando metadatos del WAV
      char srcPath[70];
      sprintf(srcPath, "%s/%d/%s", SD_WAV_FOLDER, bank + 1, filename);
      File wf = SD.open(srcPath, FILE_READ);
      if (wf) {
        tukra_wav_header hdr;
        tukra_wav_data_header dHdr;
        if (waveParser.readWaveHeaderFull(srcPath, hdr, dHdr, wf)) {
          uint32_t newSize = dHdr.data_bytes / (hdr.num_channels * 2);
          if (audioTable[bank][existingIndex].size     != newSize ||
              audioTable[bank][existingIndex].channels != hdr.num_channels) {
            needsUpdate = true;
            #ifdef ARK_DEBUG
            Serial.print("CAMBIO DETECTADO: "); Serial.println(rawFilename);
            #endif
          }
        }
        wf.close();
      }
      if (!needsUpdate) continue;
    }

    // Buscar slot
    int targetIndex = -1;
    bool isUpdate   = false;

    if (needsUpdate && existingIndex >= 0) {
      targetIndex = existingIndex;
      isUpdate    = true;
      char oldRaw[70];
      sprintf(oldRaw, "%s/%d/%s", SAMPLES_FOLDER, bank + 1, rawFilename);
      if (SD.exists(oldRaw)) SD.remove(oldRaw);
    } else if (holeCount > 0) {
      targetIndex = holes[0];
      for (int i = 0; i < holeCount - 1; i++) holes[i] = holes[i + 1];
      holeCount--;
    } else if (maxWav[bank] < MAX_SAMPLES_PER_BANK) {
      targetIndex = maxWav[bank]++;
    }

    if (targetIndex >= 0) {
      uint32_t rawSize   = 0;
      uint8_t  numCh     = 1;

      if (convertSDWavToRaw(bank, filename, &rawSize, &numCh, isUpdate)) {
        strncpy(audioTable[bank][targetIndex].fileName, rawFilename, 29);
        audioTable[bank][targetIndex].fileName[29] = '\0';
        audioTable[bank][targetIndex].size     = rawSize;
        audioTable[bank][targetIndex].channels = numCh;
        audioTable[bank][targetIndex].valid     = true;

        #ifdef ARK_DEBUG
        Serial.print(isUpdate ? "Sample ACTUALIZADO desde SD: " : "Nuevo sample desde SD: ");
        Serial.print(rawFilename);
        Serial.print(" ("); Serial.print(rawSize); Serial.print(" samples, ");
        Serial.print(numCh);
        Serial.println(numCh == 1 ? "ch mono)" : "ch estéreo)");
        #endif
        filesProcessed++;
      } else {
        if (!isUpdate && targetIndex == maxWav[bank] - 1) maxWav[bank]--;
      }
    } else {
      #ifdef ARK_DEBUG
      Serial.println("No hay espacio para más samples");
      #endif
      break;
    }
  }

  // ── PASO 5: compactar tabla ──────────────────────────────────────
  compactAudioTableArray(bank);
}

// ===================================================================
// GUARDAR TABLA
// ===================================================================
FLASHMEM
bool saveAudioTable() {
  #ifdef ARK_DEBUG
  Serial.println("=== GUARDANDO TABLA DE AUDIO ===");
  #endif

  // todo lo que cambia samples termina aquí (Update from SD, Computer Link, Add/Replace from USB):
  // los SD players sueltan su fichero aunque falle el guardado, porque la tabla en RAM ya ha cambiado
  releaseSdPlayers();

  if (!SD.exists(SAMPLES_FOLDER)) {
    #ifdef ARK_DEBUG
    Serial.println("Creando carpeta SAMPLES...");
    #endif
    if (!SD.mkdir(SAMPLES_FOLDER)) {
      #ifdef ARK_DEBUG
      Serial.println("ERROR: No se pudo crear carpeta SAMPLES");
      #endif
      return false;
    }
  }

  #ifdef ARK_DEBUG
  Serial.println("Contenido a guardar:");
  #endif
  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    #ifdef ARK_DEBUG
    Serial.print("Banco "); Serial.print(bank); Serial.print(": ");
    Serial.print(maxWav[bank]); Serial.println(" archivos");
    #endif
  }

  if (SD.exists(WAV_TABLE_FILE)) {
    #ifdef ARK_DEBUG
    Serial.println("Eliminando tabla anterior...");
    #endif
    SD.remove(WAV_TABLE_FILE);
  }

  #ifdef ARK_DEBUG
  Serial.print("Creando archivo: "); Serial.println(WAV_TABLE_FILE);
  #endif

  File tableFile = SD.open(WAV_TABLE_FILE, FILE_WRITE);
  if (!tableFile) {
    #ifdef ARK_DEBUG
    Serial.println("ERROR: No se pudo crear archivo de tabla");
    #endif
    return false;
  }

  size_t bytesWritten = tableFile.write((uint8_t*)maxWav, sizeof(int16_t) * MAX_SAMPLE_BANKS);
  #ifdef ARK_DEBUG
  Serial.print("Contadores escritos: "); Serial.print(bytesWritten); Serial.println(" bytes");
  #endif

  if (bytesWritten != sizeof(int16_t) * MAX_SAMPLE_BANKS) {
    #ifdef ARK_DEBUG
    Serial.println("ERROR: No se pudieron escribir los contadores");
    #endif
    tableFile.close(); return false;
  }

  int totalEntries = 0;
  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    for (int i = 0; i < maxWav[bank]; i++) {
      if (audioTable[bank][i].valid) {
        size_t eb = tableFile.write((uint8_t*)&audioTable[bank][i], sizeof(AudioFileEntry));
        if (eb != sizeof(AudioFileEntry)) {
          #ifdef ARK_DEBUG
          Serial.print("ERROR: Error escribiendo entrada "); Serial.print(i);
          Serial.print(" del banco "); Serial.println(bank);
          #endif
          tableFile.close(); return false;
        }
        totalEntries++;
      }
    }
  }

  tableFile.flush();
  tableFile.close();

  if (SD.exists(WAV_TABLE_FILE)) {
    File vf = SD.open(WAV_TABLE_FILE, FILE_READ);
    if (vf) {
      uint32_t fileSize = vf.size(); vf.close();
      #ifdef ARK_DEBUG
      Serial.print("SUCCESS: Tabla guardada. Tamaño: ");
      Serial.print(fileSize); Serial.print(" bytes, ");
      Serial.print(totalEntries); Serial.println(" entradas");
      #endif
      return true;
    }
  }

  #ifdef ARK_DEBUG
  Serial.println("ERROR: No se pudo verificar el archivo creado");
  #endif
  return false;
}

// Importa todos los bancos desde la SD (/WAV/)
FLASHMEM
void importAllSamplesFromSD() {
  // Serial.println("=== IMPORTANDO TODOS LOS BANCOS DESDE SD ===");

  if (!SD.exists(SAMPLES_FOLDER)) SD.mkdir(SAMPLES_FOLDER);

  importStepsDone  = 0;
  importStepsTotal = 0;
  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    importStepsTotal += countSDWavs(bank);
  }

  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    importBankFromSD(bank);
  }

  printImportCompleted();

}


// ===================================================================
// CARGAR TABLA
// ===================================================================
FLASHMEM
bool loadAudioTable() {
  #ifdef ARK_DEBUG
  Serial.println("=== CARGANDO TABLA DE AUDIO ===");
  #endif

  if (!SD.exists(WAV_TABLE_FILE)) {
    return false;
  }

  File tableFile = SD.open(WAV_TABLE_FILE, FILE_READ);
  if (!tableFile) {
    return false;
  }


  size_t bytesRead = tableFile.read((uint8_t*)maxWav, sizeof(int16_t) * MAX_SAMPLE_BANKS);
  if (bytesRead != sizeof(int16_t) * MAX_SAMPLE_BANKS) {
    tableFile.close(); return false;
  }


  int totalLoaded = 0;
  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    for (int i = 0; i < maxWav[bank]; i++) {
      size_t eb = tableFile.read((uint8_t*)&audioTable[bank][i], sizeof(AudioFileEntry));
      if (eb != sizeof(AudioFileEntry)) {
        tableFile.close(); return false;
      }
      totalLoaded++;
    }
  }

  tableFile.close();
  #ifdef ARK_DEBUG
  Serial.print("SUCCESS: Tabla cargada. "); Serial.print(totalLoaded); Serial.println(" entradas");
  #endif
  return true;
}

// ===================================================================
// VERIFICAR INTEGRIDAD
// ===================================================================
FLASHMEM
bool fileExistsOnMainSD(int bank, const char* filename) {
  char fullPath[70];
  sprintf(fullPath, "%s/%d/%s", SAMPLES_FOLDER, bank + 1, filename);
  return SD.exists(fullPath);
}

FLASHMEM
uint32_t getRawFileSize(int bank, const char* filename) {
  char fullPath[70];
  sprintf(fullPath, "%s/%d/%s", SAMPLES_FOLDER, bank + 1, filename);
  if (!SD.exists(fullPath)) return 0;
  File file = SD.open(fullPath, FILE_READ);
  if (!file) return 0;
  uint32_t size = file.size();
  file.close();
  return size;
}

FLASHMEM
void verifyTableIntegrity() {
  // Serial.println("=== VERIFICANDO INTEGRIDAD ===");

  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    int validFiles  = 0;
    int monoFiles   = 0;
    int stereoFiles = 0;
    int originalMax = maxWav[bank];

    for (int i = 0; i < originalMax; i++) {
#ifdef ARK_DEBUG
      // Serial.print("Banco "); Serial.print(bank); Serial.print(" Slot "); Serial.print(i);
      // Serial.print(": "); Serial.println(audioTable[bank][i].fileName);
#endif

      if (fileExistsOnMainSD(bank, audioTable[bank][i].fileName)) {
        audioTable[bank][i].valid = true;

        uint32_t currentSize = getRawFileSize(bank, audioTable[bank][i].fileName);
        if (currentSize > 0) {
          uint32_t correctSize = currentSize / (audioTable[bank][i].channels * 2);
          if (audioTable[bank][i].size != correctSize) {
            audioTable[bank][i].size = correctSize;
          }
        }

        if (audioTable[bank][i].channels == 2) stereoFiles++;
        else monoFiles++;
        validFiles++;
      } else {
        // Primer slot vacío encontrado: truncar maxWav y marcar resto como "empty"
#ifdef ARK_DEBUG
        // Serial.print("Slot vacio en "); Serial.print(i); Serial.println(", truncando...");
#endif
        maxWav[bank] = i;
        for (int j = i; j < MAX_SAMPLES_PER_BANK; j++) {
          audioTable[bank][j].valid = false;
          audioTable[bank][j].size  = 0;
          strcpy(audioTable[bank][j].fileName, "empty    ");
#ifdef ARK_DEBUG
          // Serial.print("  Slot "); Serial.print(j); Serial.println(" -> empty");
#endif

        }
        break;
      }
    }

    // Marcar TODOS los slots desde maxWav[bank] hasta el final como "empty"
    for (int j = maxWav[bank]; j < MAX_SAMPLES_PER_BANK; j++) {
      audioTable[bank][j].valid = false;
      audioTable[bank][j].size  = 0;
      strcpy(audioTable[bank][j].fileName, "empty    ");
    }

#ifdef ARK_DEBUG
    Serial.print("Banco "); Serial.print(bank); Serial.print(": ");
    Serial.print(validFiles); Serial.print("/"); Serial.print(originalMax);
    Serial.print(" válidos ("); Serial.print(monoFiles);
    Serial.print(" mono, "); Serial.print(stereoFiles); Serial.println(" estéreo)");
    Serial.print("Slots "); Serial.print(maxWav[bank]); Serial.print("-");
    Serial.print(MAX_SAMPLES_PER_BANK - 1); Serial.println(" marcados como empty");
#endif
  }
}

// ===================================================================
// LIMPIEZA DE ARCHIVOS .RAW HUÉRFANOS
// Escanea físicamente /SAMPLES/{bank}/ y borra los .raw que no tengan
// una entrada válida correspondiente en audioTable[bank]. Es la
// contraparte de la limpieza basada en la tabla (que solo puede ver lo
// que ya está en audioTable): protege contra residuos dejados por
// ediciones manuales de la SD, borrado de WAVTABLE.DAT, o cortes de
// corriente a mitad de una conversión.
// ===================================================================

// Comprueba si un nombre de fichero tiene extensión .raw (case-insensitive)
static inline bool hasRawExt(const char* filename) {
  int len = strlen(filename);
  return (len > 4 &&
          filename[len-4] == '.' &&
          (filename[len-3] == 'r' || filename[len-3] == 'R') &&
          (filename[len-2] == 'a' || filename[len-2] == 'A') &&
          (filename[len-1] == 'w' || filename[len-1] == 'W'));
}

FLASHMEM
int cleanOrphanedRawFilesInBank(int bank) {
  char bankPath[50];
  sprintf(bankPath, "%s/%d", SAMPLES_FOLDER, bank + 1);

  if (!SD.exists(bankPath)) return 0;

  File dir = SD.open(bankPath);
  if (!dir || !dir.isDirectory()) {
    #ifdef ARK_DEBUG
    Serial.print("ERROR: No se pudo abrir carpeta SAMPLES para limpieza: "); Serial.println(bankPath);
    #endif
    return 0;
  }

  int deleted = 0;
  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;
    if (entry.isDirectory()) { entry.close(); continue; }

    char name[40];
    strncpy(name, entry.name(), 39);
    name[39] = '\0';
    entry.close();

    if (name[0] == '.' || !hasRawExt(name)) continue;

    bool referenced = false;
    for (int i = 0; i < maxWav[bank]; i++) {
      if (audioTable[bank][i].valid && strcmp(audioTable[bank][i].fileName, name) == 0) {
        referenced = true;
        break;
      }
    }

    if (!referenced) {
      char fullPath[70];
      sprintf(fullPath, "%s/%s", bankPath, name);
      if (SD.remove(fullPath)) {
        deleted++;
        #ifdef ARK_DEBUG
        Serial.print("RAW huérfano eliminado: "); Serial.println(fullPath);
        #endif
      } else {
        #ifdef ARK_DEBUG
        Serial.print("ERROR al eliminar huérfano: "); Serial.println(fullPath);
        #endif
      }
    }
  }
  dir.close();
  return deleted;
}

// Recorre todos los bancos y borra los .raw sin entrada válida en audioTable
FLASHMEM
void cleanOrphanedRawFiles() {
  int totalDeleted = 0;
  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    totalDeleted += cleanOrphanedRawFilesInBank(bank);
  }
  #ifdef ARK_DEBUG
  Serial.print("Limpieza de huérfanos completa. Total eliminados: "); Serial.println(totalDeleted);
  #endif
}

// ===================================================================
// SINCRONIZACIÓN COMPLETA DESDE USB  (reemplaza syncAllBanksUSB)
// ===================================================================

// Copia WAVs de un banco del USB al SD y llama a importBankFromSD.
// replaceAll=true  → borra todo /WAV/{bank}/ en SD antes de copiar
//                    (solo si la carpeta /WAV/{bank}/ existe en el pendrive)
// replaceAll=false → solo añade / actualiza archivos individuales
FLASHMEM
void syncBankUSBViaSD(int bank, bool replaceAll = true) {
  if (!myfs) { 
    #ifdef ARK_DEBUG
    Serial.println("ERROR: Pendrive no disponible"); 
    #endif
    return; }

  char usbBankPath[50];
  sprintf(usbBankPath, "%s/%d", USB_WAV_FOLDER, bank + 1);

  if (!myfs.exists(usbBankPath)) {
    #ifdef ARK_DEBUG
    Serial.print("Banco "); Serial.print(bank);
    Serial.println(" no existe en pendrive, saltando");
    #endif
    return;
  }

  #ifdef ARK_DEBUG
  Serial.print("=== SYNC BANCO "); Serial.print(bank);
  Serial.println(replaceAll ? " (REEMPLAZAR) ===" : " (AÑADIR) ===");
  #endif

  if (replaceAll) {
    #ifdef ARK_DEBUG
    Serial.print("Borrando /WAV/"); Serial.print(bank); Serial.println("/ en SD...");
    #endif

    clearSDWavBank(bank);
    // Limpiar la tabla del banco para que se reconstruya desde cero en orden alfabético
    for (int i = 0; i < maxWav[bank]; i++) {
      audioTable[bank][i].valid = false;
      audioTable[bank][i].size = 0;
      audioTable[bank][i].channels = 1;
      memset(audioTable[bank][i].fileName, 0, sizeof(audioTable[bank][i].fileName));
    }
    maxWav[bank] = 0;
    #ifdef ARK_DEBUG
    Serial.println("Tabla del banco limpiada para reordenamiento alfabético");
    #endif
  }

  ensureSDWavBankFolder(bank);

  // Copiar WAVs del pendrive a la SD
  File root = myfs.open(usbBankPath);
  if (!root || !root.isDirectory()) {
    #ifdef ARK_DEBUG
    Serial.println("ERROR al abrir carpeta USB");
    #endif
    return;
  }

  int copied = 0;
  char stepTitle[16];
  sprintf(stepTitle, "Copy bank %d", bank + 1);
  while (true) {
    File entry = root.openNextFile();
    if (!entry) break;
    if (!entry.isDirectory()) {
      char filename[40];
      strncpy(filename, entry.name(), 39); filename[39] = '\0';
      int len = strlen(filename);
      entry.close();

      if (len <= 4 || len > 29 || filename[0] == '.' || !hasWavExt(filename)) continue;

      if (!replaceAll) {
        // Modo añadir: saltar si ya existe en la SD
        char sdPath[70];
        sprintf(sdPath, "%s/%d/%s", SD_WAV_FOLDER, bank + 1, filename);
        if (SD.exists(sdPath)) {
          #ifdef ARK_DEBUG
          Serial.print("SKIP (ya en SD): "); Serial.println(filename);
          #endif
          importStepsDone++;
          continue;
        }
      }

      printImportStep(stepTitle, filename);
      if (copyWavFileUSBToSD(bank, filename)) copied++;
      importStepsDone++;
    } else {
      entry.close();
    }
  }
  root.close();

  #ifdef ARK_DEBUG
  Serial.print("WAVs copiados a SD banco "); Serial.print(bank);
  Serial.print(": "); Serial.println(copied);
  #endif

  // Importar desde SD (convierte WAV → RAW y actualiza tabla)
  importBankFromSD(bank);
}

// Sincroniza todos los bancos desde el USB
// replaceAll=true  → reemplaza todo el contenido de /WAV/ en la SD
//                    (SOLO SI el pendrive tiene carpeta /WAV/)
// replaceAll=false → añade samples nuevos sin borrar los existentes
FLASHMEM
void syncAllBanksUSB(bool replaceAll = true) {
  printProgressDialog("Importing WAV...", "", 0, 0);
  if (!myfs) {
    // Serial.println("ERROR: Pendrive USB no disponible para sincronización");
    printMsg("USB flash drive not available", false);
    return;
  }

  // Seguridad: en modo replaceAll, solo proceder si /WAV/ existe en el pendrive
  if (replaceAll && !myfs.exists(USB_WAV_FOLDER)) {
    #ifdef ARK_DEBUG
    Serial.println("ERROR: El pendrive no contiene carpeta /WAV/. Abortando reemplazo.");
    #endif
    return;
  }

  #ifdef ARK_DEBUG
  Serial.println(replaceAll ? "=== SINCRONIZACIÓN USB (REEMPLAZAR) ===" :
    "=== SINCRONIZACIÓN USB (AÑADIR) ===");
  #endif

  if (!SD.exists(SAMPLES_FOLDER)) SD.mkdir(SAMPLES_FOLDER);

  importStepsDone  = 0;
  importStepsTotal = 0;
  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    importStepsTotal += countUSBBankSteps(bank, replaceAll);
  }

  for (int bank = 0; bank < MAX_SAMPLE_BANKS; bank++) {
    syncBankUSBViaSD(bank, replaceAll);
  }

  printImportCompleted();

  #ifdef ARK_DEBUG
  Serial.println("=== SINCRONIZACIÓN USB COMPLETA ===");
  #endif
}


// ===================================================================
// FUNCIONES AUXILIARES RESTANTES
// ===================================================================

FLASHMEM
void initializeSampleSystemUSB() {
  // Serial.println("=== INICIALIZANDO SISTEMA DE SAMPLES CON USB ===");

  bool tableLoaded = loadAudioTable();

  if (tableLoaded) {
    verifyTableIntegrity();
    cleanOrphanedRawFiles();
    // Serial.println("Integridad verificada");
  } else {
    // Serial.println("Primera ejecución - esperando USB para configurar");
    // Sin tabla y sin USB, audioTable está vacía: no limpiar aquí o se
    // borrarían todos los .raw existentes por falta de referencias.
    if (myfs) {
      syncAllBanksUSB(true);
      cleanOrphanedRawFiles();
    }
  }

}

#endif
