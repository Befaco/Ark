// Sistema de backup/restore entre la SD interna y un pendrive USB (myfs / LittleFS).
// Copia las carpetas PROJECTS, CHANNELS, SAMPLES, SCALES y WAV.
//
// El backup se guarda dentro de una carpeta en el USB (BCKP_ARK) en lugar de la raíz,
// para poder ampliar la funcionalidad en el futuro.
//
// Comportamiento:
//   - Backup  = espejo exacto: limpia la carpeta destino en USB antes de copiar (sin huérfanos).
//   - Restore = espejo seguro: cada archivo se copia a un temporal y sustituye al original al
//     completarse; lo que no está en el backup se borra al final, con la carpeta ya copiada entera.
//   - Al primer fallo se para y sale un cartel que se queda hasta pulsar un botón.
#pragma once

using namespace newdigate; // for AudioEventResponder
// Carpeta raíz del backup dentro del pendrive
#define USB_BACKUP_ROOT "/BCKP_ARK"


// ── Barras de progreso ────────────────────────────────────────────────
// ITEM: bytes del archivo en curso. TOTAL: bytes de todo el proceso.
uint64_t bkpTotalBytes = 0;
uint64_t bkpDoneBytes  = 0;

FLASHMEM
uint8_t backupTotalPercent() {
  if (bkpTotalBytes == 0) return 0;
  return (uint8_t)min((uint64_t)100, bkpDoneBytes * 100 / bkpTotalBytes);
}

// Anuncia una carpeta
FLASHMEM
void printBackupMsg(const char* title, const char* folder) { // título arriba y carpeta debajo
  printProgressDialog(title, folder, 0, backupTotalPercent());
}

// Avance durante la copia de un archivo
FLASHMEM
void drawBackupBars(size_t copied, size_t fileSize) {
  const uint8_t itemPercent = fileSize > 0 ? (uint8_t)((uint64_t)copied * 100 / fileSize) : 100;
  drawDialogProgressBars(itemPercent, backupTotalPercent());
}

// Cartel de error a pantalla completa: se queda hasta pulsar un botón (ALERT_MESSAGE)
FLASHMEM
void printBackupAlert(const char* title, const char* line1, const char* line2, const char* line3) {
  tft.waitUpdateAsyncComplete();
  tft.fillScreen(Red);
  tft.setTextColor(White);
  tft.setFont(Arial_12_Bold);
  tft.setCursor(80, 22, true);
  tft.print(title);
  tft.setFont(Arial_10);
  tft.setCursor(80, 50, true);
  tft.print(line1);
  tft.setCursor(80, 67, true);
  tft.print(line2);
  tft.setCursor(80, 84, true);
  tft.print(line3);
  tft.setCursor(80, 112, true);
  tft.print("Press any button");
  tft.updateScreenAsync();
  tftTimer = 0;
  displayNeedsUpdate = false;
  messageOn = ALERT_MESSAGE;
}

// Suma recursiva del tamaño de todos los archivos de una carpeta (SD o myfs)
FLASHMEM
uint64_t folderSizeBytes(FS &fs, const char* path) {
  File dir = fs.open(path);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return 0;
  }

  uint64_t total = 0;
  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;

    if (entry.isDirectory()) {
      char subPath[120];
      if (path[strlen(path)-1] == '/')
        snprintf(subPath, sizeof(subPath), "%s%s", path, entry.name());
      else
        snprintf(subPath, sizeof(subPath), "%s/%s", path, entry.name());
      total += folderSizeBytes(fs, subPath);
    } else {
      total += entry.size();
    }
    entry.close();
  }
  dir.close();
  return total;
}


// Dado un path "lógico" (el de la SD), devuelve su equivalente en USB con prefijo
FLASHMEM
void makeUSBPath(const char* sdPath, char* out, size_t outSize) {
  snprintf(out, outSize, "%s%s", USB_BACKUP_ROOT, sdPath);
}


