//
// wavHeaderParser.h
// Parser WAV robusto - versión independiente para Tukra-mkII
// Soporta chunks en cualquier orden (JUNK, bext, smpl, LIST, etc.)
//
// Basado en waveheaderparser.h de Nicholas Newdigate (teensy-variable-playback)
// Modificado para recorrer chunks dinámicamente en lugar de asumir offsets fijos
//

#ifndef TUKRA_WAV_HEADER_PARSER_H
#define TUKRA_WAV_HEADER_PARSER_H

#include <cstdint>
#include <SD.h>

struct tukra_wav_header {
    // RIFF Header
    char riff_header[4] = {0,0,0,0};    // "RIFF"
    int header_chunk_size = 0;           // File size - 8
    char wave_header[4] = {0,0,0,0};    // "WAVE"
    // Format Header
    char fmt_header[4] = {0,0,0,0};     // "fmt "
    int fmt_chunk_size = 0;             
    short audio_format = 0;              // 1 = PCM, 3 = IEEE Float
    short num_channels = 0;             
    int sample_rate = 0;                
    int byte_rate = 0;                  
    short sample_alignment = 0;         
    short bit_depth = 0;                
};

struct tukra_wav_data_header {
    char data_header[4] = {0,0,0,0};
    unsigned int data_bytes = 0;
    uint32_t data_offset = 0;           // posición en el archivo donde empiezan los datos de audio
};

class WavHeaderParser {
public:

    // ===================================================================
    // API PRINCIPAL: lee header + localiza chunk "data"
    // ===================================================================
    bool readWaveHeader(const char *filename, tukra_wav_header &header, tukra_wav_data_header &dataHeader) {
        File wavFile = SD.open(filename);
        if (!wavFile) {
            #ifdef ARK_DEBUG
            Serial.printf("WAV parser: no se pudo abrir %s\n", filename);
            #endif
            return false;
        }
        bool result = readWaveHeaderFromFile(header, dataHeader, wavFile);
        wavFile.close();
        return result;
    }

    // Versión que recibe File ya abierto (para USB u otro FS)
    bool readWaveHeader(const char *filename, tukra_wav_header &header, File &wavFile) {
        tukra_wav_data_header dataHeader;
        return readWaveHeaderFromFile(header, dataHeader, wavFile);
    }

    // Versión completa que devuelve también el data header
    bool readWaveHeaderFull(const char *filename, tukra_wav_header &header, tukra_wav_data_header &dataHeader, File &wavFile) {
        return readWaveHeaderFromFile(header, dataHeader, wavFile);
    }

private:

