//=========================//
//   PSRAM Integrity Test  //
//   Teensy 4.1 - 16MB     //
//   (2x 8MB chips)        //
//=========================//

#ifndef PSRAM_TEST_H
#define PSRAM_TEST_H

#include <Arduino.h>

// Dirección base de PSRAM en Teensy 4.1
#define PSRAM_START_ADDR 0x70000000
#define PSRAM_SIZE (16 * 1024 * 1024)  // 16MB (2 chips)

// Declaración externa del TFT
extern ST7735_t3 tft;

namespace PSRAMTest {

    // Colores RGB565
    constexpr uint16_t COL_WHITE  = 0xFFFF;
    constexpr uint16_t COL_BLACK  = 0x0000;
    constexpr uint16_t COL_GREEN  = 0x07E0;
    constexpr uint16_t COL_RED    = 0xF800;
    constexpr uint16_t COL_YELLOW = 0xFFE0;
    constexpr uint16_t COL_ORANGE = 0xFD20;

    constexpr int lineHeight = 8;

    FLASHMEM inline void tftPrint(const char* text, uint16_t color = COL_WHITE) {
        tft.setTextColor(color);
        tft.print(text);
    }

    FLASHMEM inline void tftPrintln(const char* text, uint16_t color = COL_WHITE) {
        tft.setTextColor(color);
        tft.println(text);
    }

    // NOT IN USE
    // FLASHMEM inline void tftPrintHex(uint32_t value, uint16_t color = COL_WHITE) {
    //     tft.setTextColor(color);
    //     tft.print(value, HEX);
    // }

    FLASHMEM inline void tftPrintNum(uint32_t value, uint16_t color = COL_WHITE) {
        tft.setTextColor(color);
        tft.print(value);
    }

    FLASHMEM inline uint8_t* getPSRAMAddress(uint32_t offset) {
        return (uint8_t*)(PSRAM_START_ADDR + offset);
    }

    // Test básico: verifica si PSRAM está disponible
    FLASHMEM inline bool checkPSRAMAvailable() {
        tftPrintln("PSRAM Test", COL_YELLOW);

        uint32_t* psram = (uint32_t*)PSRAM_START_ADDR;

        // Intentar escribir y leer un valor al inicio
        uint32_t testValue = 0xDEADBEEF;
        *psram = testValue;
        __DSB();  // Data Synchronization Barrier

        uint32_t readValue = *psram;

        if (readValue == testValue) {
            tftPrint("C1:", COL_WHITE);
            tftPrintln("OK", COL_GREEN);
        } else {
            tftPrint("C1:", COL_WHITE);
            tftPrintln("FAIL", COL_RED);
            return false;
        }

        // Probar en 8MB (inicio del segundo chip)
        uint32_t* psram2 = (uint32_t*)(PSRAM_START_ADDR + 8 * 1024 * 1024);
        testValue = 0xCAFEBABE;
        *psram2 = testValue;
        __DSB();

        readValue = *psram2;

        if (readValue == testValue) {
            tftPrint("C2:", COL_WHITE);
            tftPrintln("OK  16MB total", COL_GREEN);
            return true;
        } else {
            tftPrint("C2:", COL_WHITE);
            tftPrintln("FAIL  Solo 8MB", COL_RED);
            return false;
        }
    }

    // Test de patrón simple (más rápido)
    FLASHMEM inline bool quickPatternTest(uint32_t testSize = 1024 * 1024) {
        tftPrintln("", COL_WHITE);
        tftPrint("Patrones ", COL_YELLOW);
        tftPrintNum(testSize / 1024, COL_WHITE);
        tftPrintln("KB", COL_WHITE);

        uint32_t errorsFound = 0;
        uint8_t* psram = getPSRAMAddress(0);

        // Patrón 1: 0xAA
        tftPrint("0xAA:", COL_WHITE);
        for (uint32_t i = 0; i < testSize; i++) {
            psram[i] = 0xAA;
        }

        for (uint32_t i = 0; i < testSize; i++) {
            if (psram[i] != 0xAA) {
                errorsFound++;
            }
        }

        if (errorsFound == 0) {
            tftPrint("OK ", COL_GREEN);
        } else {
            tftPrintNum(errorsFound, COL_RED);
            tftPrintln("err", COL_RED);
            return false;
        }

        // Patrón 2: 0x55
        tftPrint("0x55:", COL_WHITE);
        errorsFound = 0;
        for (uint32_t i = 0; i < testSize; i++) {
            psram[i] = 0x55;
        }

        for (uint32_t i = 0; i < testSize; i++) {
            if (psram[i] != 0x55) {
                errorsFound++;
            }
        }

        if (errorsFound == 0) {
            tftPrintln("OK", COL_GREEN);
            return true;
        } else {
            tftPrintNum(errorsFound, COL_RED);
            tftPrintln("err", COL_RED);
            return false;
        }
    }