// Crea la estructura de carpetas en USB (maneja rutas anidadas)
FLASHMEM
void createUSBPath(const char* path) {
  if (!myfs) return;

  char tempPath[120];
  strcpy(tempPath, path);

  // Procesar cada nivel de carpeta
  char* token = strtok(tempPath, "/");
  char currentPath[120] = "";

  while (token != nullptr) {
    if (strlen(currentPath) > 0) {
      strcat(currentPath, "/");
    }
    strcat(currentPath, token);

    // Crear carpeta si no existe
    if (!myfs.exists(currentPath)) {
      if (myfs.mkdir(currentPath)) {
        #ifdef ARK_DEBUG
        Serial.print("Carpeta USB creada: ");
        Serial.println(currentPath);
        #endif
      }
    }

    token = strtok(nullptr, "/");
  }
}


// Crea la estructura de carpetas en SD (maneja rutas anidadas)
FLASHMEM
void createSDPath(const char* path) {
  char tempPath[120];
  strcpy(tempPath, path);

  // Procesar cada nivel de carpeta
  char* token = strtok(tempPath, "/");
  char currentPath[120] = "";

  while (token != nullptr) {
    if (strlen(currentPath) > 0) {
      strcat(currentPath, "/");
    }
    strcat(currentPath, token);

    // Crear carpeta si no existe
    if (!SD.exists(currentPath)) {
      if (SD.mkdir(currentPath)) {
        #ifdef ARK_DEBUG
        Serial.print("Carpeta SD creada: ");
        Serial.println(currentPath);
        #endif
      }
    }

    token = strtok(nullptr, "/");
  }
}


// Borra una carpeta y todo su contenido. Sirve para SD y para myfs (ambos son FS&).
// Reabre el directorio tras cada borrado para no invalidar el iterador mientras se recorre.
FLASHMEM
bool removeDirRecursive(FS &fs, const char* path) {
  while (true) {
    File dir = fs.open(path);
    if (!dir || !dir.isDirectory()) {
      if (dir) dir.close();
      return false;
    }

    File entry = dir.openNextFile();
    if (!entry) {           // carpeta ya vacía
      dir.close();
      break;
    }

    char childPath[120];
    if (path[strlen(path)-1] == '/')
      snprintf(childPath, sizeof(childPath), "%s%s", path, entry.name());
    else
      snprintf(childPath, sizeof(childPath), "%s/%s", path, entry.name());

    bool isDir = entry.isDirectory();
    entry.close();
    dir.close();            // cerrar antes de borrar

    if (isDir) {
      if (!removeDirRecursive(fs, childPath)) return false;
    } else {
      if (!fs.remove(childPath)) return false;
    }
  }

  return fs.rmdir(path);    // ya vacía, borrar la carpeta en sí
}


// Borra de una carpeta de la SD lo que no está en el backup.
// Llamar solo con la carpeta ya copiada entera. SdFat permite borrar mientras se recorre.
FLASHMEM
bool removeOrphansFromSD(const char* sdPath) {
  char usbPath[120];
  makeUSBPath(sdPath, usbPath, sizeof(usbPath));

  File dir = SD.open(sdPath);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return false;
  }

  bool success = true;
  while (success) {
    File entry = dir.openNextFile();
    if (!entry) break;

    char sdChild[120];
    char usbChild[120];
    snprintf(sdChild, sizeof(sdChild), "%s/%s", sdPath, entry.name());
    const bool tooLong = strlen(sdPath) + strlen(entry.name()) + 1 + strlen(USB_BACKUP_ROOT) >= sizeof(usbChild);
    makeUSBPath(sdChild, usbChild, sizeof(usbChild));
    const bool isDir = entry.isDirectory();
    entry.close();

    if (tooLong) continue;  // no se puede comparar con el backup: no se toca

    if (myfs.exists(usbChild)) {
      if (isDir && !removeOrphansFromSD(sdChild)) success = false;
      continue;
    }

    // Sin pendrive todo parecería sobrante: se comprueba justo antes de borrar
    if (!myfs || !myfs.exists(usbPath)) {
      success = false;
    } else if (isDir) {
      if (!removeDirRecursive(SD, sdChild)) success = false;
    } else {
      if (!SD.remove(sdChild)) success = false;
    }
  }

  dir.close();
  return success;
}


