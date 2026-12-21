/*
test de pasram 
test de leds
test botones
test leds rgb

test encoders
midi trs (con loop?)
test trigger outs (loop?)
cv out calibration
cv in auto calibration/test
*/

#pragma once

// código del archivo
#include "psramTest.h"

enum testPahse
{
    PSRAM_TEST,
    BUTTONS_TEST,
    ENCODERS_CLICK_TEST,
    ENCODERS_TEST,
    RGB_LEDS_TEST,
    MIDI_TRS_TEST_,
    CLOCK_TEST_,
    GATE_TEST,
    CV_OUT_CALIBRATION_TEST,
    CV_IN_OFFSET_TEST,
    CV_IN_TEST
    
};

PROGMEM const char buttonName[][14] = {
    "SHIFT",
    "TRACK SEL",                        
    "PATTERN",                        
    "STEP",                            
    "FILL",     
    "REC",      
    "MUTE",     
    "BANK A",    
    "BANK B",    
    "BANK C",   
    "BANK D", 
    "[SELECT]",    
    "GRID 1",    // RANDOM LAYER       
    "GRID 2",    // RANGE LAYER        
    "GRID 3",    // REPEATS             
    "GRID 4",    // CLOCK DIV           
    "GRID 5",    // TRIPLETS            
    "GRID 6",    // SLIDE               
    "GRID 7",    // ROLL               
    "GRID 8",    // MICROGIRD          
    "GRID 9",    // FORCE TRIPLETS     
    "GRID 10",   // FREEZE              
    "GRID 11",   // FILL TRACK         
    "GRID 12",   // FILL PATTERN       
    "GRID 13",   // PART SELECT        
    "GRID 14",   // EDIT PART            
    "GRID 15",   // SUSTAIN             
    "GRID 16",   // CHORD TRACK         
    "ENC.NOTE",   
    "ENC.VELOCITY",   
    "ENC.LENGTH",     
    "ENC.CHANCE",     
    // core buttons
    "TEMPO", 
    "[CONFIG]", 
    "PROJECT",
    "TRACK", 
    "PLAY",
    "MACRO/SCENE",
    "LFO", 
    "MOD", 
    "ENC.CORE 4",
    "ENC.CORE 3",
    "ENC.CORE 2" ,
    "ENC.CORE 1",
    "MIXER",
    "DEVICE",
    "->|",
    "|<-",
};


FLASHMEM // funcion para el auto test, sin USB
void writeControllerLed2(int8_t ledId, int8_t color)
{
    serialMsg serData_;
    serData_.type = ledId;
    serData_.val = color;
    serData_.check = ledId + color;
    Serial8.write((byte*)&serData_, sizeof(serData_));
};

FLASHMEM void readEncoderTest()
    {
        for (int i = 0; i < 4; i++)
        {
            uint8_t currentState = (bitRead(encCoreRef, i * 2) << 1) | (bitRead(encCoreRef, (i * 2) + 1));
            uint8_t tableIndex   = (encoderPrevState[i] << 2) | currentState;
            encoderCount[i]     += ENCODER_STATES[tableIndex];
            encoderPrevState[i]  = currentState;
        }
    };

// Lee un serialMsg del controller por Serial8. Devuelve true y rellena out
// si hay mensaje completo con checksum válido; false si no hay nada o falla.
FLASHMEM bool readControllerMsg(serialMsg &out)
{
    if((unsigned int)Serial8.available() < sizeof(serialMsg)) return false;
    Serial8.readBytes((byte*)&out, sizeof(out));
    return (out.check == (int8_t)(out.type + out.val));
}

