#ifndef FILE_MANAGER_MODE_H
#define FILE_MANAGER_MODE_H

#include <SD.h>
#include <TimeLib.h>

// ═══════════════════════════════════════════════════════════════
//  FILE MANAGER MODE — ARK
//
//  Usage:
//    Call enterFileManagerMode() from your sequencer menu.
//    Blocks until EX command or hardware button.
//
//  Protocol (newline-terminated):
//    HELLO               → web (re)connecting, restart handshake
//    LS|/path/           → list directory (JSON response)
//    UP|/path/file|size  → upload (followed by DA|base64 chunks + ED)
//    DN|/path/file       → download (sends base64 chunks)
//    DP|/path/file|offset|len → download only that byte range (same format as DN)
//    VR                  → firmware version + extra features (VR|102|DP,...)
//                          Firmwares without VR don't answer, that's how the web detects them
//    RM|/path/file       → delete file/dir
//    MK|/path/dir        → create directory
//    EX                  → exit file manager mode entirely
//
//  Outside this mode, a HELLO opens it (computerLinkRequest in UI.h). If the ARK is playing
//  it answers ARK_FM_PLAYING instead, and LINK (the web asked to stop it) stops it and opens it.
// ═══════════════════════════════════════════════════════════════

namespace FileManager {

// Optional hardware exit button pin (-1 = disabled)
static constexpr int EXIT_BUTTON_PIN = -1;

static constexpr size_t CHUNK_BUFFER_SIZE = 6144;

// ── Base64 ────────────────────────────────────────────────────

static const char B64_TABLE[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static uint8_t b64_lookup(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return 0;
}

static size_t base64Decode(const char* input, size_t inputLen, uint8_t* output, size_t maxOutput) {
  size_t out = 0;
  for (size_t i = 0; i < inputLen && out < maxOutput; i += 4) {
    uint32_t a = (i < inputLen) ? b64_lookup(input[i]) : 0;
    uint32_t b = (i+1 < inputLen) ? b64_lookup(input[i+1]) : 0;
    uint32_t c = (i+2 < inputLen) ? b64_lookup(input[i+2]) : 0;
    uint32_t d = (i+3 < inputLen) ? b64_lookup(input[i+3]) : 0;
    uint32_t triple = (a << 18) | (b << 12) | (c << 6) | d;
    if (out < maxOutput) output[out++] = (triple >> 16) & 0xFF;
    if (out < maxOutput && input[i+2] != '=') output[out++] = (triple >> 8) & 0xFF;
    if (out < maxOutput && input[i+3] != '=') output[out++] = triple & 0xFF;
  }
  return out;
}

static size_t base64Encode(const uint8_t* input, size_t inputLen, char* output, size_t maxOutput) {
  size_t out = 0;
  for (size_t i = 0; i < inputLen && out + 4 < maxOutput; i += 3) {
    uint32_t a = input[i];
    uint32_t b = (i+1 < inputLen) ? input[i+1] : 0;
    uint32_t c = (i+2 < inputLen) ? input[i+2] : 0;
    uint32_t triple = (a << 16) | (b << 8) | c;
    output[out++] = B64_TABLE[(triple >> 18) & 0x3F];
    output[out++] = B64_TABLE[(triple >> 12) & 0x3F];
    output[out++] = (i+1 < inputLen) ? B64_TABLE[(triple >> 6) & 0x3F] : '=';
    output[out++] = (i+2 < inputLen) ? B64_TABLE[triple & 0x3F] : '=';
  }
  output[out] = '\0';
  return out;
}

// ── Helpers ───────────────────────────────────────────────────

static void sendOK() { Serial.println("OK"); }
static void sendError(const char* msg) { Serial.print("ER|"); Serial.println(msg); }

// ── SD commands ───────────────────────────────────────────────

static FLASHMEM void cmdList(const String& path) {
  File dir = SD.open(path.c_str());
  if (!dir || !dir.isDirectory()) { sendError("Cannot open directory"); return; }

  Serial.print("[");
  bool first = true;
  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;
    if (!first) Serial.print(",");
    first = false;

    Serial.print("{\"name\":\"");
    Serial.print(entry.name());
    Serial.print("\",\"type\":\"");
    Serial.print(entry.isDirectory() ? "dir" : "file");
    Serial.print("\"");
    if (!entry.isDirectory()) {
      Serial.print(",\"size\":");
      Serial.print(entry.size());
    }
    DateTimeFields tm;
    if (entry.getModifyTime(tm)) {
      char buf[12];
      snprintf(buf, sizeof(buf), "%04u-%02u-%02u", tm.year + 1900, tm.mon + 1, tm.mday);
      Serial.print(",\"modified\":\"");
      Serial.print(buf);
      Serial.print("\"");
    }
    Serial.print("}");
    entry.close();
  }
  Serial.println("]");
  dir.close();
}

static FLASHMEM void removeRecursive(const String& path) {
  File dir = SD.open(path.c_str());
  if (!dir || !dir.isDirectory()) {
    SD.remove(path.c_str());
    return;
  }
  while (true) {
    File entry = dir.openNextFile();
    if (!entry) break;
    String childPath = path + "/" + entry.name();
    bool isDir = entry.isDirectory();
    entry.close();
    if (isDir) removeRecursive(childPath);
    else SD.remove(childPath.c_str());
  }
  dir.close();
  SD.rmdir(path.c_str());
}

static FLASHMEM void cmdDelete(const String& path) {
  if (!SD.exists(path.c_str())) { sendError("File not found"); return; }
  File f = SD.open(path.c_str());
  bool isDir = f.isDirectory();
  f.close();
  if (isDir) removeRecursive(path);
  else SD.remove(path.c_str());
  sendOK();
}

static FLASHMEM void cmdMkdir(const String& path) {
  if (SD.mkdir(path.c_str())) sendOK();
  else sendError("Failed to create directory");
}

// No data of any kind (not even a partial line) received for this long → abort the upload
// and hand control back to the command loop, instead of blocking the firmware forever.
static constexpr unsigned long UPLOAD_INACTIVITY_TIMEOUT_MS = 15000;

static FLASHMEM void cmdUpload(const String& path, uint32_t expectedSize) {
  if (SD.exists(path.c_str())) SD.remove(path.c_str());
  File file = SD.open(path.c_str(), FILE_WRITE);
  if (!file) { sendError("Cannot create file"); return; }

  sendOK();

  uint8_t decodeBuf[CHUNK_BUFFER_SIZE];
  uint32_t totalWritten = 0;
  String line;
  line.reserve(8192);

  unsigned long lastActivity = millis();

  while (true) {
    line = "";
    bool gotLine = false;
    unsigned long start = millis();
    while (millis() - start < 1000) {
      if (Serial.available()) {
        char c = Serial.read();
        if (c == '\n') { gotLine = true; break; }
        if (c != '\r') line += c;
        start = millis();
        lastActivity = millis();
      }
    }

    if (!gotLine) {
      if (millis() - lastActivity > UPLOAD_INACTIVITY_TIMEOUT_MS) {
        file.close();
        SD.remove(path.c_str());
        sendError("Upload timeout");
        return;
      }
      continue;
    }
    lastActivity = millis();

    if (line.startsWith("ED")) break;
    if (line.startsWith("DA|")) {
      const char* b64 = line.c_str() + 3;
      size_t decoded = base64Decode(b64, line.length() - 3, decodeBuf, CHUNK_BUFFER_SIZE);
      totalWritten += file.write(decodeBuf, decoded);
      Serial.print("OK|");
      Serial.println(totalWritten);
    }
    // Ignore anything else silently
  }

  file.close();
  Serial.print("OK|");
  Serial.println(totalWritten);
}

// No OK from the web for this long → abort the download instead of sending the next block
static constexpr unsigned long DOWNLOAD_ACK_TIMEOUT_MS = 5000;

// Sends bytesLeft bytes from the current file position, one block per OK from the web.
// Returns the same codes as processCommand: HELLO or EX can arrive here if the web
// goes away in the middle of a download.
static FLASHMEM int sendFileBlocks(File& file, uint32_t bytesLeft) {
  uint8_t readBuf[3072];
  char encodeBuf[4100];

  while (bytesLeft > 0) {
    size_t bytesRead = file.read(readBuf, bytesLeft < sizeof(readBuf) ? bytesLeft : sizeof(readBuf));
    if (bytesRead == 0) { sendError("Read failed"); return 0; }
    bytesLeft -= bytesRead;
    base64Encode(readBuf, bytesRead, encodeBuf, sizeof(encodeBuf));
    Serial.print("DA|");
    Serial.println(encodeBuf);

    bool acked = false;
    unsigned long start = millis();
    while (!acked) {
      if (millis() - start >= DOWNLOAD_ACK_TIMEOUT_MS) { sendError("Download timeout"); return 0; }
      if (Serial.available()) {
        String ack = Serial.readStringUntil('\n');
        ack.trim();
        if (ack == "OK") acked = true;
        else if (ack == "HELLO") return 1;
        else if (ack == "EX") { sendOK(); return 2; }
      }
    }
  }
  Serial.println("ED");
  return 0;
}

static FLASHMEM int cmdDownload(const String& path) {
  File file = SD.open(path.c_str(), FILE_READ);
  if (!file) { sendError("File not found"); return 0; }

  Serial.print("OK|");
  Serial.println(file.size());

  int result = sendFileBlocks(file, file.size());
  file.close();
  return result;
}

// Answers OK|fileSize like DN, so the web also learns the real size of the file.
// A range past the end of the file is cut short, not an error.
static FLASHMEM int cmdDownloadPart(const String& path, uint32_t offset, uint32_t len) {
  File file = SD.open(path.c_str(), FILE_READ);
  if (!file) { sendError("File not found"); return 0; }

  uint32_t fileSize = file.size();
  if (offset > fileSize) offset = fileSize;
  if (!file.seek(offset)) { file.close(); sendError("Seek failed"); return 0; }

  Serial.print("OK|");
  Serial.println(fileSize);

  int result = sendFileBlocks(file, len < fileSize - offset ? len : fileSize - offset);
  file.close();
  return result;
}

// Lists what this firmware adds to the original protocol
static FLASHMEM void cmdVersion() {
  Serial.print("VR|");
  Serial.print((unsigned int)firmwareVersion);
  Serial.println("|DP");
}

// ── Command dispatch ──────────────────────────────────────────
// Returns: 0=continue, 1=HELLO(restart session), 2=EX(exit mode)

static FLASHMEM int processCommand(const String& line) {
  if (line.length() == 0) return 0;

  int sep = line.indexOf('|');
  String cmd = (sep >= 0) ? line.substring(0, sep) : line;
  String args = (sep >= 0) ? line.substring(sep + 1) : "";

  if (cmd == "HELLO") return 1;
  if (cmd == "EX")    { sendOK(); return 2; }

  if (cmd == "LS")      cmdList(args.length() > 0 ? args : "/");
  else if (cmd == "RM") { if (args.length()) cmdDelete(args); else sendError("Missing path"); }
  else if (cmd == "MK") { if (args.length()) cmdMkdir(args); else sendError("Missing path"); }
  else if (cmd == "UP") {
    int sep2 = args.lastIndexOf('|');
    if (sep2 > 0) cmdUpload(args.substring(0, sep2), args.substring(sep2+1).toInt());
    else sendError("Usage: UP|path|size");
  }
  else if (cmd == "DN") { if (args.length()) return cmdDownload(args); else sendError("Missing path"); }
  else if (cmd == "DP") {
    int sep3 = args.lastIndexOf('|');
    int sep2 = (sep3 > 0) ? args.lastIndexOf('|', sep3 - 1) : -1;
    if (sep2 > 0) return cmdDownloadPart(args.substring(0, sep2), args.substring(sep2+1, sep3).toInt(), args.substring(sep3+1).toInt());
    else sendError("Usage: DP|path|offset|len");
  }
  else if (cmd == "VR") cmdVersion();
  // Ignore unknown commands silently

  return 0;
}

// ── Exit check helper ─────────────────────────────────────────

static bool checkExit(bool (*exitCheck)()) {
  if (EXIT_BUTTON_PIN >= 0 && digitalRead(EXIT_BUTTON_PIN) == LOW) {
    delay(50);
    if (digitalRead(EXIT_BUTTON_PIN) == LOW) return true;
  }
  if (exitCheck && exitCheck()) return true;
  return false;
}

// ── Main entry point ──────────────────────────────────────────

static FLASHMEM void enterFileManagerMode(
  void (*onEnter)() = nullptr,
  void (*onExit)() = nullptr,
  bool (*exitCheck)() = nullptr
) {
  if (EXIT_BUTTON_PIN >= 0) pinMode(EXIT_BUTTON_PIN, INPUT_PULLUP);
  if (onEnter) onEnter();

  bool exitMode = false;

  while (!exitMode) {

    // ── BEACON PHASE: send ARK_FM_READY until web responds OK ──
    Serial.flush();
    while (Serial.available()) Serial.read();

    bool handshaken = false;
    while (!handshaken && !exitMode) {
      Serial.println("ARK_FM_READY");
      unsigned long t = millis();
      while (millis() - t < 500) {
        if (Serial.available()) {
          String resp = Serial.readStringUntil('\n');
          resp.trim();
          if (resp == "OK") { handshaken = true; break; }
        }
        if (checkExit(exitCheck)) { exitMode = true; break; }
        delay(1);
      }
    }
    if (exitMode) break;

    // ── COMMAND LOOP: process commands until HELLO or EX ──
    String line;
    line.reserve(8192);
    bool sessionActive = true;

    while (sessionActive && !exitMode) {
      while (Serial.available()) {
        char c = Serial.read();
        if (c == '\n') {
          line.trim();
          int result = processCommand(line);
          line = "";
          if (result == 1) { sessionActive = false; break; }  // HELLO → back to beacons
          if (result == 2) { exitMode = true; break; }        // EX → exit entirely
        } else if (c != '\r') {
          line += c;
        }
      }
      if (checkExit(exitCheck)) { exitMode = true; break; }
      delay(1);
    }

  } // outer while

  Serial.println("BYE");
  Serial.flush();
  delay(50);  // Allow SD to finish any pending writes
  if (onExit) onExit();
}

}  // namespace FileManager
#endif