// Copia un archivo individual de SD a USB
// El buffer de copia se pasa desde arriba (backupToUSB) para no reservar 16 KB
// en el stack en cada llamada ni tenerlo como static permanente.
FLASHMEM
bool copyFileToUSB(const char* sourcePath, const char* destPath,
                   uint8_t* buffer, size_t bufferSize) {
  // Abrir archivo fuente
  File sourceFile = SD.open(sourcePath, FILE_READ);
  if (!sourceFile) {
    return false;
  }

  // Si el archivo ya existe en USB, eliminarlo para sobrescribir
  if (myfs.exists(destPath)) {
    myfs.remove(destPath);
  }

  // Crear archivo destino
  File destFile = myfs.open(destPath, FILE_WRITE);
  if (!destFile) {
    sourceFile.close();
    return false;
  }

  // Copiar datos
  size_t totalCopied = 0;
  size_t fileSize = sourceFile.size();

  drawBackupBars(0, fileSize); // basta con el nombre de la carpeta

  while (sourceFile.available()) {
    int bytesRead = sourceFile.read(buffer, bufferSize);  // -1 si falla
    size_t bytesWritten = (bytesRead > 0) ? destFile.write(buffer, bytesRead) : 0;

    if (bytesRead <= 0 || (size_t)bytesRead != bytesWritten) {
      // Error de lectura o escritura
      sourceFile.close();
      destFile.close();
      myfs.remove(destPath); // Eliminar archivo parcial
      return false;
    }

    totalCopied += bytesWritten;
    bkpDoneBytes += bytesWritten;
    drawBackupBars(totalCopied, fileSize);
  }

  sourceFile.close();
  destFile.close();

  // Verificar que se copió todo
  return (totalCopied == fileSize);
}


// Copia un archivo individual de USB a SD
// El buffer de copia se pasa desde arriba (restoreFromUSB), igual que en copyFileToUSB.
FLASHMEM
bool copyFileFromUSB(const char* sourcePath, const char* destPath,
                     uint8_t* buffer, size_t bufferSize) {
  // Abrir archivo fuente en USB
  File sourceFile = myfs.open(sourcePath, FILE_READ);
  if (!sourceFile) {
    return false;
  }

  // Se copia a un temporal: el original no se toca hasta que la copia esté completa
  char tempPath[124];
  snprintf(tempPath, sizeof(tempPath), "%s.TMP", destPath);
  if (SD.exists(tempPath)) {
    SD.remove(tempPath);
  }

  // Crear archivo temporal en SD
  File destFile = SD.open(tempPath, FILE_WRITE);
  if (!destFile) {
    sourceFile.close();
    return false;
  }

  // Copiar datos
  size_t totalCopied = 0;
  size_t fileSize = sourceFile.size();

  drawBackupBars(0, fileSize); // basta con el nombre de la carpeta

  while (sourceFile.available()) {
    int bytesRead = sourceFile.read(buffer, bufferSize);  // -1 si falla
    size_t bytesWritten = (bytesRead > 0) ? destFile.write(buffer, bytesRead) : 0;

    if (bytesRead <= 0 || (size_t)bytesRead != bytesWritten) {
      // Error de lectura o escritura
      sourceFile.close();
      destFile.close();
      SD.remove(tempPath); // Eliminar archivo parcial
      return false;
    }

    totalCopied += bytesWritten;
    bkpDoneBytes += bytesWritten;
    drawBackupBars(totalCopied, fileSize);
  }

  sourceFile.close();
  destFile.close();

  // Verificar que se copió todo; solo entonces sustituye al original
  if (totalCopied != fileSize) {
    SD.remove(tempPath);
    return false;
  }
  if (SD.exists(destPath)) {
    SD.remove(destPath);
  }
  return SD.rename(tempPath, destPath);
}