    // ===================================================================
    // IMPLEMENTACIÓN: recorre chunks dinámicamente
    // ===================================================================
    bool readWaveHeaderFromFile(tukra_wav_header &header, tukra_wav_data_header &dataHeader, File &wavFile) {
        
        // --- 1) Leer RIFF header (12 bytes) ---
        uint8_t riffBuf[12];
        wavFile.seek(0);

        if (wavFile.read(riffBuf, 12) != 12) {
            #ifdef ARK_DEBUG
            Serial.println("WAV parser: archivo demasiado corto");
            #endif
            return false;
        }

        if (riffBuf[0] != 'R' || riffBuf[1] != 'I' || riffBuf[2] != 'F' || riffBuf[3] != 'F') {
            #ifdef ARK_DEBUG
            Serial.println("WAV parser: no es RIFF");
            #endif
            return false;
        }

        if (riffBuf[8] != 'W' || riffBuf[9] != 'A' || riffBuf[10] != 'V' || riffBuf[11] != 'E') {
            #ifdef ARK_DEBUG
            Serial.println("WAV parser: no es WAVE");
            #endif
            return false;
        }

        for (int i = 0; i < 4; i++) header.riff_header[i] = riffBuf[i];
        for (int i = 0; i < 4; i++) header.wave_header[i] = riffBuf[i + 8];
        header.header_chunk_size = riffBuf[7] << 24 | riffBuf[6] << 16 | riffBuf[5] << 8 | riffBuf[4];

        // --- 2) Recorrer chunks buscando "fmt " y "data" ---
        bool fmtFound = false;
        bool dataFound = false;

        while (wavFile.available() >= 8) {
            uint32_t chunkPos = wavFile.position();

            uint8_t chunkHdr[8];
            if (wavFile.read(chunkHdr, 8) != 8) break;

            uint32_t chunkSize = chunkHdr[4] | (chunkHdr[5] << 8) | 
                                 (chunkHdr[6] << 16) | (chunkHdr[7] << 24);

            // --- chunk "fmt " ---
            if (chunkHdr[0] == 'f' && chunkHdr[1] == 'm' && 
                chunkHdr[2] == 't' && chunkHdr[3] == ' ') {
                
                if (chunkSize < 16) {
                    #ifdef ARK_DEBUG
                    Serial.printf("WAV parser: fmt chunk demasiado pequeño (%lu)\n", chunkSize);
                    #endif
                    return false;
                }

                uint8_t fmt[16];
                if (wavFile.read(fmt, 16) != 16) {
                    #ifdef ARK_DEBUG
                    Serial.println("WAV parser: error leyendo fmt");
                    #endif
                    return false;
                }

                for (int i = 0; i < 4; i++) header.fmt_header[i] = chunkHdr[i];
                header.fmt_chunk_size   = chunkSize;
                header.audio_format     = fmt[1]  << 8  | fmt[0];
                header.num_channels     = fmt[3]  << 8  | fmt[2];
                header.sample_rate      = fmt[7]  << 24 | fmt[6]  << 16 | fmt[5]  << 8 | fmt[4];
                header.byte_rate        = fmt[11] << 24 | fmt[10] << 16 | fmt[9]  << 8 | fmt[8];
                header.sample_alignment = fmt[13] << 8  | fmt[12];
                header.bit_depth        = fmt[15] << 8  | fmt[14];

                fmtFound = true;

                // Si fmt tiene bytes extra (fmt_chunk_size > 16), saltar al final del chunk
                if (chunkSize > 16) {
                    wavFile.seek(chunkPos + 8 + chunkSize);
                }

                if (dataFound) break;  // ya tenemos todo
                continue;
            }

            // --- chunk "data" ---
            if (chunkHdr[0] == 'd' && chunkHdr[1] == 'a' && 
                chunkHdr[2] == 't' && chunkHdr[3] == 'a') {
                
                for (int i = 0; i < 4; i++) dataHeader.data_header[i] = chunkHdr[i];
                dataHeader.data_bytes = chunkSize;
                dataHeader.data_offset = wavFile.position();  // justo después del header del chunk

                dataFound = true;

                if (fmtFound) break;  // ya tenemos todo
                
                // Saltar datos para seguir buscando fmt (raro pero posible)
                wavFile.seek(chunkPos + 8 + chunkSize);
                if (chunkSize % 2 != 0) wavFile.seek(wavFile.position() + 1);
                continue;
            }

            // --- chunk desconocido (JUNK, LIST, bext, smpl, cue, iXML...) ---
            // Simplemente saltar
            wavFile.seek(chunkPos + 8 + chunkSize);
            // Pad byte para chunks de tamaño impar
            if (chunkSize % 2 != 0) {
                wavFile.seek(wavFile.position() + 1);
            }
        }

        if (!fmtFound) {
            #ifdef ARK_DEBUG
            Serial.println("WAV parser: chunk fmt no encontrado");
            #endif
            return false;
        }

        if (!dataFound) {
            #ifdef ARK_DEBUG
            Serial.println("WAV parser: chunk data no encontrado");
            #endif
            return false;
        }
        return true;
    }
};

#endif // TUKRA_WAV_HEADER_PARSER_H