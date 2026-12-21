#ifndef capture_tft_bitmap_h
#define capture_tft_bitmap_h
//====================================//
//                                    //
// make BMP files from the tft buffer //
//                                    //
//====================================//
#include <SD.h>

// Estructura para el header BMP
struct BMPHeader {
    uint16_t signature = 0x4D42;  // "BM"
    uint32_t fileSize;
    uint32_t reserved = 0;
    uint32_t dataOffset = 54;     // Offset donde empiezan los datos
    uint32_t headerSize = 40;     // Tamaño del header DIB
    int32_t width = 162;          // 160 + 2 píxeles de borde
    int32_t height = 130;         // 128 + 2 píxeles de borde
    uint16_t planes = 1;
    uint16_t bitsPerPixel = 24;   // RGB888
    uint32_t compression = 0;     // Sin compresión
    uint32_t imageSize;
    int32_t xPixelsPerMeter = 2835;
    int32_t yPixelsPerMeter = 2835;
    uint32_t colorsUsed = 0;
    uint32_t importantColors = 0;
} __attribute__((packed));

FLASHMEM
void saveScreenshotBMP(const char* filename) {
    tft.waitUpdateAsyncComplete();
    // AudioEventResponder::disableResponse();

    // Crear carpeta BMP si no existe
    if (!SD.exists("/BMP")) {
        SD.mkdir("/BMP");
    }

    // Construir ruta completa
    char fullPath[64];
    snprintf(fullPath, sizeof(fullPath), "/BMP/%s", filename);

    // Si el archivo existe, eliminarlo primero
    if (SD.exists(fullPath)) {
        SD.remove(fullPath);
    }

    File file = SD.open(fullPath, FILE_WRITE);
    if (!file) {
        Serial.println("Error: No se pudo crear el archivo");
        // AudioEventResponder::enableResponse();
        return;
    }
    
    // Calcular tamaños con el marco incluido (162x130)
    uint32_t rowSize = ((162 * 3 + 3) / 4) * 4; // Padding a múltiplo de 4
    uint32_t imageSize = rowSize * 130;
    uint32_t fileSize = 54 + imageSize;
    
    // Crear header
    BMPHeader header;
    header.fileSize = fileSize;
    header.imageSize = imageSize;
    
    // Escribir header
    file.write((uint8_t*)&header, sizeof(header));
    
    // Escribir datos de imagen (BMP se guarda de abajo hacia arriba)
    
    // Primera fila: borde inferior (todo negro)
    for (int x = 0; x < 162; x++) {
        file.write((uint8_t)0); // B
        file.write((uint8_t)0); // G
        file.write((uint8_t)0); // R
    }
    // Padding de la primera fila
    uint8_t padding = rowSize - (162 * 3);
    for (int p = 0; p < padding; p++) {
        file.write((uint8_t)0);
    }
    
    // Filas con datos del TFT (128 filas)
    for (int y = 127; y >= 0; y--) {
        // Píxel negro del borde izquierdo
        file.write((uint8_t)0); // B
        file.write((uint8_t)0); // G
        file.write((uint8_t)0); // R
        
        // Datos reales del TFT (160 píxeles)
        for (int x = 0; x < 160; x++) {
            uint16_t pixel = my_frame_buffer[y * 160 + x];
            
            // Convertir RGB565 a RGB888
            uint8_t r = (pixel >> 11) << 3;          // 5 bits -> 8 bits
            uint8_t g = ((pixel >> 5) & 0x3F) << 2;  // 6 bits -> 8 bits  
            uint8_t b = (pixel & 0x1F) << 3;         // 5 bits -> 8 bits
            
            // BMP guarda en orden BGR
            file.write(b);
            file.write(g);
            file.write(r);
        }
        
        // Píxel negro del borde derecho
        file.write((uint8_t)0); // B
        file.write((uint8_t)0); // G
        file.write((uint8_t)0); // R
        
        // Padding para que cada fila sea múltiplo de 4 bytes
        for (int p = 0; p < padding; p++) {
            file.write((uint8_t)0);
        }
    }
    
    // Última fila: borde superior (todo negro)
    for (int x = 0; x < 162; x++) {
        file.write((uint8_t)0); // B
        file.write((uint8_t)0); // G
        file.write((uint8_t)0); // R
    }
    // Padding de la última fila
    for (int p = 0; p < padding; p++) {
        file.write((uint8_t)0);
    }
    
    file.close();
    // AudioEventResponder::enableResponse();
    Serial.print("Screenshot guardado: ");
    Serial.println(fullPath);
}

// NO uses esta versión
FLASHMEM
void takeScreenshot() {
    static int screenshotCount = 0;
    char filename[32];
    sprintf(filename, "screen_%03d.bmp", screenshotCount++);
    saveScreenshotBMP(filename);
}

#endif