// Función recursiva para copiar una carpeta completa de SD a USB.
//   sourcePath          = ruta SD (sin prefijo). El destino USB se deriva con makeUSBPath().
//   announceSubfolders  = si true, muestra un mensaje por cada subcarpeta directa (1er nivel).
// FLASHMEM
// bool backupFolder(const char* sourcePath, bool announceSubfolders = false) {
//   announcePrefix = si != nullptr, anuncia cada subcarpeta directa como "Backup: <prefix>/<sub>".

FLASHMEM
bool backupFolder(const char* sourcePath, uint8_t* buffer, size_t bufferSize,
                  const char* announcePrefix = nullptr) {
  // Verificar que la carpeta existe en SD
  if (!SD.exists(sourcePath)) {
    #ifdef ARK_DEBUG
    Serial.print("Carpeta no existe en SD: ");
    Serial.println(sourcePath);
    #endif

    return true; // No es error si no existe
  }

  // Ruta equivalente en USB (con prefijo)
  char usbPath[120];
  makeUSBPath(sourcePath, usbPath, sizeof(usbPath));

  // Crear carpeta en USB si no existe
  if (!myfs.exists(usbPath)) {
    createUSBPath(usbPath);
  }

  // Abrir carpeta fuente
  File sourceDir = SD.open(sourcePath);
  if (!sourceDir || !sourceDir.isDirectory()) {
    #ifdef ARK_DEBUG
    Serial.print("Error abriendo carpeta SD: ");
    Serial.println(sourcePath);
    #endif

    return false;
  }

  bool success = true;
  int filesProcessed = 0;

  // Procesar cada archivo/subcarpeta
  while (true) {
    File entry = sourceDir.openNextFile();
    if (!entry) break; // No más archivos

    // Construir rutas completas
    char fullSourcePath[120];  // ruta SD
    char fullDestPath[120];    // ruta USB (con prefijo)

    if (sourcePath[strlen(sourcePath)-1] == '/')
      snprintf(fullSourcePath, sizeof(fullSourcePath), "%s%s", sourcePath, entry.name());
    else
      snprintf(fullSourcePath, sizeof(fullSourcePath), "%s/%s", sourcePath, entry.name());

    makeUSBPath(fullSourcePath, fullDestPath, sizeof(fullDestPath));

    if (entry.isDirectory()) {
      #ifdef ARK_DEBUG
      Serial.print("  Subcarpeta: ");
      Serial.println(entry.name());
      #endif

      if (announcePrefix) {
        char msg[40];
        snprintf(msg, sizeof(msg), "%s %s", announcePrefix, entry.name());
        printBackupMsg("Backup:", msg);
      }

      // recursión SIEMPRE con nullptr: solo anunciamos el primer nivel
      if (!backupFolder(fullSourcePath, buffer, bufferSize, nullptr)) {
        success = false;
      }
    } else {
      // Es archivo - copiarlo
      if (copyFileToUSB(fullSourcePath, fullDestPath, buffer, bufferSize)) {
        filesProcessed++;
        if (filesProcessed % 10 == 0) {
          #ifdef ARK_DEBUG
          Serial.print("  Archivos copiados: ");
          Serial.println(filesProcessed);
          #endif
        }
      } else {
        #ifdef ARK_DEBUG
        Serial.print("Error copiando: ");
        Serial.println(entry.name());
        #endif
        success = false;
      }
    }

    entry.close();
    if (!success) break;  // al primer fallo no se sigue copiando
  }

  sourceDir.close();

  if (filesProcessed > 0) {
    #ifdef ARK_DEBUG
    Serial.print("Carpeta completada: ");
    Serial.print(sourcePath);
    Serial.print(" (");
    Serial.print(filesProcessed);
    Serial.println(" archivos)");
    #endif
  }

  return success;
}