FLASHMEM void buttTest()
{
    if(buttonTimer[buttonId] > DEBOUNCE_LIMIT) // solo leemos si ha pasado un ratico
    {
        const bool readState_ = bitRead(coreButtons, buttonId - BUTT_TEMPO);
        if(buttonRef[buttonId] != readState_)
        {
            buttonRef[buttonId] = readState_;
            buttonTimer[buttonId] = 0;
        }
    }
    // funcion para leer botones del core:
    buttonId ++;
    if(buttonId > MAX_BUTTONS) 
    {
        buttonId = BUTT_TEMPO;
        readCoreButt();
    }

    // lee el serial del controller y si el mensaje es válido lo procesa
    // los push buttons vienen debounceados del core (a 15 en vez de 30)
    serialMsg serData_;
    if(readControllerMsg(serData_))
    {
        // solo procesamos los release del grid:
        if(serData_.val != BUTT_RELEASE || (
                serData_.type < ENC_NOTE
                && serData_.type != BUTT_SHIFT
                && serData_.type != BUTT_REC
                // && serData_.type != BUTT_SELECT
            )) 
        {
            const bool isEncoder_ = (serData_.val == ENC_MINUS || serData_.val == ENC_PLUS);
            const bool state_ = (serData_.val == BUTT_PRESS || serData_.val == ENC_PLUS);
            // importante el timer para el PRESS solamente
            // ya que el botton viene debounceado del controler
            // y usamos el release para el estado del step etc...
            if(isEncoder_ == false && state_ == true) buttonTimer[serData_.type] = 0;
        }
        if(serData_.val == BUTT_PRESS) {
            buttonRef[serData_.type] = true;
        }
        else if(serData_.val == BUTT_RELEASE) {
            buttonRef[serData_.type] = false;
        }
    }
}

// true si el id es uno de los 8 clicks de encoder (4 core + 4 controller)
inline bool isEncoderClick(uint8_t id)
{
    return (id >= ENC_NOTE   && id <= ENC_CHANCE) ||
           (id == ENC_CORE_4 || id == ENC_CORE_3  ||
            id == ENC_VALUE  || id == ENC_SELECT);
}

// Escanea un botón del core por llamada (método buttonId++) y lee el controller
// por Serial8. Devuelve true en el flanco de PRESS de cualquier botón
// que NO sea un click de encoder.
FLASHMEM bool anyButtonPressed(bool ignoreEnc = true)
{
    bool pressed_ = false;

    // ---------- CORE ----------
    if(buttonTimer[buttonId] > DEBOUNCE_LIMIT)
    {
        const bool readState_ = bitRead(coreButtons, buttonId - BUTT_TEMPO);
        if(buttonRef[buttonId] != readState_)
        {
            buttonRef[buttonId] = readState_;
            buttonTimer[buttonId] = 0;
            if(readState_ == true && (ignoreEnc == false || isEncoderClick(buttonId) == false)) pressed_ = true;
        }
    }
    buttonId++;
    if(buttonId > MAX_BUTTONS)
    {
        buttonId = BUTT_TEMPO;
        readCoreButt();
    }

    // ---------- CONTROLLER ----------
    serialMsg serData_;
    if(readControllerMsg(serData_))
    {
        if(serData_.val == BUTT_PRESS)
        {
            buttonRef[serData_.type] = true;
            if(isEncoderClick(serData_.type) == false) pressed_ = true;
        }
        else if(serData_.val == BUTT_RELEASE)
        {
            buttonRef[serData_.type] = false;
        }
        // ENC_MINUS / ENC_PLUS (rotación) se ignoran
    }

    return pressed_;
}

// Los encoders están en dos filas: SELECT y VALUE arriba, CORE_3 y CORE_4 abajo.
// Se queda leyendo los botones del core hasta que se pulsa uno de los dos
// encoders. Devuelve true si se pulsó uno de los dos de la derecha (YES),
// false si se pulsó uno de los dos de la izquierda (NO). Solo reacciona en el flanco de press.
FLASHMEM bool waitYesNo()
{
    // estado de partida, para no disparar si ya venía pulsado
    bool prev2 = buttonRef[ENC_VALUE] || buttonRef[ENC_CORE_4];
    bool prev1 = buttonRef[ENC_SELECT] || buttonRef[ENC_CORE_3];

    while(true)
    {
        anyButtonPressed(false);   // refresca buttonRef[] (core + controller)

        const bool state2 = buttonRef[ENC_VALUE] || buttonRef[ENC_CORE_4];
        const bool state1 = buttonRef[ENC_SELECT] || buttonRef[ENC_CORE_3];

        if(state2 && !prev2)    // derecha (YES)
        {
            flashDialogButton(true);
            // la prueba escribe su progreso abajo: se quitan los botones para que no quede encima
            tft.waitUpdateAsyncComplete();
            tft.fillRect(0, DIALOG_BUTTON_Y - 1, 160, 128 - (DIALOG_BUTTON_Y - 1), Black);
            tft.setFont(Arial_10);
            tft.setTextColor(White);
            tft.setCursor(10, 110);
            tft.updateScreenAsync();
            return true;
        }
        if(state1 && !prev1)    // izquierda (NO)
        {
            flashDialogButton(false);
            return false;
        }

        prev2 = state2;
        prev1 = state1;
    }
}