    // Test de direcciones únicas (detecta problemas de addressing)
    // NOT IN USE
    FLASHMEM inline bool addressingTest(uint32_t step = 4096) {
        // Serial.println("\n=== Test 3: Test de direccionamiento ===");
        // Serial.print("Probando con saltos de ");
        // Serial.print(step);
        // Serial.println(" bytes...");

        uint32_t errorsFound = 0;
        uint32_t* psram = (uint32_t*)PSRAM_START_ADDR;
        uint32_t numPositions = PSRAM_SIZE / step;

        // Escribir dirección en cada posición
        // Serial.print("Escribiendo direcciones... ");
        for (uint32_t i = 0; i < numPositions; i++) {
            psram[i * (step/4)] = i;

            // Progreso cada 2MB
            if (i % 512 == 0 && i > 0) {
                // Serial.print(".");
            }
        }
        // Serial.println(" OK");

        // Verificar
        // Serial.print("Verificando... ");
        for (uint32_t i = 0; i < numPositions; i++) {
            uint32_t expected = i;
            uint32_t read = psram[i * (step/4)];
            if (read != expected) {
                errorsFound++;
                if (errorsFound <= 10) {
                    // Serial.print("\n  ERROR en posición ");
                    // Serial.print(i);
                    // Serial.print(" (offset 0x");
                    // Serial.print(i * step, HEX);
                    // Serial.print("): esperado ");
                    // Serial.print(expected);
                    // Serial.print(", leído ");
                    // Serial.println(read);
                }
            }

            // Progreso cada 2MB
            if (i % 512 == 0 && i > 0) {
                // Serial.print(".");
            }
        }
        // Serial.println();

        if (errorsFound == 0) {
            // Serial.println("Test de direccionamiento PASADO");
            return true;
        } else {
            // Serial.print(errorsFound);
            // Serial.println(" errores encontrados");
            return false;
        }
    }

    // Test para verificar ambos chips separadamente
    FLASHMEM inline bool testBothChips() {
        tftPrintln("", COL_WHITE);
        tftPrintln("Test Individual", COL_YELLOW);

        bool chip1OK = true;
        bool chip2OK = true;
        uint32_t errorsFound = 0;

        // Test Chip 1 (primeros 8MB)
        tftPrint("C1 1MB:", COL_WHITE);
        uint8_t* chip1 = getPSRAMAddress(0);

        for (uint32_t i = 0; i < 1024 * 1024; i++) {  // Probar 1MB
            chip1[i] = 0xA5;
        }

        for (uint32_t i = 0; i < 1024 * 1024; i++) {
            if (chip1[i] != 0xA5) {
                errorsFound++;
                chip1OK = false;
            }
        }

        if (chip1OK) {
            tftPrintln("OK", COL_GREEN);
        } else {
            tftPrintNum(errorsFound, COL_RED);
            tftPrintln("err", COL_RED);
        }

        // Test Chip 2 (segundos 8MB)
        tftPrint("C2 1MB:", COL_WHITE);
        uint8_t* chip2 = getPSRAMAddress(8 * 1024 * 1024);
        errorsFound = 0;

        for (uint32_t i = 0; i < 1024 * 1024; i++) {  // Probar 1MB
            chip2[i] = 0x5A;
        }

        for (uint32_t i = 0; i < 1024 * 1024; i++) {
            if (chip2[i] != 0x5A) {
                errorsFound++;
                chip2OK = false;
            }
        }

        if (chip2OK) {
            tftPrintln("OK", COL_GREEN);
        } else {
            tftPrintNum(errorsFound, COL_RED);
            tftPrintln("err", COL_RED);
        }

        return chip1OK && chip2OK;
    }