// Función recursiva para restaurar una carpeta completa desde USB a SD.
//   sourcePath          = ruta SD destino (sin prefijo). La fuente USB se deriva con makeUSBPath().
//   announceSubfolders  = si true, muestra un mensaje por cada subcarpeta directa (1er nivel).
// FLASHMEM
// bool restoreFolder(const char* sourcePath, bool announceSubfolders = false) {
FLASHMEM
bool restoreFolder(const char* sourcePath, uint8_t* buffer, size_t bufferSize,
                   const char* announcePrefix = nullptr) {
  // Ruta equivalente en USB (donde está el backup)
  char usbPath[120];
  makeUSBPath(sourcePath, usbPath, sizeof(usbPath));

  // Verificar que la carpeta existe en USB
  if (!myfs.exists(usbPath)) {
    #ifdef ARK_DEBUG
    Serial.print("Carpeta no existe en USB: ");
    Serial.println(usbPath);
    #endif

    return true; // No es error si no existe
  }

  // Crear carpeta en SD si no existe
  if (!SD.exists(sourcePath)) {
    createSDPath(sourcePath);
  }

  // Abrir carpeta fuente en USB
  File sourceDir = myfs.open(usbPath);
  if (!sourceDir || !sourceDir.isDirectory()) {
    #ifdef ARK_DEBUG
    Serial.print("Error abriendo carpeta USB: ");
    Serial.println(usbPath);
    #endif

    return false;
  }

  bool success = true;
  int filesProcessed = 0;

  // Procesar cada archivo/subcarpeta
  while (true) {
    File entry = sourceDir.openNextFile();
    if (!entry) break; // No más archivos

    // Construir rutas completas
    char fullSDPath[120];   // destino SD (sin prefijo)
    char fullUSBPath[120];  // fuente USB (con prefijo)

    if (sourcePath[strlen(sourcePath)-1] == '/')
      snprintf(fullSDPath, sizeof(fullSDPath), "%s%s", sourcePath, entry.name());
    else
      snprintf(fullSDPath, sizeof(fullSDPath), "%s/%s", sourcePath, entry.name());

    makeUSBPath(fullSDPath, fullUSBPath, sizeof(fullUSBPath));

    if (entry.isDirectory()) {
      // Es subcarpeta - llamada recursiva
      #ifdef ARK_DEBUG
      Serial.print("  Subcarpeta: ");
      Serial.println(entry.name());
      #endif

      if (announcePrefix) {
        char msg[40];
        snprintf(msg, sizeof(msg), "%s %s", announcePrefix, entry.name());
        printBackupMsg("Restore:", msg);
      }

      if (!restoreFolder(fullSDPath, buffer, bufferSize, nullptr)) {
        success = false;
      }
    } else {
      // Es archivo - copiarlo
      if (copyFileFromUSB(fullUSBPath, fullSDPath, buffer, bufferSize)) {
        filesProcessed++;
        if (filesProcessed % 10 == 0) {
          #ifdef ARK_DEBUG
          Serial.print("  Archivos restaurados: ");
          Serial.println(filesProcessed);
          #endif
        }
      } else {
        #ifdef ARK_DEBUG
        Serial.print("Error restaurando: ");
        Serial.println(entry.name());
        #endif
        success = false;
      }
    }

    entry.close();
    if (!success) break;  // al primer fallo no se sigue copiando
  }

  sourceDir.close();

  #ifdef ARK_DEBUG
  if (filesProcessed > 0) {
    Serial.print("Carpeta completada: ");
    Serial.print(sourcePath);
    Serial.print(" (");
    Serial.print(filesProcessed);
    Serial.println(" archivos)");
  }
  #endif

  return success;
}