FLASHMEM  void setAllRGB(int8_t color_)
{
    for(int8_t i = BUTT_BANK_A; i < ENC_NOTE; i++)
    {
        if(i == BUTT_SELECT) continue;
        controllerLeds[i] = color_;
        writeControllerLed(i, color_);
    }
};

FLASHMEM void autoTest()
{
    bool testPhase[CV_IN_TEST + 1] = {0};

    // si el controller no está conectado, saltamos sus botones (IDs 0..ENC_CHANCE)
    // y sus 4 encoders; solo se testea el core
    const bool hasController = (controlConnect != CONTROL_DISCONNECTED);

    // muestra un nombre centrado en verde y refresca la pantalla
    auto showName = [](const char* name) {
        tft.waitUpdateAsyncComplete();
        tft.fillScreen(Black);
        tft.setCursor(80, 30, true);
        tft.setTextColor(Green);
        tft.print(name);
        tft.updateScreenAsync();
    };

    tft.waitUpdateAsyncComplete();
    tft.fillScreen(Black);
    tft.setTextColor(White);
    tft.setFont(Arial_9);
    tft.setCursor(0, 0);
    
    // Test rápido (solo verificación básica)
    if (PSRAMTest::checkPSRAMAvailable()) {
        PSRAMTest::quickPatternTest(512 * 1024);  // Test 512KB
        PSRAMTest::testBothChips();  // Verificar ambos chips
    }

    tft.waitUpdateAsyncComplete();
    tft.updateScreenAsync();
    tft.setFont(Arial_11_Bold);
    initSeqData();
    prepareCalOut();
    delay(3000);  // Mostrar resultado 3 segundos
    
    // versión para el auto test: decodifica cuadratura y actualiza encoderCount[],
    // sin aceleración ni llamadas a processUI
    
    // test de botones
    // Función helper para iluminar LEDs según el botón
    auto setButtonLed = [](uint8_t buttonId1, bool isPressed) {
        // Botones 0-27 son del controller (hasta BUTT_GRID_16)
        if(buttonId1 <= BUTT_GRID_16) {
        if(isPressed) {
            writeControllerLed2(buttonId1, VERDE); // VERDE
            } else {
                writeControllerLed2(buttonId1, ROJO); // ROJO
            }
        }
        // Encoders del controller (ENC_NOTE a ENC_CHANCE) - no tienen LED, saltar
        else if(buttonId1 >= ENC_NOTE && buttonId1 <= ENC_CHANCE) {
        // Sin LED
        }
        // Botones del core con LED (BUTT_TEMPO en adelante, excepto encoders del core)
        else if(buttonId1 >= BUTT_TEMPO && buttonId1 <= BUTT_PREV) {
        // Encoders del core no tienen LED (ENC_CORE_4, ENC_CORE_3, ENC_VALUE, ENC_SELECT)
        if(buttonId1 == ENC_CORE_4 || buttonId1 == ENC_CORE_3 ||
                buttonId1 == ENC_VALUE || buttonId1 == ENC_SELECT) {
                return; // Sin LED
            }
        // Mapear botón a LED bicolor
        // NOTA: Algunos LEDs tienen G,R y otros R,G - hay que manejarlo individualmente
        int ledG = -1, ledR = -1;

        // Mapeo según enum coreLeds
        if(buttonId1 == BUTT_TEMPO) { ledR = BUTT_TEMPO_R; ledG = BUTT_TEMPO_G; }
        else if(buttonId1 == BUTT_GLOBAL) { ledR = BUTT_GLOBAL_R; ledG = BUTT_GLOBAL_G; }
        else if(buttonId1 == BUTT_PROJECT) { ledR = BUTT_PROJECT_R; ledG = BUTT_PROJECT_G; }
        else if(buttonId1 == BUTT_TRACK) { ledR = BUTT_TRACK_R; ledG = BUTT_TRACK_G; }
        else if(buttonId1 == BUTT_PLAY) { ledR = BUTT_PLAY_R; ledG = BUTT_PLAY_G; }
        else if(buttonId1 == BUTT_SCENE) { ledR = BUTT_SCENE_R; ledG = BUTT_SCENE_G; }
        else if(buttonId1 == BUTT_LFO) { ledR = BUTT_LFO_R; ledG = BUTT_LFO_G; }
        else if(buttonId1 == BUTT_MOD) { ledR = BUTT_MOD_R; ledG = BUTT_MOD_G; }
        else if(buttonId1 == BUTT_MIXER) { ledR = BUTT_MIXER_R; ledG = BUTT_MIXER_G; }
        else if(buttonId1 == BUTT_DEVICE) { ledR = BUTT_DEVICE_R; ledG = BUTT_DEVICE_G; }
        else if(buttonId1 == BUTT_NEXT) { ledR = BUTT_NEXT_R; ledG = BUTT_NEXT_G; }
        else if(buttonId1 == BUTT_PREV) { ledR = BUTT_PREV_R; ledG = BUTT_PREV_G; }

        if(ledR != -1 && ledG != -1) {
            if(isPressed) {
                // VERDE: apagar rojo, encender verde
                bitWrite(coreLeds, ledR, 0);
                bitWrite(coreLeds, ledG, 1);
                } else {
                // ROJO: encender rojo, apagar verde
                bitWrite(coreLeds, ledR, 1);
                bitWrite(coreLeds, ledG, 0);
                }
            }
        }
    };

    // Helper para verificar si es un encoder (excluir del test de botones)
    auto isEncoder = [](uint8_t id) -> bool {
        // Controller encoders: ENC_NOTE, ENC_LENGTH, ENC_VELOCITY, ENC_CHANCE
        if(id >= ENC_NOTE && id <= ENC_CHANCE) return true;
        // Core encoders: ENC_CORE_4, ENC_CORE_3, ENC_VALUE, ENC_SELECT
        if(id >= ENC_CORE_4 && id <= ENC_SELECT) return true;
        return false;
    };


    // Array para trackear qué botones se han pulsado
    bool buttonPressed[48] = {false};
    uint8_t pressedCount = 0;
    // con controller: 40 botones (48 - 8 encoders). sin controller: solo los 12
    // botones de core con LED (BUTT_TEMPO..|<- menos los 4 encoders de core)
    const uint8_t firstButton  = hasController ? 0 : BUTT_TEMPO;
    const uint8_t totalButtons = hasController ? (48 - 8) : 12;

    // Poner todos los LEDs en rojo (solo botones, no encoders)
    for(uint8_t i = firstButton; i < 48; i++) {
        if(!isEncoder(i)) {
            setButtonLed(i, false);
        }
    }
    writeCoreLeds();

    // Mensaje inicial
    tft.fillScreen(Black);
    tft.setCursor(80, 30, true);
    tft.setTextColor(White);
    printMsg("PRESS ALL RED BUTTONS", true, false, DIALOG_TEST);

    if(waitYesNo())
    while(pressedCount < totalButtons) // LOOP TEST DE BOTONES
    {
        // Detectar botón pulsado (excluir encoders)
        for(uint8_t i = firstButton; i < 48; i++)
        {
            // Saltar encoders
            if(isEncoder(i)) continue;

            if(buttonRef[i] == true && buttonPressed[i] == false)
            {
                // Nuevo botón pulsado
                buttonPressed[i] = true;
                pressedCount++;

                // Cambiar LED a verde
                setButtonLed(i, true);
                writeCoreLeds(); // Enviar cambios al hardware

                showName(buttonName[i]);
            }
            buttTest();
        }
    }

    // ========== TEST DE ENCODER CLICKS ==========
    // Los encoders no tienen LED, solo mostramos nombre en pantalla
    bool encoderClicked[8] = {false};
    uint8_t clickedCount = 0;

    // Lista de IDs de encoders: los 4 del controller primero, los 4 del core después.
    // Sin controller arrancamos en el índice 4 (solo core) y el tope baja a 4.
    const uint8_t encoderIds[8] = {
        ENC_NOTE, ENC_LENGTH, ENC_VELOCITY, ENC_CHANCE,  // Controller
        ENC_CORE_4, ENC_CORE_3, ENC_VALUE, ENC_SELECT    // Core
    };
    const uint8_t firstEnc      = hasController ? 0 : 4;
    const uint8_t totalEncoders = hasController ? 8 : 4;

    // Mensaje inicial
    printMsg("CLICK ALL ENCODERS", true, false, DIALOG_TEST);
    if(waitYesNo())
    while(clickedCount < totalEncoders)
    {
        // Detectar encoder clickeado
        for(uint8_t e = firstEnc; e < 8; e++)
        {
            uint8_t encId = encoderIds[e];
            if(buttonRef[encId] == true && encoderClicked[e] == false)
            {
                // Nuevo encoder clickeado
                encoderClicked[e] = true;
                clickedCount++;

                showName(buttonName[encId]);
            }
        }

        // escanea core + controller y actualiza buttonRef[] (sin filtrar encoders)
        anyButtonPressed(false);
    }

    // ========== TEST DE ROTACIÓN DE ENCODERS ==========
    // cada encoder necesita girarse en los dos sentidos (CW y CCW) para darse por bueno
    bool encoderRotated[8] = {false};
    bool encoderRotatedCW[8] = {false};
    bool encoderRotatedCCW[8] = {false};
    uint8_t rotatedCount = 0;
    // core: índices 4-7 (4 encoders). controller: índices 0-3, solo si está conectado
    const uint8_t totalRotateEncoders = hasController ? 8 : 4;

    // sembrar estado previo con la lectura actual
    readCoreEnc();
    for(int i = 0; i < 4; i++)
        encoderPrevState[i] = (bitRead(encCoreRef, i * 2) << 1) | (bitRead(encCoreRef, (i * 2) + 1));

    int16_t initialEncoderCount[4];
    for(int i = 0; i < 4; i++) initialEncoderCount[i] = encoderCount[i];

    printMsg("ROTATE ALL ENCODERS BOTH WAYS", true, false, DIALOG_TEST);
    if(waitYesNo())
    while(rotatedCount < totalRotateEncoders)
    {
        // Leer encoders del core
        readCoreEnc();       // refresca encCoreRef
        readEncoderTest();   // decodifica -> encoderCount[]

        // Detectar rotación en encoders del core (índices 4-7 en nuestro array)
        // encoderCount[0] = ENC_SELECT, [1] = ENC_VALUE, [2] = ENC_CORE_3, [3] = ENC_CORE_4
        for(int i = 0; i < 4; i++)
        {
            uint8_t encIdx = 4 + i; // Índice en nuestro array encoderRotated (4-7 para core)
            if(!encoderRotated[encIdx])
            {
                // Detectar si se ha girado en cada sentido respecto al valor inicial
                int16_t delta = encoderCount[i] - initialEncoderCount[i];
                if(delta > 3) encoderRotatedCW[encIdx] = true;
                else if(delta < -3) encoderRotatedCCW[encIdx] = true;

                if(encoderRotatedCW[encIdx] && encoderRotatedCCW[encIdx])
                {
                    encoderRotated[encIdx] = true;
                    rotatedCount++;

                    // Mapeo: i=0->ENC_SELECT, i=1->ENC_VALUE, i=2->ENC_CORE_3, i=3->ENC_CORE_4
                    uint8_t encId = ENC_SELECT - i;
                    showName(buttonName[encId]);
                }
            }
        }

        // Leer encoders del controller (Serial8)
        serialMsg serData_;
        if(hasController && readControllerMsg(serData_))
        {
            // Detectar rotación (ENC_MINUS o ENC_PLUS)
            if(serData_.val == ENC_MINUS || serData_.val == ENC_PLUS)
            {
                // serData_.type contiene el ID del encoder (ENC_NOTE, ENC_LENGTH, etc.)
                if(serData_.type >= ENC_NOTE && serData_.type <= ENC_CHANCE)
                {
                    uint8_t encIdx = serData_.type - ENC_NOTE; // 0-3
                    if(!encoderRotated[encIdx])
                    {
                        if(serData_.val == ENC_PLUS) encoderRotatedCW[encIdx] = true;
                        else encoderRotatedCCW[encIdx] = true;

                        if(encoderRotatedCW[encIdx] && encoderRotatedCCW[encIdx])
                        {
                            encoderRotated[encIdx] = true;
                            rotatedCount++;
                            showName(buttonName[serData_.type]);
                        }
                    }
                }
            }
        }
    }

    // añadir test visual de color rgb y tft!!
    // (los LEDs RGB son del controller; sin él solo se testea el TFT)
    printMsg("CHECK RGB LED & TFT?", true, false, DIALOG_TEST);
    if(waitYesNo())
    {
        tft.waitUpdateAsyncComplete();
        tft.fillScreen(Red);
        if(hasController) setAllRGB(ROJO);
        tft.updateScreenAsync();
        delay(1000);
        while(1)
        {
            if(anyButtonPressed(false))
            break;
        }
        tft.fillScreen(Green);
        if(hasController) setAllRGB(VERDE);
        tft.updateScreenAsync();
        delay(1000);
        while(1)
        {
            if(anyButtonPressed(false))
            break;
        }
        tft.fillScreen(Blue);
        if(hasController) setAllRGB(AZUL);
        tft.updateScreenAsync();
        delay(1000);
        while(1)
        {
            if(anyButtonPressed(false))
            break;
        }
    }

    
    uint8_t channel = 0;
    uint8_t note = 0;
    uint8_t velocity = 0;
    MIDI.turnThruOff();
    
    printMsg("CONNECT MIDI TRS OUT TO MIDI TRS IN", true, false, DIALOG_TEST);
    tft.setCursor(10, 110);
    bool exitMidiTest = false;
    if(waitYesNo())
    while(1)
    {
        channel++; if(channel > 16) break;;
        note++;
        velocity++;
        MIDI.sendNoteOn(note, velocity, channel);
        while(2)
        {
            if(MIDI.read())
            {
                #ifdef ARK_DEBUG
                Serial.printf("\nChannel: %d Data 1: %d Data2: %d", channel, note, velocity);
                #endif
                if(MIDI.getChannel() == channel &&
                    MIDI.getData1() == note &&
                    MIDI.getData2() == velocity)
                break;
            }

            if(anyButtonPressed(false) == true)
            {
                printMsg("EXIT MIDI TEST?", true, false, DIALOG_TEST);
                if(waitYesNo()) { exitMidiTest = true; break; }
            }
        }
        if(exitMidiTest) break;
        MIDI.sendNoteOff(note, velocity, channel);
        while(2)
        {
            if(MIDI.read())
            {
                if(MIDI.getChannel() == channel &&
                    MIDI.getData1() == note &&
                    MIDI.getData2() == velocity)
                {
                    break;
                }
            }

            if(anyButtonPressed(false) == true)
            {
                printMsg("EXIT MIDI TEST?", true, false, DIALOG_TEST);
                if(waitYesNo()) { exitMidiTest = true; break; }
            }
        }
        if(exitMidiTest) break;
        tft.print(". ");
        tft.waitUpdateAsyncComplete();
        tft.updateScreenAsync();
    }
    
    tft.fillScreen(Black);
    printMsg("CONNECT CLOCK & RESET OUT TO IN", true, false, DIALOG_TEST);
    tft.setCursor(10, 110);
    // tecla de confirmacion
    if(waitYesNo())
    for(int i = 0; i < 16; i++)
    {
        digitalWriteFast(clockOutput, HIGH);
        digitalWriteFast(resetOutput, HIGH);
        while(2)
        {
            if(digitalRead(clockInput) == true &&
                digitalRead(resetInput) == true)
                break;
        }
        digitalWriteFast(clockOutput, LOW);
        digitalWriteFast(resetOutput, LOW);
        while(2)
        {
            if(digitalRead(clockInput) == false &&
                digitalRead(resetInput) == false)
                break;
        }
        tft.print(". ");
        tft.waitUpdateAsyncComplete();
        tft.updateScreenAsync();
    }

    tft.fillScreen(Black);
    for(int i = 0; i < 8; i++)
    {
        char buffer[40];
        sprintf(buffer, "CONNECT GATE %d TO CLOCK IN", i + 1);
        printMsg(buffer, true, false, DIALOG_TEST);
        tft.setCursor(10, 110);
        if(waitYesNo())
        for(int x = 0; x < 16; x++)
        {
            bitWrite(triggOut, i, true);
            writeTrigg();
            while(2)
            {
                if(!digitalRead(clockInput) == true)
                break;
            }
            digitalWriteFast(clockOutput, LOW);
            digitalWriteFast(resetOutput, LOW);
            bitWrite(triggOut, i, false);
            writeTrigg();

            while(2)
            {
                if(!digitalRead(clockInput) == false)
                break;
            }
            tft.print(". ");
            tft.waitUpdateAsyncComplete();
            tft.updateScreenAsync();
        }
        tft.fillScreen(Black);
    }

    printMsg("CALIBRATE CV OUTPUTS", true, false, DIALOG_TEST);
    if(waitYesNo())
    {
        // Leer estado inicial de los encoders
        readCoreEnc();
        encoderPrevState[0] = (bitRead(encCoreRef, 0)  << 1) | (bitRead(encCoreRef, 1));
        encoderPrevState[1] = (bitRead(encCoreRef, 2)  << 1) | (bitRead(encCoreRef, 3));
        encoderPrevState[2] = (bitRead(encCoreRef, 4)  << 1) | (bitRead(encCoreRef, 5));
        encoderPrevState[3] = (bitRead(encCoreRef, 6)  << 1) | (bitRead(encCoreRef, 7));
        encoderCount[0] = lastEncoderCount[0];
        encoderCount[1] = lastEncoderCount[1];
        encoderCount[2] = lastEncoderCount[2];
        encoderCount[3] = lastEncoderCount[3];
        tft.fillScreen(Black);
        tft.setFont(Arial_10);
        messageOn = NO_MESSAGE;
        selMenu = CV_OUT_CALIBRATION;
        while(1)
        {
            if(tftTimer > TFT_REFRESH)
            {
                tftTimer = 0;
                
                tft.fillScreen(Black);
                displayList();
                tft.updateScreenAsync();
            }
            readCoreEnc();
            readEncoder();

            // necesitamos algo para hacer las funciones de los encoder y poder salir...
            
            if(anyButtonPressed() == true)
            {
                printMsg("EXIT CV CALIBRATION?", true, false, DIALOG_TEST);
                if(waitYesNo()) 
                {
                    testPhase[CV_OUT_CALIBRATION_TEST] = true;
                    break;
                }
                else
                {
                    // printMsg() deja messageOn == YES_NO_MESSAGE, y processUI()
                    // ignora los encoders mientras tanto: hay que devolverlo a NO_MESSAGE
                    // para que la calibración vuelva a responder.
                    tft.setFont(Arial_10);
                    messageOn = NO_MESSAGE;
                }
            }
        }
    }

    // añadir calibrado de las entradas
    printMsg("DISCONNECT ANY CABLE FROM CV INPUTS", true, false, DIALOG_TEST);
    if(waitYesNo())
    {
        // media de 10 ms de tomas de cada entrada (unas 200 a 20 kHz)
        cvAdcSettle(10);

        for(int i = 0; i < 6; i++)
        {
            cvInOffset[i] = cvMemory[i] - 170000;
            #ifdef ARK_DEBUG
            Serial.print(cvInOffset[i]);
            Serial.print(", ");
            #endif
        }

        testPhase[CV_IN_OFFSET_TEST] = true;
    }

    tft.setFont(Arial_11_Bold);
    printMsg("CONNECT ANY CV OUT TO ANY CV IN", true, false, DIALOG_TEST);
    if(waitYesNo())
    {
        tft.fillScreen(Black);
        tft.setFont(Arial_10);
        selMenu = CV_OUT_CALIBRATION;
        note = 12;
        seq.note[0] = 12;
        seq.note[1] = 24;
        seq.note[2] = 36;
        seq.note[3] = 48;
        seq.note[4] = 84;
        seq.note[5] = 108;
        seq.note[6] = 132;
        seq.note[7] = 156;
        for(int i = 0; i < 8; i++)
        {
            seq.playSynth(i, true);
        }

        while(1)
        {
            // entradas CV: media de lo que haya entrado desde la vuelta anterior
            cvAdcUpdate();

            if(tftTimer > TFT_REFRESH)
            {
                tftTimer = 0;
                tft.fillScreen(Black);
                printCal();
                tft.updateScreenAsync();
            }

            if(anyButtonPressed(false) == true)
            {
                printMsg("EXIT?", true, false, DIALOG_TEST);
                if(waitYesNo()) break;
            }
        }
    }

    // añadir salvar eeprom
    if(testPhase[CV_OUT_CALIBRATION_TEST] == true || testPhase[CV_IN_OFFSET_TEST] == true)
    {
        printMsg("SAVE EEPROM?", true, false, DIALOG_TEST);
        if(waitYesNo() == true)
        saveEeprom();
    }

    messageOn = NO_MESSAGE;
    initSeqData();

    setMenu(PROJECT_MENU);
}