    // Test completo de toda la PSRAM (LENTO - puede tardar varios minutos)
    // NOT IN USE
    FLASHMEM inline bool fullMemoryTest() {
        // Serial.println("\n=== Test 5: Test completo de memoria ===");
        // Serial.println("ADVERTENCIA: Este test puede tardar varios minutos");
        // Serial.print("Probando ");
        // Serial.print(PSRAM_SIZE / 1024 / 1024);
        // Serial.println(" MB (2 chips)...");

        uint32_t errorsFound = 0;
        uint8_t* psram = getPSRAMAddress(0);

        // Test con patrón incremental
        // Serial.println("Escribiendo patrón incremental...");
        for (uint32_t i = 0; i < PSRAM_SIZE; i++) {
            psram[i] = (uint8_t)(i & 0xFF);

            // Progreso cada 2MB
            if (i % (2 * 1024 * 1024) == 0 && i > 0) {
                // Serial.print("  ");
                // Serial.print(i / 1024 / 1024);
                // Serial.println(" MB escritos");
            }
        }

        // Serial.println("Verificando...");
        for (uint32_t i = 0; i < PSRAM_SIZE; i++) {
            uint8_t expected = (uint8_t)(i & 0xFF);
            if (psram[i] != expected) {
                errorsFound++;
                if (errorsFound <= 20) {
                    // Serial.print("  ERROR en 0x");
                    // Serial.print(i, HEX);
                    // Serial.print(": esperado 0x");
                    // Serial.print(expected, HEX);
                    // Serial.print(", leído 0x");
                    // Serial.println(psram[i], HEX);
                }
            }

            // Progreso cada 2MB
            if (i % (2 * 1024 * 1024) == 0 && i > 0) {
                // Serial.print("  ");
                // Serial.print(i / 1024 / 1024);
                // Serial.println(" MB verificados");
            }
        }

        if (errorsFound == 0) {
            // Serial.println("Test completo PASADO - 16MB OK");
            return true;
        } else {
            // Serial.print(errorsFound);
            // Serial.println(" errores encontrados");
            return false;
        }
    }

    // Ejecutar todos los tests
    // NOT IN USE
    FLASHMEM inline void runAllTests() {
        // Serial.println("\n");
        // Serial.println("========================================");
        // Serial.println("  PSRAM INTEGRITY TEST - Teensy 4.1");
        // Serial.println("         16MB (2x 8MB chips)");
        // Serial.println("========================================");

        uint32_t startTime = millis();
        bool allPassed = true;

        // Test 1: Disponibilidad
        if (!checkPSRAMAvailable()) {
            // Serial.println("\nPSRAM no completamente disponible. Verificar instalación.");
        }

        // Test 2: Patrones rápidos (1MB)
        if (!quickPatternTest(1024 * 1024)) {
            allPassed = false;
        }

        // Test 3: Direccionamiento
        if (!addressingTest(4096)) {
            allPassed = false;
        }

        // Test 4: Ambos chips
        if (!testBothChips()) {
            allPassed = false;
        }

        // Test 5: Preguntar si hacer test completo
        #ifdef ARK_DEBUG
        Serial.println("\nEjecutar test completo de 16MB? (puede tardar varios minutos)");
        Serial.println("Envia cualquier caracter para continuar o espera 5 segundos para saltar...");
        #endif

        uint32_t waitStart = millis();
        bool doFullTest = false;
        while (millis() - waitStart < 5000) {
            if (Serial.available()) {
                Serial.read();
                doFullTest = true;
                break;
            }
        }

        if (doFullTest) {
            if (!fullMemoryTest()) {
                allPassed = false;
            }
        } else {
            #ifdef ARK_DEBUG
            Serial.println("Test completo omitido");
            #endif
        }

        // Resumen final
        uint32_t elapsedTime = millis() - startTime;
        // Serial.println("\n");
        // Serial.println("========================================");
        // Serial.println("         RESUMEN FINAL");
        // Serial.println("========================================");

        if (allPassed) {
            // Serial.println("TODOS LOS TESTS PASADOS");
            // Serial.println("  16MB PSRAM funcionando correctamente");
            // Serial.println("  Ambos chips operativos");
        } else {
            // Serial.println("ALGUNOS TESTS FALLARON");
            // Serial.println("  Revisar PSRAM o conexiones de soldadura");
        }

        // Serial.print("Tiempo total: ");
        // Serial.print(elapsedTime / 1000);
        // Serial.println(" segundos");
        // Serial.println("========================================\n");
    }

} // namespace PSRAMTest

#endif // PSRAM_TEST_H