// Función principal de backup de SD a USB
FLASHMEM
bool backupToUSB() {
  if (!myfs) {
    printMsg("Usb storage not found", false);
    return false;   // aún no hemos desactivado el audio, no hay que reactivar
  }

  const size_t bufferSize = 16384;
  uint8_t *buffer = (uint8_t*)malloc(bufferSize);
  if (!buffer) { printMsg("Out of memory", false); return false; }

  // AudioEventResponder::disableResponse();   // antes de tocar la SD

  const char* foldersToBackup[] = {"/PROJECTS", "/CHANNELS", "/SAMPLES", "/SCALES", "/WAV", "/WAVETABLES"};
  const int numFolders = 6;

  bool allSuccess = true;

  // Total a copiar, para la barra de progreso
  bkpTotalBytes = 0;
  bkpDoneBytes  = 0;
  uint64_t folderBytes[numFolders];
  for (int i = 0; i < numFolders; i++) {
    folderBytes[i] = folderSizeBytes(SD, foldersToBackup[i]);
    bkpTotalBytes += folderBytes[i];
  }

  for (int i = 0; i < numFolders; i++) {
    #ifdef ARK_DEBUG
    Serial.print("Backing up: ");
    Serial.println(foldersToBackup[i]);
    #endif

    // SAMPLES y WAV anuncian también sus subcarpetas (son las más lentas)
    const char* verbosePrefix = (strcmp(foldersToBackup[i], "/SAMPLES") == 0 ||
                                strcmp(foldersToBackup[i], "/WAV") == 0)
                                ? foldersToBackup[i] + 1   // "SAMPLES" / "WAV"
                                : nullptr;

    printBackupMsg("Backup:", foldersToBackup[i] + 1); // +1 salta la '/'

    // Espejo: limpiar la carpeta destino en USB antes de copiar (evita huérfanos)
    char usbPath[120];
    makeUSBPath(foldersToBackup[i], usbPath, sizeof(usbPath));
    if (myfs.exists(usbPath)) {
      removeDirRecursive(myfs, usbPath);
    }

    // Por bytes: si el pendrive desaparece entre dos archivos, parece que no hay más archivos
    const uint64_t doneBefore = bkpDoneBytes;
    if (!backupFolder(foldersToBackup[i], buffer, bufferSize, verbosePrefix)
        || bkpDoneBytes - doneBefore != folderBytes[i]) {
      allSuccess = false;
      break;
    }
  }

  // AudioEventResponder::enableResponse();    // después de terminar
  bkpTotalBytes = 0;

  if (allSuccess) {
    printMsg("Backup completed", false);
  } else {
    printBackupAlert("BACKUP FAILED", "USB backup incomplete", "Your SD is OK", "Try the backup again");
  }

  free(buffer);   // en TODAS las salidas de la función
  return allSuccess;
}


// Función principal para restaurar el backup desde USB a SD
FLASHMEM
// sampleManagerUsb.h y audioElements.h (se incluyen después)
bool loadAudioTable();
void verifyTableIntegrity();
void releaseSdPlayers();

