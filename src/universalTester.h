#pragma once

FLASHMEM void sendTesterMsg(int8_t type_, int8_t val_)
{
    serialMsg serData_;
    serData_.type = type_;
    serData_.val = val_;
    serData_.check = type_ + val_;
    userial.write((byte*)&serData_, sizeof(serData_));
}

FLASHMEM void universalTester()
{
    // con el control en Serial8 lo incluimos en el test: avisamos al tester con val = 1
    const bool hasController = (controlConnect == CONTROL_SERIAL_UNIVERSAL_TESTER_USB);
    sendTesterMsg(ENTER_AUTO_CALIBRATION, hasController);

    serialMsg serData_;
    uint8_t num = 0;
    bool tempBool = false;


    // inicio del test remoto:
    tft.fillScreen(Black);
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.setCursor(80, 60, true);
    tft.print("Universal Tester");
    tft.waitUpdateAsyncComplete();
    tft.updateScreenAsync();

    // poner todos los leds del core en rojo
    coreLeds = 0;
    bitSet(coreLeds, BUTT_PLAY_R);
    bitSet(coreLeds, BUTT_TEMPO_R);
    bitSet(coreLeds, BUTT_PROJECT_R);
    bitSet(coreLeds, BUTT_GLOBAL_R);
    bitSet(coreLeds, BUTT_SCENE_R);
    bitSet(coreLeds, BUTT_TRACK_R);
    bitSet(coreLeds, BUTT_MOD_R);
    bitSet(coreLeds, BUTT_LFO_R);
    bitSet(coreLeds, BUTT_PREV_R);
    bitSet(coreLeds, BUTT_NEXT_R);
    bitSet(coreLeds, BUTT_DEVICE_R);
    bitSet(coreLeds, BUTT_MIXER_R);
    writeCoreLeds();

    // y los del controller también en rojo
    if(hasController)
    {
        for(int8_t i = BUTT_SHIFT; i <= BUTT_GRID_16; i++)
        {
            writeControllerLed(i, ROJO);
        }
    }

    initSeqData();
    prepareCalOut();

    int volts[8] = {0, 0, 0, 0, 0, 0, 0, 0};

    char buffer[40];
    while(1)
    {
        myusb.Task();

        if ((unsigned int)userial.available() >= sizeof(serialMsg)) 
        {
            userial.readBytes((byte*)&serData_, sizeof(serData_));
            int8_t chk = serData_.type + serData_.val;
            if(serData_.check == chk)
            {
                switch(serData_.type)
                {
                    case SET_VOLTAGE_CVOUT_1 ...SET_VOLTAGE_CVOUT_8:
                        num = serData_.type - SET_VOLTAGE_CVOUT_1;
                        volts[num] = serData_.val;
                        seq.note[num] = 60 + (volts[num] * 12);
                        seq.playSynth(num, true);
                        
                        sendTesterMsg(serData_.type, 0);
                        sprintf(buffer, "Out %d -> %d Volts", num + 1, serData_.val);
                        printMsg(buffer, false);
                        break;

                    case SET_CALIB_0V_OUT_1 ...SET_CALIB_0V_OUT_8:
                        num = serData_.type - SET_CALIB_0V_OUT_1;
                        calibZero[num] -= serData_.val;
                        seq.note[num] = 60 + (volts[num] * 12);
                        seq.playSynth(num, true);

                        sprintf(buffer, "Out %d -> 0V Calib. %d points", num + 1, serData_.val);
                        printMsg(buffer, false);
                        
                        break;

                    case SET_CALIB_5V_OUT_1 ...SET_CALIB_5V_OUT_8:
                        num = serData_.type - SET_CALIB_5V_OUT_1;
                        calibPlusFive[num] -= serData_.val;
                        seq.note[num] = 60 + (volts[num] * 12);
                        seq.playSynth(num, true);

                        sprintf(buffer, "Out %d -> 5V Calib. %d points", num + 1, serData_.val);
                        printMsg(buffer, false);
                        break;

                    case SET_GATE_ON:
                        bitSet(triggOut, serData_.val);
                        writeTrigg();

                        sprintf(buffer, "Gate %d ON", num + 1, serData_.val + 1);
                        printMsg(buffer, false);
                        break;

                    case SET_GATE_OFF:
                        bitClear64(triggOut, serData_.val);
                        writeTrigg();

                        sprintf(buffer, "Gate %d OFF", serData_.val + 1);
                        printMsg(buffer, false);
                        break;

                    case MIDI_TRS_TEST:
                        MIDI.sendNoteOn(serData_.val, 100, 1); // note, velocity, midi channel

                        sprintf(buffer, "MIDI TRS -> Send noteON");
                        printMsg(buffer, false);
                        break;

                    case CLOCK_TEST:
                        tempBool = (serData_.val == 1);
                        digitalWriteFast(clockOutput, tempBool);

                        sprintf(buffer, "Clock Out");
                        printMsg(buffer, false);
                        break;

                    case RESET_TEST:
                        tempBool = (serData_.val == 1);
                        digitalWriteFast(resetOutput, tempBool);

                        sprintf(buffer, "Reset Out");
                        printMsg(buffer, false);
                        break;

                    case CALIBRATE_CV_INPUTS:
                        for(int i = 0; i < 6; i++)
                        {
                            cvInOffset[i] = cvMemory[i] - 170000;
                        }

                        sprintf(buffer, "Calibrate CV Inputs");
                        printMsg(buffer, false);
                        break;

                    case REQUEST_READ_CV_IN_A ...REQUEST_READ_CV_IN_F:
                        num = serData_.type - REQUEST_READ_CV_IN_A;
                        // esta funcion no manda decimales porque es int8_t :-(
                        sendTesterMsg(serData_.type, cvVoct[num] / 12);

                        sprintf(buffer, "CV In %d read", num + 1);
                        printMsg(buffer, false);
                        break;

                    case SAVE_EEPROM:
                        saveEeprom();
                        initSeqData();
                        setMenu(PROJECT_MENU);
                        controlNeedsUpdate = true; // repintar los leds del controller

                        printMsg("Save EEPROM & Exit");
                        messageOn = NO_MESSAGE;
                        return;
                        break;
                    
                    case RESET_OUT_CALIB_SETTINGS:
                        for(int i = 0; i < 8; i++)
                        {
                            calibZero[i] = 0;
                            calibPlusFive[i] = -17000;
                        }
                        break;
                    case TEST_MICRO_SD:
                        if(utilSdCardTest() == true)
                        sendTesterMsg(serData_.type, true);
                        else
                        sendTesterMsg(serData_.type, false);
                        break;

                    case CHECK_SAMPLES:
                        // mostrar samples en la microSD o algo azín!
                    {
                        int totalSamples = 0;
                        for(int i = 0; i < MAX_SAMPLE_BANKS; i++)
                        {
                            totalSamples += maxWav[i]; 
                        }
                        sendTesterMsg(serData_.type, totalSamples - 127);
                        sprintf(buffer, "Samples on SD: %d", totalSamples);
                        printMsg(buffer, false);
                    }
                        break;
                    
                }
            }
        }  

        // botones y encoders del controller: se reenvían tal cual al tester
        if(hasController && (unsigned int)Serial8.available() >= sizeof(serialMsg))
        {
            Serial8.readBytes((byte*)&serData_, sizeof(serData_));
            int8_t chk = serData_.type + serData_.val;
            if(serData_.check == chk && serData_.type >= BUTT_SHIFT && serData_.type <= ENC_CHANCE)
            {
                sendTesterMsg(serData_.type, serData_.val);
                // poner en verde el boton pulsado
                if(serData_.type <= BUTT_GRID_16 && serData_.val == BUTT_PRESS)
                writeControllerLed(serData_.type, VERDE);
            }
        }

        // lectura midi trs
        if(MIDI.read())
        {
            if(MIDI.getType() == midi::NoteOn)
            sendTesterMsg(MIDI_TRS_TEST, MIDI.getData1());
        }

        // lectura encoders:
        readCoreEnc();
        for (int i = 0; i < 4; i++)
        {
            // Leer el estado actual usando digitalReadFast para mayor velocidad
            uint8_t currentState = (bitRead(encCoreRef, i * 2)  << 1) | (bitRead(encCoreRef, (i * 2) + 1));
            // Calcular el índice para la tabla de transición
            uint8_t tableIndex = (encoderPrevState[i] << 2) | currentState;
            // Actualizar el contador según la tabla de transición
            encoderCount[i] += ENCODER_STATES[tableIndex];       
            // Actualizar el estado previo
            encoderPrevState[i] = currentState;

            if(abs(encoderCount[i] - lastEncoderCount[i]) > 3)
            {
                if(encoderCount[i] > lastEncoderCount[i])
                {
                    sendTesterMsg(ENC_SELECT - i, ENC_PLUS); 
                    lastEncoderCount[i] += 4;
                }
                else if(encoderCount[i] < lastEncoderCount[i])
                {
                    sendTesterMsg(ENC_SELECT - i, ENC_MINUS); 
                    lastEncoderCount[i] -= 4;
                }
            }
        }
    
        // lectura clock y reset
        // manda mensaje si cambia el estado
        tempBool = !digitalRead(clockInput);
        if(clockInRef != tempBool) 
        {
            clockInRef = tempBool;
            sendTesterMsg(CLOCK_TEST, clockInRef);
        }
        tempBool = !digitalRead(resetInput);
        if(resetInRef != tempBool) 
        {
            resetInRef = tempBool;
            sendTesterMsg(RESET_TEST, resetInRef);
        }

        // funcion para leer botones del core:
        buttonId ++;
        if(buttonId > MAX_BUTTONS) 
        {
            buttonId = BUTT_TEMPO;
            readCoreButt();
        }

        if(buttonTimer[buttonId] > DEBOUNCE_LIMIT) // solo leemos si ha pasado un ratico
        {
            const bool readState_ = bitRead(coreButtons, buttonId - BUTT_TEMPO);

            if(buttonRef[buttonId] != readState_)
            {
                buttonRef[buttonId] = readState_;
                buttonTimer[buttonId] = 0;
                // si quieres podemos hacer que solamente procese el 'press' y no el release...
                int8_t val = 1 - (2 * (readState_ == false));
                // poner en verde el boton pulsado
                if(readState_ == true) // press
                {
                    switch(buttonId)
                    {
                        case BUTT_PLAY:    bitClear(coreLeds, BUTT_PLAY_R);    bitSet(coreLeds, BUTT_PLAY_G); break;
                        case BUTT_TEMPO:   bitClear(coreLeds, BUTT_TEMPO_R);   bitSet(coreLeds, BUTT_TEMPO_G); break;
                        case BUTT_PROJECT: bitClear(coreLeds, BUTT_PROJECT_R); bitSet(coreLeds, BUTT_PROJECT_G); break;
                        case BUTT_GLOBAL:  bitClear(coreLeds, BUTT_GLOBAL_R);  bitSet(coreLeds, BUTT_GLOBAL_G); break;
                        case BUTT_SCENE:   bitClear(coreLeds, BUTT_SCENE_R);   bitSet(coreLeds, BUTT_SCENE_G); break;
                        case BUTT_TRACK:   bitClear(coreLeds, BUTT_TRACK_R);   bitSet(coreLeds, BUTT_TRACK_G); break;
                        case BUTT_MOD:     bitClear(coreLeds, BUTT_MOD_R);     bitSet(coreLeds, BUTT_MOD_G); break;
                        case BUTT_LFO:     bitClear(coreLeds, BUTT_LFO_R);     bitSet(coreLeds, BUTT_LFO_G); break;
                        case BUTT_PREV:    bitClear(coreLeds, BUTT_PREV_R);    bitSet(coreLeds, BUTT_PREV_G); break;
                        case BUTT_NEXT:    bitClear(coreLeds, BUTT_NEXT_R);    bitSet(coreLeds, BUTT_NEXT_G); break;
                        case BUTT_DEVICE:  bitClear(coreLeds, BUTT_DEVICE_R);  bitSet(coreLeds, BUTT_DEVICE_G); break;
                        case BUTT_MIXER:   bitClear(coreLeds, BUTT_MIXER_R);   bitSet(coreLeds, BUTT_MIXER_G); break;
                    }
                    writeCoreLeds();
                }
                sendTesterMsg(buttonId, val);
            }
        }

        // entradas CV: media de lo que haya entrado desde la vuelta anterior
        cvAdcUpdate();

    }
}