FLASHMEM
bool restoreFromUSB() {
  if (!myfs) {
    printMsg("Usb storage not found", false);
    return false;   // aún no hemos desactivado el audio, no hay que reactivar
  }

  const size_t bufferSize = 16384;
  uint8_t *buffer = (uint8_t*)malloc(bufferSize);
  if (!buffer) { printMsg("Out of memory", false); return false; }

  // AudioEventResponder::disableResponse();   // antes de tocar la SD

  const char* foldersToRestore[] = {"/PROJECTS", "/CHANNELS", "/SAMPLES", "/SCALES", "/WAV", "/WAVETABLES"};
  const int numFolders = 6;

  bool allSuccess = true;

  // Total a copiar (solo lo que existe en el backup del USB), para la barra de progreso
  bkpTotalBytes = 0;
  bkpDoneBytes  = 0;
  uint64_t folderBytes[numFolders];
  for (int i = 0; i < numFolders; i++) {
    char usbPath[120];
    makeUSBPath(foldersToRestore[i], usbPath, sizeof(usbPath));
    folderBytes[i] = folderSizeBytes(myfs, usbPath);
    bkpTotalBytes += folderBytes[i];
  }

  for (int i = 0; i < numFolders; i++) {
    #ifdef ARK_DEBUG
    Serial.print("Restoring: ");
    Serial.println(foldersToRestore[i]);
    #endif

    // ¿Existe esta carpeta en el backup del USB? Si no, NO tocamos la SD.
    char usbPath[120];
    makeUSBPath(foldersToRestore[i], usbPath, sizeof(usbPath));
    if (!myfs.exists(usbPath)) {
      if (folderBytes[i] > 0) {   // estaba al empezar: el pendrive ha desaparecido
        allSuccess = false;
        break;
      }
      continue;
    }

    // SAMPLES y WAV anuncian sus subcarpetas; el resto, nullptr
    const char* verbosePrefix = (strcmp(foldersToRestore[i], "/SAMPLES") == 0 ||
                                 strcmp(foldersToRestore[i], "/WAV") == 0)
                                ? foldersToRestore[i] + 1   // "SAMPLES" / "WAV"
                                : nullptr;

    printBackupMsg("Restore:", foldersToRestore[i] + 1); // +1 salta la '/'

    // Por bytes: si el pendrive desaparece entre dos archivos, parece que no hay más archivos
    const uint64_t doneBefore = bkpDoneBytes;
    if (!restoreFolder(foldersToRestore[i], buffer, bufferSize, verbosePrefix)
        || bkpDoneBytes - doneBefore != folderBytes[i]
        || !removeOrphansFromSD(foldersToRestore[i])) {   // lo sobrante, solo con la carpeta entera
      #ifdef ARK_DEBUG
      Serial.print("ERROR en carpeta: ");
      Serial.println(foldersToRestore[i]);
      #endif
      allSuccess = false;
      break;
    }
  }

  // AudioEventResponder::enableResponse();    // después de terminar
  bkpTotalBytes = 0;

  // La tabla de samples en RAM tiene que ser la de la SD restaurada (también si se ha quedado a medias):
  // si no, apuntaría a RAW que ya no existen o han cambiado. Como al arrancar: cargar y verificar (corta la
  // tabla en el primer fichero que falte). Lo que hay en la PSRAM no molesta y se queda.
  loadAudioTable();
  verifyTableIntegrity();
  releaseSdPlayers();

  if (allSuccess) {
    printMsg("Restore completed", false);
  } else {
    printBackupAlert("RESTORE FAILED", "SD only partly restored", "Reconnect USB and", "restore again");
  }

  free(buffer);   // en TODAS las salidas de la función
  return allSuccess;
}


// Función auxiliar para contar archivos recursivamente (en el USB, dentro del backup)
FLASHMEM
int countFilesInFolder(const char* folderPath) {
  File dir = myfs.open(folderPath);
  if (!dir || !dir.isDirectory()) {
    return 0;
  }

  int count = 0;

  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;

    if (entry.isDirectory()) {
      // Contar archivos en subcarpeta
      char subPath[120];
      snprintf(subPath, sizeof(subPath), "%s/%s", folderPath, entry.name());
      count += countFilesInFolder(subPath);
    } else {
      count++;
    }

    entry.close();
  }

  dir.close();
  return count;
}


// Función para mostrar estadísticas del backup (lee del USB, dentro de BCKP_ARK)
// NOT IN USE
FLASHMEM
void showBackupStats() {
  if (!myfs) {
    #ifdef ARK_DEBUG
    Serial.println("USB no disponible");
    #endif

    return;
  }

  #ifdef ARK_DEBUG
  Serial.println("=== ESTADÍSTICAS DE BACKUP ===");
  #endif

  const char* folders[] = {"/PROJECTS", "/CHANNELS", "/SAMPLES", "/SCALES", "/WAV"};

  for (int i = 0; i < 5; i++) {
    // Ruta dentro del backup en USB
    char usbPath[120];
    makeUSBPath(folders[i], usbPath, sizeof(usbPath));

    #ifdef ARK_DEBUG
    Serial.print(folders[i]);
    Serial.print(": ");
    #endif

    if (myfs.exists(usbPath)) {
      int fileCount = countFilesInFolder(usbPath);
      #ifdef ARK_DEBUG
      Serial.print(fileCount);
      Serial.println(" archivos");
      #endif

    } else {
      #ifdef ARK_DEBUG
      Serial.println("No existe");
      #endif
    }
  }

  #ifdef ARK_DEBUG
  Serial.println("==============================");
  #endif
}