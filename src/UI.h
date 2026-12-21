#ifndef UI_H
#define UI_H 1


// en principio lo dejamos solo con este x si la clase se encarga de lo demas...
uint8_t lastMenu;
uint8_t selPage = 0;

// compresor del master track (DEVICE_MENU con masterSelect): 2 páginas de 4 encoders.
// Un hueco vacío lleva nombre nullptr (menuId 0, no se usa)
const uint8_t COMP_PAGES = 2;
const char* const compParamNames[COMP_PAGES][4] = {
    {"THRESHOLD", "RATIO", "ATTACK", "RELEASE"},
    {"MAKE UP", "SIDECHAIN", "MIX", "SC HP"},
};
const uint8_t compMenuIds[COMP_PAGES][4] = {
    {COMP_THRESHOLD, COMP_RATIO, COMP_ATTACK, COMP_DECAY},
    {COMP_MAKEUP, COMP_SC, COMP_MIX, COMP_SC_HP},
};
uint8_t selSlot; // para el cargado de samples, samplePollManager
uint8_t octaveOffset = 4; // boton de oactava para rec y keypad
// lo que hizo cada tecla del grid al pulsarla: el release lo deshace con estos datos,
// esté donde esté la UI al soltar (otro menú, otro track, otro banco o con SHIFT)
struct GridKey
{
    uint8_t menu;   // selMenuController al pulsar (DUMB_MENU si se pulsó con SHIFT: el release no hace nada)
    uint8_t track;  // selTrack al pulsar
    uint8_t step;   // step seleccionado (menús de steps, lo guarda stepSelect)
    uint8_t note;   // nota tocada (ISO)
};
GridKey gridKey[16];
// estas variables qui nos ahorran tener que estar llamando a la clase seq
// y hacer publicas sus variables
uint8_t selLayer;  // note, velocity, length -> val, probability y range

enum selLayer
{
    VAL_LAYER,
    PROB_LAYER,
    RANGE_LAYER
};

// La salida exige una pulsación nueva: el encoder con el que se entró aún puede estar pulsado
static bool computerLinkExitArmed = false;

RELATED_TO(COMPUTER_LINK)
// Para pantalla y LEDs: 0 = apagado, 1 = step del usuario, 2 = solo lo pone el euclidiano.
// Sonando y con modulación, el ritmo que se está tocando; si no, el euclidiano tal como está ajustado.
FLASHMEM uint64_t euclShownMask(uint8_t p, uint8_t t)
{
    if(seq.playIng && p == seq.actPatt[t] && seq.euclModulated(t)) return seq.euclMask[t];
    return euclPattern(pat[p].trk[t].euclDens - 1, pat[p].trk[t].euclRot, pat[p].trk[t].size);
}

FLASHMEM uint8_t stepShow(uint8_t p, uint8_t t, uint8_t s)
{
    if(bitRead(pat[p].trk[t].step[s].nChance, STEP_ON_BIT)) return 1;
    if(!euclMaskMode() || t >= MAX_TRACKS || pat[p].trk[t].euclDens == 0) return 0;
    if(seq.euclErased(p, t, s)) return 0; // golpe del euclidiano borrado
    return bitRead(euclShownMask(p, t), s) ? 2 : 0;
}

// Step pulsado con el euclidiano activo, sobre un golpe del euclidiano:
// si suena se apaga (se marca como borrado y se apaga el del usuario); si estaba borrado,
// se enciende como step del usuario.
// Devuelve false si no es un golpe del euclidiano: entonces se edita el step del usuario como siempre.
FLASHMEM bool euclStepPress(uint8_t p, uint8_t t, uint8_t s)
{
    if(!euclMaskMode() || t >= MAX_TRACKS || pat[p].trk[t].euclDens == 0) return false;
    if(bitRead(seq.euclClearPending[p], t)) seq.clearEuclErased(p, t); // recálculo pendiente de limpiar
    tukraStep& st = pat[p].trk[t].step[s];
    if(!bitRead(euclShownMask(p, t), s))
    {
        bitClear(st.dot, STEP_ERASED_BIT);
        return false;
    }
    if(bitRead(st.dot, STEP_ERASED_BIT))
    {
        bitClear(st.dot, STEP_ERASED_BIT);
        bitSet(st.nChance, STEP_ON_BIT);
        if((st.dot & DOT_GRID_MASK) == 0) st.dot |= 1;
        bitSet(pattContent[p], t);
    }
    else
    {
        bitSet(st.dot, STEP_ERASED_BIT);
        bitClear(st.nChance, STEP_ON_BIT);
        if((st.dot & DOT_GRID_MASK) == 1) st.dot &= ~DOT_GRID_MASK;
    }
    return true;
}

// PROJECT CONFIG > Euclidean: cambia el modo del proyecto y convierte los patrones que usan el euclidiano
// (con sus valores guardados, sin modulación):
//   a máscara: los golpes del euclidiano salen del patrón; los que habías borrado quedan marcados (bit 7 de dot)
//   a escrito: los golpes del euclidiano (salvo los borrados) se escriben en el patrón y se quitan las marcas
// Un step del usuario que coincide con un golpe del euclidiano no se puede distinguir: pasa a ser del euclidiano.
FLASHMEM void setEuclMaskMode(bool on)
{
    if(on == (bool)euclMaskMode()) return;
    seq.flushEuclErased();
    for(int p = 0; p < MAX_PATTERNS; p++)
    {
        for(int t = 0; t < MAX_TRACKS; t++)
        {
            tukraTrack& trk = pat[p].trk[t];
            if(trk.euclDens == 0) continue;
            const uint64_t mask = euclPattern(trk.euclDens - 1, trk.euclRot, trk.size);
            for(int s = 0; s <= trk.size; s++)
            {
                tukraStep& st = trk.step[s];
                const bool hit = bitRead(mask, s);
                if(on)
                {
                    if(hit && bitRead(st.nChance, STEP_ON_BIT)) bitClear(st.nChance, STEP_ON_BIT);
                    else if(hit) bitSet(st.dot, STEP_ERASED_BIT);
                }
                else
                {
                    if(hit && !bitRead(st.dot, STEP_ERASED_BIT))
                    {
                        bitSet(st.nChance, STEP_ON_BIT);
                        if((st.dot & DOT_GRID_MASK) == 0) st.dot |= 1;
                    }
                    bitClear(st.dot, STEP_ERASED_BIT);
                }
            }
        }
    }
    bitWrite(prj.fv, EUCL_MASK_BIT, on);
    memset(seq.euclKey, 0xFF, sizeof(seq.euclKey)); // máscaras por calcular
    for(int t = 0; t < MAX_TRACKS; t++) getTrackContent(t);
}

FLASHMEM
void computerLink() {
    computerLinkExitArmed = false;
    // el loop se queda parado mientras dura: sin stop el reloj se pondría al día de golpe al salir,
    // las notas quedarían colgadas y los SD players se quedarían sin datos a mitad de un sample
    if(seq.playIng) seq.stop();
    FileManager::enterFileManagerMode(
    []() { printMsg("Computer link", false); },  // onEnter
    []() { updateSamples(); },                    // onExit
    []() -> bool {                                // exitCheck
        // Tu lógica aquí, retorna true para salir
        readCoreButt();
        // EXIT está a la derecha de la pantalla: lo confirman los dos encoders de la derecha
        const bool pressed = bitRead(coreButtons, ENC_VALUE - BUTT_TEMPO) || bitRead(coreButtons, ENC_CORE_4 - BUTT_TEMPO);
        if(!pressed) computerLinkExitArmed = true;
        return(computerLinkExitArmed && pressed);
        // o: return (digitalRead(BTN_A) == LOW && digitalRead(BTN_B) == LOW);
        // o: return backButtonPressed();
        }
    );

}

// Las webs de samples, files y wavetables mandan HELLO al conectar: si llega con el Ark en marcha, se va a la
// línea de Computer Link y se entra, como desde el menú. Sonando, la web pregunta antes si se para: el Ark le
// contesta ARK_FM_PLAYING y, si le dicen que sí, la web manda LINK.
// Lo llama el loop cada BLINK_TIME_MAX ms si hay algo en el serie del USB.
FLASHMEM void computerLinkRequest()
{
    // con una pregunta o un aviso que espera respuesta no se lee: lo que ha llegado espera en el buffer
    if(messageOn == YES_NO_MESSAGE || messageOn == BACKUP_MESSAGE || messageOn == ALERT_MESSAGE) return;
    static const char hello[] PROGMEM = "HELLO";
    static const char link[] PROGMEM = "LINK";
    uint8_t h = 0, l = 0;
    bool asked = false, confirmed = false;
    while(Serial.available()) // se vacía entero: lo demás no lo entiende nadie fuera de Computer Link
    {
        const char c = Serial.read();
        if(c == hello[h]) { if(++h == sizeof(hello) - 1) { asked = true; h = 0; } }
        else h = (c == hello[0]);
        if(c == link[l]) { if(++l == sizeof(link) - 1) { confirmed = true; l = 0; } }
        else l = (c == link[0]);
    }
    if(!asked && !confirmed) return;
    if(seq.playIng && !confirmed)
    {
        Serial.println("ARK_FM_PLAYING");
        return;
    }
    setMenu(COMPUTER_LINK, false);
    computerLink(); // para el secuenciador si está sonando
    displayNeedsUpdate = true;
}

// valor real de un parámetro de device (p 0-7), fx (8-11) o mixer (12-15), para pintarlo;
// si aún no se ha mandado nada desde que se creó el device, el que tendría
inline uint8_t liveValue(uint8_t t, uint8_t p)
{
    const uint8_t v = liveParam[t][p];
    return v != NO_LIVE_VALUE ? v : seq.calcMod(t, DEV_1_PARAM + p, trkScn[t][p]);
}

// FLASHMEM
void applyMixerParams(uint8_t track, bool onlyIfChanged)
{
    // se supone que esta funcion no se procesa si el device es IS_CV
    // valores finales del mixer, se apuntan en liveParam[track][12-15]
    uint8_t* live = liveParam[track] + 12;
    const uint8_t vol_ = seq.calcMod(track, MIXER_VOL_PARAM, trkScn[track][TRKSCN_MIX_VOL]);
    const uint8_t pan_ = seq.calcMod(track, MIXER_PAN_PARAM, trkScn[track][TRKSCN_MIX_PAN]);
    const uint8_t send1_ = seq.calcMod(track, MIXER_SEND1_PARAM, trkScn[track][TRKSCN_MIX_FX1]);
    const uint8_t send2_ = seq.calcMod(track, MIXER_SEND2_PARAM, trkScn[track][TRKSCN_MIX_FX2]);
    // CONT: si no ha cambiado nada no hace falta aplicarlo
    if(onlyIfChanged && live[0] == vol_ && live[1] == pan_ && live[2] == send1_ && live[3] == send2_) return;
    live[0] = vol_;
    live[1] = pan_;
    live[2] = send1_;
    live[3] = send2_;

    uint8_t val1;
    if(stereo[track] == false)
    {
        // mixer params - vol
        val1 = vol_;
        float vol = volumeTable[val1] * gainTable[chan[track].gain];
        if(chan[track].deviceOut == 0 || chan[track].deviceOut == 9)
        {
            // en SUB: a su bus (3), también si SUB va al MIX (el mixer lo suma tras el compresor); el otro, a 0
            const uint8_t bus = chan[track].deviceOut == 9 ? 3 : 0;
            masterMixer.setGain(track, bus, vol);
            masterMixer.setGain(track, 3 - bus, 0.0f);
        }
        else vca[chan[track].deviceOut - 1].gain(vol);
        
        // pan
        val1 = pan_;
        float val2 = ((val1 * 2) - 126) / 126.0;
        masterMixer.pan(track, val2);                     
        // reverb send
        val1 = send1_;
        val2 = vol * volumeTable[val1];
        masterMixer.setGain(track, 1, val2);
        // delay send
        val1 = send2_;
        val2 = vol * volumeTable[val1];
        masterMixer.setGain(track, 2, val2);
    }
    else
    {
        // volume
        val1 = vol_;
        float volL = volumeTable[val1] * gainTable[chan[track].gain];;
        float volR = volumeTable[val1] * gainTable[chan[track].gain];;

        // pan
        val1 = pan_;
        float pan = (val1 - 63) / 63.0f; // ((val1 * 2) - 126) / 126.0f;
        if(pan < 0.0f)
        volR *= (1.0f + pan);
        else if(pan > 0.0f)
        volL *= (1.0f - pan);

        if(chan[track].deviceOut == 0 || chan[track].deviceOut == 9)
        {
            // en SUB: a su bus (3), también si SUB va al MIX (el mixer lo suma tras el compresor); el otro, a 0
            const uint8_t bus = chan[track].deviceOut == 9 ? 3 : 0;
            masterMixer.setGain(track, bus, volL);
            masterMixer.setGain(track + 20, bus, volR);
            masterMixer.setGain(track, 3 - bus, 0.0f);
            masterMixer.setGain(track + 20, 3 - bus, 0.0f);
        }
        else // salida independiente
        {
            vca[chan[track].deviceOut - 1].gain(volL);
            if(chan[track].deviceOut < 8 && prj.trackOuts[chan[track].deviceOut] == track + 1 + MAX_TRACKS)
            vca[chan[track].deviceOut].gain(volR);
        }

        // reverb send
        val1 = send1_;
        float send = volumeTable[val1]; //val1 / 127.0f; 
        masterMixer.setGain(track, 1, volL * send);
        masterMixer.setGain(track + 20, 1, volR * send);
        
        // delay send
        val1 = send2_;
        send = volumeTable[val1]; // val1 / 127.0f;
        masterMixer.setGain(track, 2, volL * send);
        masterMixer.setGain(track + 20, 2, volR * send);
    }
}

// devices IS_RAW (RAW OSC, COMPLEX): suenan sin notas, así que el mute corta su salida
// (mute__, con el slew de su AudioAmplifier). Con fill suenan, como los demás synths, y también mientras se toca
// en vivo en su pista (record(): ISO_MODE, MIDI), como los synths normales, que en mute suenan al tocar en vivo.
// Solo se llama cuando cambia algo de eso: recalcMute() (mute, solo, cargar proyecto), el fill en la UI,
// mover pistas, cargar un device y record()
void updateRawMute(uint8_t t)
{
    if(!(deviceInfo[t] & IS_RAW)) return;
    const bool silent = bitRead(seq.mute, t) == true && seq.fill[t] == false && bitRead(rawLiveHeld, t) == false;
    if(silent == bitRead(rawMuted, t)) return;
    waves[t]->setParam(SynthVoice::param_::mute__, silent);
    bitWrite(rawMuted, t, silent);
}

// esta función debería estar en audio elements...
void continuousMod()
{
    // uint8_t params;
    uint8_t val;
    for(int t = 0; t < MAX_TRACKS; t++)
    {
        if(!(deviceInfo[t] & IS_DEVICE)) continue;
        // esto tb ajustarlo para el master mod flag ...
        // params = waves[t]->getConstModParams();
        // if(params == 0) continue;
        if(chan[t].mod.contModControl == 0) continue;
        for(int p = 0; p < 16; p++)
        {
            // aqui mejor si creamos unos marcadores
            // que se actualizan al cargar el propyecto y
            // cuando ajustamos algo de MOD
            // if(bitRead(params, p) == true
            if(bitRead(chan[t].mod.contModControl, p) == true
            && chan[t].mod.p[DEV_1_PARAM + p].source != NO_MODSOURCE    
            && chan[t].mod.p[DEV_1_PARAM + p].amount != 0)
            {
                if(p < 8) // devices
                {
                    val = seq.calcMod(t, DEV_1_PARAM + p, trkScn[t][p]);
                    if(val != liveParam[t][p]) sendParam(t, p, val);
                }
                else if(p < 12 && (fxInfo[t] & IS_DEVICE)) // devFx
                {
                    val = seq.calcMod(t, DEV_1_PARAM + p, trkScn[t][p]);
                    if(val != liveParam[t][p]) sendParam(t, p, val);
                }
                else if(p >= 12) // mixer:
                {
                    if(!(deviceInfo[t] & IS_CV))
                    applyMixerParams(t, true);
                    // como el mixer se procesa de una vez avanzamos...
                    break;
                }
            }
        }        
    }
}

// función para pintar la barra  de un parámetro en base a un menu
// thin: barra fina de 7 px como la de los devices; y sigue siendo el inicio de la barra gruesa
FLASHMEM void drawBarFromMenu(uint8_t menuId, uint16_t x, uint16_t y, bool thin = false)
{
    // cambiamod int para tempo:
    int16_t val = 0;
    uint8_t param = NO_PARAM;
    int16_t maxVal_ = 127;
    uint16_t color = Green;
    uint8_t mode = 0;
    switch (menuId)
    {
        // ojo!! para comp maxVal es 250!!
        case COMP_THRESHOLD:
            val = 250 - prj.compThreshold;
            maxVal_ = 250;
            break;
        case COMP_RATIO:
            val = prj.compRatio;
            maxVal_ = 250;
            break;
        case COMP_ATTACK:
            val = prj.compAtack;
            maxVal_ = 250;
            break;
        case COMP_DECAY:
            val = prj.compDecay;
            maxVal_ = 250;
            break;
        case COMP_MIX:
            val = compMix();
            maxVal_ = 100;
            break;
        case COMP_SC:
            val = compSc();
            maxVal_ = COMP_SC_SUB;
            break;
        case COMP_SC_HP:
            val = compScHp();
            maxVal_ = COMP_SC_HP_MAX;
            break;
        case COMP_MAKEUP:
            val = compMakeup();
            maxVal_ = COMP_MAKEUP_MAX;
            break;
        case LIMITER_GAIN:
            val = prj.limiterGain;
            maxVal_ = 250;
            break;
        case LFO_TO_NOTE:
            val = pat[selPatt].trk[selTrack].arp.lfoToNote;
            maxVal_ = 100;
            break;
        case LFO_TO_NOTE_INTERVAL:
            val = pat[selPatt].trk[selTrack].arp.minSemitones;
            maxVal_ = 12;
            break;
        case LFO_TO_VELOCITY:
            val = pat[selPatt].trk[selTrack].arp.lfoToVelocity;
            maxVal_ = 100;
            break;
        case LFO_TO_LENGTH:
            val = pat[selPatt].trk[selTrack].arp.lfoToLength;
            maxVal_ = 100;
            break;
        case LFO_ARP_MODE:
            val = pat[selPatt].trk[selTrack].arp.lfoMode;
            maxVal_ = 1;
            break;
        case REVERB_TIME ...DELAY_LP:
        {
            param = menuId - REVERB_TIME + REVERB_TIME_PL;
            const uint8_t fxp = menuId - REVERB_TIME;
            val = prj.fxParams[fxp]; 
            maxVal_ = maxVal[param];
        }
            break;
        case LFO_FREQUENCY ...LFO_PHASE:
            param = menuId - LFO_FREQUENCY + LFO_FREQUENCY_PARAM;
            val = trkScn[selTrack][parTrkScn[param]];
            if(bitRead(trkScnLaned[selTrack], parTrkScn[param]) == true)
                color = Cyan;

            maxVal_ = maxVal[param];
            // esto no se aplica si hay plocks
            if(param == LFO_FREQUENCY_PARAM) val = maxVal_ - val;
            break;
        case LFO_RANGE:
        case LFO_RESET:
            param = menuId - LFO_RANGE + LFO_RANGE_PARAM;
            val = trkScn[selTrack][parTrkScn[param]];
            if(bitRead(trkScnLaned[selTrack], parTrkScn[param]) == true)
                color = Cyan;

            maxVal_ = maxVal[param];
            break;
        case PROJECT_TEMPO:
            val = tempo - 10;
            maxVal_ = 290;
            param = PROJECT_TEMPO_PARAM;
            if(tempo != prj.tempo) color = Cyan;
            break;
        case TAP_TEMPO:
            val = constrain(seq.tapCounter, 0, 4);
            maxVal_ = 4;
            break;
        case SHUFFLE_AMOUNT:
            param = SHUFFLE_AMOUNT_PARAM;
            val = shuffleAmount;
            if(shuffleAmount != prj.swingAmount)
                color = Cyan;
            maxVal_ = 100;
            break;
        case TEMPO_X:
        {
            // barra relativa: el centro es el tempo sin half/double y cada lado se llena
            // en los pasos que caben (1 a 4, por eso 120: divisible entre todos)
            int8_t steps, down, up;
            seq.tempoXRange(steps, down, up);
            maxVal_ = 120;
            if(steps < 0) val = 60 + (steps * 60) / down;
            else if(steps > 0) val = 60 + (steps * 60) / up;
            else val = 60;
            mode = 1;
        }
            break;
    }

    if(param != NO_PARAM && (selectedSteps != 0 || apply2All == true))
    {
        const uint8_t newVal = plockValue(param);
        if(newVal != USE_STORED_VALUE)
        {
            val = newVal;
            color = Cyan;
            if(param == LFO_FREQUENCY_PARAM) val = maxVal_ - val;
        }
    }

    
    if(maxVal_ == 10 || maxVal_ == 126) mode = 1;
    if(thin) drawParamLine(x == 0 ? 3 : x + 2, y + 4, 70, val, maxVal_, color, mode, false, 0);
    else drawParamBar(x, y, 75, 13, val, maxVal_, color, mode);
}

bool blink;
elapsedMillis blinkTimer;
uint32_t BLINK_TIME_MAX = 300;
/*
structure of some of the variables within patterns:
// step level
pat[actPatt].track[actTrack].step[actStep].note = 64;
// track level
pat[actPatt].track[actTrack].size = 16;
// patern level
pat[actPatt].masterReset = true;
// project level:
prj.tempo = 120.0f;
*/

enum bank
{
    BANK_A,
    BANK_B,
    BANK_C,
    BANK_D
};


uint8_t buttonId = BUTT_GLOBAL; // para la lectura de botones, uno por ciclo
elapsedMillis buttonTimer[MAX_BUTTONS + 1];
elapsedMillis encoderTimer[8];  // Timer para aceleración de cada encoder
const uint32_t LONG_PRESS = 200; // 150; // 80; // 200; // límite de milisegundos para longPress

// Función para obtener el ID del elemento seleccionado actualmente
FLASHMEM uint16_t getCurrentId(MenuSystem& menu1) {
    MenuItem* currentItem = menu1.getCurrentItem();
    if (currentItem != nullptr) {
        return currentItem->id;
    }
    // Si no hay un elemento seleccionado, devolver el ID del menú actual
    return menu1.getCurrentMenu()->id;
}

bool hasCopied = false; // copy() solo guarda referencias: sin ellas no hay nada que pegar

// pantallas donde se puede pegar; con DEVICE pulsado se copia y pega el device
FLASHMEM static bool pasteAvailable(uint8_t menu_)
{
    if(buttonRef[BUTT_DEVICE] == true) return true;
    switch(menu_)
    {
        case PART_SELECT_MENU:
        case PART_SELECT_MENU_NO_EDIT:
        case PATTERN_SELECT_MENU:
        case TRACK_MENU:
        case STEP_ON:
        case SLIDE_ON:
        case ROLL_ON:
        case SCENE_MENU ...LINK_SCENE_TO_PATTERN:
        case CHORDS_TRACK:
            return true;
        default:
            return false;
    }
}

FLASHMEM void copy()
{
    if(!pasteAvailable(selMenuController))
    {
        printMsg("Can't Copy here", false);
        return;
    }
    hasCopied = true;
    copyChannel = selTrack; 
    copyPattern = seq.actPatt[selTrack];
    if(seq.nextPatt[selTrack] != copyPattern) copyPattern = seq.nextPatt[selTrack]; 
    copyPart = prj.actPart;
    if(seq.nextPart != copyPart) copyPart = seq.nextPart; 
    copyTrack = selTrack;
    copyStep = selStep;
    copyScene = selScene;
    copySelectedSteps = selectedSteps;
    if(uiSelect <= 63) copySlot = uiSelect; // for part edit
    else copySlot = 0;
    shiftMsg(BUTT_BANK_A);
}


FLASHMEM
void paste(uint8_t selMenu_)
{
    char buffer[72] = "";

    // en la pista master, selTrack sigue en 0: no tocar la pista 1 sin que se vea
    const bool stepOnMaster = masterSelect == true && buttonRef[BUTT_DEVICE] == false
        && (selMenu_ == STEP_ON || selMenu_ == SLIDE_ON || selMenu_ == ROLL_ON);
    if(!pasteAvailable(selMenu_) || stepOnMaster)
    {
        printMsg("Can't Paste here", false);
        return;
    }
    if(!hasCopied)
    {
        printMsg("Nothing to Paste", false);
        return;
    }

    if(buttonRef[BUTT_DEVICE] == false)
    switch(selMenu_)
    {
        case PART_SELECT_MENU: //COPY_PART: 
            backupSystem.autoBackup(BACKUP_PART, selTrack, selPatt, selPart);
            part[prj.actPart][uiSelect] = part[copyPart][copySlot];
            if(part[prj.actPart][PART_SIZE] <= uiSelect) part[prj.actPart][PART_SIZE] = uiSelect + 1;


            sprintf(buffer, "Slot %d from part %d copied into slot %d of part %d", copySlot + 1, copyPart + 1, uiSelect + 1, prj.actPart + 1);
            break;
        case PART_SELECT_MENU_NO_EDIT: //COPY_PART: 
        {
            uint8_t part_ = prj.actPart; // selPart;
            if(seq.nextPart != part_) part_ = seq.nextPart;
            backupSystem.autoBackup(BACKUP_PART, selTrack, selPatt, part_);
            memcpy(part[part_], part[copyPart], 66);
            sprintf(buffer, "Part %d copied into part %d", copyPart + 1, part_ + 1);
        }
            break;
        case PATTERN_SELECT_MENU: //COPY_PATTERN: 
        {
            uint8_t patt_ = seq.actPatt[selTrack + masterSelect];
            // para copiar en el patrón seleccionado aunque esté en cola:
            if (seq.nextPatt[selTrack + masterSelect] != patt_) patt_ = seq.nextPatt[selTrack + masterSelect];
            // esto anterior podría simplificarse, digo yo...    
            
            backupSystem.autoBackup(BACKUP_PATTERN, selTrack, patt_, selPart);
            pat[patt_] = pat[copyPattern];
            // visualizacion de patt
            pattContent[patt_] = pattContent[copyPattern];
            // los lanes que suenan (laneFlags) solo cambian en los tracks que tocan ese patrón;
            // si está en cola, se rellenan al cambiar de patrón
            if(seq.playIng == true)
            {
                if(seq.actPatt[MASTER_TRACK] == patt_)
                {
                    restoreMasterLaneParams();
                    fillMasterFlags(patt_);
                }
                for(int i = 0; i < MAX_TRACKS; i++)
                {
                    if(seq.actPatt[i] != patt_) continue;
                    restoreLaneParams(i);
                    fillFlags(patt_, i);
                }
            }
            sprintf(buffer, "Pattern %d copied into pattern %d", copyPattern + 1, patt_ + 1);
        }
            break;
        case TRACK_MENU:
        {
            // como al pegar un patrón: si hay otro en cola, se pega en ese
            const uint8_t t = masterSelect ? MASTER_TRACK : selTrack;
            const uint8_t dest = (seq.nextPatt[t] != seq.actPatt[t]) ? seq.nextPatt[t] : seq.actPatt[t];
            // si es el que suena, sus lanes (laneFlags) se actualizan ya: si no, los p-locks
            // moverían los parámetros del track de antes
            const bool destPlaying = seq.playIng == true && dest == seq.actPatt[t];
            if(masterSelect == false)
            {
                backupSystem.autoBackupTrack(selTrack, dest);
                // esto es copiar el patron solo de un track:
                pat[dest].trk[selTrack] = pat[copyPattern].trk[copyTrack];
                // visualizacion de patt
                bitWrite(pattContent[dest], selTrack, bitRead(pattContent[copyPattern], copyTrack));
                // aqui limpiar parameter locks a menos que sea el mismo track
                if(selTrack != copyTrack)
                {
                    initTrackLanes(dest, selTrack);
                }
                if(destPlaying)
                {
                    restoreLaneParams(selTrack);
                    fillFlags(dest, selTrack);
                }
            }
            else // pegar TODO el master track:
            {
                backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, dest, selPart);
                pat[dest].master = pat[copyPattern].master;
                if(destPlaying)
                {
                    restoreMasterLaneParams();
                    fillMasterFlags(dest);
                }
            }

            // ...y esto sería copair el track settings:
            // chan[selTrack] = chan[copyTrack];

            sprintf(buffer, "Track %d from pattern %d copied into track %d pattern %d",
                copyTrack + 1, copyPattern + 1, selTrack + 1, dest + 1);
        }
            break;
        case STEP_ON:
        case SLIDE_ON:
        case ROLL_ON:
            backupSystem.autoBackupTrack(selTrack, selPatt);
            if(copySelectedSteps == 0)
            {
                if(selectedSteps == 0)
                {
                    // sin selección en ninguno de los dos → paste normal a selStep
                    pat[seq.actPatt[selTrack]].trk[selTrack].step[selStep] =
                        pat[copyPattern].trk[copyTrack].step[copyStep];
                }
                else
                {
                    // fuente única → estampar en todos los destinos seleccionados
                    for(int dest = 0; dest < MAX_STEPS; dest++)
                    {
                        if(bitRead(selectedSteps, dest) == true) 
                        pat[seq.actPatt[selTrack]].trk[selTrack].step[dest] =
                            pat[copyPattern].trk[copyTrack].step[copyStep];
                    }
                }
            }
            else
            {
                uint8_t firstStepSource = MAX_STEPS;
                uint8_t firstStepDest = MAX_STEPS;
                // comprobar si hay selección de steps:
                if(selectedSteps == 0) firstStepDest = selStep;

                for (int i = 0; i < MAX_STEPS; i++)
                {
                    if(firstStepDest == MAX_STEPS && bitRead(selectedSteps, i) == true)
                    {
                        firstStepDest = i;
                    }

                    if(firstStepSource == MAX_STEPS && bitRead(copySelectedSteps, i) == true)
                    {
                        firstStepSource = i;
                    }
                }                

                int offset = firstStepSource - firstStepDest;
                for(int stp = 0; stp < MAX_STEPS; stp++)
                {
                    if(bitRead(copySelectedSteps, stp) == false) continue;  // solo los seleccionados

                    int dest = stp - offset;   // offset = firstStepSource - firstStepDest

                    if(dest >= MAX_STEPS) continue;  // se sale del patrón → no se pega

                    pat[seq.actPatt[selTrack]].trk[selTrack].step[dest] =
                        pat[copyPattern].trk[copyTrack].step[stp];
                }
            }

            // param locks: en cada step pegado solo se mantienen los lanes que tienen
            // el mismo parámetro en origen y destino (vale también para la CV del CV Recorder)
            {
                const uint8_t destPatt = seq.actPatt[selTrack];
                auto& dst = pat[destPatt].trk[selTrack];
                const auto& src = pat[copyPattern].trk[copyTrack];
                uint64_t pasted = 0;
                if(copySelectedSteps == 0)
                {
                    if(selectedSteps == 0) bitSet64(pasted, selStep);
                    else pasted = selectedSteps;
                }
                else
                {
                    uint8_t firstStepSource = MAX_STEPS;
                    uint8_t firstStepDest = (selectedSteps == 0) ? selStep : MAX_STEPS;
                    for(int i = 0; i < MAX_STEPS; i++)
                    {
                        if(firstStepDest == MAX_STEPS && bitRead(selectedSteps, i)) firstStepDest = i;
                        if(firstStepSource == MAX_STEPS && bitRead(copySelectedSteps, i)) firstStepSource = i;
                    }
                    const int offset = firstStepSource - firstStepDest;
                    for(int stp = 0; stp < MAX_STEPS; stp++)
                    {
                        if(!bitRead(copySelectedSteps, stp)) continue;
                        const int dest = stp - offset;
                        if(dest >= 0 && dest < MAX_STEPS) bitSet64(pasted, dest);
                    }
                }
                for(int l = 0; l < MAX_MOD_LANES; l++)
                {
                    if(src.paramId[l] == dst.paramId[l]) continue;
                    for(int stp = 0; stp < MAX_STEPS; stp++)
                    {
                        if(bitRead(pasted, stp)) dst.step[stp].lanes[l] = USE_STORED_VALUE;
                    }
                }
            }
            sprintf(buffer, "Steps from track %d pattern %d copied into track %d pattern %d", 
                copyTrack + 1, copyPattern + 1, selTrack + 1,  selPatt + 1); 
            break;
        case SCENE_MENU ...LINK_SCENE_TO_PATTERN:
            backupSystem.autoBackup(BACKUP_SCENE_ALL_TRACKS, 0, 0, selScene);
            for(int i = 0; i < MAX_TRACKS; i++)
            {
                chan[i].scn[selScene] = chan[i].scn[copyScene];
            }
            selScene++; // con esto forzamos
            setScene(selScene - 1);
            sprintf(buffer, "Scene %d copied into scene %d", copyScene + 1, selScene + 1);
            break;
        case CHORDS_TRACK:
            backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
            if(copySelectedSteps == 0)
            {
                if(selectedSteps == 0)
                {
                    // fuente única + destino único → paste normal
                    pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[selStep] =
                        pat[copyPattern].master.chordTrack[copyStep];
                }
                else
                {
                    // fuente única + destino múltiple → stamp
                    for(int dest = 0; dest < MAX_STEPS; dest++)
                    {
                        if(bitRead(selectedSteps, dest) == false) continue;
                        pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[dest] =
                            pat[copyPattern].master.chordTrack[copyStep];
                    }
                }
            }
            else
            {
                // fuente múltiple → offset desde el primer step
                uint8_t firstStepSource = MAX_STEPS;
                uint8_t firstStepDest   = MAX_STEPS;

                if(selectedSteps == 0) firstStepDest = selStep;

                for(int i = 0; i < MAX_STEPS; i++)
                {
                    if(firstStepDest == MAX_STEPS && bitRead(selectedSteps, i))     firstStepDest   = i;
                    if(firstStepSource == MAX_STEPS && bitRead(copySelectedSteps, i)) firstStepSource = i;
                }

                int offset = firstStepSource - firstStepDest;

                for(int stp = 0; stp < MAX_STEPS; stp++)
                {
                    if(bitRead(copySelectedSteps, stp) == false) continue;

                    int dest = stp - offset;
                    if(dest >= MAX_STEPS) continue;

                    pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[dest] =
                        pat[copyPattern].master.chordTrack[stp];
                }
            }
            sprintf(buffer, "Chords from pattern %d copied into pattern %d", copyPattern + 1, seq.actPatt[0] + 1);
            
            break;
    }
    else // copy device:
    {
        backupSystem.autoBackup(BACKUP_CHANNEL, selTrack, selPatt, selPart);
        chan[selTrack].device = chan[copyTrack].device;
        chan[selTrack].devFx = chan[copyTrack].devFx;
        memcpy(chan[selTrack].scn, chan[copyTrack].scn, sizeof(chan[copyTrack].scn));
        memcpy(chan[selTrack].devPresetName, chan[copyTrack].devPresetName, sizeof(chan[copyTrack].devPresetName));
        chan[selTrack].mixOut = chan[copyTrack].mixOut;   // table or preset slot of the device
        deviceConstructor(selTrack, false, false);
        updateScene(MIXER_VOL_PARAM, selTrack);
        updateScene(MIXER_PAN_PARAM, selTrack);
        updateScene(MIXER_SEND1_PARAM, selTrack);
        updateScene(MIXER_SEND2_PARAM, selTrack);
        updateScene(SLIDE_TIME_PARAM, selTrack);
        if(deviceInfo[selTrack] & IS_CV)
        openDeviceOutMenu();
        sprintf(buffer, "Device & Fx from track %d copied into track %d", copyTrack + 1, selTrack + 1);

    }

    if(buffer[0] != '\0')
    {
        printMsg(buffer, false);
        messageHoldMs = MESSAGE_HOLD_LONG; // da tiempo a leer de dónde a dónde se ha copiado
    }
}

FLASHMEM
void drawCoreLeds()
{
    coreLeds = 0;

    const uint16_t currentMenu = menu.getCurrentMenu()->id;
    switch(currentMenu)
    {
        case CONFIG_MENU:
            bitSet(coreLeds, BUTT_GLOBAL_G);
            break;
        case OPTIONS: 
        case GLOBAL_MENU:
        // case SCALE_EDITOR_2:
            bitSet(coreLeds, BUTT_GLOBAL_R);
            break;
        case TRACK_CONFIG_MENU: // ok!
            bitWrite(coreLeds, BUTT_TRACK_R, blink);
            bitSet(coreLeds, BUTT_GLOBAL_R);
            break;
        case PROJECT_CONFIG: // ok!
            bitWrite(coreLeds, BUTT_PROJECT_R, blink);
            bitSet(coreLeds, BUTT_GLOBAL_R);
            break;
        case DEVICE_SETTINGS: // ok!
            bitWrite(coreLeds, BUTT_DEVICE_R, blink);
            bitSet(coreLeds, BUTT_GLOBAL_R);
            break;
        case MIXER_CONFIG:
            bitWrite(coreLeds, BUTT_MIXER_R, blink);
            bitSet(coreLeds, BUTT_GLOBAL_R);
            break;    
        case SET_MOD_LANE_VAL:
        case MOD_LANE_LIST:
            bitWrite(coreLeds, BUTT_MOD_R, blink);
            bitSet(coreLeds, BUTT_GLOBAL_R);
            break;
        case TEMPO_CONFIG_MENU: // ok!
            bitSet(coreLeds, BUTT_GLOBAL_R);
            bitWrite(coreLeds, BUTT_TEMPO_R, blink);
            break;

        case PROJECT_MENU: // ...CLEAR_PROJECT:
            bitSet(coreLeds, BUTT_PROJECT_G);
            break;
        case SCENE_MENU: // ...COPY_TRACK_TO_ALL_SCENES:
            bitSet(coreLeds, BUTT_SCENE_R);
            break;
        case TEMPO_MENU: // ...DOUBLE_TEMPO:
            bitSet(coreLeds, BUTT_TEMPO_G);
            break;
        case TRACK_MENU: // ...FREEZE_TRACK:
            bitSet(coreLeds, BUTT_TRACK_G);
            break;
        case REPEATS_MENU:
            if(coreLedControl)
            bitSet(coreLeds, BUTT_TRACK_G);
            else
            bitSet(coreLeds, BUTT_TRACK_R);
            break;
        
        case LFO_MENU://  ...LFO_TO_LENGTH:
            switch(clusterPage)
            {
                case 0:
                    bitSet(coreLeds, BUTT_LFO_G);
                    break;
                case 1:
                    bitSet(coreLeds, BUTT_LFO_R);
                    break;
                case 2:
                    if(coreLedControl)
                        bitSet(coreLeds, BUTT_LFO_R);
                    else
                        bitSet(coreLeds, BUTT_LFO_G);
                    break;
            }
            break;
        case MOD_MENU: // ...MOD_AMOUNT:
            bitSet(coreLeds, BUTT_MOD_G);
            break;
       
        case FX_SEND_MENU: // ...DELAY_LP:
            switch(clusterPage)
            {
                case 0:
                    bitSet(coreLeds, BUTT_MIXER_R);
                    break;
                case 1:
                default:
                    bitWrite(coreLeds, BUTT_MIXER_R, coreLedControl);
                    bitWrite(coreLeds, BUTT_MIXER_G, !coreLedControl);
                    break;
            }
            break;
        default:
            switch(selMenu)
            {
                case MIXER_MENU:
                    bitSet(coreLeds, BUTT_MIXER_G);
                    break;
                case DEVICE_MENU:
                    if(selPage == 0)
                    {  
                        bitSet(coreLeds, BUTT_DEVICE_G);
                    }
                    else if(selPage == 1)
                    {  
                        bitSet(coreLeds, BUTT_DEVICE_R);
                    }
                    else
                    {
                        bitWrite(coreLeds, BUTT_DEVICE_R, coreLedControl);
                        bitWrite(coreLeds, BUTT_DEVICE_G, !coreLedControl);
                    }
                    break;
                case MACRO_MENU:
                    bitSet(coreLeds, BUTT_SCENE_G);
                    break;
                case MOD_LIST:
                    bitSet(coreLeds, BUTT_MOD_R);
                    break;
                case SCALE_EDITOR_2:
                    bitSet(coreLeds, BUTT_GLOBAL_R);
                    break;
                case ALL_TRACKS_VIEW: // segunda página de TRACK
                    bitSet(coreLeds, BUTT_TRACK_R);
                    break;
            }
            break;
    }

    if(seq.playIng == true)
    {
        blink = !(seq.ticCounter / 12);
        if(seq.liveRecord < LIVE_RECORD_ON)
        {
            bitWrite(coreLeds, BUTT_PLAY_G, blink);
        }
        else // recording...
        {
            bitWrite(coreLeds, BUTT_PLAY_R, blink);
        }
    }

    if(currentMenu == TEMPO_MENU)// nudge
    {
        if(buttonRef[BUTT_NEXT] == true || coreLedControl == true)
        bitSet(coreLeds, BUTT_NEXT_R);
        else 
        bitSet(coreLeds, BUTT_NEXT_G);
        
        
        if(buttonRef[BUTT_PREV] == true || coreLedControl == true)
        bitSet(coreLeds, BUTT_PREV_R);
        else
        bitSet(coreLeds, BUTT_PREV_G);
    }
    else if (specialUi == true &&
        (selMenu == SAMPLES_ON_MICROSD || selMenu == SAMPLES_ON_MICROSD_2))
    {
        if(buttonRef[BUTT_NEXT] == true)
        bitSet(coreLeds, BUTT_NEXT_G);
        else 
        bitSet(coreLeds, BUTT_NEXT_R);
        
        
        if(buttonRef[BUTT_PREV] == true)
        bitSet(coreLeds, BUTT_PREV_G);
        else
        bitSet(coreLeds, BUTT_PREV_R);
    }
    else 
    {
        bitWrite(coreLeds, BUTT_NEXT_G, buttonRef[BUTT_NEXT]);
        bitWrite(coreLeds, BUTT_PREV_G, buttonRef[BUTT_PREV]);
    }
}

// The scope queue holds audio blocks until a screen reads them, so only record
// when the device page will draw the oscilloscope (printOsc / printSlowOsc).
FLASHMEM
void updateDeviceScope()
{
    if(masterSelect == false && (deviceInfo[selTrack] & IS_DEVICE) && !(deviceInfo[selTrack] & NO_SCOPE))
    {
        oscCable.disconnect();
        if(fxInfo[selTrack] & IS_DEVICE)
        oscCable.connect(wavesFx[selTrack]->getOutputStream(), 0, oscilloscope, 0);
        else
        oscCable.connect(waves[selTrack]->getOutputStream(), 0, oscilloscope, 0);
        oscilloscope.begin();
        if(deviceInfo[selTrack] & IS_CV) memset(oscArray, 0, sizeof(oscArray));
    }
    else
    {
        oscilloscope.clear();
        oscilloscope.end();
    }
}

// ALL TRACKS: el parámetro que se acaba de editar, para el pop-up. El pop-up es un mensaje más
// (ALL_TRACKS_MESSAGE): lo pinta drawAllTracks y el loop lo quita pasado messageHoldMs, como los avisos
uint8_t allTracksPopParam = DUMB_MENU;
const uint16_t ALL_TRACKS_POP_MS = 1200;

void wtViewFree();   // tft.h

FLASHMEM
void setMenu(uint8_t newMenu, bool callBack = false);

// DEVICE CONFIG: Sample Pool, Wavetable, Meta Preset y Meta FX Preset solo salen si el device o el FX del track los usa
FLASHMEM
static bool deviceConfigItemShown(uint16_t id)
{
    switch(id)
    {
        case SAMPLE_LOADER:
            return ((deviceInfo[selTrack] | fxInfo[selTrack]) & IS_PSRAM_SAMPLER) != 0;
        case WAVETABLE_LOAD:
            return chan[selTrack].device == WAVETABLE;   // getInfo() no tiene un flag para esto
        default:
            return true;
    }
}

// Las líneas ocultas pasan al final de la lista y childCount cuenta solo las visibles: el dibujo, el scroll y el
// encoder no cambian, y findById / goToId siguen encontrando las ocultas. El orden es el de deviceConfigLines
// (MenuSystem.h). list es el menú DEVICE CONFIG.
// Con keepSelection (lista en pantalla) el cursor se queda en la misma línea; si esa línea desaparece, en la de su sitio.
FLASHMEM
static void refreshDeviceConfigItems(MenuItem* list, bool keepSelection)
{
    if(list == nullptr) return;
    // las líneas, en el orden de la tabla (se buscan por id entre las que tiene ahora, en cualquier orden)
    MenuItem* lines[DEVICE_CONFIG_LINES] = {};
    for(MenuItem* c = list->firstChild; c != nullptr; c = c->nextSibling)
        for(uint8_t i = 0; i < DEVICE_CONFIG_LINES; i++)
            if(deviceConfigLines[i].id == c->id) { lines[i] = c; break; }

    const bool onList = keepSelection && menu.getCurrentMenu() == list;
    const MenuItem* selected = onList ? menu.getCurrentItem() : nullptr;
    const uint8_t oldIndex = menu.getSelectedIndex();

    MenuItem* head = nullptr;
    MenuItem** tail = &head;
    uint8_t shown = 0;
    for(uint8_t pass = 0; pass < 2; pass++)   // primero las visibles, luego las ocultas, cada grupo en su orden
    {
        for(uint8_t i = 0; i < DEVICE_CONFIG_LINES; i++)
        {
            if(lines[i] == nullptr || deviceConfigItemShown(lines[i]->id) != (pass == 0)) continue;
            *tail = lines[i];
            tail = &lines[i]->nextSibling;
            if(pass == 0) shown++;
        }
    }
    *tail = nullptr;
    list->firstChild = head;
    list->childCount = shown;

    if(!onList || shown == 0) return;
    uint8_t index = min(oldIndex, (uint8_t)(shown - 1));
    uint8_t i = 0;
    for(const MenuItem* c = head; i < shown; c = c->nextSibling, i++)
    {
        if(c == selected) index = i;
    }
    if(index != oldIndex || menu.getCurrentItem() != selected)
    {
        menu.setSelectedIndex(index);
        setMenu(DUMB_MENU);   // selMenu pasa a la línea nueva
    }
}

FLASHMEM
void setMenu(uint8_t newMenu, bool callBack)
{
    // ALL TRACKS: los parámetros de TRACK y de STEP que abren los encoders y el grid del controller se editan
    // sin cerrar la vista: hacen lo mismo con el controller, pero el menú no cambia y sale el pop-up
    const bool keepAllTracks = selMenu == ALL_TRACKS_VIEW && specialUi == true
        && ((newMenu >= EUCLIDEAN && newMenu <= PLAY_MODE) || newMenu == SIZE || newMenu == CLOCK_DIV
            || (newMenu >= STEP_ON && newMenu <= ROLL_CHANCE));
    if(keepAllTracks)
    {
        allTracksPopParam = newMenu;
        messageOn = ALL_TRACKS_MESSAGE;
        popUpTimer = 0;
        messageHoldMs = ALL_TRACKS_POP_MS;
    }
    // salir de la lista de wavetables con otra tabla sonando: antes, "Load before leave?" en la lista;
    // al responder se sigue hasta aquí (wt::leaveTo)
    if(selMenu == WAVETABLE_LOAD && specialUi && !(newMenu == WAVETABLE_LOAD && callBack) && !keepAllTracks
        && wt::askBeforeLeaving(newMenu, callBack)) return;
    clusterMode = false;
    uint8_t oldMenu_ = selMenu;
    // dentro de la lista de GLOBAL CONFIG: al salir de ella se guardan las opciones en la EEPROM
    const bool wasInOptions = menu.getCurrentMenu() != nullptr && menu.getCurrentMenu()->id == OPTIONS;
    // en la lista de wavetables (al girar suena la tabla del cursor): al salir, se elige o se pregunta (wt::menuExit)
    const bool wasInWavetables = selMenu == WAVETABLE_LOAD && specialUi;
    
    if(newMenu != DUMB_MENU && !keepAllTracks)
    {
        // a una línea de DEVICE CONFIG: antes, las líneas en su sitio, para que goToId ponga bien el cursor
        const MenuItem* target = menu.findById(newMenu);
        if(target != nullptr && target->parent != nullptr && target->parent->id == DEVICE_SETTINGS)
            refreshDeviceConfigItems(target->parent, false);
        menu.goToId(newMenu);

        if(callBack == false)
        {
            specialUi = false;
        }
        else
        {
            menu.enter();
        }
    }
    
    selMenu = keepAllTracks ? newMenu : getCurrentId(menu);  // y aqui tambien esta el tema...
    if(selMenu != DEVICE_ADD) routingForgetDevice(); // fuera de la lista de devices: la matriz ya no espera uno
    if(wasInWavetables && !(selMenu == WAVETABLE_LOAD && specialUi)) wt::menuExit();
    if(oldMenu_ != selMenu && !keepAllTracks)
    {
        lastMenu = oldMenu_;
        if(lastMenu == SAMPLES_ON_MICROSD)
        samPreview.stop();
        else if(lastMenu == SAMPLE_LOADER && selMenu != SAMPLES_ON_MICROSD_2)
        samPreview.stop();
        else if(lastMenu == SAMPLES_ON_MICROSD_2 && selMenu != SAMPLE_LOADER)
        {
            samPreview.stop();
        }
        
        // OSC check
        if(lastMenu == DEVICE_MENU && selMenu != lastMenu)
        {
            oscilloscope.clear();
            oscilloscope.end();
            wtViewFree();   // fondo de la vista del WAVETABLE (tft.h)
        }
        
        if(lastMenu == MIDI_MONITOR && selMenu != lastMenu)
        {
            setMidiMonitor(false);
        }
        
        if(lastMenu == TUNER_MENU && selMenu != lastMenu)
        {
            setTuner(false);
        }
        
        if(lastMenu == SCOPE_MENU && selMenu != lastMenu)
        {
            setScope(false);
        }

        // se mira la lista (el menú padre), no la línea: así vale para cualquier opción, esté donde esté en el enum
        const bool inOptions = menu.getCurrentMenu() != nullptr && menu.getCurrentMenu()->id == OPTIONS;
        if(wasInOptions && !inOptions && globalEdit == true)
        {
            saveEeprom();
        }
    }
    
    switch(selMenu)
    {   
        case DEVICE_MENU:
            updateDeviceScope();
            break;
   
        case PATTERN_SELECT_MENU:
        case PART_SELECT_MENU:
        case PART_SELECT_MENU_NO_EDIT:
            selMenuController = selMenu;
            break;
        case STEP_ON ...VEL_RANGE:
            if(apply2All == false) // esto es para q no se salga de track select
            // y se quede el apply2all perenne!!
            selMenuController = STEP_ON;
            break;
        case MICRO_GRID:
            selMenuController = selMenu;
            break;
        case SLIDE_ON:
        case SLIDE_CHANCE:
            selMenuController = SLIDE_ON;
            break;
        case ROLL_ON:
        case ROLL_CHANCE:
            selMenuController = ROLL_ON;
            break;
        case SIZE:
            selParam = SIZE_PARAM;
            selMenuController = selMenu;
            break;
        case CLOCK_DIV:
            selParam = CLOCK_DIV_PARAM;
            selMenuController = selMenu;
            break;
        case EUCLIDEAN ...PLAY_MODE: 
            selMenuController = STEP_ON;
            selParam = selMenu - EUCLIDEAN + EUCL_NUM_PARAM;
            break;
        case TRACK_MENU:
            selMenuController = selMenu;
            break;
        case SCENE_MENU ...COPY_TRACK_TO_ALL_SCENES:
            selMenuController = selMenu;
            break;
        case SLIDE_TIME:
            selParam = SLIDE_TIME_PARAM;
            break;
        
            break;  
        
            break;
        case PROJECT_KEY:
            selParam = PROJECT_KEY_PARAM;
            break;
        case PROJECT_SCALE:
            selParam = PROJECT_SCALE_PARAM;
            break;
        // case MOD_TRACK:
        case MOD_MENU:
        case MOD_PARAM:
            selParam = constrain(selParam, 0, MAX_MOD_PARAMS - 1); // importante el -1!!
            clusterMode = true;
            selCluster = modCluster;
            clusterPage = 0;
            editContOpt = false;
            break;
        case TRACK_SOURCE ...TRACK_MONITOR: // OJO: sin MONITOR_MENU -> si no, al recorrer TRACK_CONFIG_MENU
        // y pasar por encima de "Monitor" (resaltado, sin entrar) ya activaría el cluster/selMenuController
            clusterMode = true;
            selCluster = monitorCluster;
            clusterPage = 0;
            selMenuController = TRACK_MONITOR;
            break;
        case LFO_MENU ...LFO_TO_LENGTH:
            clusterMode = true;
            selCluster = lfoCluster;
            break;

        case TEMPO_MENU:
        case PROJECT_TEMPO:
            // selParam = PROJECT_TEMPO_PARAM;
        case SHUFFLE_AMOUNT:
            // selParam = SHUFFLE_AMOUNT_PARAM;
        case TEMPO_X:
            clusterMode = true;
            selCluster = tempoCluster;
            break;
        
        case FX_SEND_MENU ...DELAY_LP:
            clusterMode = true;
            selCluster = mixCluster;
            break;
       
        case SAMPLE_LOADER:
            uiSelect = selSlot;
            break;
     
        case TRIPLETS:
            selMenuController = selMenu;
            break;
            
    }
    
    if(selMenuControllerOld != selMenuController) selMenuControllerOld = selMenuController;
    if(seq.liveRecord == LIVE_RECORD_ARM && (selMenuController != ISO_MODE && selMenuController != TRACK_MENU))
    seq.liveRecord = LIVE_RECORD_OFF;


    // fix para quitar modos del grid 'secundarios'
    if((selMenuController == TRIPLETS && selMenu != TRIPLETS)
        || (selMenuController == MICRO_GRID && selMenu != MICRO_GRID)
        || (selMenuController == MICRO_GRID && selMenu != MICRO_GRID)
        || (selMenuController == SIZE && selMenu != SIZE)
        || (selMenuController == CLOCK_DIV && selMenu != CLOCK_DIV)
        || (selMenuController == PART_SELECT_MENU && selMenu != PART_SELECT_MENU)
        || (selMenuController == ROLL_ON && (selMenu != ROLL_ON && selMenu != ROLL_CHANCE))
        || (selMenuController == SLIDE_ON && (selMenu != SLIDE_ON && selMenu != SLIDE_CHANCE))
    )
    selMenuController = STEP_ON;
    if(keepAllTracks) selMenu = ALL_TRACKS_VIEW; // los efectos sobre el controller ya están hechos
#ifdef ARK_DEBUG
        Serial.print("newMenu: ");
        Serial.print(newMenu);
        Serial.print(" ---- selMenu: ");
        Serial.print(selMenu);
        Serial.print(" - ");
        Serial.println(menu.getCurrentMenu()->title);
#endif
    
}

FLASHMEM void cleanPlocks()
{
    if(selParam < PROJECT_TEMPO_PARAM)
    {
        int8_t lane = findLane(selPatt, selTrack, selParam);
        if(lane < MAX_MOD_LANES) 
        {
            backupSystem.autoBackup(BACKUP_PATTERN, selTrack, selPatt, selPart);
            if(selectedSteps == 0)
            {
                initLane(lane, selPatt, selTrack);
            }
            else 
            {
                for(int i = 0; i < MAX_STEPS; i++)
                {
                    if(bitRead(selectedSteps, i) == true)
                    {
                        pat[selPatt].trk[selTrack].step[i].lanes[lane] = USE_STORED_VALUE;
                    }
                }
            }
            // volver el parámetro a su valor:
            restoreSingleParam(selParam, selTrack);
            printMsg(selectedSteps == 0 ? "Plock lane cleared" : "Step plocks cleared", false);
        }
        return;
    }

    // los globales van en el patrón del master, que puede no ser el del track seleccionado
    const uint8_t masterPatt = seq.actPatt[MASTER_TRACK];
    int8_t lane = findMasterLane(masterPatt, selParam);
    if(lane < MAX_MOD_LANES)
    {
        backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, masterPatt, selPart);
        if(selectedSteps == 0)
        {
            initSingleMasterLane(lane, masterPatt);
        }
        else 
        {
            for(int i = 0; i < MAX_STEPS; i++)
            {
                if(bitRead(selectedSteps, i) == true)
                {
                    pat[masterPatt].master.step[i].lanes[lane] = USE_STORED_VALUE;
                }
            }
        }
        // para volver a poner el parámetro global como debería:
        restoreSingleMasterParam(selParam);
        
        printMsg(selectedSteps == 0 ? "Plock lane cleared" : "Step plocks cleared", false);
    }
}

// parámetro con p-locks que edita el encoder del core encId (0..3) en el menú actual,
// NO_PARAM si no edita ninguno. Shift+click y encoder pulsado + C limpian su lane
FLASHMEM
uint8_t plockParamOf(uint8_t encId)
{
    if(clusterMode) return menuToParam(selCluster.menuId[clusterPage][encId]);

    switch(selMenu)
    {
        case DEVICE_MENU:
            if(!(deviceInfo[selTrack] & IS_DEVICE)) return NO_PARAM;
            return encId + DEV_1_PARAM + (selPage * 4);
        case MIXER_MENU:
        {
            static const uint8_t mixParam[4] = { MIXER_SEND2_PARAM, MIXER_SEND1_PARAM, MIXER_PAN_PARAM, MIXER_VOL_PARAM };
            return mixParam[encId];
        }
    }

    // en las listas solo el encoder de valor (2º)
    if(encId != 1) return NO_PARAM;
    return menuToParam(selMenu);
}

// parámetro con plocks del encoder del core que esté pulsado, NO_PARAM si no hay ninguno
FLASHMEM
static uint8_t heldEncParam()
{
    for(uint8_t e = 0; e < 4; e++)
    {
        if(buttonRef[ENC_SELECT - e] == true) return plockParamOf(e);
    }
    return NO_PARAM;
}

// Generador de títulos que se puedan leer en español: una o dos palabras inventadas, a veces con artículo
// o preposición, reales o inventados. Usa su propio generador para no alterar el random() del secuenciador.
static uint32_t nameRandomState = 0;

FLASHMEM
uint32_t nameRandom(uint32_t limit)
{
    nameRandomState ^= nameRandomState << 13;
    nameRandomState ^= nameRandomState >> 17;
    nameRandomState ^= nameRandomState << 5;
    return nameRandomState % limit;
}

// Palabra de sílabas sencillas, sin pasarse de maxLen. Devuelve su longitud (puede ser 0 si no cabe)
FLASHMEM
uint8_t nameWord(char* out, int8_t maxLen, uint8_t minSyllables, uint8_t maxSyllables)
{
    static const char ONSETS[][3] PROGMEM = {"B", "C", "D", "F", "G", "J", "L", "M", "N", "P", "R", "S", "T", "V", "Z",
                                             "CH", "BR", "CR", "DR", "FR", "GR", "PR", "TR", "BL", "CL", "FL", "PL"};
    static const char DIPHTHONGS[][3] PROGMEM = {"IA", "IO", "UE", "UA", "IE"};
    const uint8_t SIMPLE_ONSETS = 15; // las primeras, de una sola consonante
    const uint8_t MAX_SYLLABLE = 4;   // la más larga: BRAN, TIAN...

    const uint8_t syllables = minSyllables + nameRandom(maxSyllables - minSyllables + 1);
    uint8_t pos = 0;
    char lastCoda = '\0';
    bool usedDiphthong = false;
    for(uint8_t s = 0; s < syllables && pos + MAX_SYLLABLE <= maxLen; s++)
    {
        // tras una consonante final, la siguiente sílaba empieza por una sola consonante y distinta
        const char* onset;
        do {
            onset = ONSETS[lastCoda != '\0' ? nameRandom(SIMPLE_ONSETS) : nameRandom(sizeof(ONSETS) / sizeof(ONSETS[0]))];
        } while(onset[0] == lastCoda);
        for(uint8_t c = 0; onset[c] != '\0'; c++) out[pos++] = onset[c];

        // como mucho un diptongo por palabra, y solo tras consonante simple
        if(!usedDiphthong && onset[1] == '\0' && nameRandom(6) == 0)
        {
            const char* diphthong = DIPHTHONGS[nameRandom(sizeof(DIPHTHONGS) / sizeof(DIPHTHONGS[0]))];
            out[pos++] = diphthong[0];
            out[pos++] = diphthong[1];
            usedDiphthong = true;
        }
        else
        {
            out[pos++] = "AEIOU"[nameRandom(5)];
        }

        lastCoda = '\0';
        if(nameRandom(s == syllables - 1 ? 3 : 5) == 0)
        {
            lastCoda = "NSRL"[nameRandom(4)];
            out[pos++] = lastCoda;
        }
    }
    out[pos] = '\0';
    return pos;
}

// Artículo que concuerda con la palabra; 1 de cada 3, inventado
FLASHMEM
void nameArticle(char* out, const char* word)
{
    static const char REAL[4][2][5] PROGMEM = {{"EL", "UN"}, {"LA", "UNA"}, {"LOS", "UNOS"}, {"LAS", "UNAS"}};
    static const char INVENTED[4][3][4] PROGMEM = {{"OL", "OM", "UL"}, {"NA", "DA", "MA"}, {"OLS", "OMS", "ULS"}, {"NAS", "DAS", "MAS"}};
    const uint8_t len = strlen(word);
    const char last = word[len - 1];
    const bool plural = (last == 'S');
    const char vowel = (plural && len > 1) ? word[len - 2] : last;
    const bool feminine = (vowel == 'A') || (vowel != 'O' && nameRandom(2) == 0);
    const uint8_t kind = (plural ? 2 : 0) + (feminine ? 1 : 0);
    if(nameRandom(3) == 0) strcpy(out, INVENTED[kind][nameRandom(3)]);
    else strcpy(out, REAL[kind][nameRandom(2)]);
}

// Preposición corta; 1 de cada 3, inventada
FLASHMEM
void namePreposition(char* out)
{
    static const char REAL[7][5] PROGMEM = {"DE", "EN", "SIN", "CON", "POR", "TRAS", "BAJO"};
    if(nameRandom(3) != 0)
    {
        strcpy(out, REAL[nameRandom(7)]);
        return;
    }
    const char vowel = "AEIOU"[nameRandom(5)];
    const char first = "DSTPBCM"[nameRandom(7)];
    const char last = "NSRL"[nameRandom(4)];
    uint8_t pos = 0;
    const uint8_t shape = nameRandom(3);
    if(shape != 0) out[pos++] = first;
    out[pos++] = vowel;
    if(shape != 1) out[pos++] = last;
    out[pos] = '\0';
}

FLASHMEM
bool nameWordAllowed(const char* word)
{
    static const char BLOCKED[][7] PROGMEM = {"PUTA", "PUTO", "PUTAS", "PUTOS", "CACA", "CULO", "CULOS", "POLLA", "PENE",
                                              "NAZI", "MIERDA", "PIS", "TETA", "TETAS", "COJON", "MEAR", "CAGA", "CAGO"};
    for(const auto& blocked : BLOCKED)
    {
        if(strcmp(word, blocked) == 0) return false;
    }
    return true;
}

FLASHMEM
void generateRandomName(char* nameArray)
{
    const int8_t LIMIT = MAX_PROJECT_NAME_LENGTH - 1;
    char parts[4][MAX_PROJECT_NAME_LENGTH];
    nameRandomState ^= micros() | 1;

    for(uint8_t tries = 0; tries < 50; tries++)
    {
        uint8_t count = 0;
        const uint8_t roll = nameRandom(100);
        if(roll < 30) // una palabra
        {
            nameWord(parts[0], LIMIT, 2, 4);
            count = 1;
        }
        else if(roll < 55) // dos palabras
        {
            const int8_t first = nameWord(parts[0], 9, 1, 3);
            nameWord(parts[1], LIMIT - first - 1, 1, 3);
            count = 2;
        }
        else if(roll < 80) // artículo y palabra
        {
            nameWord(parts[1], 9, 2, 3);
            if(parts[1][0] == '\0') continue;
            nameArticle(parts[0], parts[1]);
            count = 2;
        }
        else if(roll < 95) // palabra, preposición y palabra
        {
            const int8_t first = nameWord(parts[0], 6, 1, 2);
            namePreposition(parts[1]);
            nameWord(parts[2], LIMIT - first - (int8_t)strlen(parts[1]) - 2, 1, 2);
            count = 3;
        }
        else // artículo, palabra, preposición y palabra
        {
            nameWord(parts[1], 5, 1, 2);
            if(parts[1][0] == '\0') continue;
            nameArticle(parts[0], parts[1]);
            namePreposition(parts[2]);
            nameWord(parts[3], LIMIT - (int8_t)strlen(parts[0]) - (int8_t)strlen(parts[1]) - (int8_t)strlen(parts[2]) - 3, 1, 1);
            count = 4;
        }

        // comprobar antes de escribir: que no sobre ni falte nada
        int8_t total = count - 1;
        bool valid = true;
        for(uint8_t p = 0; p < count; p++)
        {
            const uint8_t partLen = strlen(parts[p]);
            total += partLen;
            if(partLen == 0 || !nameWordAllowed(parts[p])) valid = false;
        }
        if(!valid || total > LIMIT || total < 3) continue;

        memset(nameArray, ' ', LIMIT);
        nameArray[LIMIT] = '\0';
        uint8_t pos = 0;
        for(uint8_t p = 0; p < count; p++)
        {
            if(p > 0) pos++; // el espacio ya está escrito
            memcpy(nameArray + pos, parts[p], strlen(parts[p]));
            pos += strlen(parts[p]);
        }
        return;
    }

    // en la práctica no se llega aquí
    memset(nameArray, ' ', LIMIT);
    nameArray[LIMIT] = '\0';
    memcpy(nameArray, "TUKRA", 5);
}

FLASHMEM
// SHIFT + click en un encoder del CORE dentro del menú MACROS: ese macro vuelve a su valor por defecto
void resetMacro(uint8_t id)
{
    if(buttonRef[BUTT_SHIFT] == false) return;
    macros[id].setValue(ext.macro[id]);
    macro[id] = ext.macro[id];
    displayNeedsUpdate = true;
}

SamplePoolManager* trackSamplePool(uint8_t t); // tft.h

// Si un slot del pool de samples de la pista (sampler, slicer o granular) tiene sample cargado.
// Se pregunta al pool, como la pantalla: el id 0 de chan[].samples es un sample válido (banco 1, el primero)
FLASHMEM
static bool trackPoolSlotLoaded(uint8_t t, uint8_t slot)
{
    if(slot >= 16) return false;
    SamplePoolManager* pool = trackSamplePool(t);
    return pool != nullptr && pool->isSlotLoaded(slot);
}

// Editor de nombres (PROJECT_NAME, SAVE_DEVICE, DEVICE_NAME)
FLASHMEM
char* nameEditArray()
{
    return (selMenu == PROJECT_NAME) ? prj.name : chan[selTrack].devPresetName;
}

// el nombre de preset y track tiene un carácter menos que el de proyecto
FLASHMEM
int nameEditLimit()
{
    return (selMenu == PROJECT_NAME) ? MAX_PROJECT_NAME_LENGTH : MAX_PROJECT_NAME_LENGTH - 1;
}

// CLEAR: encoder de arriba a la izquierda, deja el nombre en blanco
FLASHMEM
void nameClear()
{
    // CLEAR en verde un momento: es un mensaje más, el loop lo quita pasado messageHoldMs y repinta
    messageOn = EDIT_NAME_MESSAGE;
    popUpTimer = 0;
    messageHoldMs = NAME_FLASH_MS;
    char* nameArray = nameEditArray();
    memset(nameArray, ' ', MAX_PROJECT_NAME_LENGTH - 1);
    nameArray[MAX_PROJECT_NAME_LENGTH - 1] = '\0';
    uiSelect = 0;
    nameNavIndex = -1;
    displayNeedsUpdate = true;
}

// SAVE: encoder de arriba a la derecha
FLASHMEM
void nameSave()
{
    nameNavIndex = -1;
    if (selMenu == PROJECT_NAME) {
        if(lastMenu != SAVE_PROJECT)
        {
            if(seq.playIng == false)
            printMsg("Save Project?", true);
            else
            printMsg("This will interrupt the audio, continue?", true, false, DIALOG_CRITICAL);
        }
        else {
            if(saveProject(lastProject))
                printMsg("Project saved", false);
            else {
                printMsg("Save error", false);
                lastProject = 0;
            }
            setMenu(PROJECT_MENU);
        }
    }
    else if (selMenu == SAVE_DEVICE) {
        if(saveChannelPreset(chan[selTrack].devPresetName))
            printMsg("Track saved", false);
        else
            printMsg("Save error", false);
        setMenu(TRACK_CONFIG_MENU);
    }
    else { // DEVICE_NAME
        setMenu(TRACK_CONFIG_MENU);
    }
}

// última línea del selector de samples (SAMPLE POOL > sample), para volver a ella; -1 = aún no has estado
int16_t lastSampleSelect = -1;

// otro banco en el selector de samples: se empieza por su primer sample
FLASHMEM
static void changeSampleBank(int8_t dir)
{
    selSampleBank += dir;
    uiSelect = 0;
    if(selMenu == SAMPLES_ON_MICROSD_2) lastSampleSelect = 0;
}

// accion de las listas de menus: no necesita velocidad, va en flash para dejar sitio en RAM1
FLASHMEM
void listAction(uint8_t encNumber = 0)
{
    switch(selMenu)
    {
        case WAVETABLE_LOAD:
            wt::menuLoad(uiSelect);
            break;
        case LOAD_DEVICE_2:
            if(loadChannelPresetByIndex(uiSelect))
            {
                printMsg("Preset loaded", false);
            }
            else
            {
                printMsg("Load error", false);
            }
            break;
        case PROJECT_NAME:
        case SAVE_DEVICE:
        case DEVICE_NAME:
        {
            // encoders de abajo: el dado genera un nombre; en una letra, pasa a la siguiente
            char* nameArray = nameEditArray();
            const int nameLimit = nameEditLimit();
            if (nameNavIndex == DICE_NAME_INDEX) {
                // sigue en el dado para poder probar otro
                generateRandomName(nameArray);
                uiSelect = 0;
            }
            else {
                uiSelect++;
                nameNavIndex = -1;
                if (uiSelect >= nameLimit)
                    uiSelect = 0;
            }
            break;
        }
        case LOAD_PROJECT:
            if(checkProjectFolder(uiSelect + 1) == true)
            printMsg("Load project?", true, false, DIALOG_CRITICAL);
            break;
        case SAVE_PROJECT:
            if(uiSelect + 1 == lastProject)
            {
                if(seq.playIng == false)
                printMsg("Save Project?", true);
                else
                printMsg("This will interrupt the audio, continue?", true, false, DIALOG_CRITICAL);
            }
            else
            {
                // comprobar si hay un proyecto en ese slot
                char projName[15];
                if(readProjectName(uiSelect + 1, projName, 15))
                {
                    char msg[48];
                    if(seq.playIng == false)
                    sprintf(msg, "Overwrite project %s?", projName);
                    else
                    sprintf(msg, "This will interrupt the audio, Overwrite?");

                    printMsg(msg, true, false, DIALOG_CRITICAL);
                }
                else
                {
                    lastProject = uiSelect + 1;
                    setMenu(PROJECT_NAME, true);
                    // esto debe estar después porque makeItSpecial
                    // con save project pone el uiSelect en el hueco o algo...
                    uiSelect = 0;
                }
            }
            break;
        case LOAD_TEMPLATE:
            if(checkProjectFolder(uiSelect + 1) == true)
            printMsg("Load template?", true, false, DIALOG_CRITICAL);
            break;
        case ERASE_PROJECT:
            if(checkProjectFolder(uiSelect + 1) == true)
            printMsg("Erase project, are you sure?", true, false, DIALOG_CRITICAL);
            break;
        case DEVICE_ADD:
            if(deviceInfo[selTrack] & IS_DEVICE) clearDeviceLanes();
            
            selPage = 0;
            chan[selTrack].device = deviceList[uiSelect];
            memset(chan[selTrack].devPresetName, 0, sizeof(chan[selTrack].devPresetName));
            strcpy(chan[selTrack].devPresetName, deviceName[deviceList[uiSelect]]);
            
            deviceConstructor(selTrack, true, false);
            if((deviceInfo[selTrack] & ASSIGN_OUTPUT) && chan[selTrack].device == CV_RECORDER)
            {
                prepareCvRecorderLanes(selTrack);
            }
            // elegido desde la matriz (celda de un track sin device): vuelve a ella
            if(routingDeviceChosen()) {}
            else if(deviceInfo[selTrack] & ASSIGN_OUTPUT)
            {
                openDeviceOutMenu();
            }
            else if(deviceInfo[selTrack] & IS_PSRAM_SAMPLER)
            {
                setMenu(SAMPLE_LOADER, true);
            }
            else if(chan[selTrack].device == WAVETABLE)
            {
                setMenu(WAVETABLE_LOAD, true);
                wt::menuEnter();
            }
            else
            {
                setMenu(DEVICE_MENU, true);
            }
            AudioInterrupts();
            break;
        case DEVICE_FX_ADD:    
            // hacer un clear para fx:
            chan[selTrack].devFx = devFxList[uiSelect];
            if((!(deviceInfo[selTrack] & IS_DEVICE) || (deviceInfo[selTrack] & (IS_CV | IS_MIDI_ONLY)))
                && (chan[selTrack].devFx != NO_DEVICE))
            {
                chan[selTrack].devFx = NO_DEVICE;
                printMsg("No audio device!", false);
            }
            else
            {
                if(chan[selTrack].devFx != NO_DEVICE) clearDevFxLanes();
                // el isNew debemos de especificarlo para el device o el fx...
                deviceConstructor(selTrack, false, true);
                setMenu(DEVICE_MENU, true);
                selPage = 2;
            }
            AudioInterrupts();
            break;
        case SCALE_EDITOR:
        case SCALE_EDITOR_2:
            if(uiSelect == 1) saveScales();
            else // if (uiSelect != 0) 
            mainEdit(1, 1, 1, selMenu);
            break;
        case MIXER_MENU:
            selParam = plockParamOf(encNumber);
            if(buttonRef[BUTT_SHIFT] == true)
            {
                cleanPlocks();
            }
            break;
        case DEVICE_MENU:
            // enc click+shift -> set def device param (and mode settings)
            selParam = plockParamOf(encNumber);
            if(buttonRef[BUTT_SHIFT] == true)
            {
                cleanPlocks();
            }
            else popUpTimer = 0;
            break;
        
        case SAMPLES_ON_MICROSD:
            char previewPath[64];
            sprintf(previewPath, "SAMPLES/%d/%s", selSampleBank + 1, audioTable[selSampleBank][uiSelect].fileName);
            samPreview.playRaw(previewPath, audioTable[selSampleBank][uiSelect].channels);
            break;
        case SAMPLES_ON_MICROSD_2:
        {
            samPreview.stop();
            lastSampleSelect = uiSelect; // al volver desde SAMPLE POOL, en esta línea
            // IGUAL DE AQUI SE PUEDE QUITAR LA CARGA:::NO SE:::
            // punteros SynthVoice* waves[MAX_TRACKS]
            if(chan[selTrack].device == SAMPLE_PLAYER_MELODIC)
            {
                samplePlayerMelodic* sampler = static_cast<samplePlayerMelodic*>(waves[selTrack]);
                if(sampler != nullptr)
                {
                    sampler->wave.stop();
                    if(sampler->myPool.loadSample(selSlot, (selSampleBank * 128) + uiSelect))
                    {
                        chan[selTrack].samples[selSlot] = (selSampleBank * 128) + uiSelect;
                        waves[selTrack]->setParam(SynthVoice::reload__, selSlot);
                        setMenu(SAMPLE_LOADER, true);
                    }
                    else
                    {
                        waves[selTrack]->setParam(SynthVoice::reload__, selSlot);
                        printMsg("Not enough memory", false);
                    }
                }
                else
                {
                    printMsg("No sample player", false);
                }
            }
            else
            if(chan[selTrack].device == SLICER)
            {
                loopPlayer* sampler = static_cast<loopPlayer*>(waves[selTrack]);
                if(sampler != nullptr)
                {
                    sampler->wave.stop();
                    if(sampler->myPool.loadSample(selSlot, (selSampleBank * 128) + uiSelect))
                    {
                        chan[selTrack].samples[selSlot] = (selSampleBank * 128) + uiSelect;
                        waves[selTrack]->setParam(SynthVoice::reload__, selSlot);
                        setMenu(SAMPLE_LOADER, true);
                    }
                    else
                    {
                        waves[selTrack]->setParam(SynthVoice::reload__, selSlot);
                        printMsg("Not enough memory", false);
                    }
                }
                else
                {
                    printMsg("No sample player", false);
                }
            }
            else
            if(chan[selTrack].device == GRANULAR_SYNTH || chan[selTrack].device == POLY_GRAINS)
            {
                samplePlayerGranular* sampler = static_cast<samplePlayerGranular*>(waves[selTrack]);
                if(sampler != nullptr)
                {
                    sampler->wave.stop();
                    if(sampler->myPool.loadSample(selSlot, (selSampleBank * 128) + uiSelect))
                    {
                        chan[selTrack].samples[selSlot] = (selSampleBank * 128) + uiSelect;
                        waves[selTrack]->setParam(SynthVoice::reload__, selSlot);
                        setMenu(SAMPLE_LOADER, true);
                    }
                    else
                    {
                        waves[selTrack]->setParam(SynthVoice::reload__, selSlot);
                        printMsg("Not enough memory", false);
                    }
                }
                else
                {
                    printMsg("No sample player", false);
                }
            }

        }
            break;
        case SAMPLE_LOADER:
        {
            // pista sin sample player (o master): la pantalla lo indica en gris, el click no hace nada
            if(masterSelect || !(deviceInfo[selTrack] & IS_PSRAM_SAMPLER))
                break;
            selSlot = uiSelect;
            // la lista vuelve a la última línea en la que estuviste (banco incluido); la primera vez, al sample del slot
            if(lastSampleSelect >= 0) uiSelect = lastSampleSelect;
            else if(trackPoolSlotLoaded(selTrack, selSlot))
            {
                selSampleBank = chan[selTrack].samples[selSlot] / 128;
                uiSelect = chan[selTrack].samples[selSlot] % 128;
            }

            setMenu(SAMPLES_ON_MICROSD_2, true);
        }
            break;
        case MOVE_TRACK:
            if(uiSelect > selTrack)
            {
                moveTrack(selTrack, true);
                if(uiSelect < 15) uiSelect++;
            }
            else if(uiSelect < selTrack)
            {
                moveTrack(selTrack, false);
                if(uiSelect != 0) uiSelect--;
            }
            break;
        case MOD_LIST:
            findModEntry();
            break;
        case MIDI_THING_CONFIGURATOR:
            if(encNumber == 0)
            {
                switch(mtUi.onClick(uiSelect))
                {
                    case MidiThing::CLICK_DEF_LOADED:  printMsg("CONFIG LOADED", false); break;
                    case MidiThing::CLICK_SAVED:       printMsg("SAVED", false);         break;
                    case MidiThing::CLICK_LOADED:      printMsg("LOADED", false);        break;
                    case MidiThing::CLICK_PORT_SENT:   printMsg("PORT SENT", false);     break;
                    case MidiThing::CLICK_ALL_SENT:    printMsg("ALL SENT", false);      break;
                    case MidiThing::CLICK_READING:     printMsg("READING...", false);    break;
                    case MidiThing::CLICK_IDENTIFYING: printMsg("IDENTIFYING...", false); break;
                    default: break;   // CLICK_NONE: navegación, sin mensaje
                }
                if(mtUi.takePageChanged()) { uiSelect = 0; tft.fillScreen(Black); }
            }
        
            break;
        case CV_OUT_CALIBRATION:
            switch(encNumber)
            {
                case 1:
                case 3:
                    seq.note[uiSelect] = 120;
                    seq.playSynth(uiSelect, true);
                    break;
                case 2:
                    seq.note[uiSelect] = 60;
                    seq.playSynth(uiSelect, true);
                    break;
            }
            break;
        case MOD_LANE_LIST:
            if(uiSelect >= MAX_MOD_LANES) uiSelect = MAX_MOD_LANES - 1;
            selLane = uiSelect;
            setMenu(SET_MOD_LANE_VAL);
            break;
        
    }
    #ifdef ARK_DEBUG
    Serial.println("LIST ACTION");
    #endif
}

void writeControllerLed(int8_t ledId, int8_t color)
{
    serialMsg serData_;
    serData_.type = ledId;
    serData_.val = color;
    serData_.check = ledId + color;
    if(controlConnect == CONTROL_SERIAL_OK || controlConnect == CONTROL_SERIAL_UNIVERSAL_TESTER_USB)
    Serial8.write((byte*)&serData_, sizeof(serData_));
    else if(controlConnect == CONTROL_USB_OK)
    userial.write((byte*)&serData_, sizeof(serData_));
}


enum colores
{
    Negro, Azul_oscuro, Azul_medio, Azul_brillante, 
    Verde_oscuro, Turquesa_muy_oscuro, Turquesa_oscuro, Cian_oscuro, 
    Verde_medio, Azul_petróleo, Turquesa_medio, Cian_medio, 
    Verde_brillante, Turquesa_azulado, Turquesa_brillante, 
    Cian_brillante, Rojo_oscuro, Púrpura_oscuro, Violeta_oscuro, 
    Morado_intenso, Marrón_oscuro, Gris_oscuro, Lavanda_oscuro, 
    Azul_eléctrico, Ocre, Verde_pálido, Turquesa_pálido, Celeste, 
    Amarillo_limón, Verde_fluorescente, Aguamarina, Cian_pálido, 
    Rojo_medio, Púrpura_medio, Violeta, Púrpura_brillante, Marrón, 
    Terracota, Rosa_oscuro, Lila, Amarillo_opaco, Caqui, Gris_medio, 
    Lavanda, Amarillo_verdoso, Verde_lima, Menta, Cian_pálido_brillante, 
    Rojo_brillante, Carmesí, Magenta_oscuro, Magenta_brillante, Naranja_rojizo, 
    Coral, Rosa_intenso, Rosa_neón, Naranja_dorado, Melocotón, Rosa_claro, 
    Rosa_pastel, Amarillo_brillante, Amarillo_neón, Amarillo_pastel, Blanco
};

const uint8_t ROJO     = 0b110000;
const uint8_t ROJO_    = 0b100000;
const uint8_t ROJO__   = 0b010000;
const uint8_t VERDE    = 0b001100;
const uint8_t VERDE_   = 0b001000;
const uint8_t VERDE__  = 0b000100;
const uint8_t AZUL     = 0b000011;
const uint8_t AZUL_    = 0b000010;
const uint8_t AZUL__   = 0b000001;
const uint8_t AMARILLO = 0b111100; // ROJO + VERDE;
const uint8_t TURQUESA_ = 0b001010; // VERDE_ + AZUL_: steps con plock del encoder pulsado

uint8_t countBits(uint8_t valor) {
    uint8_t count = 0;
    while (valor) {
        count += valor & 1;
        valor >>= 1;
    }
    
    // Mapear: 1 bit→1, 2-3 bits→2, 4-5 bits→3, 0 bits→0
    if (count == 0) return 0;
    if (count == 1) return 1;
    if (count <= 3) return 2;
    return 3;  // 4-5 bits
}

uint8_t convertPatternAColor(uint16_t pattern) {
    // Extraer cada sección de bits
    uint8_t rojoSection  = (pattContent[pattern] >> 11) & 0b11111;  // bits 15-11
    uint8_t verdeSection = (pattContent[pattern] >> 6)  & 0b11111;  // bits 10-6
    uint8_t azulSection  = pattContent[pattern] & 0b111111;         // bits 5-0
    
    // Contar bits activos en cada sección y mapear a intensidad
    uint8_t rojo  = countBits(rojoSection);
    uint8_t verde = countBits(verdeSection);
    uint8_t azul  = countBits(azulSection);
    
    // Combinar: RRGGBB
    return (rojo << 4) | (verde << 2) | azul;
}

// memoria de los colores para ahorrar mensajes x serial...
uint8_t controllerLeds[ENC_NOTE];// [ENC_CHANCE];

#define MASTER_TRACK_BREAK if(masterSelect == true) break;

// de los 16 steps visibles, los que tienen plock en el parámetro del encoder del core pulsado
FLASHMEM
static uint16_t heldEncPlockSteps()
{
    const uint8_t param = heldEncParam();
    if(param == NO_PARAM) return 0;
    if(masterSelect == true && param < PROJECT_TEMPO_PARAM) return 0; // el grid muestra el master track

    const uint8_t lane = plockLane(param);
    if(lane >= MAX_MOD_LANES) return 0;

    uint16_t steps = 0;
    for(uint8_t i = 0; i < 16; i++)
    {
        if(plockLaneVal(param, lane, i + (selBank * 16)) != USE_STORED_VALUE) bitSet(steps, i);
    }
    return steps;
}

FLASHMEM
void drawControlGrid() // rgb
{
    const uint16_t heldPlockSteps = heldEncPlockSteps(); // antes de cambiar selTrack a MASTER_TRACK
    uint8_t selTrackMem = selTrack;
    uint8_t selPattMem = selPatt;
    if(masterSelect == true) 
    {
        selTrack = MASTER_TRACK;
        selPatt = seq.actPatt[MASTER_TRACK];
    }
    uint8_t color;
    for (int i = 0; i < 16; i++)
    {
        color = 0;
        switch(selMenuController)
        {
            case ISO_MODE:
            if(seq.liveRecord != LIVE_RECORD_OFF)
            {
                MASTER_TRACK_BREAK
                const uint8_t key = ((3 - (i / 4)) * 4) + (i % 4);
                if(chan[selTrack].followProjectScale != 0)
                {
                    const uint8_t numNotes = notesOnScale[chan[selTrack].followProjectScale];
                    color = noteToColor[scaleNotes[chan[selTrack].followProjectScale][key % numNotes] % 12];
                }
                else // chromatic
                {
                    color = noteToColor[key % 12];
                }

                // la tecla se pone blanca si la nota coincide
                if(seq.out[selTrack] == true)
                {
                    uint8_t keyNote;
                    if(chan[selTrack].followProjectScale != 0)
                    {
                        const uint8_t numNotes = notesOnScale[chan[selTrack].followProjectScale];
                        keyNote = scaleNotes[chan[selTrack].followProjectScale][key % numNotes] % 12;
                    }
                    else
                    {
                        keyNote = key % 12;
                    }
                    if(seq.note[selTrack] % 12 == keyNote) color = 0b00111111;
                }
                break;
            }
            else selMenuController = STEP_ON;
            [[fallthrough]];
            
            case STEP_MENU:
            case STEP_ON ...NOTE_RANGE:
            case LENGTH ...VEL_RANGE:
            case EUCLIDEAN ...PLAY_MODE:
                {
                    if(seq.pos[selTrack] == i + (selBank * 16))
                    {
                        color |= 0b101010 * (seq.playIng || blink); //ROJO; blanco medio
                    }
                    // encoder del core pulsado: sus plocks en lugar del estado del step
                    if(bitRead(heldPlockSteps, i) == true)
                    {
                        color |= TURQUESA_;
                        break;
                    }
                    MASTER_TRACK_BREAK
                    {
                        // step del usuario: rojo medio; solo euclidiano: rojo tenue
                        const uint8_t show = stepShow(seq.actPatt[selTrack], selTrack, i + (selBank * 16));
                        if(show == 1) color |= ROJO_;
                        else if(show == 2) color |= ROJO__;
                    }
                    if(bitRead(selectedSteps, i + (selBank * 16)) == true || apply2All == true)
                    {
                        color |= AZUL_; // AZUL;
                    }
                }
                
                
                /*
                // test casos espciales 
                // VELOCITY:    
                if(seq.pos[selTrack] == i + (selBank * 16))
                {
                    color = 0b111111;
                }
                else
                {
                    if(bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[i + (selBank * 16)].nChance, STEP_ON_BIT) == true)
                    {
                        color |= VERDE__;
                        switch (selParam) // aunque no tenemos note, vel..en params...
                        {
                            case NOTE_PARAM:
                            color = pat[seq.actPatt[selTrack]].trk[selTrack].step[i + (selBank * 16)].note;
                            break;
                            case VELOCITY_PARAM:
                            color = pat[seq.actPatt[selTrack]].trk[selTrack].step[i + (selBank * 16)].vel;
                            break;  
                            case LENGTH_PARAM:
                            color = pat[seq.actPatt[selTrack]].trk[selTrack].step[i + (selBank * 16)].leng;
                            break;
                        }
                    }
                    bitSet(color, 7);
                    // if(bitRead(selectedSteps, i + (selBank * 16)) == true)
                    // {
                        //     color |= AZUL__;
                        // }
                    }
                */
                break;
            case TRIPLETS:
                if(bitRead(pat[seq.actPatt[MASTER_TRACK]].master.triplets, (i + (selBank * 16)) / 4 ) == true)
                {
                    color |= AZUL_;// AZUL;
                }
                if(seq.pos[selTrack] == i + (selBank * 16))
                {
                    color |= 0b101010 * (seq.playIng || blink); //ROJO; blanco medio
                }
                MASTER_TRACK_BREAK
                if(stepShow(seq.actPatt[selTrack], selTrack, i + (selBank * 16)) != 0)
                {
                    color |= ROJO__; // VERDE;
                }
                
                break;
            case CHORDS_TRACK:
                if(prj.chordSystem == CHORD_TRACK_DEF) // pongo < por el mod input
                {
                    if (bitRead(pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[i + (selBank * 16)], STEP_ON_BIT) == true)
                    {
                        color = noteToColor[READFROM(pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[i + (selBank * 16)], 0, 7)];
                    }
                }
                else // sistema de colores expert:
                if(prj.chordSystem == CHORD_TRACK_EXPERT) 
                {
                    for(int x = 0; x < 12; x++)
                    {
                        if(bitRead(pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[i + (selBank * 16)], x) == true)
                        color += (x + 1);
                    }
                    if(color > 63) color = 63;
                }
                else if(prj.chordSystem == CHORD_TRACK_FROM_1ST_TRACK)
                {
                    if(bitRead(pat[seq.actPatt[0]].trk[0].step[i + (selBank * 16)].nChance, STEP_ON_BIT) == true)
                    color = ROJO;
                }

                if(seq.pos[MASTER_TRACK] == i + (selBank * 16))
                {
                    color |= 0b101010 * (seq.playIng || blink); 
                }

                if(bitRead(selectedSteps, i + (selBank * 16)) == true || apply2All == true)
                {
                    color |= AZUL_; // AZUL;
                }
                break;
            case ROLL_ON:
            case ROLL_CHANCE:
                MASTER_TRACK_BREAK
                if(seq.pos[selTrack] == i + (selBank * 16))
                {
                    color |= 0b101010 * (seq.playIng || blink); //ROJO;
                }
               
                if(bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[i + (selBank * 16)].rChance, STEP_ON_BIT) == true)
                {
                    color |= VERDE_; // VERDE;
                }
                if(bitRead(selectedSteps, i + (selBank * 16)) == true || apply2All == true)
                {
                    color |= AZUL_; //AZUL; 
                }
                if(stepShow(seq.actPatt[selTrack], selTrack, i + (selBank * 16)) != 0)
                {
                    color |= ROJO__; // VERDE__;
                }
                break;
            case SLIDE_ON:
            case SLIDE_CHANCE:
                MASTER_TRACK_BREAK
                if(seq.pos[selTrack] == i + (selBank * 16))
                {
                    color |= 0b101010 * (seq.playIng || blink); // ROJO;
                }
                
                if(bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[i + (selBank * 16)].sChance, STEP_ON_BIT) == true)
                {
                    color |= VERDE_; // VERDE;
                }
                if(bitRead(selectedSteps, i + (selBank * 16)) == true || apply2All == true)
                {
                    color |= AZUL_; // AZUL;
                }
                if(stepShow(seq.actPatt[selTrack], selTrack, i + (selBank * 16)) != 0)
                {
                    color |= ROJO__; // VERDE__;
                }
                break;
            case SOLO_MENU:
                if(bitRead(seq.solo, i) == true)
                color = ROJO;
                // sin break!!
                [[fallthrough]];
            case MUTE_MENU:
                if(bitRead(updateMutes, i) == true)
                {
                    color |= 0b101000 * blink;
                }
                else if(bitRead(seq.mute, i) == true)
                {
                    color |= 0b101000; //0b010100;
                }
                if(seq.outMon[i] == true)
                {
                    color |= ROJO;
                }
                break;
            case TRACK_MENU:
                if(masterSelect == false && 
                    (bitRead(selectedTracks, i) == true || (apply2AllTracks == true 
                        // &&  (selectedTracks & (selectedTracks - 1)) == 0
                        )))
                {
                    color |= AZUL_; // AZUL;
                }
                [[fallthrough]];
            case FILL_MENU:
                if(seq.outMon[i] == true)
                {
                    color |= ROJO;
                }
                break;
            case TRACK_MONITOR:
                if(seq.outMon[i] == true)
                {
                    color |= ROJO;
                }
                
                if((chan[i].monitor & 1) == true)
                {
                    color |= 0b100001;
                }
                break;
            case PATTERN_SELECT_MENU:
                if((seq.actPatt[selTrack] == i + (selBankPatt * 16)) && blink)
                {
                    color = 0b111111;
                }
                else if(seq.nextPatt[selTrack] == i + (selBankPatt * 16) && seq.actPatt[selTrack] != seq.nextPatt[selTrack] && !blink)
                {
                    color = 0b101010;
                }
                else
                {
                    color = convertPatternAColor(i + (selBankPatt * 16));
                }
                break;
            case PART_SELECT_MENU: // edit!
                if(seq.pattCount == i + (selBankPatt * 16) && blink) color = 0b111111;
                else if(part[prj.actPart][PART_SIZE] > i + (selBankPatt * 16))
                color = convertPatternAColor(part[prj.actPart][i + (selBankPatt * 16)]);
                break;
            case PART_SELECT_MENU_NO_EDIT:
                if((prj.actPart == i) && blink)
                {
                    color = 0b111111;
                }
                else
                {
                    color = part[i][PART_SIZE];
                }
                break;
            case MICRO_GRID:
                MASTER_TRACK_BREAK
                {
                    // mapeo: LEDs 0,1,2 (fila 1) y 4,5,6 (fila 2) → micro grid 0-5
                    int microIndex = (i < 3) ? i : (i == 3) ? -1 : i - 1;
                    if(microIndex >= 0 && microIndex < 6)
                    {
                        if(bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[selStep].dot, microIndex) == true)
                        {
                            color |= ROJO_; // VERDE;
                        }
                        else color |= 0b010100;

                        if(seq.pos[selTrack] == selStep && seq.ticCountMicro % 6 == microIndex)
                        {
                            color |= 0b101010; // ROJO;
                        }
                    }
                }
                break;
            case SIZE:
                if(seq.pos[selTrack] == i + (selBank * 16))
                {
                    color |= 0b101010 * (seq.playIng || blink); // playhead;
                }
                if(masterSelect == false)
                {
                    
                    if(pat[seq.actPatt[selTrack]].trk[selTrack].size >= (i + (selBank * 16)))
                    {
                        color |= VERDE_; 
                    }
                }
                else
                if(pat[seq.actPatt[selTrack]].master.size >= (i + (selBank * 16)))
                {
                    color |= VERDE_; 
                }

                break;
            case CLOCK_DIV:
                if(seq.pos[selTrack] == i + (selBank * 16))
                {
                    color |=  0b101010 * (seq.playIng || blink); // playhead
                }
                if(masterSelect == false)
                {
                    
                    if(pat[seq.actPatt[selTrack]].trk[selTrack].div >= (i + (selBank * 16)))
                    {
                        color |= VERDE_; 
                    }
                }
                else
                if(pat[seq.actPatt[selTrack]].master.div >= (i + (selBank * 16)))
                {
                    color |= VERDE_; 
                }
                break;
                
            case SCENE_MENU ...COPY_TRACK_TO_ALL_SCENES:
                if(i == selScene)
                {
                    color |= 52; 
                }
                break;
            case SHUFFLED_TRACKS:
                if(seq.outMon[i] == true)
                {
                    color |= ROJO;
                }

                if(bitRead(prj.swingTracks, i) == true)
                {
                    color |= AZUL_; // ROJO;
                }
                break;
        }
        // aqui comprobar si el color ha cambiado y mandar el mensaje...
        if(controllerLeds[i + BUTT_GRID_1] != color)
        {
            writeControllerLed(i + BUTT_GRID_1, color);
            controllerLeds[i + BUTT_GRID_1] = color;
        }
    }

    selTrack = selTrackMem;
    selPatt = selPattMem;
   
}

FLASHMEM
void drawControlLeds()
{
    if(seq.playIng == true && followPlayhead == true)
    {
        selBank = seq.pos[selTrack] / 16;
        if(masterSelect == true) selBank = seq.pos[MASTER_TRACK] / 16;
    }
    uint8_t color; 
    for(int i = BUTT_SHIFT; i < BUTT_GRID_1; i++)
    {
        color = 0;
        switch(i)
        {
            case BUTT_SHIFT:
                color = VERDE * buttonRef[BUTT_SHIFT];
                break;
            case BUTT_TRACK_SELECT:
                if (((selectedTracks & (selectedTracks - 1)) != 0 || apply2AllTracks == true) 
                && blink == true)
                {
                    color = ROJO;
                }
                else if(selMenuController == TRACK_MENU)
                {
                    if(seq.liveRecord == LIVE_RECORD_ARM) color = VERDE * blink;
                    else color = VERDE;
                }
                break;
            case BUTT_PATTERN:
                // indicar aqui multipattern
                if((selMenuController == PATTERN_SELECT_MENU))
                {
                    color = (VERDE * !seq.multiPattern) + (ROJO * seq.multiPattern);
                }
                break;
            case BUTT_STEP:
                if ((selectedSteps != 0 || apply2All == true) && blink == true)
                color = ROJO;
                else if(selMenuController == ISO_MODE)
                {
                    if(seq.liveRecord == LIVE_RECORD_ARM) color = VERDE * blink;
                    else if(seq.liveRecord == LIVE_RECORD_ON) color = VERDE;
                }
                else if (selMenuController == STEP_ON || 
                    (selMenuController >= SLIDE_ON && selMenuController <= ROLL_CHANCE) 
                    || selMenuController == MICRO_GRID
                    || selMenuController == TRIPLETS
                    || selMenuController == CHORDS_TRACK   // los steps del master
                    )
                {
                    color = VERDE;
                }
                
                break;
            case BUTT_FILL:
                color = (VERDE * (selMenuController == FILL_MENU)); // + (ROJO * (selMenuController == ROLL_ON));
                // fill desde el teclado: parpadea verde (sin grabar) o rojo (grabando)
                if(seq.fillIso && seq.liveRecord != LIVE_RECORD_OFF) color = blink ? (seq.liveRecord == LIVE_RECORD_ON ? ROJO : VERDE) : 0;
                break;
            case BUTT_REC: // rec
                color = (ROJO * (seq.liveRecord == LIVE_RECORD_ON && blink == true)) + (VERDE * (seq.liveRecord == LIVE_RECORD_ARM)); //  && blink == true));
                break;
            case BUTT_MUTE:
                color = (VERDE * (selMenuController == MUTE_MENU)) + (ROJO * (selMenuController == SOLO_MENU));
                break;
            case BUTT_BANK_A ...BUTT_BANK_D:
                switch(selMenuController)
                {
                    case FILL_MENU:
                    {
                        // mostrar patrón de roll para cada banco
                        // BANK_D = fill normal (solo micro 0), BANK_C/B/A = roll 0/1/2
                        uint8_t rollIndex = BUTT_BANK_D - i;
                        if(seq.playIng == true)
                        {
                            if(rollIndex == 0)
                            {
                                // fill normal: solo parpadea en micro step 0
                                color = ((seq.ticCountMicro % 6) == 0) ? 0b010101 : 0;
                            }
                            else
                            {
                                // parpadea según el patrón de roll
                                color = bitRead(seq.defRollPatt[rollIndex - 1], seq.ticCountMicro % 6) ? 0b010101 : 0;
                            }
                            // resaltar el fillType seleccionado
                            if(seq.fillType == rollIndex)
                            {
                                color = (color == 0) ? 0 : 0b111111;
                            }
                        }
                        else if(seq.fillType == rollIndex) color = 0b111111;
                    }    
                        break;
                    
                    case TRACK_MENU:
                        color |= AZUL; 
                        break;

                    case MUTE_MENU:
                    case SOLO_MENU:
                        color |= 0b101000;
                        break;

                    case TRACK_MONITOR:
                        color |= 0b100001;
                        break;

                    case SCENE_MENU ...LINK_SCENE_TO_PATTERN:
                        color |= 52; 
                        break;

                    case PART_SELECT_MENU_NO_EDIT: 
                        color = 0b111111;
                        break;
                    
                    case PART_SELECT_MENU:
                    case PATTERN_SELECT_MENU:
                        if(selBankPatt == (i - BUTT_BANK_A)) color = VERDE;
                        // en marcha y viendo otro banco: el del patrón que suena (o, en PART EDIT, el del slot de la parte) parpadea, como en STEP
                        else if(seq.playIng && (selMenuController == PATTERN_SELECT_MENU
                            ? seq.actPatt[masterSelect ? MASTER_TRACK : selTrack] / 16 == (i - BUTT_BANK_A)
                            : selPart == prj.actPart && seq.pattCount / 16 == (i - BUTT_BANK_A)))
                            color = VERDE * blink;
                        break;

                    case ISO_MODE:
                        if(seq.liveRecord != LIVE_RECORD_OFF)
                        {
                            switch(octaveOffset)
                            {
                                case 0:
                                    color = (i == BUTT_BANK_D) * 0b010011;
                                    break;
                                case 1:
                                    color = (i == BUTT_BANK_C) * 0b000011;
                                    break;
                                case 2:
                                    color = (i == BUTT_BANK_B) * 0b000111;
                                    break;
                                case 3:
                                    color = (i == BUTT_BANK_A) * 0b001011;
                                    break;
                                case 4:
                                    color = (i == BUTT_BANK_D) * 0b001110;
                                    break;
                                case 5:
                                    color = (i == BUTT_BANK_C) * 0b001101;
                                    break;
                                case 6:
                                    color = (i == BUTT_BANK_B) * 0b001100;
                                    break;
                                case 7:
                                    color = (i == BUTT_BANK_A) * 0b011100;
                                    break;
                                case 8:
                                    color = (i == BUTT_BANK_D) * 0b101100;
                                    break;
                                case 9:
                                    color = (i == BUTT_BANK_C) * 0b111000;
                                    break;
                                case 10:
                                    color = (i == BUTT_BANK_B) * 0b110100;
                                    break;
                            }
                            break;
                        }
                        else selMenuController = STEP_ON;
                        __attribute__((fallthrough));
                    case STEP_MENU ...MICRO_GRID:
                    case CHORDS_TRACK:
                    {
                        const uint8_t selTrackMem = selTrack;
                        if(masterSelect == true) selTrack = MASTER_TRACK;
                        {
                            if(selBank == (i - BUTT_BANK_A))
                            {
                                color = ROJO;
                            }
                            else if(seq.playIng && (seq.pos[selTrack] / 16 == (i - BUTT_BANK_A)))
                            {
                                color = ROJO * blink;
                            }
                        }
                        selTrack = selTrackMem;
                    }
                        break;
                    
                    case SIZE:
                    case CLOCK_DIV:
                    {
                        const uint8_t selTrackMem = selTrack;
                        if(masterSelect == true) selTrack = MASTER_TRACK;
                        if(selBank == (i - BUTT_BANK_A))
                        {
                            color = ROJO;
                        }
                        else if(seq.playIng && (seq.pos[selTrack] / 16 == (i - BUTT_BANK_A)))
                        {
                            color = ROJO * blink;
                        }
                        selTrack = selTrackMem;
                    }
                        break;  

                }
                break;
            case BUTT_SELECT: // select
                if ((((selectedTracks & (selectedTracks - 1)) != 0 || apply2AllTracks == true) && blink == true)
                    || ((selectedSteps != 0 || apply2All == true) && blink == true))
                color = ROJO;
                else 
                if(buttonRef[BUTT_SELECT] == true)
                color = VERDE;
                break;
            
        }

        if(controllerLeds[i] != color)
        {
            writeControllerLed(i, color);
            controllerLeds[i] = color;
        }
    }
}

#ifdef ARK_DEBUG
elapsedMicros mainLoopTimer;
elapsedMicros singleLoopTimer;
uint32_t mainLoop;
uint32_t singleLoop;
#endif
uint16_t keyStepRef;        // teclas del grid con un step pulsado (un bit por tecla)
#ifdef BANK_HOLD_SELECT
// Banco mantenido: pasado LONG_PRESS, como en los steps, sus 16 steps quedan seleccionados mientras dura,
// y al soltarlo vuelve la selección de antes. Un toque solo cambia de banco.
int16_t bankHoldButton = -1;
bool bankHoldActive = false;
uint64_t bankHoldSavedSteps = 0;
#endif

FLASHMEM
void stepSelect(uint8_t stepNumber, bool keyState, bool multiSelectKey)
{
    if(keyState)
    {
        apply2All = false;
        if(keyStepRef == 0 && multiSelectKey == false) selectedSteps = 0;
        else if(multiSelectKey == true && (selectedTracks & (selectedTracks - 1)))
        {
            // deseleccionamos por si hay multitrack!
            uint8_t tempBank  = selBank;
            buttonRef[BUTT_SELECT] = false;
            selectTrack(selTrack);
            buttonRef[BUTT_SELECT] = true;
            selBank = tempBank;
        }
        
        bitSet(keyStepRef, stepNumber % 16);
        gridKey[stepNumber % 16].step = stepNumber;
        bitSwap(selectedSteps, stepNumber); 
        selStep = stepNumber;

        // poner playhead:
        if(seq.playIng == false) seq.pos[selTrack] = selStep;
        
        // seleccionar por parámetros
        if(buttonRef[BUTT_STEP] == true && multiSelectKey == true)
        {
            selectedSteps = 0;
            bitSet(selectedSteps, stepNumber);
            for(int i = 0; i < MAX_STEPS; i++)
            {
                switch(selMenu)
                {
                    case NOTE:
                        if(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].note ==
                            pat[seq.actPatt[selTrack]].trk[selTrack].step[i].note)
                            bitSet64(selectedSteps, i);
                        break;
                    case NOTE_PROB:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].noteProb, 0, 3) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].noteProb, 0, 3))
                            bitSet64(selectedSteps, i);
                        break;
                    case NOTE_RANGE:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].noteProb, 3, 5) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].noteProb, 3, 5))
                            bitSet64(selectedSteps, i);
                        break;
                    case VELOCITY:
                        if(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].vel ==
                            pat[seq.actPatt[selTrack]].trk[selTrack].step[i].vel)
                            bitSet64(selectedSteps, i);
                        break;
                    case VEL_PROB:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].velProb, 0, 3) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].velProb, 0, 3))
                            bitSet64(selectedSteps, i);
                        break;
                    case VEL_RANGE:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].velProb, 3, 5) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].velProb, 3, 5))
                            bitSet64(selectedSteps, i);
                        break;
                    case LENGTH:
                        if(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].leng ==
                            pat[seq.actPatt[selTrack]].trk[selTrack].step[i].leng)
                            bitSet64(selectedSteps, i);
                        break;
                    case LENGTH_PROB:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].lengProb, 0, 3) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].lengProb, 0, 3))
                            bitSet64(selectedSteps, i);
                        break;
                    case LENGTH_RANGE:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].lengProb, 3, 5) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].lengProb, 3, 5))
                            bitSet64(selectedSteps, i);
                        break;
                    case STEP_ON:
                        if(bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].nChance, STEP_ON_BIT) ==
                            bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].nChance, STEP_ON_BIT))
                            bitSet64(selectedSteps, i);
                        break;
                    case STEP_CHANCE:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].nChance, 0, 7) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].nChance, 0, 7))
                            bitSet64(selectedSteps, i);
                        break;
                    case SLIDE_ON:
                        if(bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].sChance, STEP_ON_BIT) ==
                            bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].sChance, STEP_ON_BIT))
                            bitSet64(selectedSteps, i);
                        break;
                    case SLIDE_CHANCE:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].sChance, 0, 7) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].sChance, 0, 7))
                            bitSet64(selectedSteps, i);
                        break;
                    case ROLL_ON:
                        if(bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].rChance, STEP_ON_BIT) ==
                            bitRead(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].rChance, STEP_ON_BIT))
                            bitSet64(selectedSteps, i);
                        break;
                    case ROLL_CHANCE:
                        if(READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[stepNumber].rChance, 0, 7) ==
                            READFROM(pat[seq.actPatt[selTrack]].trk[selTrack].step[i].rChance, 0, 7))
                            bitSet64(selectedSteps, i);
                        break;
                }
            }
        }
    }
    else 
    {
        // release: solo si esa tecla seleccionó un step (si no, gridKey[].step tiene un valor viejo)
        if(bitRead(keyStepRef, stepNumber % 16) == true)
        {
            bitClear(keyStepRef, stepNumber % 16);
            if(!multiSelectKey) bitClear64(selectedSteps, gridKey[stepNumber % 16].step);
        }
    }
}

FLASHMEM
void selectTrack(int8_t track)
{
    if(track == MASTER_TRACK && masterSelect == true) return;   // ya estamos en el master (si no, acabaría en el track 17)
    apply2AllTracks = false;
    editContOpt = false;
    if(followOnTrackChange) { selBank = 0; followPlayhead = true; } // OFF: el banco y el follow, como estaban
    selPage = 0;

    // cuando venimos del master track (PREV/NEXT ya piden 15 o 0):
    if(masterSelect == true)
    {
        const uint8_t memControlMenu = selMenuController;
        if(selMenu == CHORDS_TRACK)
        {
            // setMenu(STEP_MENU_JON) pone el controller en STEP_ON y desarmaría la grabación (ISO): se conservan
            const uint8_t memLiveRecord = seq.liveRecord;
            setMenu(STEP_MENU_JON);
            if(memControlMenu != CHORDS_TRACK)
            {
                selMenuController = memControlMenu;
                seq.liveRecord = memLiveRecord;
            }
        }
        else if(memControlMenu == CHORDS_TRACK) selMenuController = STEP_ON;

        masterSelect = false;
        selPatt = seq.actPatt[track];
    }
    // venimos de otro track y llegamos al master:
    else if(track == - 1 || track == MAX_TRACKS)
    {
        const uint8_t memControlMenu = selMenuController;
        if(menu.getCurrentMenu()->id == STEP_MENU_JON)
        {
            // enterAndMake pone el controller en CHORDS_TRACK antes del check de setMenu y desarmaría la grabación (ISO): se conserva
            const uint8_t memLiveRecord = seq.liveRecord;
            setMenu(CHORDS_TRACK, true);
            selMenuControllerOld = selMenuController;
            selMenuController = selMenu;
            if(memControlMenu != STEP_ON)
            {
                selMenuController = memControlMenu;
                seq.liveRecord = memLiveRecord;
            }
        }
        else if(memControlMenu == STEP_ON) selMenuController = CHORDS_TRACK;
        
        track = 0;
        masterSelect = true;
        selPatt = seq.actPatt[MASTER_TRACK];

    }
    else 
    {
        masterSelect = false;
        selPatt = seq.actPatt[track];
    }


    // caso especial para cv_input_x cuando estemos grabando
    // añadir un método también en el boton de grabar
    if(seq.liveRecord != LIVE_RECORD_OFF && (chan[selTrack].monitor & 1) == false)
    {
        trackSource[selTrack] = selTrack; 
    }

    if(buttonRef[BUTT_SELECT] == false) 
    {
        selectedTracks = 0;
        bitSet(selectedTracks, track);
        selTrack = track;
    }
    else // multiselección de tracks
    {
        // deseleccionamos steps para q no haya multiselección de tracks y steps simultánea!
        selectedSteps = 0;
        // comprobar que hay más de un track seleccionado, si no, no podemos 'deseleccionar'
        uint16_t tempTracks = selectedTracks;
        bitSwap(tempTracks, track);
        if(tempTracks != 0)
        {
            selectedTracks = tempTracks;
            if(bitRead(selectedTracks, track) == true)
            {
                selTrack = track;
            }
            else if (selTrack == track) // hemos deseleccionado y el que había no vale, buscamos otro...
            {
                for(int i = 0; i < MAX_TRACKS; i++)
                {
                    if(bitRead(selectedTracks, i) == true)
                    {
                        selTrack = i;
                        break;
                    }
                }
            }
        }
    }

    // el banco que se conserva no puede pasar del último del track nuevo
    if(!followOnTrackChange)
    {
        const uint8_t lastBank = (masterSelect ? pat[seq.actPatt[MASTER_TRACK]].master.size : pat[seq.actPatt[selTrack]].trk[selTrack].size) / 16;
        if(selBank > lastBank) selBank = lastBank;
    }

    if(selMenu == DEVICE_MENU) updateDeviceScope();
    else if (selMenu == DEVICE_ADD  && specialUi == true) makeItSpecial();
    else if (selMenu == ROUTING_MATRIX && specialUi == true) routingFollowTrack();

    if(seq.liveRecord != LIVE_RECORD_OFF && chan[selTrack].trackInput >= SOURCE_LFO_1 
        && (chan[selTrack].monitor & 1) == false )
    {
        trackSource[selTrack] = chan[selTrack].trackInput;    
    }
}

FLASHMEM
void setScene(uint8_t newScene)
{
    newScene = constrain(newScene, 0, MAX_SCENES - 1);
    // para que se de la vuelta sería esto:
    // newScene %= MAX_SCENES;

    if(newScene != selScene)
    {
        // trkScn version:
        seq.actScene = newScene;
        selScene = seq.actScene;
        for(int t = 0; t < MAX_TRACKS; t++)
        {
            uint8_t* scnData = (uint8_t*)&chan[t].scn[selScene];
            for(int p = 0; p < 16; p++)
            {
                if(bitRead(trkScnLaned[t], p) == false)
                {
                    trkScn[t][p] = scnData[p];
                }
            }
            if(deviceInfo[t] & DIRECT_PLOCKS)
            {
                for(int p = TRKSCN_DEV_1; p <= TRKSCN_DEV_8; p++)
                {
                    if(bitRead(trkScnLaned[t], p) == false)
                    {
                        sendParam(t, p, seq.calcMod(t, DEV_1_PARAM + p, trkScn[t][p])); // con su modulación
                    }
                }
            }
        }
    }
}

// FLASHMEM // sin esto porque corre con el seq etc
void updateScene(uint8_t param, uint8_t track = selTrack)
{
    // esta funcion espera que el param 0 sea deviceParam[0]
    
    // esta comprobación podría no ser necesaria
    // depende de donde llamemos a la funcion...
    if(bitRead(trkScnLaned[track], param) == false)
    {
        if(param >= TRKSCN_DEV_1 && param <= TRKSCN_MIX_FX2)
        {
            uint8_t* scnData = (uint8_t*)&chan[track].scn[selScene];
            trkScn[track][param] = scnData[param];    
        }
        else switch(param)
        {
            case TRKSCN_SLIDE_TIME:
                trkScn[track][param] = chan[track].slideTime;
                break;
            case TRKSCN_LFO_FREQ:
                trkScn[track][param] = chan[track].lfoFreq;
                break;
            case TRKSCN_LFO_WAVE:
                trkScn[track][param] = chan[track].lfoWave;
                break;
            case TRKSCN_LFO_AMP:
                trkScn[track][param] = chan[track].lfoAmp;
                break;
            case TRKSCN_LFO_OFFSET:
                trkScn[track][param] = chan[track].lfoOffset;
                break;
            case TRKSCN_LFO_PHASE:
                trkScn[track][param] = chan[track].lfoPhase;
                break;
            case TRKSCN_LFO_RANGE:
                trkScn[track][param] = chan[track].lfoRange;
                break;
            case TRKSCN_LFO_RESET:
                trkScn[track][param] = chan[track].lfoReset;
                break;
        }
    }
    // los devices DIRECT_PLOCKS no usan noteon para actualizar
    // en mainEdit estamos duplicando 'setParam'
    // pero esto es necesario para los plocks
    if((deviceInfo[track] & DIRECT_PLOCKS) 
        && param >= TRKSCN_DEV_1 && param <= TRKSCN_DEV_8)
    {
        sendParam(track, param, seq.calcMod(track, DEV_1_PARAM + param, trkScn[track][param])); // con su modulación
    }
}

#define MASTER_TRACK_EDIT_FIX if(masterSelect == true) {return;}

// Step pulsado en el grid y apagado: al editarlo se enciende (igual que STEP_ON) y, si queda fuera, la pista
// crece hasta su bloque de 16. En las pistas (nota, velocity, chance) también se le pone micro step; con
// chords = true es la pista de acordes del master track (root, tipo). Pulsar un step pone apply2All a false.
// Con un banco mantenido (BANK_HOLD_SELECT) no se enciende nada.
FLASHMEM
static void turnOnHeldStep(uint8_t i, bool chords = false)
{
    if(bitRead(selectedSteps, i) == false) return;
    #ifdef BANK_HOLD_SELECT
    if(bankHoldActive) return;   // selección del banco mantenido: se edita sin encender, como con apply2All
    #endif
    if(chords)
    {
        uint16_t& chord = pat[selPatt].master.chordTrack[i];
        if(bitRead(chord, STEP_ON_BIT) == true) return;
        bitSet(chord, STEP_ON_BIT);   // la copia para el undo ya la hace el case CHORDS_TRACK
    }
    else
    {
        auto& step = pat[selPatt].trk[selTrack].step[i];
        if(bitRead(step.nChance, STEP_ON_BIT) == true) return;
        backupSystem.autoBackupTrack(selTrack, selPatt);
        bitSet(step.nChance, STEP_ON_BIT);
        if((step.dot & DOT_GRID_MASK) == 0) step.dot |= 1;   // sin tocar la marca de borrado del euclidiano
    }
    uint8_t& size = chords ? pat[selPatt].master.size : pat[selPatt].trk[selTrack].size;
    if(size < i) size = (((i / 16) + 1) * 16) - 1;
}

// MIDI Perform (GLOBAL CONFIG > MIDI Perform y MIDI Edit). Las notas del puerto y canal elegidos (seq.handleNote) van al
// primero de estos usos:
//  1. Steps pulsados o seleccionados y MIDI Edit en NOTE o NOTE+VEL: escribe la nota (y la velocidad) como el encoder NOTE,
//     encendiendo el step pulsado y apagado. En la pista de acordes: el root (DEF, sin velocidad) o las notas del acorde
//     (EXPERT, midiScaleNoteOn). Con el secuenciador parado, la nota de una pista suena mientras se mantiene la tecla.
//  2. REC armado (suena sin grabar) o grabando: record() en la pista seleccionada.
//  3. Acordes en INPUT y la nota llega también por Chords MIDI In (chordIn): hace el acorde (midiScaleNoteOn).
// Si no (REC apagado y nada que editar, o el master seleccionado), la nota sigue (devuelve false) a Chords MIDI In y a la
// entrada MIDI de cada pista, como sin MIDI Perform.
// El destino se decide con la primera tecla: mientras quede alguna pulsada, las demás van al mismo sitio, y cada note off va
// donde fue su note on. Así no se cuelgan notas ni se descuadra la polifonía de los acordes si cambian los steps, la pista
// o REC con teclas pulsadas.
enum PerformDest : uint8_t { PERF_EDIT, PERF_ROOT, PERF_CHORD, PERF_PLAY };
static uint32_t performHeld[4];   // teclas pulsadas que han entrado por aquí, un bit por nota
static uint8_t  performDest;      // PerformDest en los 4 bits bajos, pista en los 4 altos

FLASHMEM
bool performNote(uint8_t note_, uint8_t vel, bool onOff, bool chordIn)
{
    uint32_t& held = performHeld[note_ >> 5];
    const uint32_t bit = 1UL << (note_ & 31);

    if(onOff == false)
    {
        if((held & bit) == 0) return false;   // su note on no pasó por aquí
        held &= ~bit;
        const uint8_t track = performDest >> 4;
        switch(performDest & 0x0F)
        {
            case PERF_EDIT:  if(seq.playIng == false) seq.playSynth(track, false); break;
            case PERF_CHORD: midiScaleNoteOff(); displayNeedsUpdate = true; break;
            case PERF_PLAY:  seq.record(track, false, note_); break;
        }
        return true;
    }

    if(held & bit) return true;   // note on repetido sin su note off: no se cuenta dos veces
    if((performHeld[0] | performHeld[1] | performHeld[2] | performHeld[3]) == 0)
    {
        // primera tecla: se decide el destino
        bool steps = midiEdit != PERFORM_EDIT_OFF && selectedSteps != 0 && apply2All == false;
        #ifdef BANK_HOLD_SELECT
        if(bankHoldActive) steps = false;
        #endif
        uint8_t dest;
        if(steps && selMenu == CHORDS_TRACK && prj.chordSystem == CHORD_TRACK_DEF)         dest = PERF_ROOT;
        else if(steps && selMenu == CHORDS_TRACK && prj.chordSystem == CHORD_TRACK_EXPERT) dest = PERF_CHORD;
        else if(steps && selMenu != CHORDS_TRACK && masterSelect == false)                 dest = PERF_EDIT;
        else if(seq.liveRecord != LIVE_RECORD_OFF && masterSelect == false)                dest = PERF_PLAY;
        else if(chordIn && prj.chordSystem == CHORD_TRACK_INPUT)                           dest = PERF_CHORD;
        else return false;
        performDest = dest | (selTrack << 4);
    }
    held |= bit;

    const uint8_t track = performDest >> 4;
    switch(performDest & 0x0F)
    {
        case PERF_EDIT:
            if(track == selTrack)   // los steps seleccionados son de la pista con la que empezó
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                for(uint8_t i = 0; i < MAX_STEPS; i++)
                {
                    if(bitRead(selectedSteps, i) == false) continue;
                    turnOnHeldStep(i);
                    pat[selPatt].trk[selTrack].step[i].note = note_;
                    if(midiEdit == PERFORM_EDIT_VEL) pat[selPatt].trk[selTrack].step[i].vel = vel;
                }
            }
            if(seq.playIng == false)
            {
                seq.note[track] = quantize(note_, projectScale[chan[track].followProjectScale]);
                seq.velocity[track] = pat[selPatt].trk[track].step[selStep].vel;
                seq.playSynth(track, true);
            }
            break;
        case PERF_ROOT:
            backupSystem.autoBackup(BACKUP_MASTER_TRACK, MASTER_TRACK, seq.actPatt[MASTER_TRACK], selPart);
            for(uint8_t i = 0; i < MAX_STEPS; i++)
            {
                if(bitRead(selectedSteps, i) == false) continue;
                turnOnHeldStep(i, true);
                WRITETO(pat[selPatt].master.chordTrack[i], 0, 7, note_ % 12);
            }
            if(seq.playIng == false) makeChord(pat[selPatt].master.chordTrack[selStep]);
            break;
        case PERF_CHORD:
            if(prj.chordSystem == CHORD_TRACK_EXPERT && polyphony == 0)
                backupSystem.autoBackup(BACKUP_MASTER_TRACK, MASTER_TRACK, seq.actPatt[MASTER_TRACK], selPart);
            midiScaleNoteOn(0, note_, vel);
            break;
        case PERF_PLAY:
            seq.record(track, true, note_, vel);
            break;
    }
    displayNeedsUpdate = true;
    return true;
}

static bool masterNoticeMenu();

FLASHMEM
void mainEdit(uint8_t encId, int8_t rawAmount, int8_t amount, uint8_t menuId)
{
    // con el master, las pantallas de aviso tapan la lista: no se edita nada que no se ve
    if(specialUi == false && masterNoticeMenu()) return;

    // editor general de todos los parámetros por su menuId
    switch(menuId)
    {
        case PROJECT_TEMPO:
        case TAP_TEMPO: // TEMPO va de 1 en 1 BPM, con aceleración; TAP-FINE, de 0.01 en 0.01 y sin ella
        {
            const bool fine = menuId == TAP_TEMPO;
            if(fine) amount = rawAmount;
            selParam = PROJECT_TEMPO_PARAM;
            if(seq.clockSource == CLOCK_INTERNAL || seq.clockSource == CLOCK_UNDEF)
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                prj.tempo = constrain(prj.tempo + (fine ? amount / 100.0f : (float)amount), 10.0f, 300.0f);
                if(!fine) prj.tempo = truncf(prj.tempo);
                seq.setTempo(prj.tempo); // ya reajusta el delay si está en Steps
            }
        }
            break;
        case SHUFFLE_AMOUNT:
            selParam = SHUFFLE_AMOUNT_PARAM;
            popUpTimer = 0; // no se pinta en la página de tempo: popup con el valor
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                prj.swingAmount = editParam(prj.swingAmount, amount, 100);
                shuffleAmount = prj.swingAmount; // paramLocks
                // seq.setTempo(prj.tempo); // esto para recalcular el ticSwingRef
                seq.setTempo(tempo); // esto para recalcular el ticSwingRef
            }
            break;
        case TEMPO_X:
            if(amount > 0) doubleTempo();
            else
            halfTempo();
            break;
        
        case CLOCK_IN_SET:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            prj.clockInSelect = editParam(prj.clockInSelect, rawAmount, MAX_CLOCK_IN_SETTINGS);
            clockInSettings = clockSettings[prj.clockInSelect];
            break;
        case CLOCK_OUT_SET:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            prj.clockOutSelect = editParam(prj.clockOutSelect, rawAmount, MAX_CLOCK_OUT_SETTINGS);
            clockOutSettings = clockSettingsOut[prj.clockOutSelect];
            break;
        case RESET_IN_SET:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            prj.resetInSettings = editParam(prj.resetInSettings, rawAmount, RESET_PATTERN);               
            break;
        case RESET_OUT_SET:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            prj.resetOutSettings = editParam(prj.resetOutSettings, rawAmount, RESET_CLOCK_DIVIDED + 127);               
            break;
        case EUCLIDEAN:
            MASTER_TRACK_EDIT_FIX
            selParam = EUCL_NUM_PARAM;
            {
                uint8_t backupType = BACKUP_TRACK;
                if(((selectedTracks & (selectedTracks - 1)) != 0 || apply2AllTracks == true) && seq.multiPattern == false)
                {
                    // múltiples tracks seleccionados:
                    backupType = BACKUP_PATTERN;
                }

                for(int t = 0; t < MAX_TRACKS; t++)
                {
                    if(bitRead(selectedTracks, t) == true || apply2AllTracks == true)
                    {
                        backupSystem.autoBackup(backupType, t, seq.actPatt[t], selPart);
                        //ponemos 64 max para 0=off y ajustar funciiones en seq
                        // modo de siempre: al pasar a OFF se limpian los steps que había escrito
                        // (modo máscara: vuelven los steps del usuario tal cual)
                        const bool euclMem = pat[seq.actPatt[t]].trk[t].euclDens > 1;
                        pat[seq.actPatt[t]].trk[t].euclDens = editParam(pat[seq.actPatt[t]].trk[t].euclDens, amount, 65);
                        if(pat[seq.actPatt[t]].trk[t].euclDens != 0) seq.euclFunct(t, true);
                        else if(euclMem && !euclMaskMode())
                        {
                            pat[seq.actPatt[t]].trk[t].euclDens = 1;
                            seq.euclFunct(t);
                            pat[seq.actPatt[t]].trk[t].euclDens = 0;
                        }
                    }
                }
            }
            break;
        case ROTATION:
            MASTER_TRACK_EDIT_FIX
            {
            selParam = EUCL_ROT_PARAM;
            uint8_t backupType = BACKUP_TRACK;
            if(((selectedTracks & (selectedTracks - 1)) != 0 || apply2AllTracks == true) && seq.multiPattern == false)
            {   // múltiples tracks seleccionados:
                backupType = BACKUP_PATTERN;
            }

            for(int t = 0; t < MAX_TRACKS; t++)
            {
                if(bitRead(selectedTracks, t) == true || apply2AllTracks == true)
                {
                    backupSystem.autoBackup(backupType, t, seq.actPatt[t], selPart);

                    if(pat[seq.actPatt[t]].trk[t].euclDens != 0)
                    {
                        pat[seq.actPatt[t]].trk[t].euclRot = editTrackParam(pat[seq.actPatt[t]].trk[t].euclRot, amount, 63);
                        seq.euclFunct(t, true);
                    }
                    else
                    {
                        // para que la variable rote sobre si misma, si > 63 -> 0 y si < 0 -> 63
                        uint8_t tempRot = editParam(pat[seq.actPatt[t]].trk[t].euclRot + 1, rawAmount, 65);
                        if(tempRot == 0)
                        {
                            tempRot = 63;
                        }
                        else if(tempRot == 65)
                        {
                            tempRot = 0;
                        }
                        else {tempRot--;}
                        
                        pat[seq.actPatt[t]].trk[t].euclRot = tempRot;
                        
                        if(amount > 0) 
                        {
                            seq.rotateSeq(t);
                        }
                        else 
                        {
                            seq.rotateSeqNeg(t);
                        }
                    }
                }
            }
            }
            break;
        case PLAY_MODE:
            MASTER_TRACK_EDIT_FIX
            selParam = PLAY_MODE_PARAM;
            {
                const uint8_t pMode = editParam(pat[selPatt].trk[selTrack].playMode, amount, PLAY_RANDOM_REPEAT);
                if(pMode != pat[selPatt].trk[selTrack].playMode)
                {
                    backupSystem.autoBackupTrack(selTrack, selPatt, selPart);
                    pat[selPatt].trk[selTrack].playMode = pMode;
                }
               
            }
            break;
        
        case CLOCK_DIV:
            selParam = CLOCK_DIV_PARAM;
            if(masterSelect == false)
            pat[selPatt].trk[selTrack].div = editTrackParam(pat[selPatt].trk[selTrack].div, amount, 63);
            else 
            {
                backupSystem.autoBackup(BACKUP_MASTER_TRACK, MASTER_TRACK,seq.actPatt[MASTER_TRACK], selPart);
                pat[seq.actPatt[MASTER_TRACK]].master.div = editParam(pat[seq.actPatt[MASTER_TRACK]].master.div, amount, 63);
            }
            break;
        case SIZE:
            selParam = SIZE_PARAM;
        if(masterSelect == false)
        {
            uint8_t backupType = BACKUP_TRACK;
            if(((selectedTracks & (selectedTracks - 1)) != 0 || apply2AllTracks == true) && seq.multiPattern == false)
            {// múltiples tracks seleccionados:
                backupType = BACKUP_PATTERN;
            }

            for(int t = 0; t < MAX_TRACKS; t++)
            {
                if(bitRead(selectedTracks, t) == true || apply2AllTracks == true)
                {
                    backupSystem.autoBackup(backupType, t, seq.actPatt[t], selPart);
                    pat[seq.actPatt[t]].trk[t].size = editParam(pat[seq.actPatt[t]].trk[t].size, amount, 63);
                    if(pat[seq.actPatt[t]].trk[t].euclDens != 0)
                    {
                        seq.euclFunct(t, true);
                    }
                    if(t == selTrack)
                    {
                        selBank = pat[seq.actPatt[t]].trk[t].size / 16;
                        followPlayhead = false;
                    }
                }
            }
        }
        else
        {
            uint8_t backupType = BACKUP_MASTER_TRACK;
            backupSystem.autoBackup(backupType, selTrack, seq.actPatt[MASTER_TRACK], selPart);
            pat[seq.actPatt[MASTER_TRACK]].master.size = editParam(pat[seq.actPatt[MASTER_TRACK]].master.size, amount, 63);
            
            {
                selBank = pat[seq.actPatt[MASTER_TRACK]].master.size / 16;
                followPlayhead = false;
            }
        }
            break;
        case MASTER_RESET: // lo aplica al patrón del master track
            backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, seq.actPatt[MASTER_TRACK], selPart);
            pat[seq.actPatt[0]].master.masterReset = editParam(pat[seq.actPatt[0]].master.masterReset, amount, MASTER_RESET_ON);
            break;
        
        case STEP_ON:
            // tendríamos que crear una función para esto...
            // de momento:
            MASTER_TRACK_EDIT_FIX
        
            backupSystem.autoBackupTrack(selTrack, selPatt);
            if(euclStepPress(selPatt, selTrack, selStep)) break;

            bitSwap(pat[selPatt].trk[selTrack].step[selStep].nChance, STEP_ON_BIT);
            // arrglar microGrid aqui
            if(bitRead(pat[selPatt].trk[selTrack].step[selStep].nChance, STEP_ON_BIT) == true)
            {
                if(pat[selPatt].trk[selTrack].size < selStep)
                {
                    pat[selPatt].trk[selTrack].size = (((selStep / 16) + 1) * 16) - 1;
                    
                }

                if ((pat[selPatt].trk[selTrack].step[selStep].dot & DOT_GRID_MASK) == 0)
                {pat[selPatt].trk[selTrack].step[selStep].dot |= 1;}
            }
            else if ((pat[selPatt].trk[selTrack].step[selStep].dot & DOT_GRID_MASK) == 1)
            {
                pat[selPatt].trk[selTrack].step[selStep].dot &= ~DOT_GRID_MASK;
            }
        
            break;
        case STEP_CHANCE:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);

            for(int i = 0; i < MAX_STEPS; i++)
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    turnOnHeldStep(i);   // step pulsado y apagado: se enciende
                    pat[selPatt].trk[selTrack].step[i].nChance = editChance(pat[selPatt].trk[selTrack].step[i].nChance, amount);
                }
            }
        }
            break;
        case SLIDE_CHANCE:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            for(int i = 0; i < MAX_STEPS; i++)
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].sChance = editChance(pat[selPatt].trk[selTrack].step[i].sChance, amount);
                }
            }
        }
            break;
        case ROLL_CHANCE:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            for(int i = 0; i < MAX_STEPS; i++)
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].rChance = editChance(pat[selPatt].trk[selTrack].step[i].rChance, amount);
                }
            }
        }
            break;
        case NOTE:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            {
                uint8_t q = NO_SCALE;
                if(chan[selTrack].followProjectScale == MAIN_SCALE) q = MAIN_SCALE;
                else if(chan[selTrack].followProjectScale == AUX_SCALE) q = AUX_SCALE;
                for(int i = 0; i < MAX_STEPS; i++) 
                {
                    if(bitRead(steps, i) == true || apply2All == true)
                    {
                        turnOnHeldStep(i);   // step pulsado y apagado: se enciende
                        pat[selPatt].trk[selTrack].step[i].note = editNote(pat[selPatt].trk[selTrack].step[i].note, amount, q);
                    }  
                }

                if(seq.playIng == false)
                {
                    seq.note[selTrack] = quantize(pat[selPatt].trk[selTrack].step[selStep].note, projectScale[chan[selTrack].followProjectScale]);
                    seq.velocity[selTrack] = pat[selPatt].trk[selTrack].step[selStep].vel;
                    seq.playSynth(selTrack, true);
                }
            }
        }
            break;
        
        case NOTE_PROB:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            for(int i = 0; i < MAX_STEPS; i++) 
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].noteProb = editProb(pat[selPatt].trk[selTrack].step[i].noteProb, amount);
                }
            }
        }
            break;
        case NOTE_RANGE:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);

            for(int i = 0; i < MAX_STEPS; i++) 
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].noteProb = 
                    editRange(pat[selPatt].trk[selTrack].step[i].noteProb, amount);
                }
            }
        }
            break;
        case MIXER_MENU:
            if(specialUi == true) 
            {
                selParam = MIXER_SEND2_PARAM - encId;
                if(masterSelect == false)
                {   
                    if(!autoParamLock(amount))
                    {
                        // el backup de scene usa backupPart
                        backupSystem.autoBackup(BACKUP_SCENE, selTrack, selPatt, selScene);
                        switch(encId)
                        {
                        case 0: 
                            chan[selTrack].scn[selScene].mixerFx2 = editParam(chan[selTrack].scn[selScene].mixerFx2, amount, 127);
                            break;
                        case 1: 
                            chan[selTrack].scn[selScene].mixerFx1 = editParam(chan[selTrack].scn[selScene].mixerFx1, amount, 127);
                            break;
                        case 2: 
                            chan[selTrack].scn[selScene].mixerPan = editParam(chan[selTrack].scn[selScene].mixerPan, amount, 126);
                            break;
                        case 3: 
                            chan[selTrack].scn[selScene].mixerVol = editParam(chan[selTrack].scn[selScene].mixerVol, amount, 127);
                            break;
                        }
                        updateScene(selParam - DEV_1_PARAM);
                        if((deviceInfo[selTrack] & IS_DEVICE) && !(deviceInfo[selTrack] & IS_CV))
                        applyMixerParams(selTrack);
                        
                    }
                }
                else switch(selParam) 
                {
                    case MIXER_VOL_PARAM:
                    {
                        backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                        prj.masterVol = editParam(prj.masterVol, amount, 127);
                        masterMixer.setMasterVolume(volumeTable[prj.masterVol]);
                    }
                        break;
                    
                    case MIXER_SEND1_PARAM:
                    {
                        backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                        prj.revReturn = editParam(prj.revReturn, amount, 127);
                        applyFxReturns(); // al MIX o al SUB, según la ruta de AUX1
                    }
                        break;

                    case MIXER_SEND2_PARAM:
                    {
                        backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                        prj.delReturn = editParam(prj.delReturn, amount, 127);
                        applyFxReturns(); // al MIX o al SUB, según la ruta de AUX2
                    }
                        break;

                    case MIXER_PAN_PARAM:
                    {
                        backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                        prj.delToRev = editParam(prj.delToRev, amount, 127);
                        masterMixer.gainAux1(18, volumeTable[prj.delToRev]);
                        masterMixer.gainAux1(19, volumeTable[prj.delToRev]);
                    }
                        break;
                }
            }
            break;
        case ENABLE_LIMITER:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            prj.enableLimiter = !prj.enableLimiter;
            masterMixer.setLimiter(prj.enableLimiter, prj.limiterGain / 100.0f);
            break;
        case LIMITER_GAIN:
        {
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            int temp = prj.limiterGain + amount;
            prj.limiterGain = constrain(temp, 0, 250);
            masterMixer.setLimiter(prj.enableLimiter, prj.limiterGain / 100.0f);
        }
            break;
        case ENABLE_COMP:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            prj.compOn = !prj.compOn;
            masterMixer.setCompressor(prj.compOn);
            break;
        case COMP_THRESHOLD:
        {
            popUpTimer = 0;
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            int x = prj.compThreshold - amount;
            prj.compThreshold = constrain(x, 0, 250);
            masterMixer.setCompressorThreshold(-prj.compThreshold * 0.2f); 
        }
            break;
        case COMP_RATIO:
        {
            popUpTimer = 0;
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            int x = prj.compRatio + amount;
            prj.compRatio = constrain(x, 10, 250);
            masterMixer.setCompressorRatio(prj.compRatio * 0.1f);
        }
            break;
        case COMP_ATTACK:
        {
            popUpTimer = 0;
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            int x = prj.compAtack + amount;
            prj.compAtack = constrain(x, 0, 250);
            float atkMs = 0.2f * powf(350.0f, prj.compAtack / 250.0f);      // 0.2 - 70 ms
            masterMixer.setCompressorAttack(atkMs * 0.001f);
        }
            break;
        case COMP_DECAY:
        {
            popUpTimer = 0;
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            int x = prj.compDecay + amount;
            prj.compDecay = constrain(x, 0, 250);
            float relMs = 38.0f * powf(36.842f, prj.compDecay / 250.0f);    // 38 - 1400 ms
            masterMixer.setCompressorRelease(relMs * 0.001f);
        }
            break;
        // MIX y SIDECHAIN van en ext (EXTRA.DAT), que el undo de proyecto no copia: sin autoBackup
        case COMP_MIX:
        {
            popUpTimer = 0;
            int x = compMix() + amount;
            setCompMix(constrain(x, 0, 100));
            masterMixer.setCompressorMix(compMix() * 0.01f);
        }
            break;
        case COMP_SC:
        {
            popUpTimer = 0;
            int x = compSc() + rawAmount; // de una en una
            ext.comp2[1] = constrain(x, 0, COMP_SC_SUB);
            applyCompSidechain();
        }
            break;
        case COMP_SC_HP:
        {
            popUpTimer = 0;
            ext.comp2[3] = constrain(compScHp() + rawAmount, 0, COMP_SC_HP_MAX); // de paso en paso
            applyCompScHp();
        }
            break;
        case COMP_MAKEUP:
        {
            popUpTimer = 0;
            int x = compMakeup() + rawAmount; // de 0.5 dB en 0.5 dB
            ext.comp2[2] = constrain(x, 0, COMP_MAKEUP_MAX);
            applyCompMakeup();
        }
            break;
        case REVERB_TIME ...DELAY_LP:
        {
            popUpTimer = 0;
            selParam = menuId - REVERB_TIME + REVERB_TIME_PL;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                const uint8_t fxp = menuId - REVERB_TIME;
                // el tiempo del delay en Steps se para donde se llega a los 2 s del delay
                const uint8_t fxMax = menuId == DELAY_TIME ? delayStepsMax() : 127;
                prj.fxParams[fxp] = editParam(min(prj.fxParams[fxp], fxMax), amount, fxMax); 
                applyFxParams(fxp, prj.fxParams[fxp]);
            }
        }
            break;
       
        case DEVICE_MENU: // ...DEVICE_P_8:
            // Si es master track, editar parámetros del compresor
            if(masterSelect == true)
            {
                if(selPage >= COMP_PAGES) selPage = 0;
                if(compParamNames[selPage][encId] == nullptr) break; // hueco vacío
                popUpTimer = 0;
                selParam = DEV_1_PARAM + encId + selPage * 4; // Para que printCompressor sepa cuál está seleccionado
                mainEdit(encId, rawAmount, amount, compMenuIds[selPage][encId]);
                break;
            }
            MASTER_TRACK_EDIT_FIX
            if(!(deviceInfo[selTrack] & IS_DEVICE)) return; // sin device: no editar valores ocultos
            popUpTimer = 0;
            if(specialUi == true)
            {
                if(selPage < 2)
                {
                    const uint8_t devParam = encId + (selPage * 4);
                    if(devParamName(selTrack, devParam)[0] == ' ') return; // hueco: no editar valores ocultos
                    selParam = DEV_1_PARAM + encId + (selPage * 4);
                    // FM: MODE con el encoder pulsado salta de onda en onda (mismo algoritmo y mismo LPG)
                    if(chan[selTrack].device == FM_SYNTH && devParam == FmSynth::param_::mode && buttonRef[ENC_SELECT - encId] == true)
                        amount = rawAmount * 16;
                    if(!autoParamLock(amount))
                    {
                        const uint8_t max_ = devMaxVar(selTrack, devParam);
                        backupSystem.autoBackup(BACKUP_SCENE, selTrack, selPatt, selScene); // selScene para el undo...
                        chan[selTrack].scn[selScene].deviceParams[devParam] =
                            editParam(chan[selTrack].scn[selScene].deviceParams[devParam], amount, max_);
                        //update antes de setParam (ya que este usa trkscn):
                        updateScene(devParam);
                        if(deviceInfo[selTrack] & IS_DEVICE)
                        {
                            // calcMod pertenece a sequencer...real time setParam:
                            uint8_t val1 = seq.calcMod(selTrack, selParam, trkScn[selTrack][parTrkScn[selParam]]);
                            sendParam(selTrack, devParam, val1);
                        }
                    }
                }
                else // dev fx
                {
                    const uint8_t devFxParam = encId;
                    if(fxParamName(selTrack, devFxParam)[0] == ' ') return; // hueco: no editar valores ocultos
                    selParam = DEV_FX_1_PARAM + encId;
                    if(!autoParamLock(amount))
                    {
                        const uint8_t max_ = fxMaxVar(selTrack, devFxParam);
                        backupSystem.autoBackup(BACKUP_SCENE, selTrack, selPatt, selScene); // selScene para el undo...
                        chan[selTrack].scn[selScene].fxParams[devFxParam] =
                            editParam(chan[selTrack].scn[selScene].fxParams[devFxParam], amount, max_);
                        //update antes de setParam:
                        updateScene(selParam - DEV_1_PARAM);
                        if(fxInfo[selTrack] & IS_DEVICE)
                        {
                            // calcMod pertenece a sequencer...real time setParam:
                            uint8_t val1 = seq.calcMod(selTrack, selParam, trkScn[selTrack][parTrkScn[selParam]]);
                            sendParam(selTrack, devFxParam + 8, val1);
                        }
                    }
                }
            }
            break;
        case VELOCITY:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            for(int i = 0; i < MAX_STEPS; i++) 
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    turnOnHeldStep(i);   // step pulsado y apagado: se enciende
                    pat[selPatt].trk[selTrack].step[i].vel = editTrackParam(pat[selPatt].trk[selTrack].step[i].vel, amount, 127);
                }
            }
            if(seq.playIng == false) 
            {
                seq.note[selTrack] = pat[selPatt].trk[selTrack].step[selStep].note;
                seq.velocity[selTrack] = pat[selPatt].trk[selTrack].step[selStep].vel;
                seq.playSynth(selTrack);
            }
        }
            break;
        case VEL_PROB:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            for(int i = 0; i < MAX_STEPS; i++) 
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].velProb = editProb(pat[selPatt].trk[selTrack].step[i].velProb, amount);
                }
            }
        }
            break;
        case VEL_RANGE:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            for(int i = 0; i < MAX_STEPS; i++) 
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].velProb = editRange(pat[selPatt].trk[selTrack].step[i].velProb, amount);
                }
            }
        }
            break;
        case LENGTH:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            {
                for(int i = 0; i < MAX_STEPS; i++) 
                {
                    if(bitRead(steps, i) == true || apply2All == true)
                    {
                        pat[selPatt].trk[selTrack].step[i].leng = editTrackParam(pat[selPatt].trk[selTrack].step[i].leng, amount, maxVal[LENGTH_PARAM]);
                    }  
                }
            }
        }
            break;
        case LENGTH_PROB:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);

            for(int i = 0; i < MAX_STEPS; i++) 
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].lengProb = editProb(pat[selPatt].trk[selTrack].step[i].lengProb, amount);
                }
            }
        }
            break;
        case LENGTH_RANGE:
            MASTER_TRACK_EDIT_FIX
        {
            uint64_t steps = selectedSteps;
            if(selectedSteps == 0 && apply2All == false) 
            bitSet64(steps, selStep);
            for(int i = 0; i < MAX_STEPS; i++) 
            {
                if(bitRead(steps, i) == true || apply2All == true)
                {
                    pat[selPatt].trk[selTrack].step[i].lengProb = editRange(pat[selPatt].trk[selTrack].step[i].lengProb, amount);
                }
            }
        }
            break;
        case SLIDE_TIME:
            MASTER_TRACK_EDIT_FIX
            selParam = SLIDE_TIME_PARAM;
            if(!autoParamLock(amount))
            {
                uint8_t tempSlide = editParam(chan[selTrack].slideTime, amount, 127);
                if(tempSlide != chan[selTrack].slideTime)
                {
                    backupSystem.autoBackupChannel(selTrack, selPatt);
                    chan[selTrack].slideTime = tempSlide;
                    // comprobar si slide esta 'laned'...
                    if(bitRead(trkScnLaned[selTrack], TRKSCN_SLIDE_TIME) == false)
                    setSlideTime(chan[selTrack].slideTime, selTrack);
                }
            }
            break;
        case TRACK_GAIN:
            MASTER_TRACK_EDIT_FIX
            chan[selTrack].gain = constrain(chan[selTrack].gain + amount, 0,  6);
            if((deviceInfo[selTrack] & IS_DEVICE) && !(deviceInfo[selTrack] & IS_CV))
            applyMixerParams(selTrack);
            
            break;
        case CONNECT_TO_MIDI:
            MASTER_TRACK_EDIT_FIX
            if(amount == 12) amount = 16;
            else if(amount == -12) amount = -16;
            editChanParam(&chan[selTrack].midiChannel, amount, 64); //48);  cambios para puerto seleccionable
            break;
        case TRACK_SOURCE:
            MASTER_TRACK_EDIT_FIX
            backupSystem.autoBackupChannel(selTrack, selPatt);
            if(amount > 0)
            {
                switch(chan[selTrack].trackInput)
                {
                    case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                        chan[selTrack].trackInput = SOURCE_MIDI_1 + selTrack;
                        break;
                    case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                        chan[selTrack].trackInput = SOURCE_LFO_1 + selTrack;
                        break;
                    case SOURCE_LFO_1 ...SOURCE_LFO_16:
                        chan[selTrack].trackInput = SOURCE_NOTE_1 + selTrack;
                        break;
                    case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                        chan[selTrack].trackInput = SOURCE_VELOCITY_1 + selTrack;
                        break;
                    case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                        chan[selTrack].trackInput = SOURCE_CV_1;
                        break;
                    case SOURCE_CV_1 ...SOURCE_CV_6:
                        chan[selTrack].trackInput = SOURCE_TRACKOUT_1 + selTrack;
                        break;
                    case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                        chan[selTrack].trackInput = SOURCE_CONTROLLER_ENC_1;
                        break;
                    case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                        chan[selTrack].trackInput = SOURCE_MIDI_CC_0;
                        break;
                    
                }
            }
            else if(amount < 0)
            {
                switch(chan[selTrack].trackInput)
                {
                    
                    case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                        chan[selTrack].trackInput = SOURCE_TRACK_1 + selTrack;
                        break;
                    case SOURCE_LFO_1 ...SOURCE_LFO_16:
                        chan[selTrack].trackInput = SOURCE_MIDI_1 + selTrack;
                        break;
                    case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                        chan[selTrack].trackInput = SOURCE_LFO_1 + selTrack;
                        break;
                    case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                        chan[selTrack].trackInput = SOURCE_NOTE_1 + selTrack;
                        break;
                    case SOURCE_CV_1 ...SOURCE_CV_6:
                        chan[selTrack].trackInput = SOURCE_VELOCITY_1 + selTrack;
                        break;
                    case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                        chan[selTrack].trackInput = SOURCE_CV_1;
                        break;
                    case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                        chan[selTrack].trackInput = SOURCE_TRACKOUT_1 + selTrack;
                        break;
                    case SOURCE_MIDI_CC_0 ...SOURCE_MIDI_CC_127:
                        chan[selTrack].trackInput = SOURCE_CONTROLLER_ENC_1;
                        break;
                }
            }
            if((chan[selTrack].monitor & 1) == true || (seq.liveRecord != LIVE_RECORD_OFF && chan[selTrack].trackInput >= SOURCE_LFO_1))
            {
                trackSource[selTrack] = chan[selTrack].trackInput;
            }
            else
            {
                trackSource[selTrack] = selTrack;
            }
            break;
        case TRACK_SOURCE_INDEX:
            MASTER_TRACK_EDIT_FIX
            {
                uint8_t min_, max_;
                switch(chan[selTrack].trackInput)
                {
                    case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                        min_ = SOURCE_TRACK_1; max_ = SOURCE_TRACK_16;
                        break;
                    case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                        min_ = SOURCE_MIDI_1; max_ = SOURCE_MIDI_16;
                        break;
                    case SOURCE_LFO_1 ...SOURCE_LFO_16:
                        min_ = SOURCE_LFO_1; max_ = SOURCE_LFO_16;
                        break;
                    case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                        min_ = SOURCE_NOTE_1; max_ = SOURCE_NOTE_16;
                        break;
                    case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                        min_ = SOURCE_VELOCITY_1; max_ = SOURCE_VELOCITY_16;
                        break;
                    case SOURCE_CV_1 ...SOURCE_CV_6:
                        min_ = SOURCE_CV_1; max_ = SOURCE_CV_6;
                        break;
                    case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                        min_ = SOURCE_TRACKOUT_1; max_ = SOURCE_TRACKOUT_16;
                        break;
                    case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                        min_ = SOURCE_CONTROLLER_ENC_1; max_ = SOURCE_CONTROLLER_ENC_4;
                        break;
                    case SOURCE_MIDI_CC_0 ...SOURCE_MIDI_CC_127:
                        min_ = SOURCE_MIDI_CC_0; max_ = SOURCE_MIDI_CC_127;
                        break;
                }
                int result = constrain(chan[selTrack].trackInput + amount, min_, max_);
                if(result != chan[selTrack].trackInput)
                {
                    backupSystem.autoBackupChannel(selTrack, selPatt);
                    chan[selTrack].trackInput = result;
                    if((chan[selTrack].monitor & 1) == true || (seq.liveRecord != LIVE_RECORD_OFF && chan[selTrack].trackInput >= SOURCE_LFO_1))
                    {
                        trackSource[selTrack] = chan[selTrack].trackInput;
                    }
                    else
                    {
                        trackSource[selTrack] = selTrack;
                    }
                }
            }
            break;
        case TRACK_MONITOR:
            MASTER_TRACK_EDIT_FIX
            backupSystem.autoBackupChannel(selTrack, selPatt);
            bitSwap(chan[selTrack].monitor, 0);
            
            if((chan[selTrack].monitor & 1) || (seq.liveRecord != LIVE_RECORD_OFF && chan[selTrack].trackInput >= SOURCE_LFO_1))
            {
                trackSource[selTrack] = chan[selTrack].trackInput;
            }
            else
            {
                trackSource[selTrack] = selTrack;
            }
            break;
        case TRACK_MONITOR_MODE:
            MASTER_TRACK_EDIT_FIX
            backupSystem.autoBackupChannel(selTrack, selPatt);
            {
                uint8_t mon = editParam(chan[selTrack].monitor >> 1, rawAmount, 2);
                chan[selTrack].monitor = (mon << 1) | (chan[selTrack].monitor & 1);
            }
           
            break;
        case FOLLOW_PROJECT_SCALE:
            MASTER_TRACK_EDIT_FIX
            if(!(deviceInfo[selTrack] & IS_CHORDS))
            {
                backupSystem.autoBackupChannel(selTrack, selPatt);
                chan[selTrack].followProjectScale = editParam(chan[selTrack].followProjectScale, rawAmount, CHORD_BASS_SCALE);
            }
            else printMsg("Not allowed on tracks with polyphonic devices", false);
            
            break;
        
        case SLIDE_ON:
            MASTER_TRACK_EDIT_FIX
            backupSystem.autoBackupTrack(selTrack, selPatt);
            bitSwap(pat[selPatt].trk[selTrack].step[selStep].sChance, STEP_ON_BIT);
            break;
        case ROLL_ON:
            MASTER_TRACK_EDIT_FIX
            backupSystem.autoBackupTrack(selTrack, selPatt);
            bitSwap(pat[selPatt].trk[selTrack].step[selStep].rChance, STEP_ON_BIT);
            break;
        case DEF_ROLL:
            MASTER_TRACK_EDIT_FIX
            seq.defRoll = constrain(seq.defRoll + rawAmount, 0, 2);
            break;

        case LFO_FREQUENCY:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            selParam = LFO_FREQUENCY_PARAM;
            if(!autoParamLock(amount))
            {
                editChanParam(&chan[selTrack].lfoFreq, -amount, 127);
                updateScene(selParam - DEV_1_PARAM);
                if(seq.playIng == false)
                {
                    lfoSys.getLfo(selTrack).setFrequency(chan[selTrack].lfoFreq);
                }
                else
                {
                    todoList = TODO_LFO_1_FRQ + selTrack;
                }
            }
            break;
        case LFO_WAVEFORM:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            selParam = LFO_WAVEFORM_PARAM;
            if(!autoParamLock(rawAmount))
            {    
                editChanParam(&chan[selTrack].lfoWave, rawAmount, MAX_LFO_WAVEFORMS);
                updateScene(selParam - DEV_1_PARAM);
                if(seq.playIng == false)
                lfoSys.getLfo(selTrack).setWaveform(chan[selTrack].lfoWave);
                else
                todoList = TODO_LFO_1_WAV + selTrack;
            }
            break;
        case LFO_AMPLITUDE:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            selParam = LFO_AMPLITUDE_PARAM;
            if(!autoParamLock(amount))
            {
                editChanParam(&chan[selTrack].lfoAmp, amount, 127);
                lfoSys.getLfo(selTrack).setAmplitude(chan[selTrack].lfoAmp);
                updateScene(selParam - DEV_1_PARAM);
            }
            break;
        case LFO_OFFSET:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            selParam = LFO_OFFSET_PARAM;
            if(!autoParamLock(amount))
            {
                editChanParam(&chan[selTrack].lfoOffset, amount, maxVal[LFO_OFFSET_PARAM]);
                lfoSys.getLfo(selTrack).setAmplitudeOffset(chan[selTrack].lfoOffset);
                updateScene(selParam - DEV_1_PARAM);
            }
            break;
        case LFO_PHASE:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            selParam = LFO_PHASE_PARAM;
            if(!autoParamLock(amount))
            {
                editChanParam(&chan[selTrack].lfoPhase, amount, maxVal[LFO_PHASE_PARAM]);
                updateScene(selParam - DEV_1_PARAM);
                if(seq.playIng == false)
                lfoSys.getLfo(selTrack).setPhaseOffset(chan[selTrack].lfoPhase);
                else
                todoList = TODO_LFO_1_PHS + selTrack;
            }
            break;
        case LFO_RANGE:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            selParam = LFO_RANGE_PARAM;
            if(!autoParamLock(amount))
            {
                editChanParam(&chan[selTrack].lfoRange, amount, maxVal[LFO_RANGE_PARAM]);
                updateScene(TRKSCN_LFO_RANGE);

                if(seq.playIng == false)
                lfoSys.getLfo(selTrack).setRange(chan[selTrack].lfoRange);
                else
                todoList = TODO_LFO_1_RNG + selTrack;
            }
            break;
        case LFO_RESET:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            selParam = LFO_RESET_PARAM;
            if(!autoParamLock(amount))
            {
                editChanParam(&chan[selTrack].lfoReset, amount, maxVal[LFO_RESET_PARAM]);
                updateScene(TRKSCN_LFO_RESET);
            }
            break;
        // LOS LFO Y MOD SETTINGS PERTENECEN A PATTERN!!
        case LFO_TO_NOTE:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            pat[selPatt].trk[selTrack].arp.lfoToNote = editTrackParam(pat[selPatt].trk[selTrack].arp.lfoToNote, amount, 100);
            break;
        case LFO_TO_NOTE_INTERVAL:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            pat[selPatt].trk[selTrack].arp.minSemitones = editTrackParam(pat[selPatt].trk[selTrack].arp.minSemitones, amount, 12);
            break;
        case LFO_TO_VELOCITY:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            pat[selPatt].trk[selTrack].arp.lfoToVelocity = editTrackParam(pat[selPatt].trk[selTrack].arp.lfoToVelocity, amount, 100);
            break;
        case LFO_TO_LENGTH:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            pat[selPatt].trk[selTrack].arp.lfoToLength = editTrackParam(pat[selPatt].trk[selTrack].arp.lfoToLength, amount, 100);
            break;
        case LFO_ARP_MODE:
            MASTER_TRACK_EDIT_FIX
            popUpTimer = 0;
            backupSystem.autoBackupTrack(selTrack, selPatt);
            pat[selPatt].trk[selTrack].arp.lfoMode = !pat[selPatt].trk[selTrack].arp.lfoMode;
            break;
        case MOD_PARAM:
            MASTER_TRACK_EDIT_FIX
            if(editContOpt == false)
            selParam = editParam(selParam, amount, MAX_MOD_PARAMS - 1); // importante el -1!!
            else // if (editContOpt == true) 
            bitSwap(chan[selTrack].mod.contModControl, selParam - DEV_1_PARAM);
            break;
        case MOD_SOURCE:
            MASTER_TRACK_EDIT_FIX
            backupSystem.autoBackup(BACKUP_CHANNEL, selTrack, selPatt, selPart);
            if(amount > 0)
            {
                switch(chan[selTrack].mod.p[selParam].source)
                {
                    case NO_MODSOURCE:             
                        chan[selTrack].mod.p[selParam].source = LFO_1 + selTrack;
                        break;
                    case LFO_1 ...LFO_16:
                        chan[selTrack].mod.p[selParam].source = TRACK_NOTE_1 + selTrack;
                        break;
                    case TRACK_NOTE_1 ...TRACK_NOTE_16:
                        chan[selTrack].mod.p[selParam].source = TRACK_VELOCITY_1 + selTrack;
                        break;
                    case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                        chan[selTrack].mod.p[selParam].source = CV_INPUT_1;
                        break;
                    case CV_INPUT_1 ...CV_INPUT_6:
                        chan[selTrack].mod.p[selParam].source = TRACK_OUT_1;
                        break;
                    case TRACK_OUT_1 ...TRACK_OUT_16:
                        chan[selTrack].mod.p[selParam].source = CONTROLLER_ENC_1;
                        break;
                    case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                        chan[selTrack].mod.p[selParam].source = MIDI_CC_0;
                        break;
                    case MIDI_CC_0 ...MIDI_CC_127:
                        chan[selTrack].mod.p[selParam].source = MIDI_LEARN;
                        midiLearn = true;
                        break;
                }
            }
            else switch(chan[selTrack].mod.p[selParam].source)
            {
                case MIDI_LEARN:
                    chan[selTrack].mod.p[selParam].source = MIDI_CC_0;
                    break;
                case MIDI_CC_0 ...MIDI_CC_127:
                    chan[selTrack].mod.p[selParam].source = CONTROLLER_ENC_1;
                    break;
                case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                    chan[selTrack].mod.p[selParam].source = TRACK_OUT_1;
                    break;
                case TRACK_OUT_1 ...TRACK_OUT_16:
                    chan[selTrack].mod.p[selParam].source = CV_INPUT_1;
                    break;
                case CV_INPUT_1 ...CV_INPUT_6:
                    chan[selTrack].mod.p[selParam].source = TRACK_VELOCITY_1 + selTrack;
                    break;
                case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                    chan[selTrack].mod.p[selParam].source = TRACK_NOTE_1 + selTrack;
                    break;
                case TRACK_NOTE_1 ...TRACK_NOTE_16:
                    chan[selTrack].mod.p[selParam].source = LFO_1 + selTrack;
                    break;
                case LFO_1 ...LFO_16:            
                    chan[selTrack].mod.p[selParam].source = NO_MODSOURCE;
                    break;
            }
            break;
        case MOD_SOURCE_INDEX:
            MASTER_TRACK_EDIT_FIX
            {
                uint8_t min_, max_;
                switch(chan[selTrack].mod.p[selParam].source)
                {
                    case NO_MODSOURCE:
                    case MIDI_LEARN:
                        return;
                        // break;
                    case CV_INPUT_1 ...CV_INPUT_6:
                        min_ = CV_INPUT_1; max_ = CV_INPUT_6;
                        break;
                    case LFO_1 ...LFO_16:
                        min_ = LFO_1; max_ = LFO_16;
                        break;
                    case TRACK_NOTE_1 ...TRACK_NOTE_16:
                        min_ = TRACK_NOTE_1; max_ = TRACK_NOTE_16;
                        break;
                    case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                        min_ = TRACK_VELOCITY_1; max_ = TRACK_VELOCITY_16;
                        break;
                    case TRACK_OUT_1 ...TRACK_OUT_16:
                        min_ = TRACK_OUT_1; max_ = TRACK_OUT_16;
                        break;
                    case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                        min_ = CONTROLLER_ENC_1; max_ = CONTROLLER_ENC_4;
                        break;
                    case MIDI_CC_0 ...MIDI_CC_127:
                        min_ = MIDI_CC_0; max_ = MIDI_CC_127;
                        break;
                }
                int result = constrain (chan[selTrack].mod.p[selParam].source + amount, min_, max_);
                if(result != chan[selTrack].mod.p[selParam].source)
                {
                    backupSystem.autoBackup(BACKUP_CHANNEL, selTrack, selPatt, selPart);
                    chan[selTrack].mod.p[selParam].source = result;
                }
            }
            
            break;
        case MOD_AMOUNT:
            MASTER_TRACK_EDIT_FIX
            backupSystem.autoBackup(BACKUP_CHANNEL, selTrack, selPatt, selPart);
            chan[selTrack].mod.p[selParam].amount = constrain(chan[selTrack].mod.p[selParam].amount + amount,-100, 100);
            break;
        case PROJECT_NAME:
            if(specialUi == true && uiSelect < MAX_PROJECT_NAME_LENGTH)
            {
                // Rellenar con espacios si editamos más allá del final
                int len = strlen(prj.name);
                for(int i = len; i < uiSelect; i++)
                    prj.name[i] = ' ';

                int charIndex = findCharIndex(prj.name[uiSelect]);

                // Si está seleccionado el dado, partir de él
                if (nameNavIndex >= 0) charIndex = nameNavIndex;

                charIndex += rawAmount;

                // Asegurar que esté dentro de los límites
                while (charIndex < 0) charIndex += numValidChars;
                charIndex = charIndex % numValidChars;

                // En el dado no se escribe nada: solo queda seleccionado
                if (charIndex != DICE_NAME_INDEX) {
                    prj.name[uiSelect] = validChars[charIndex];
                    if(uiSelect >= len)
                        prj.name[uiSelect + 1] = '\0';
                    nameNavIndex = -1;
                } else {
                    nameNavIndex = charIndex; // queda en el dado
                }
            }
            break;
        case SAVE_DEVICE:
        case DEVICE_NAME:
            MASTER_TRACK_EDIT_FIX
            // devPresetName tiene 15 posiciones: la última es para el '\0'
            if(specialUi == true && uiSelect < MAX_PROJECT_NAME_LENGTH - 1)
            {
                // Rellenar con espacios si editamos más allá del final
                int len = strlen(chan[selTrack].devPresetName);
                for(int i = len; i < uiSelect; i++)
                    chan[selTrack].devPresetName[i] = ' ';

                int charIndex = findCharIndex(chan[selTrack].devPresetName[uiSelect]);

                // Si está seleccionado el dado, partir de él
                if (nameNavIndex >= 0) charIndex = nameNavIndex;

                charIndex += rawAmount;

                // Asegurar que esté dentro de los límites
                while (charIndex < 0) charIndex += numValidChars;
                charIndex = charIndex % numValidChars;

                // En el dado no se escribe nada: solo queda seleccionado
                if (charIndex != DICE_NAME_INDEX) {
                    chan[selTrack].devPresetName[uiSelect] = validChars[charIndex];
                    if(uiSelect >= len)
                        chan[selTrack].devPresetName[uiSelect + 1] = '\0';
                    nameNavIndex = -1;
                } else {
                    nameNavIndex = charIndex; // queda en el dado
                }
            }
            break;
        case CHORDS_MODE:
        {
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            const int8_t chordsSystemOld = prj.chordSystem;
            prj.chordSystem += rawAmount;
            prj.chordSystem = constrain(prj.chordSystem, 0, CHORD_TRACK_INPUT);
            // aqui HACEMOS unos importadores:
            if(chordsSystemOld == CHORD_TRACK_FROM_1ST_TRACK && prj.chordSystem == CHORD_TRACK_DEF)
            {
                // convertir de notas track 0 a acordes auto 3
                for(int p = 0; p < MAX_PATTERNS; p++)
                {
                    for(int s = 0; s < MAX_STEPS; s++)
                    {
                        pat[p].master.chordTrack[s] = 0; // CHORD_AUTO_3;
                        if(bitRead(pat[p].trk[0].step[s].nChance, STEP_ON_BIT) == true)
                        {
                            const uint8_t root = quantize(pat[p].trk[0].step[s].note, projectScale[chan[0].followProjectScale]) % 12;
                            WRITETO(pat[p].master.chordTrack[s], 0, 7, root);
                            bitSet(pat[p].master.chordTrack[s], STEP_ON_BIT);
                        }
                    }
                }
            }
            else if(chordsSystemOld == CHORD_TRACK_DEF && prj.chordSystem == CHORD_TRACK_EXPERT)
            {
                // convertir de nota/chord type -> nota(4 bits)/scale
                for(int p = 0; p < MAX_PATTERNS; p++)
                {
                    for(int s = 0; s < MAX_STEPS; s++)
                    {
                        if(bitRead(pat[p].master.chordTrack[s], STEP_ON_BIT) == true)
                        {
                            const uint8_t root = READFROM(pat[p].master.chordTrack[s], 0, 7);
                            const uint8_t chordMode = READFROM(pat[p].master.chordTrack[s], 8, 8);
                            pat[p].master.chordTrack[s] = root << 12;
                            WRITETO(pat[p].master.chordTrack[s], 0, 12, makeChordScaleOnly(root, chordMode));
                        }
                        else pat[p].master.chordTrack[s] = 0;
                    }
                }
            }
            else
            if((chordsSystemOld == CHORD_TRACK_EXPERT && prj.chordSystem == CHORD_TRACK_DEF)
            )
                clearChordTrack();
        }
            break;
        case CHORDS_TRACK:
            selParam = DEV_1_PARAM + encId; // Para indicar qué parámetro está seleccionado en la UI
            popUpTimer = 0;
            backupSystem.autoBackup(BACKUP_MASTER_TRACK, MASTER_TRACK, seq.actPatt[MASTER_TRACK], selPart);

            switch(encId)
            {
                case 0: // ROOT
                    if(prj.chordSystem == CHORD_TRACK_DEF)
                    {
                        uint64_t steps = selectedSteps;
                        if(selectedSteps == 0 && apply2All == false)
                        bitSet64(steps, selStep);
                        uint8_t root;
                        for(int i = 0; i < MAX_STEPS; i++)
                        {
                            if(bitRead(steps, i) == true || apply2All == true)
                            {
                                turnOnHeldStep(i, true);   // step pulsado y apagado: se enciende
                                root = READFROM(pat[selPatt].master.chordTrack[i], 0, 7);
                                root = editParam(root, rawAmount, 11);
                                WRITETO(pat[selPatt].master.chordTrack[i], 0, 7, root);
                            }
                        }
                        if(!seq.playIng) makeChord(pat[selPatt].master.chordTrack[selStep]);
                    }
                    break;
                case 1: // CHORD TYPE
                    if(prj.chordSystem == CHORD_TRACK_DEF)
                    {
                        uint64_t steps = selectedSteps;
                        if(selectedSteps == 0 && apply2All == false)
                        bitSet64(steps, selStep);
                        uint8_t chordType;
                        for(int i = 0; i < MAX_STEPS; i++)
                        {
                            if(bitRead(steps, i) == true || apply2All == true)
                            {
                                turnOnHeldStep(i, true);   // step pulsado y apagado: se enciende
                                chordType = READFROM(pat[selPatt].master.chordTrack[i], 8, 8);
                                chordType = editParam(chordType, rawAmount, MAX_CHORD_TYPES);
                                WRITETO(pat[selPatt].master.chordTrack[i], 8, 8, chordType);
                            }
                        }
                        if(!seq.playIng) makeChord(pat[selPatt].master.chordTrack[selStep]);
                    }
                    break;
                case 2: // SIZE (master track)
                {
                    pat[seq.actPatt[MASTER_TRACK]].master.size = editParam(pat[seq.actPatt[MASTER_TRACK]].master.size, amount, 63);
                }
                    break;
                case 3: // CLK DIV (master track)
                {
                    pat[seq.actPatt[MASTER_TRACK]].master.div = editParam(pat[seq.actPatt[MASTER_TRACK]].master.div, amount, 63);
                }
                    break;
            }
            break;
        case REPEATS_BYPASS:
            MASTER_TRACK_EDIT_FIX
            selParam = REPEATS_BYPASS_PARAM;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                pat[selPatt].trk[selTrack].del.bypass = !pat[selPatt].trk[selTrack].del.bypass;
                echo[selTrack].del.bypass = pat[seq.actPatt[selTrack]].trk[selTrack].del.bypass;
            }
            break;
        case REPEATS_NO_MICROSTEPS:
            MASTER_TRACK_EDIT_FIX
            selParam = REPEATS_NO_MICROSTEPS_PARAM;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                editParamBipolar(&pat[selPatt].trk[selTrack].del.minMicroSteps, amount, 1, 24);
                echo[selTrack].del.minMicroSteps = pat[seq.actPatt[selTrack]].trk[selTrack].del.minMicroSteps;
            }
            break;
        case REPEATS_LENGTH:
            MASTER_TRACK_EDIT_FIX
            selParam = REPEATS_LENGTH_PARAM;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                editParamBipolar(&pat[selPatt].trk[selTrack].del.microSteps, amount, 1, 96);
                echo[selTrack].del.microSteps = pat[seq.actPatt[selTrack]].trk[selTrack].del.microSteps;
            }
            break;
        case REPEATS_LENGTH_OFFSET:
            MASTER_TRACK_EDIT_FIX
            selParam = REPEATS_LENGTH_OFFSET_PARAM;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                editParamBipolar(&pat[selPatt].trk[selTrack].del.microStepOffset, amount, -96, 96);
                echo[selTrack].del.microStepOffset = pat[seq.actPatt[selTrack]].trk[selTrack].del.microStepOffset;
            }
            break;
        case REPEATS_REPEATS:
            MASTER_TRACK_EDIT_FIX
            selParam = REPEATS_REPEATS_PARAM;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                editParamBipolar(&pat[selPatt].trk[selTrack].del.repeats, amount, 1, 255);
                echo[selTrack].del.repeats = pat[seq.actPatt[selTrack]].trk[selTrack].del.repeats;
            }
            break;
        case REPEATS_VEL_OFFSET:
            MASTER_TRACK_EDIT_FIX
            selParam = REPEATS_VEL_OFFSET_PARAM;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                editParamBipolar(&pat[selPatt].trk[selTrack].del.velOffset, amount, -64, 64);
                echo[selTrack].del.velOffset = pat[seq.actPatt[selTrack]].trk[selTrack].del.velOffset;
            }
            break;
        case REPEATS_NOTE_OFFSET:
            MASTER_TRACK_EDIT_FIX
            selParam = REPEATS_NOTE_OFFSET_PARAM;
            if(!autoParamLock(amount))
            {
                backupSystem.autoBackupTrack(selTrack, selPatt);
                editParamBipolar(&pat[selPatt].trk[selTrack].del.noteOffset, amount, -60, 60);
                echo[selTrack].del.noteOffset = pat[seq.actPatt[selTrack]].trk[selTrack].del.noteOffset;
            }
            break;

        case PROJECT_KEY:
            selParam = PROJECT_KEY_PARAM;
            if(!autoParamLock(rawAmount))
            {
                backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                prj.key = editParam(prj.key, rawAmount, 11);
                makeScale(MAIN_SCALE, prj.key, mainScale);
                makeScale(AUX_SCALE, prj.key, prj.scale2);
            }
            break;
        case PROJECT_SCALE:
            selParam = PROJECT_SCALE_PARAM;
            if(!autoParamLock(rawAmount))
            {
                backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                prj.scale = editParam(prj.scale, rawAmount, MAX_SCALES);
                makeScale(MAIN_SCALE, key, prj.scale);
            }
            break;
        case PROJECT_SCALE_2:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            prj.scale2 = editParam(prj.scale2, rawAmount, MAX_SCALES);
            makeScale(AUX_SCALE, key, prj.scale2);
            break;

        case SLIDE_MODE:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            bitSwap(prj.fv, 0);
            break;
        case EUCLID_MODE: // fv bit 6: el euclidiano escribe en el patrón (0) o es una máscara (1)
            setEuclMaskMode(!euclMaskMode());
            break;
        case DELAY_MODE:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            bitSwap(prj.fv, 1);
            setDelayMode();
            break;
        case DELAY_CONTROL_MODE: // fv bit 5: tiempo del delay en steps (0) o en tiempo (1)
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            // el tiempo se convierte al modo nuevo para que suene parecido (los p-locks no se tocan)
            prj.fxParams[DELAY_TIME_PARAM] = delayTimeConvert(prj.fxParams[DELAY_TIME_PARAM], !bitRead(prj.fv, 5));
            bitSwap(prj.fv, 5);
            applyFxParams(DELAY_TIME_PARAM, prj.fxParams[DELAY_TIME_PARAM]);
            break;
        case REVERB_MODE:
        {
            uint8_t newReverbType = constrain(reverbType + rawAmount, 0, REVERB_OFF);
            if(newReverbType != reverbType)
            {
                backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
                reverbType = newReverbType;
                switch(reverbType)
                {
                    case REVERB_SC:
                        bitSet(prj.fv, 3);
                        bitClear(prj.fv, 4);
                        break;
                    case REVERB_PLATE:
                        bitClear(prj.fv, 3);
                        bitSet(prj.fv, 4);
                        break;
                    case REVERB_FDN:
                        bitSet(prj.fv, 3);
                        bitSet(prj.fv, 4);
                        break;
                    case REVERB_OFF:
                        bitClear(prj.fv, 3);
                        bitClear(prj.fv, 4);
                        break;
                }    
                setReverbType();
            }

        }
            break;
        case INVERT_FX_PAN:
            backupSystem.autoBackup(BACKUP_PROJECT, selTrack, selPatt, selPart);
            bitSwap(prj.fv, 2);
            setFxPan();
            break;

        case MIDI_TRS_THRU:
            midiThru = !midiThru;
            globalEdit = true;
            break;
        case MIDI_PERFORM: // OFF, TRS 1 … DEV 16; pulsado salta de puerto en puerto (16), como CONNECT_TO_MIDI
            if(amount == 12) amount = 16;
            else if(amount == -12) amount = -16;
            midiPerform = constrain(midiPerform + amount, 0, MIDI_PERFORM_MAX);
            globalEdit = true;
            break;
        case MIDI_PERFORM_EDIT: // OFF, NOTE, N+VEL (en gris y sin efecto con MIDI Perform en OFF)
            midiEdit = constrain(midiEdit + rawAmount, PERFORM_EDIT_OFF, PERFORM_EDIT_VEL);
            globalEdit = true;
            break;
        case CHORDS_MIDI_CHANNEL: // 1-16 = canal en cualquier puerto; luego puerto x 16 + canal (pulsado salta de 16 en 16)
            if(amount == 12) amount = 16;
            else if(amount == -12) amount = -16;
            chordsMidiChannel = constrain(chordsMidiChannel + amount, 1, CHORDS_MIDI_IN_MAX);
            globalEdit = true;
            break;
        case CHORDS_LIVE_OFFSET:
            chordsLiveOffset = constrain(chordsLiveOffset + amount, 0, 6);
            globalEdit = true;
            break;
        
        case SYNCH_MUTES:
            synchMutes = !synchMutes;
            globalEdit = true;
            break;
        case FOLLOW_ON_TRACK_CHANGE:
            followOnTrackChange = !followOnTrackChange;
            globalEdit = true;
            break;
        case CONTROLLER_LED_BRIGHTNESS:
        {
            int lb = ledBright + amount;
            ledBright = constrain(lb, 10, 127);
            writeControllerLed(LED_BRIGHTNESS, ledBright);
            globalEdit = true;
        }
            break;
        case ACCIDENTALS_DISPLAY:
            accidentalMode = constrain(accidentalMode + amount, 0, 3);
            globalEdit = true;
            break;
        case GLOBAL_PITCH:
            newSampleRate += (amount * 10);
            todoList = TODO_SAMPLE_RATE;
            globalEdit = true;
            break;
        case MACRO_MENU:
        {
            // macro[encId] = editParam(macro[encId], amount, 127);
            // test de macros con acelerometro y smoother
            // girar con el encoder pulsado salta de parada en parada: 0, centro (64) y 127
            const uint8_t buttons[4] = {ENC_SELECT, ENC_VALUE, ENC_CORE_3, ENC_CORE_4};
            if(buttonRef[buttons[encId]])
            {
                const int target = macros[encId].getTarget();
                const int next = rawAmount > 0 ? (target < 64 ? 64 : 127) : (target > 64 ? 64 : 0);
                macros[encId].updateFromEncoder(next - target);
            }
            else macros[encId].updateFromEncoder(amount);
            break;
        }
        case SCENE_NUMBER:
            selParam = LINK_SCENE_PARAM;
            if(!autoParamLock(rawAmount))
            setScene(selScene + rawAmount);
            break;
        case PATTERN_SELECT_MENU:
            if(masterSelect == false)
            {
                uint8_t pat_ = seq.nextPatt[selTrack];
                pat_ = editParam(pat_, amount, MAX_PATTERNS - 1);
                seq.setPart(pat_, buttonRef[BUTT_SELECT], buttonRef[BUTT_PATTERN], selTrack);
            }
            else
            {
                uint8_t pat_ = seq.nextPatt[MASTER_TRACK];
                pat_ = editParam(pat_, amount, MAX_PATTERNS - 1);
                seq.setPart(pat_, buttonRef[BUTT_SELECT], buttonRef[BUTT_PATTERN], MASTER_TRACK);
            }

            break;
        case PART_SELECT_MENU_NO_EDIT: 
            {
                uint8_t part_ = seq.nextPart;
                part_ += rawAmount;
                if(part_ == MAX_PARTS + 1) part_ = 0;
                else if(part_ > MAX_PARTS - 1) part_ = MAX_PARTS - 1;
                seq.selectPart(part_);
            }
            break;
        case PART_SELECT_MENU: // en realidad esto es edit!!
            backupSystem.autoBackup(BACKUP_PART, selTrack, selPatt, selPart);
            if(uiSelect + 1 > part[selPart][64]) 
                part[selPart][64]++;
            else
                part[selPart][uiSelect] = constrain(part[selPart][uiSelect] + amount, 0, 63); 
            break;
        case SCALE_EDITOR:
            if(uiSelect == 0)
            {
                prj.scale = editParam(prj.scale, rawAmount, MAX_SCALES);
                makeScale(MAIN_SCALE, key, prj.scale);
            }
            else if (uiSelect > 1 && uiSelect < 14 && prj.scale > 19)
            {
                bitSwap(myScales[prj.scale], uiSelect - 2);
                // no se puede quitar la última nota: se deshace el cambio
                if((myScales[prj.scale] & SCALE_NOTES_MASK) == 0) bitSwap(myScales[prj.scale], uiSelect - 2);
                makeScale(MAIN_SCALE, key, prj.scale);
            }
            break;
        case SCALE_EDITOR_2:
            if(uiSelect == 0)
            {
                prj.scale2 = editParam(prj.scale2, rawAmount, MAX_SCALES);
                makeScale(AUX_SCALE, key, prj.scale2);
            }
            else if (uiSelect > 1 && uiSelect < 14 && prj.scale2 > 19)
            {
                bitSwap(myScales[prj.scale2], uiSelect - 2);
                // no se puede quitar la última nota: se deshace el cambio
                if((myScales[prj.scale2] & SCALE_NOTES_MASK) == 0) bitSwap(myScales[prj.scale2], uiSelect - 2);
                makeScale(AUX_SCALE, key, prj.scale2);
            }
            break;
        case CV_OUT_CALIBRATION:
            if(encId == 2)
            {
                calibZero[uiSelect] -= amount;
                seq.note[uiSelect] = 60;
                seq.playSynth(uiSelect, true);
            }
            else if (encId == 1 || encId == 3)
            {
                calibPlusFive[uiSelect] -= amount;
                seq.note[uiSelect] = 120;
                seq.playSynth(uiSelect, true);
            }
            break;
        case MOD_LANE_NUMBER:
            selLane = editParam(selLane, rawAmount, MAX_MOD_LANES - 1);
            break;
        case MOD_LANE_TYPE:
            if(masterSelect == false)
            {
                backupSystem.autoBackup(BACKUP_TRACK, selTrack, seq.actPatt[selTrack], selPart);
                if(pat[selPatt].trk[selTrack].laneMode[selLane] == THIS_PATTERN_LANE
                )
                {
                    pat[selPatt].trk[selTrack].laneMode[selLane] = THIS_STEPS_LANE;
                    laneFlags[selTrack][selLane].laneMode = THIS_STEPS_LANE;
                }
                else if(pat[selPatt].trk[selTrack].laneMode[selLane] == THIS_STEPS_LANE)
                {
                    pat[selPatt].trk[selTrack].laneMode[selLane] = THIS_PATTERN_LANE;
                    laneFlags[selTrack][selLane].laneMode = THIS_PATTERN_LANE;
                } 
            }
            // y para master track no hacemos nada porque son siempre 'this pattern lane'

            break;          
        case MOD_LANE_VAL:
            if(masterSelect == false)
            {
                if(pat[selPatt].trk[selTrack].paramId[selLane] != NO_PARAM)
                {
                    backupSystem.autoBackup(BACKUP_TRACK, selTrack, seq.actPatt[selTrack], selPart);
                    addValToLane(selPatt, selTrack, selLane, amount);
                }
            }
            else
            if(pat[seq.actPatt[MASTER_TRACK]].master.paramId[selLane] != NO_PARAM)
            {
                backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, seq.actPatt[MASTER_TRACK], selPart);
                addValToMasterLane(seq.actPatt[MASTER_TRACK], selLane, amount);
            }
            break;
        case PART_PLAY_MODE:
            if(prj.actPart < MAX_PARTS)
            {
                part[prj.actPart][PART_PLAY_M] = editParam(part[prj.actPart][PART_PLAY_M], rawAmount, PART_PLAY_STOP);
            }
            break;
        case MIDI_THING_CONFIGURATOR:
            if(encId == 1)
            {
                mtUi.onEncoderR(uiSelect, rawAmount, amount);
            }
            break;
        case QUANTIZE_RECORD_TO_GRID:
            quantizeRecord = !quantizeRecord;
            globalEdit = true;
            break;
        case EUCLID_DEFAULT: // modo del euclidiano de los proyectos nuevos (EEPROM)
            euclDefaultMask = !euclDefaultMask;
            globalEdit = true;
            break;
        case UI_THEME:
        {
            // cada tema aparece dos veces: primero con negrita y luego sin ella (la primera opción, Classic en negrita)
            const int16_t themeOption = constrain(uiTheme * 2 + !uiBold + rawAmount, 0, UI_THEME_COUNT * 2 - 1);
            uiTheme = themeOption / 2;
            uiBold = (themeOption % 2) == 0;
            applyUiTheme();
            globalEdit = true;
            break;
        }
        case CPU_OVERCLOCK:
        {
            cpuMode = constrain(cpuMode + rawAmount, 0, 2);
            
            switch(cpuMode)
            {
                case 1:
                    // newClock = 
                    set_arm_clock(720000000);
                    break;
                case 2:
                    // newClock = 
                    set_arm_clock(816000000);
                    break;
                case 0:
                default:
                    // newClock = 
                    set_arm_clock(600000000);
                    break;
            }
            char buffer[28];   // "New CPU clock 816 MHz" = 22 bytes con el terminador
            snprintf(buffer, sizeof(buffer), "New CPU clock %d MHz", (int)(F_CPU_ACTUAL / 1000000));
            printMsg(buffer, false);

            if(rawAmount != 0) globalEdit = true;
        }
            break;

    }
}


// "Steps 1-16 duplicated to 17-32", o en singular si es uno; from y to cuentan desde 0
FLASHMEM
const char* stepsDuplicatedMsg(uint8_t from, uint8_t to, uint8_t count)
{
    static char msg[48];
    if(count == 1) snprintf(msg, sizeof(msg), "Step %d duplicated to %d", from + 1, to + 1);
    else snprintf(msg, sizeof(msg), "Steps %d-%d duplicated to %d-%d", from + 1, from + count, to + 1, to + count);
    return msg;
}

FLASHMEM
void duplicate()
{
    const char* duplicated = nullptr;
    if(selMenuController == PATTERN_SELECT_MENU)
    {
        if(seq.actPatt[selTrack] > 62) { printMsg("Pattern 64 can not be duplicated", false); return; }
        uint8_t newPattern = seq.actPatt[selTrack] + 1;
        backupSystem.autoBackup(BACKUP_PATTERN, selTrack, newPattern, selPart);
        pat[newPattern] = pat[seq.actPatt[selTrack]];
        pattContent[newPattern] = pattContent[seq.actPatt[selTrack]];
        // sin multipattern, como elegirlo en el grid con cambio directo: si no, la parte seguía
        // apuntando al patrón viejo y play() o el fin de patrón volvían a él
        if(seq.multiPattern == false) seq.setPart(newPattern, false, true, selTrack);
        else
        for(int i = 0; i <= MAX_TRACKS; i++)
        {
            seq.actPatt[i] = newPattern;
            seq.nextPatt[i] = newPattern;
        }
        selPatt = newPattern;
        duplicated = "Pattern duplicated";
    }
    else if (selMenuController >= SCENE_MENU && selMenuController <= LINK_SCENE_TO_PATTERN)
    {
        if(selScene < MAX_SCENES - 1)
        {
            for(int i = 0; i < MAX_TRACKS; i++)
            {
                chan[i].scn[selScene + 1] = chan[i].scn[selScene]; 
            }
            setScene(selScene + 1);
        }
        else { printMsg("Last Scene can not be duplicated", false); return; }
        duplicated = "Scene duplicated";
    }
    else if(selMenuController >= STEP_MENU && selMenuController <= ROLL_CHANCE)
    {
        // en la pista master, selTrack sigue en 0: no tocar la pista 1 sin que se vea
        if(masterSelect == true) { printMsg("Nothing to Duplicate", false); return; }
        // Si NO hay steps seleccionados: duplicar todo el track
        if(selectedSteps == 0)
        {
            if(pat[selPatt].trk[selTrack].size > 62) { printMsg("Can't duplicate 64 Steps", false); return; }
            int trackSize = pat[selPatt].trk[selTrack].size + 1; // +1 porque size es 0-indexed
            int newSize = constrain(trackSize * 2, 0, MAX_STEPS);
            backupSystem.autoBackup(BACKUP_TRACK, selTrack, selPatt, selPart);
            // Copiar el contenido original en la segunda mitad
            for(int i = 0; i < trackSize && (trackSize + i) < newSize; i++)
            {
                pat[selPatt].trk[selTrack].step[trackSize + i] = pat[selPatt].trk[selTrack].step[i];
            }
            
            pat[selPatt].trk[selTrack].size = newSize - 1; // size va de 0 a 63
            duplicated = stepsDuplicatedMsg(0, trackSize, newSize - trackSize);
        }
        // Si HAY steps seleccionados: copiar solo esos steps después de la selección
        else
        {
            uint8_t firstStep = 0;
            uint8_t lastStep = 0;
            uint64_t newSelection = 0;
            
            // Encontrar el primer step seleccionado
            for(int x = 0; x < MAX_STEPS; x++)
            {
                if(bitRead(selectedSteps, x))
                {
                    firstStep = x;
                    break;
                }
            }
            
            // Encontrar el último step seleccionado
            for(int x = MAX_STEPS - 1; x >= 0; x--)
            {
                if(bitRead(selectedSteps, x))
                {
                    lastStep = x;
                    break;
                }
            }
            
            if(lastStep > 62) { printMsg("No room to duplicate Steps", false); return; }
            backupSystem.autoBackup(BACKUP_TRACK, selTrack, selPatt, selPart);
            int numSteps = lastStep - firstStep + 1;  // Cantidad de steps a copiar
            int destStart = lastStep + 1;              // Donde empezar a pegar
            int destEnd = constrain(destStart + numSteps - 1, 0, MAX_STEPS - 1);    // Último índice donde se pegará (0-63)
            
            // Copiar los steps seleccionados, sin pasar del step 64
            for(int i = 0; i < numSteps && destStart + i < MAX_STEPS; i++)
            {
                if(bitRead(selectedSteps, firstStep + i) == true) // solo copiamos los seleccionados
                {
                    pat[selPatt].trk[selTrack].step[destStart + i] = 
                        pat[selPatt].trk[selTrack].step[firstStep + i];
                    bitSet(newSelection, destStart + i);
                }
            }
            
            // Actualizar el size del track si es necesario
            if(destEnd > pat[selPatt].trk[selTrack].size)
            {
                pat[selPatt].trk[selTrack].size = destEnd;
            }
            selectedSteps = newSelection;
            duplicated = stepsDuplicatedMsg(firstStep, destStart, destEnd - destStart + 1);
        }
    }
    else if(selMenuController == CHORDS_TRACK && masterSelect == true)
    {
        // Si NO hay steps seleccionados: duplicar todo el track
        if(selectedSteps == 0)
        {
            if(pat[selPatt].master.size > 62) { printMsg("Can't duplicate 64 Steps", false); return; }
            int trackSize = pat[selPatt].master.size + 1; // +1 porque size es 0-indexed
            int newSize = constrain(trackSize * 2, 0, MAX_STEPS);
            backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
            // Copiar el contenido original en la segunda mitad
            for(int i = 0; i < trackSize && (trackSize + i) < newSize; i++)
            {
                // esto copiaría los global plocks:
                pat[selPatt].master.step[trackSize + i] = pat[selPatt].master.step[i];
                // chords:
                pat[selPatt].master.chordTrack[trackSize + i] = pat[selPatt].master.chordTrack[i];
                // triplets sin duplicar...
            }
            
            pat[selPatt].master.size = newSize - 1; // size va de 0 a 63
            duplicated = stepsDuplicatedMsg(0, trackSize, newSize - trackSize);
        }
        // Si HAY steps seleccionados: copiar solo esos steps después de la selección
        else
        {
            uint8_t firstStep = 0;
            uint8_t lastStep = 0;
            uint64_t newSelection = 0;
            
            // Encontrar el primer step seleccionado
            for(int x = 0; x < MAX_STEPS; x++)
            {
                if(bitRead(selectedSteps, x))
                {
                    firstStep = x;
                    break;
                }
            }
            
            // Encontrar el último step seleccionado
            for(int x = MAX_STEPS - 1; x >= 0; x--)
            {
                if(bitRead(selectedSteps, x))
                {
                    lastStep = x;
                    break;
                }
            }
            
            if(lastStep > 62) { printMsg("No room to duplicate Steps", false); return; }
            backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
            int numSteps = lastStep - firstStep + 1;  // Cantidad de steps a copiar
            int destStart = lastStep + 1;              // Donde empezar a pegar
            int destEnd = constrain(destStart + numSteps - 1, 0, MAX_STEPS - 1);    // Último índice donde se pegará (0-63)
            
            // Copiar los steps seleccionados, sin pasar del step 64
            for(int i = 0; i < numSteps && destStart + i < MAX_STEPS; i++)
            {
                if(bitRead(selectedSteps, firstStep + i) == true) // solo copiamos los seleccionados
                {
                    pat[selPatt].master.chordTrack[destStart + i] = 
                        pat[selPatt].master.chordTrack[firstStep + i];
                    bitSet(newSelection, destStart + i);
                }
            }
            
            // Actualizar el size del track si es necesario
            if(destEnd > pat[selPatt].master.size)
            {
                pat[selPatt].master.size = destEnd;
            }
            selectedSteps = newSelection;
            duplicated = stepsDuplicatedMsg(firstStep, destStart, destEnd - destStart + 1);
        }
    }
    else if(selMenuController == TRACK_MENU)
    {
        if(masterSelect == true  || selTrack == 15) { printMsg("Can't duplicate this track", false); return; }
        duplicated = "Track duplicated";
        backupSystem.autoBackup(BACKUP_TRACK, selTrack + 1,selPatt, selPart);

        restoreLaneParams(selTrack + 1);                 // antes de sobrescribir: suelta las lanes viejas
        pat[seq.actPatt[selTrack + 1]].trk[selTrack + 1] = pat[seq.actPatt[selTrack]].trk[selTrack];
        
        bitWrite(pattContent[seq.actPatt[selTrack + 1]], selTrack + 1,
                    bitRead(pattContent[seq.actPatt[selTrack]], selTrack));
        // borramos los plocks aunque podríamos dejar pasar solo los relativos a REPEATS
        initTrackLanes(seq.actPatt[selTrack + 1], selTrack + 1);

        // para actualizar el REPEATS during playback
        echo[selTrack + 1].del = pat[seq.actPatt[selTrack + 1]].trk[selTrack + 1].del;

        seq.pos[selTrack + 1] = seq.pos[selTrack];

        selectTrack(selTrack + 1);
    }
    else { printMsg("Nothing to Duplicate", false); return; }
    shiftMsg(BUTT_GRID_11, duplicated);
}


FLASHMEM void microNudge(uint8_t s, int8_t dir)
{
      
    if(dir == 1)
    {
        if(bitRead(pat[selPatt].trk[selTrack].step[s].dot, 5) == false)
        {
            backupSystem.autoBackup(BACKUP_TRACK, selTrack, selPatt, selPart);
            uint8_t& d = pat[selPatt].trk[selTrack].step[s].dot;
            d = (d & ~DOT_GRID_MASK) | ((d << 1) & DOT_GRID_MASK);
        }
    }
    else if(dir == -1)
    {
        if(bitRead(pat[selPatt].trk[selTrack].step[s].dot, 0) == false)
        {
            backupSystem.autoBackup(BACKUP_TRACK, selTrack, selPatt, selPart);
            uint8_t& d = pat[selPatt].trk[selTrack].step[s].dot;
            d = (d & ~DOT_GRID_MASK) | ((d & DOT_GRID_MASK) >> 1);
        }
    }                                     
}

// selecciona el parámetro de un control del cluster (shift borra sus plocks)
static void selectClusterParam(uint8_t param, bool resetPopUp = true)
{
    selParam = param;
    if(resetPopUp) popUpTimer = 0;
    if(buttonRef[BUTT_SHIFT] == true) cleanPlocks();
}

// encoder del core en modo cluster: girar edita su menú, pulsar selecciona su parámetro
FLASHMEM
void clusterEnc(uint8_t encId, bool isEncoder, int8_t rawAmount, int8_t amount)
{
    const uint8_t menuId = selCluster.menuId[clusterPage][encId];
    if(isEncoder) mainEdit(encId, rawAmount, amount, menuId);
    else if(menuId == MOD_PARAM)
    {
        if(contModAllowed(selTrack, selParam))
        editContOpt = ! editContOpt;
    }
    else if(menuId == TAP_TEMPO)
        seq.tapTempo();
    else
    {
        // el tempo ya se pinta en grande en su página: sin popup
        const uint8_t param = plockParamOf(encId);
        if(param != NO_PARAM) selectClusterParam(param, menuId != PROJECT_TEMPO);
    }
    selMenu = menuId;
}

// C (clear) con un encoder del core pulsado: limpia la lane de su parámetro, como
// shift+click. true si lo ha hecho
static bool clearHeldEncPlocks()
{
    const uint8_t param = heldEncParam();
    if(param == NO_PARAM) return false;
    selParam = param;
    cleanPlocks();
    return true;
}

// pulsar un encoder del core en el DEVICE MENU de una pista sin device abre la lista
// para añadir uno (no en la pista master). true si la pulsación queda atendida
static bool deviceAddPress()
{
    if(selMenu != DEVICE_MENU || (deviceInfo[selTrack] & IS_DEVICE)) return false;
    if(masterSelect == false)
    {
        setMenu(DEVICE_ADD, true);
    }
    return true;
}

// Shift + pulsar un encoder de la derecha: limpia la lane del parámetro de valor
FLASHMEM
static void clearValueEncPlocks()
{
    const uint8_t param = plockParamOf(1);
    if(param != NO_PARAM)
    {
        selParam = param;
        cleanPlocks();
    }
}

// pantallas de lista: los encoders de la derecha hacen lo mismo que los de la izquierda
static bool isListScreen()
{
    if(specialUi == false) return false;
    switch(selMenu)
    {
        case LOAD_PROJECT:
        case SAVE_PROJECT:
        case LOAD_TEMPLATE:
        case ERASE_PROJECT:
        case DEVICE_ADD:
        case DEVICE_FX_ADD:
        case SAMPLE_LOADER:
        case SAMPLES_ON_MICROSD:
        case SAMPLES_ON_MICROSD_2:
        case WAVETABLE_LOAD:
        case META_PRESET_LOAD:
        case META_FX_PRESET_LOAD:
        case MOVE_TRACK:
        case LOAD_DEVICE_2:
        case MOD_LIST:
        case MOD_LANE_LIST:
            return true;
    }
    return false;
}

// menús que en la pista master solo muestran "Not available on master track"
static bool masterNoticeMenu()
{
    if(masterSelect == false) return false;
    const uint8_t id = menu.getCurrentMenu()->id;
    return id == STEP_MENU_JON || id == DEVICE_SETTINGS || id == TRACK_CONFIG_MENU;
}

// Líneas sin efecto ahora (las que no valen con el master track seleccionado, MIDI Edit con MIDI Perform en OFF):
// se pintan en gris (displayMenu) y el clic no hace nada
FLASHMEM
static bool menuItemOff(uint16_t id)
{
    if(id == MIDI_PERFORM_EDIT) return midiPerform == 0;
    if(masterSelect == false) return false;
    switch(id)
    {
        case EUCLIDEAN:
        case ROTATION:
        case PLAY_MODE:
        case FREEZE_TRACK:
        case REPEATS_MENU:
            return true;
        default:
            return false;
    }
}

void printMasterToBuffer(char* buffer, uint16_t MenuId);

// Una línea es editable si muestra un valor. El recuento de samples es solo informativo.
FLASHMEM
static bool menuItemIsEditable(const MenuItem* item)
{
    if(item == nullptr || item->id == SAMPLES_ON_MICROSD) return false;
    char value[25];
    value[0] = '\0';
    printMasterToBuffer(value, item->id);
    return value[0] != '\0' && strcmp(value, " ") != 0;
}

// En un menú sin parámetros editables, los cuatro encoders recorren la lista
FLASHMEM
static bool menuHasEditableItems()
{
    for(const MenuItem* item = menu.getCurrentMenu()->firstChild; item != nullptr; item = item->nextSibling)
    {
        if(menuItemIsEditable(item)) return true;
    }
    return false;
}

// encoders 1 y 3 fuera de listas especiales: girar recorre el menú, pulsar entra
FLASHMEM
static void menuNavigate(bool down)
{
    if(masterNoticeMenu()) return; // no mover el menú oculto detrás del aviso
    // por si el device ha cambiado y la pantalla aún no
    if(menu.getCurrentMenu()->id == DEVICE_SETTINGS) refreshDeviceConfigItems(menu.getCurrentMenu(), true);
    if(down) menu.navigateDown();
    else menu.navigateUp();
    setMenu(DUMB_MENU);
}

FLASHMEM
static void menuEnter()
{
    if(masterNoticeMenu()) return;
    if(menu.getCurrentMenu()->id == DEVICE_SETTINGS) refreshDeviceConfigItems(menu.getCurrentMenu(), true);
    const MenuItem* item = menu.getCurrentItem();
    if(item != nullptr && menuItemOff(item->id)) return;   // en gris: no entra ni actúa
    menu.enter();
    setMenu(DUMB_MENU);
}

// mirar si usamos selStep o actStep y cosas así...
// Botones de modo (TRACK, PATTERN, STEP, FILL, MUTE): mantenidos cambian el controller y al soltarlos
// tras una pulsación larga se vuelve al de antes. Con varios a la vez, el modo de partida se guarda solo
// con el primero, y al soltar uno se va al modo de otro que siga pulsado (con tres, al primero que se
// encuentre aquí). Devuelve ese modo, o DUMB_MENU si no queda ninguno pulsado aparte de 'except'.
FLASHMEM
static uint8_t heldModeButton(uint8_t except)
{
    if(except != BUTT_TRACK_SELECT && buttonRef[BUTT_TRACK_SELECT]) return TRACK_MENU;
    if(except != BUTT_PATTERN && buttonRef[BUTT_PATTERN]) return PATTERN_SELECT_MENU;
    if(except != BUTT_STEP && buttonRef[BUTT_STEP]) return masterSelect ? CHORDS_TRACK : STEP_ON;
    if(except != BUTT_FILL && buttonRef[BUTT_FILL]) return FILL_MENU;
    if(except != BUTT_MUTE && buttonRef[BUTT_MUTE]) return MUTE_MENU;   // con SHIFT era SOLO: al soltar ya no se sabe
    return DUMB_MENU;
}

#ifdef BANK_HOLD_SELECT
// Selecciona el banco mantenido cuando deja de ser un toque. Se mira al principio de processUI():
// la selección solo hace falta cuando se pulsa otra tecla o se mueve un encoder
FLASHMEM
void bankHoldService()
{
    if(bankHoldButton < 0 || bankHoldActive) return;
    if(buttonRef[bankHoldButton] == false || buttonTimer[bankHoldButton] < LONG_PRESS) return;
    bankHoldSavedSteps = selectedSteps;
    selectedSteps = 0xFFFFULL << ((bankHoldButton - BUTT_BANK_A) * 16);
    bankHoldActive = true;
    displayNeedsUpdate = true;
    controlNeedsUpdate = true;
}
#endif

FLASHMEM
void processUI(uint8_t buttonId, int8_t val, bool isEncoder = false)
{
    bool state = (val > 0);
    // cualquier entrada (core, controller, encoders, respuestas SÍ/NO) puede cambiar los LEDs del controller;
    // el loop los repinta como mucho cada BUTT_LED_REFRESH
    controlNeedsUpdate = true;

    // cartel de error: lo cierra cualquier botón, y esa pulsación no hace nada más
    if(messageOn == ALERT_MESSAGE)
    {
        if(state == true && isEncoder == false)
        {
            messageOn = NO_MESSAGE;
            displayNeedsUpdate = true;
        }
        return;
    }

    if(messageOn != YES_NO_MESSAGE && messageOn != BACKUP_MESSAGE
    )
    {   
        displayNeedsUpdate = true;

        if(state == true || isEncoder == true)
        messageOn = NO_MESSAGE;

        // limpiar el codigo que sigue con selPatt
        selPatt = seq.actPatt[selTrack];
        if(masterSelect == true) selPatt = seq.actPatt[MASTER_TRACK];

        selPart = prj.actPart;

        // ALL TRACKS: los cuatro encoders del core recorren los tracks, como PREV y NEXT (del 16 al master y al 1)
        if(isEncoder && specialUi == true && selMenu == ALL_TRACKS_VIEW
            && (buttonId == ENC_CORE_4 || buttonId == ENC_CORE_3 || buttonId == ENC_VALUE || buttonId == ENC_SELECT))
        {
            if(state) selectTrack(masterSelect ? 0 : selTrack + 1);
            else selectTrack(masterSelect ? MAX_TRACKS - 1 : selTrack - 1);
            return;
        }

#ifdef ARK_DEBUG
        print_single_loop_timer = true;
        // if(!isEncoder)
        // {
        //     Serial.print("Button ");
        //     Serial.print(buttonId);
        //     Serial.print(":");
        //     if(!state) {Serial.println("release");}
        //     else {Serial.println("press");}
        // }
        // else
        // {
        //     Serial.print("Encoder ");
        //     Serial.print(buttonId);
        Serial.print(" menu: ");
        Serial.print(selMenu);
        Serial.println("");
        // }
#endif

        // procesará solamente si ha ocurrido un cambio,
        // si es encoder false es -1 y true es +1
        // hacemos el switch x botones
        int8_t rawAmount = (2 * state) - 1; // usamos este para el quantizador
        int8_t amount = rawAmount;
        if(isEncoder == true)
        {
            // prueba de mixer y macro sin inversión en el control de saltos grandes
            if(buttonRef[buttonId] == true)
            {
                if(selMenu == MIXER_MENU || selMenu == MACRO_MENU)
                {
                    amount *= 8;
                }
                else if (selMenu == CV_OUT_CALIBRATION)
                {
                    amount *= 100;
                }
                else 
                {
                    amount *= 12;
                }
            }
            else amount = val;
        }

        // Micro Steps: los cuatro encoders del core eligen el step
        if(isEncoder == true && specialUi == true && selMenu == MICRO_GRID && masterSelect == false
            && (buttonId == ENC_SELECT || buttonId == ENC_VALUE || buttonId == ENC_CORE_3 || buttonId == ENC_CORE_4))
        {
            selStep = constrain((int16_t)selStep + rawAmount, 0, (int16_t)pat[selPatt].trk[selTrack].size);
            selectedSteps = 0;
            selBank = selStep / 16;
            followPlayhead = false;
            if(seq.playIng == false) seq.pos[selTrack] = selStep;
            return;
        }
        
        // Routing: los encoders de la izquierda cambian de fila y los de la derecha de columna; cualquier click
        // conecta o quita la celda. PREV y NEXT cambian de canal
        if(specialUi == true && selMenu == ROUTING_MATRIX)
        {
            if(buttonId == ENC_SELECT || buttonId == ENC_VALUE || buttonId == ENC_CORE_3 || buttonId == ENC_CORE_4)
            {
                if(isEncoder == true) routingTurn((buttonId == ENC_SELECT || buttonId == ENC_CORE_3) ? 0 : 1, rawAmount);
                else if(state == true) routingClick();
                return;
            }
            if((buttonId == BUTT_PREV || buttonId == BUTT_NEXT) && isEncoder == false && keyStepRef == 0)
            {
                if(state == true) routingPrevNext(buttonId == BUTT_NEXT ? 1 : -1);
                return;
            }
        }

        // Scope: cada encoder su mando (TIME/DIV, VOLTS/DIV, POSITION, TRIGGER), con su click
        if(specialUi == true && selMenu == SCOPE_MENU
            && (buttonId == ENC_SELECT || buttonId == ENC_VALUE || buttonId == ENC_CORE_3 || buttonId == ENC_CORE_4))
        {
            const uint8_t knob = buttonId == ENC_SELECT ? 0 : buttonId == ENC_VALUE ? 1 : buttonId == ENC_CORE_3 ? 2 : 3;
            if(isEncoder == true) { scopeTurn(knob, rawAmount); return; }
            if(state == true) { scopeClick(knob); return; }
        }

        // Tuner: los dos encoders de la izquierda eligen la entrada y los dos de la derecha la velocidad
        if(isEncoder == true && specialUi == true && selMenu == TUNER_MENU)
        {
            if(buttonId == ENC_SELECT || buttonId == ENC_CORE_3)
            {
                tunerSelectInput(rawAmount);
                return;
            }
            if(buttonId == ENC_VALUE || buttonId == ENC_CORE_4)
            {
                tunerSelectSpeed(rawAmount);
                return;
            }
        }

        // System Info: el clic de los dos encoders de la izquierda resetea Max CPU y el de los de la derecha Max memory
        if(isEncoder == false && state == true && specialUi == true && selMenu == AUDIO_USAGE)
        {
            if(buttonId == ENC_SELECT || buttonId == ENC_CORE_3)
            {
                AudioProcessorUsageMaxReset();
                displayNeedsUpdate = true;
                return;
            }
            if(buttonId == ENC_VALUE || buttonId == ENC_CORE_4)
            {
                AudioMemoryUsageMaxReset();
                displayNeedsUpdate = true;
                return;
            }
        }

        // MIDI Monitor: los dos encoders de la izquierda hacen CLEAR y los dos de la derecha STOP
        if(isEncoder == false && state == true && specialUi == true && selMenu == MIDI_MONITOR)
        {
            if(buttonId == ENC_SELECT || buttonId == ENC_CORE_3)
            {
                clearMidiMonitor();
                return;
            }
            if(buttonId == ENC_VALUE || buttonId == ENC_CORE_4)
            {
                toggleMidiMonitorStop();
                return;
            }
        }

        // listas de samples (SAMPLES ON SD, SELECT SAMPLE, SAMPLE POOL): los dos encoders de la derecha cambian el
        // volumen del preview (5-70 %), que guarda el propio masterMixer; los de la izquierda siguen navegando. No se guarda
        if(isEncoder && specialUi && (buttonId == ENC_VALUE || buttonId == ENC_CORE_4)
            && (selMenu == SAMPLES_ON_MICROSD || selMenu == SAMPLES_ON_MICROSD_2 || selMenu == SAMPLE_LOADER))
        {
            const int vol = constrain((int)(masterMixer.getPreviewVolume() * 100.0f + 0.5f) + amount, 5, 70);
            masterMixer.setPreviewVolume(vol * 0.01f);
            return;
        }

        if(isListScreen())
        {
            if(buttonId == ENC_VALUE) buttonId = ENC_SELECT;
            else if(buttonId == ENC_CORE_4) buttonId = ENC_CORE_3;
        }

        switch(buttonId)
        {
            // C O R E :
            case BUTT_GLOBAL:
                if (buttonRef[BUTT_TEMPO] == true)
                {
                    setMenu(TEMPO_CONFIG_MENU);
                }
                else if (buttonRef[BUTT_TRACK] == true)
                {
                    setMenu(TRACK_CONFIG_MENU);
                }
                else if (buttonRef[BUTT_MOD] == true)
                {
                    setMenu(MOD_LANE_LIST, true);
                }
                else if (buttonRef[BUTT_MIXER] == true)
                {
                    setMenu(MIXER_CONFIG);
                }
                else if (buttonRef[BUTT_DEVICE] == true)
                {
                    setMenu(DEVICE_SETTINGS);
                }
                else if(buttonRef[BUTT_PROJECT] == true)
                {
                    setMenu(PROJECT_CONFIG);
                }
                else
                setMenu(CONFIG_MENU);
                break;
            case BUTT_PROJECT:
                if(buttonRef[BUTT_SHIFT] == false)
                {
                    if(buttonRef[BUTT_GLOBAL] == true) setMenu(PROJECT_CONFIG);
                    //  de esto no estoy muy convencido...
                    else if(menu.getCurrentMenu()->id == PROJECT_MENU && specialUi == false)
                    {
                        // segundo click: abre Load Project
                        setMenu(LOAD_PROJECT, true);
                    }
                    else setMenu(PROJECT_MENU);
                }
                else if(lastProject != 0)
                {
                    if(saveProject(lastProject))
                        printMsg("Project saved", false);
                    else
                        printMsg("Save error", false);
                }
                break;
            case BUTT_SCENE:
                if(selMenu == MACRO_MENU)
                {
                    setMenu(SCENE_MENU);
                }
                else setMenu(MACRO_MENU, true);
                break;
            case BUTT_TEMPO:
                if (buttonRef[BUTT_GLOBAL] == true)
                {
                    setMenu(TEMPO_CONFIG_MENU);
                }
                else
                {
                    if(menu.getCurrentMenu()->id != TEMPO_MENU)
                    {
                        setMenu(TEMPO_MENU);
                        clusterPage = 0; // siempre la primera página!
                    }
                }
                break;
            case BUTT_TRACK:
                if (buttonRef[BUTT_GLOBAL] == true)
                {
                    setMenu(TRACK_CONFIG_MENU);
                }
                else if(menu.getCurrentMenu()->id == TRACK_MENU && specialUi == false)
                {
                    // segundo toque, en la lista de TRACK: ALL TRACKS (LED rojo). Se queda al cambiar de track,
                    // y el controller sigue como estaba (TRACK SEL elige track, STEP edita sus steps)
                    setMenu(ALL_TRACKS_VIEW, true);
                }
                else
                {
                    setMenu(TRACK_MENU);
                }
                break;
            case BUTT_LFO:
                if(menu.getCurrentMenu()->id == LFO_MENU)
                {
                    clusterPage++;
                    if(clusterPage > selCluster.pages)
                    {
                        clusterPage = 0;   
                    }
                }
                else
                {
                    setMenu(LFO_MENU);
                    clusterPage = 0; // siempre la primera página!
                }
                break;
            case BUTT_MOD:
                if(buttonRef[BUTT_GLOBAL] == true)
                {
                    setMenu(MOD_LANE_LIST, true);
                }
                else if(menu.getCurrentMenu()->id != MOD_MENU)
                {
                    popUpTimer = devicePopUp; // sin el valor flotante que venga de la pantalla anterior
                    setMenu(MOD_MENU);
                }
                else
                {
                    uiSelect = getModEntry();
                    setMenu(MOD_LIST, true);
                }
                break;
            case BUTT_MIXER:
                if(buttonRef[BUTT_GLOBAL] == true)
                {
                    setMenu(MIXER_CONFIG);
                }
                else if (selMenu == MIXER_MENU)
                {
                    // páginas de delay (0) y reverb (1): solo las de los efectos internos encendidos
                    if(fxInternal(BUS_AUX1) || fxInternal(BUS_AUX2))
                    {
                        clusterPage = 0;
                        setMenu(FX_SEND_MENU);
                        if(!fxInternal(BUS_AUX2))
                        clusterPage = 1;
                    }
                }
                else if(menu.getCurrentMenu()->id == FX_SEND_MENU)
                {
                    clusterPage++;
                    if(clusterPage > selCluster.pages)
                    {
                        setMenu(MIXER_MENU, true);
                    }
                    else
                    {
                        // Saltar página de delay si solo hay reverb activo
                        if(clusterPage == 0 && !fxInternal(BUS_AUX2))
                        clusterPage++;
                        // Saltar página de reverb si solo hay delay activo
                        else if(clusterPage == 1 && !fxInternal(BUS_AUX1))
                        clusterPage++;
                        // Si pasamos de las páginas disponibles, volver al mixer
                        if(clusterPage > selCluster.pages)
                        setMenu(MIXER_MENU, true);
                    }
                }
                else
                {
                    setMenu(MIXER_MENU, true);
                }
                break;
            case BUTT_DEVICE:
                if (buttonRef[BUTT_GLOBAL] == true)
                {
                    setMenu(DEVICE_SETTINGS);
                }
                else if(selMenu == DEVICE_MENU && masterSelect)
                {
                    selPage = (selPage + 1) % COMP_PAGES; // páginas del compresor
                }
                else if(selMenu == DEVICE_MENU)
                {
                    if(deviceAddPress()) break; // segundo click sin device: abre Select Device
                    selPage++;
                    if(selPage == 1 && (devParamName(selTrack, 4)[0] == ' ')) selPage = 2;
                    if(selPage == 2 + ((fxInfo[selTrack] & IS_DEVICE) != 0)) selPage = 0;          
                }
                else 
                {
                    setMenu(DEVICE_MENU, true);
                }
                break;
            case ENC_SELECT:
                if(!clusterMode)
                {
                    if(isEncoder)
                    {
                        if(specialUi == false) menuNavigate(state);
                        else switch(selMenu)
                        {
                            case DEVICE_MENU:
                            case MACRO_MENU:
                            case MIXER_MENU:
                            case CHORDS_TRACK:
                                mainEdit(0, rawAmount, amount, selMenu);
                                break;
                            case PART_SELECT_MENU:
                                // hasta el tamaño (slot para añadir al final), pero nunca la celda 64, que es el tamaño
                                uiSelect = constrain(uiSelect + amount, 0, min(part[selPart][PART_SIZE], PART_SIZE - 1));
                                break;
                            case MOD_LIST:
                                uiSelect = constrain(uiSelect + amount, 0, maxModEntry);
                                break;
                            case MOVE_TRACK:
                                // el encoder elige con qué vecina se cambia: la de arriba o la de abajo
                                if(amount < 0 && selTrack > 0) uiSelect = selTrack - 1;
                                else if(amount > 0 && selTrack < MAX_TRACKS - 1) uiSelect = selTrack + 1;
                                break;
                            case PROJECT_NAME:
                            case SAVE_DEVICE:
                            case DEVICE_NAME:
                                uiSelect = constrain(uiSelect + amount, 0, nameEditLimit() - 1);
                                nameNavIndex = -1;
                                break;
                            case WAVETABLE_LOAD:   // la pista suena con la tabla del cursor
                                uiSelect = constrain(uiSelect + amount, 0, max(0, (int)wt::slotCount - 1));
                                wt::menuPreview(uiSelect);
                                break;
                            case SAMPLES_ON_MICROSD:
                            {
                                uiSelect += amount; // rawAmount;
                                if(uiSelect < 0) uiSelect = 0;

                                char previewPath[64];
                                sprintf(previewPath, "SAMPLES/%d/%s", selSampleBank + 1, audioTable[selSampleBank][uiSelect].fileName);
                                samPreview.playRaw(previewPath, audioTable[selSampleBank][uiSelect].channels);
                            }
                                break;
                            case SAMPLE_LOADER:
                            {
                                uiSelect += amount;
                                if(uiSelect < 0) uiSelect = 0;
                                // con el secuenciador parado, se escucha el sample del slot desde la SD (como en la
                                // lista de la SD): suena la muestra tal cual, no el device; slot vacío, silencio
                                if(seq.playIng || masterSelect || !(deviceInfo[selTrack] & IS_PSRAM_SAMPLER)) break;
                                if(!trackPoolSlotLoaded(selTrack, uiSelect)) { samPreview.stop(); break; }
                                const uint16_t sampleId = chan[selTrack].samples[uiSelect];
                                const uint8_t bank_ = sampleId / 128, sample_ = sampleId % 128;
                                char previewPath[64];
                                snprintf(previewPath, sizeof(previewPath), "SAMPLES/%d/%s", bank_ + 1, audioTable[bank_][sample_].fileName);
                                samPreview.playRaw(previewPath, audioTable[bank_][sample_].channels);
                            }
                                break;
                            default:
                                uiSelect += amount; // rawAmount;
                                if(uiSelect < 0) uiSelect = 0;
                                if(selMenu == SAMPLES_ON_MICROSD_2) lastSampleSelect = min((int)uiSelect, max(0, maxWav[selSampleBank] - 1));

                                if(selMenu == SAMPLES_ON_MICROSD_2 
                                    && uiSelect < maxWav[selSampleBank]
                                    && (deviceInfo[selTrack] & IS_PSRAM_SAMPLER))
                                {
                                    char previewPath[64];
                                    sprintf(previewPath, "SAMPLES/%d/%s", selSampleBank + 1, audioTable[selSampleBank][uiSelect].fileName);
                                    samPreview.playRaw(previewPath, audioTable[selSampleBank][uiSelect].channels);
                                    

                                }
                                break;
                        }
                    }
                    else if(deviceAddPress() == false)
                    {
                        if(selMenu == MACRO_MENU) { if(state == true) resetMacro(0); }
                        else if(specialUi == true && (selMenu == PROJECT_NAME || selMenu == SAVE_DEVICE || selMenu == DEVICE_NAME)) { if(state == true) nameClear(); }
                        else if(specialUi == false) menuEnter();
                        else listAction(0);
                    }
                }
                else clusterEnc(0, isEncoder, rawAmount, amount);
                break;
            case ENC_VALUE: 
                if(!clusterMode)
                {
                    if(isEncoder)
                    {
                        if(specialUi == false && !menuHasEditableItems()) menuNavigate(state);
                        else mainEdit(1, rawAmount, amount, selMenu);
                    }
                    else if(deviceAddPress() == true) {}
                    else if(selMenu == MACRO_MENU)
                    {
                        if(state == true) resetMacro(1);
                    }
                    else if(state == true && specialUi == true &&
                        (selMenu == MIXER_MENU || selMenu == DEVICE_MENU || selMenu == MIDI_THING_CONFIGURATOR || selMenu == CV_OUT_CALIBRATION
                            || selMenu == SCALE_EDITOR || selMenu == SCALE_EDITOR_2))
                    {
                        listAction(1);
                    }
                    else if(specialUi == true && (selMenu == PROJECT_NAME || selMenu == SAVE_DEVICE || selMenu == DEVICE_NAME)
                        && state == true )
                    {
                        nameSave();
                    }
                    else if(state == true && specialUi == false && buttonRef[BUTT_SHIFT] == false
                        && !menuItemIsEditable(menu.getCurrentMenu()->childAt(menu.getSelectedIndex())))
                    {
                        menuEnter();
                    }
                    else if(buttonRef[BUTT_SHIFT] == true && state == true)
                    {
                        clearValueEncPlocks();
                    }
                }
                else clusterEnc(1, isEncoder, rawAmount, amount);
                break;
            case ENC_CORE_3:
                if(!clusterMode)    
                {
                    if(isEncoder == true)
                    {
                        if(specialUi == false) menuNavigate(state);
                        else
                        switch(selMenu)
                        {
                            case DEVICE_MENU:
                            case MACRO_MENU:
                            case MIXER_MENU:
                            case CV_OUT_CALIBRATION:
                            case CHORDS_TRACK:
                                mainEdit(2, rawAmount, amount, selMenu);
                                break;
                            case MOD_LIST:
                                uiSelect = constrain(uiSelect + rawAmount, 0, maxModEntry);
                                break;
                            case PROJECT_NAME:
                            case SAVE_DEVICE:
                            case DEVICE_NAME:
                                uiSelect = constrain(uiSelect + rawAmount, 0, nameEditLimit() - 1);
                                nameNavIndex = -1; // resetear para mostrar el carácter de la nueva posición
                                break;
                            case WAVETABLE_LOAD:   // la pista suena con la tabla del cursor
                                uiSelect = constrain(uiSelect + rawAmount, 0, max(0, (int)wt::slotCount - 1));
                                wt::menuPreview(uiSelect);
                                break;
                            default:
                                uiSelect += rawAmount;
                                if(uiSelect < 0) uiSelect = 0;
                                break;
                        }
                    }
                    else if(deviceAddPress() == false)
                    {
                        if(selMenu == MACRO_MENU) { if(state == true) resetMacro(2); }
                        else if(specialUi == true && (selMenu == PROJECT_NAME || selMenu == SAVE_DEVICE || selMenu == DEVICE_NAME)) { if(state == true) listAction(); }
                        else if(specialUi == false) menuEnter();
                        else if(selMenu == MIXER_MENU || selMenu == DEVICE_MENU || selMenu == CV_OUT_CALIBRATION)
                        listAction(2);
                        else
                        listAction(0);
                    }
                }
                else clusterEnc(2, isEncoder, rawAmount, amount);
                break;
            case ENC_CORE_4:
                if(!clusterMode)
                {
                    if(isEncoder == true)
                    {
                        switch(selMenu)
                        {
                            case DEVICE_MENU:
                            case MACRO_MENU:
                            case MIXER_MENU:
                            case CV_OUT_CALIBRATION:
                            case CHORDS_TRACK:
                                mainEdit(3, rawAmount, amount, selMenu);
                                break;
                            default:
                                if(specialUi == false && !menuHasEditableItems()) menuNavigate(state);
                                else mainEdit(1, rawAmount, amount, selMenu);
                                break;
                        }
                    }
                    else
                    {
                        if(state == true)
                        {
                            if(deviceAddPress() == true) {}
                            else if(selMenu == MACRO_MENU) resetMacro(3);
                            else if(selMenu == MIXER_MENU || selMenu == DEVICE_MENU || selMenu == CV_OUT_CALIBRATION
                                || selMenu == SCALE_EDITOR || selMenu == SCALE_EDITOR_2)
                            listAction(3);
                            else if(specialUi == true && (selMenu == PROJECT_NAME || selMenu == SAVE_DEVICE || selMenu == DEVICE_NAME))
                            listAction();
                            else if(specialUi == false && buttonRef[BUTT_SHIFT] == false
                                && !menuItemIsEditable(menu.getCurrentMenu()->childAt(menu.getSelectedIndex()))) menuEnter();
                            else if(buttonRef[BUTT_SHIFT] == true) clearValueEncPlocks();
                        }
                    }
                }
                else clusterEnc(3, isEncoder, rawAmount, amount);
                break;
            case BUTT_PREV:
                if(specialUi == true && (selMenu == SAMPLES_ON_MICROSD || selMenu == SAMPLES_ON_MICROSD_2))
                {
                    if(selSampleBank > 0 && state == true) changeSampleBank(-1);
                }
                // buscar menu padre
                else if(menu.getCurrentMenu()->id == TEMPO_MENU)
                {
                    seq.tempoNudge(!state);
                }
                else if(state == true)
                {
                    if(keyStepRef != 0)          // sujetando steps -> micro-timing
                    {
                        int8_t dir = -1;
                        for(int s = 0; s < MAX_STEPS; s++)
                            if(bitRead(selectedSteps, s))
                                microNudge(s, dir);               // opción A o B (abajo)
                        
                        printMicroNudgeMsg();

                    }
                    else if(buttonRef[BUTT_NEXT] == true)
                    selectTrack(MASTER_TRACK);
                    else
                    selectTrack(masterSelect ? MAX_TRACKS - 1 : selTrack - 1);   // del master al 16
                   
                }
                break;
            case BUTT_NEXT:
                if(specialUi == true && (selMenu == SAMPLES_ON_MICROSD || selMenu == SAMPLES_ON_MICROSD_2))
                {
                    if(selSampleBank < MAX_SAMPLE_BANKS - 1 && state == true) changeSampleBank(1);
                }
                // buscar menu padre
                else if(menu.getCurrentMenu()->id == TEMPO_MENU)
                {
                    seq.tempoNudge(state);
                }
                else if(state == true)
                {
                    if(keyStepRef != 0)          // sujetando steps -> micro-timing
                    {
                        int8_t dir = 1;
                        for(int s = 0; s < MAX_STEPS; s++)
                            if(bitRead(selectedSteps, s))
                                microNudge(s, dir);     
                                
                        printMicroNudgeMsg();
                       
                    }
                    else if(buttonRef[BUTT_PREV] == true)
                    selectTrack(MASTER_TRACK);
                    else
                    selectTrack(masterSelect ? 0 : selTrack + 1);   // del master al 1
                }

                break;
            case BUTT_PLAY:
                if(seq.playIng == false)
                {
                    // previews del grid (teclas pulsadas en STEP_ON con el secuenciador parado): al soltar
                    // no se cerrarían, porque ya está en marcha; el secuenciador toma el relevo
                    for(uint8_t k = 0; k < 16; k++)
                        if(bitRead(keyStepRef, k) && gridKey[k].menu == STEP_ON) seq.playSynth(gridKey[k].track, false);
                    writeTrigg();

                    if(seq.clockSource == CLOCK_UNDEF)
                    {
                        seq.clockSource = CLOCK_INTERNAL;
                        if(buttonRef[BUTT_SHIFT]  == false)
                        {
                            seq.tempoCoef = 1;
                            seq.setProjectTempoKeepX(); // mantiene el half/double hecho en stop
                            seq.ticMainRef = 2500000 / tempo;
                            seq.ticSwingRef = (shuffleAmount * seq.ticMainRef) / 300;
                            seq.play();
                        }
                        else
                        {
                            seq.contPlay();
                        }           
                    }
                    // continuar con reloj externo
                    else seq.playIng = true;
                }
                else 
                {
                    if(seq.clockSource == CLOCK_INTERNAL)
                    {
                        seq.stop();
                    }
                    // parada con clock externo: cierra las notas sin volver al principio
                    else seq.pause();

                }
                break;

            //======================//
            // C O N T R O L L E R  //
            //======================//

            case BUTT_BANK_A ...BUTT_BANK_D:
                #ifdef BANK_HOLD_SELECT
                if(state == false && buttonId == bankHoldButton)
                {
                    if(bankHoldActive)
                    {
                        selectedSteps = bankHoldSavedSteps;
                        displayNeedsUpdate = true;
                    }
                    bankHoldButton = -1;
                    bankHoldActive = false;
                }
                #endif
                if(state == true && buttonId == BUTT_BANK_C && clearHeldEncPlocks() == true) break;
                if(selMenuController == FILL_MENU)
                {
                    // fillType preselecciona el modo de roll para el fill
                    // BUTT_BANK_D=0 (fill normal), BUTT_BANK_C=1 (roll 0), BUTT_BANK_B=2 (roll 1), BUTT_BANK_A=3 (roll 2 máximo)
                    if(state == true)
                    {
                        seq.fillType = BUTT_BANK_D - buttonId;
                        if(seq.fillType > 0)
                        {
                            seq.defRoll = seq.fillType - 1;
                        }
                        // actualizar forceRoll en tracks que ya tienen fill activo
                        for(int i = 0; i < MAX_TRACKS; i++)
                        {
                            if(seq.fill[i] == true)
                            {
                                seq.forceRoll[i] = (seq.fillType > 0);
                            }
                        }
                    }
                }
                else
                if(state == true)
                {
                    if(!buttonRef[BUTT_SHIFT])
                    {
                        // fast copy
                        if(keyStepRef != 0 && !buttonRef[BUTT_SELECT] &&
                            (selMenuController == STEP_ON || selMenuController == SLIDE_ON || selMenuController == ROLL_ON
                                || selMenuController == CHORDS_TRACK))
                        {
                            if(buttonId == BUTT_BANK_A) copy();
                            else if(buttonId == BUTT_BANK_B) paste(selMenuController);
                            else if(buttonId == BUTT_BANK_C) clear(selMenuController);
                        }
            
                        // fast copy end
                        else if(!buttonRef[BUTT_SELECT]) //butt select
                        {
                            if(selMenuController == PATTERN_SELECT_MENU 
                                || selMenuController == SCENE_NUMBER
                                || selMenuController == TRACK_MENU
                                || selMenuController == PART_SELECT_MENU
                                || selMenuController == PART_SELECT_MENU_NO_EDIT
                            )
                            {
                                bool tempBool = false;
                                for(int i = BUTT_GRID_1; i < BUTT_GRID_16 + 1; i++)
                                {
                                    if(buttonRef[i] == true)
                                    {
                                        if(buttonId == BUTT_BANK_A) copy();
                                        // else                        paste(selMenuController);
                                        else if(buttonId == BUTT_BANK_B) paste(selMenuController);
                                        else if(buttonId == BUTT_BANK_C) clear(selMenuController);
                                        
                                        tempBool = true;
                                        break;
                                    }
                                }
                                if(!tempBool) selBankPatt = buttonId - BUTT_BANK_A;
                            }
                            else if(selMenuController == PART_SELECT_MENU)
                            {
                                selBankPatt = buttonId - BUTT_BANK_A;
                            }
                            else if(selMenuController == ISO_MODE && seq.liveRecord != LIVE_RECORD_OFF)
                            {
                                if(buttonId == BUTT_BANK_A) 
                                {
                                    octaveOffset++;
                                    if(octaveOffset > 10) octaveOffset = 10;
                                }
                                else
                                if(buttonId == BUTT_BANK_D && octaveOffset > 0) octaveOffset--;
                            }
                            else 
                            {
                                selBank = buttonId - BUTT_BANK_A;
                                // con el master se sigue su cabezal, como en drawControlLeds
                                if(seq.pos[masterSelect ? MASTER_TRACK : selTrack] / 16 == selBank)
                                {
                                    followPlayhead = true;
                                }
                                else followPlayhead = false;
                                
                                #ifdef BANK_HOLD_SELECT
                                // mantenerlo pulsado selecciona el banco entero (bankHoldService); con otro ya mantenido, pasa a este
                                bankHoldButton = buttonId;
                                if(bankHoldActive) selectedSteps = 0xFFFFULL << (selBank * 16);
                                #endif
                            } 
                        }
                        else // BUTT_SELECT
                        {
                            selectedSteps ^= (0b1111111111111111ULL << (buttonId - BUTT_BANK_A) * 16);
                            selBank = buttonId - BUTT_BANK_A;
                            if(seq.pos[masterSelect ? MASTER_TRACK : selTrack] / 16 == selBank)
                            {
                                followPlayhead = true;
                            }
                            else followPlayhead = false;
                        }
                    }
                    else switch(buttonId) // shift
                    {
                        case BUTT_BANK_A:
                            copy();
                            break;
                        case BUTT_BANK_B:
                            {
                                paste(selMenuController);
                            }
                            break;
                        case BUTT_BANK_C:
                            clear(selMenuController);
                            break;
                        case BUTT_BANK_D:   // undo
                            {
                                backupSystem.getLastBackupInfo();
                            }                   
                            break;
                    }
                }
                break;
            case BUTT_GRID_1 ...BUTT_GRID_16:
            {
                // al pulsar se apunta el menú y el track; al soltar se usa el menú de la pulsación,
                // así el release siempre deshace lo que hizo su pulsación
                const uint8_t key = buttonId - BUTT_GRID_1;
                if(state == true)
                {
                    gridKey[key].menu = buttonRef[BUTT_SHIFT] ? (uint8_t)DUMB_MENU : selMenuController;
                    gridKey[key].track = selTrack;
                }
                const uint8_t gridMenu = state ? selMenuController : gridKey[key].menu;
                // en los menús de steps: al soltar, el step de la pulsación (aunque haya cambiado el banco)
                const uint8_t gridStep = state ? key + (selBank * 16) : gridKey[key].step;
                if(state ? buttonRef[BUTT_SHIFT] == false : gridMenu != DUMB_MENU)
                switch(gridMenu)
                {
                    case PATTERN_SELECT_MENU:
                        if(state == true)
                        {
                            selPatt = buttonId - BUTT_GRID_1 + (selBankPatt * 16);
                            if(seq.multiPattern == false || ((selectedTracks & (selectedTracks - 1)) == 0 && apply2AllTracks == false))
                            {   // no hay multipattern o solo hay un track seleccionado
                                uint8_t trk = masterSelect ? MAX_TRACKS : selTrack;
                                seq.setPart(selPatt, buttonRef[BUTT_SELECT], buttonRef[BUTT_PATTERN], trk);
                            }
                            else // multipattern
                            {
                                if(masterSelect == false)
                                for(int t = 0; t < MAX_TRACKS; t++)
                                {
                                    if(bitRead(selectedTracks, t) == true || apply2AllTracks == true)
                                    {
                                        seq.setPart(selPatt, buttonRef[BUTT_SELECT], buttonRef[BUTT_PATTERN], t);
                                    }
                                }
                                else seq.setPart(selPatt, buttonRef[BUTT_SELECT], buttonRef[BUTT_PATTERN], MASTER_TRACK);
                            }
                        }
                        break;
                    case PART_SELECT_MENU: // edit part!
                        if(state == true)
                        {
                            uiSelect = buttonId - BUTT_GRID_1 + (selBankPatt * 16);

                            if (uiSelect < part[selPart][PART_SIZE])
                            {
                                if(seq.playIng == false) seq.pattCount = uiSelect; 
                                // ponemos ese slot en cola
                                else if(uiSelect > 0) seq.pattCount = uiSelect - 1;
                                // como era el primero nos ponemos en el ultimo...
                                else seq.pattCount = part[selPart][PART_SIZE] - 1;
                            }
                        }
                        break;
                    case PART_SELECT_MENU_NO_EDIT:
                        if(state == true)
                        {
                            seq.selectPart(buttonId - BUTT_GRID_1); 
                        }
                        break;
                    case SLIDE_ON:
                    MASTER_TRACK_BREAK
                    {
                        // esta constante e4s importante porque el valor cambia con 'release' y la seleccion con 'press'
                        const uint8_t step = gridStep;
                        stepSelect(step, state, buttonRef[BUTT_SELECT]);
                        if(state == false && buttonRef[BUTT_SELECT] == false && buttonTimer[buttonId] < LONG_PRESS)
                        {
                            backupSystem.autoBackupTrack(selTrack, selPatt);
                            bitSwap(pat[selPatt].trk[selTrack].step[step].sChance, STEP_ON_BIT);
                        }
                    }
                        break;
                    case ROLL_ON:
                    MASTER_TRACK_BREAK
                    {
                        const uint8_t step = gridStep;
                        stepSelect(step, state, buttonRef[BUTT_SELECT]);
                        if(state == false && buttonRef[BUTT_SELECT] == false &&  buttonTimer[buttonId] < LONG_PRESS)
                        {
                            backupSystem.autoBackupTrack(selTrack, selPatt);
                            bitSwap(pat[selPatt].trk[selTrack].step[step].rChance, STEP_ON_BIT);
                        }
                    }
                        break;
                    case ISO_MODE:
                        // el release de una nota de ISO va siempre aquí, aunque ya no se esté grabando
                        if(seq.liveRecord != LIVE_RECORD_OFF || state == false)
                        {
                            MASTER_TRACK_BREAK    
                            // fix monofonico:
                            bool overlap = false;
                            if(state == true)
                            {
                                for (int i = BUTT_GRID_1; i <= BUTT_GRID_16; i++)
                                {
                                    if(buttonRef[i] == true)
                                    {
                                        overlap = true;
                                        buttonRef[i] = false;
                                    }
                                }
                            }
                            // staTe == false -> release!
                            else if(buttonRef[buttonId] == false)
                            {
                                break;
                            }

                            if(overlap == true && seq.fillIso == false)
                            {
                                // en record esta el backup ;-)
                                seq.record(selTrack, false, seq.lastNote_);
                            }

                            uint8_t note;
                            const uint8_t gridIndex = buttonId - BUTT_GRID_1;

                            // Si es release, usar la nota guardada; si es press, calcular nueva nota
                            if(state == false)
                            {
                                // Release: usar la nota que se guardó cuando se presionó
                                note = gridKey[gridIndex].note;
                            }
                            else
                            {
                                // Press: calcular la nota según la octava actual
                                const uint8_t key_ = ((3 - (gridIndex / 4)) * 4) + (gridIndex % 4);
                                // cromatic:
                                if(chan[selTrack].followProjectScale == 0)
                                {
                                    note = constrain((octaveOffset * 12) + key_, 0, 127);
                                }
                                else // isomorphic
                                {
                                    const uint8_t q = chan[selTrack].followProjectScale;

                                    // cambios porque ahora octaveOffset son octavas y ya...
                                    note = (octaveOffset * 12) // selector tesitura
                                        + scaleNotes[q][key_ % notesOnScale[q]] // nota del grid
                                        + ((key_ / notesOnScale[q]) * 12); // octava del grid

                                    // version final optimizada:
                                    if(note > 127) {
                                        const uint8_t n = note % 12;
                                        note = 120 + n - ((n > 7) * 12);}
                                }
                                // Guardar la nota calculada para el release
                                gridKey[gridIndex].note = note;
                            }
                            
                            // el release, en el track de la pulsación
                            const uint8_t isoTrack = state ? selTrack : gridKey[gridIndex].track;

                            // fill desde el teclado (FILL + REC) con el secuenciador en marcha: la tecla no suena ni
                            // graba por sí misma; pone el fill del track con su nota y lo dispara grid() en cada step
                            if(seq.fillIso && (state ? seq.playIng : seq.fill[isoTrack]))
                            {
                                if(state)
                                {
                                    seq.note[isoTrack] = chan[isoTrack].followProjectScale != 0
                                        ? quantize(note, projectScale[chan[isoTrack].followProjectScale]) : note;
                                    seq.fill[isoTrack] = true;
                                }
                                else
                                {
                                    seq.fill[isoTrack] = false;
                                    seq.playSynth(isoTrack, false);   // con el track en mute nada más la cerraría
                                    writeTrigg();
                                }
                                bitWrite(rawLiveHeld, isoTrack, state);
                                updateRawMute(isoTrack);
                                break;
                            }

                            seq.record(isoTrack, state, note);
                            break;
                        }
                        else
                        {
                            selMenuController = STEP_ON;
                            gridKey[key].menu = STEP_ON;   // su release irá a STEP_ON
                        }
                        __attribute__((fallthrough));
                    case STEP_ON:
                        if(masterSelect == false)
                        {
                            
                            const uint8_t step = gridStep;
                            stepSelect(step, state, buttonRef[BUTT_SELECT]);
                            if(state == false) // release
                            {
                                if(buttonTimer[buttonId] < LONG_PRESS && buttonRef[BUTT_SELECT] == false)
                                {
                                    // revisar xq creo q esto no es necesario!!
                                    if(!buttonRef[BUTT_STEP]) // no hay multiselect:
                                    {
                                        backupSystem.autoBackupTrack(selTrack, selPatt);
                                        if(euclStepPress(selPatt, selTrack, step)) {} // golpe del euclidiano: borrar o recuperar
                                        else {
                                            bitSwap(pat[selPatt].trk[selTrack].step[step].nChance, STEP_ON_BIT);
                                            
                                            if(bitRead(pat[selPatt].trk[selTrack].step[step].nChance, STEP_ON_BIT) == true) // &&
                                            {
                                                if(pat[selPatt].trk[selTrack].size < selStep)
                                                {
                                                    pat[selPatt].trk[selTrack].size = (((selStep / 16) + 1) * 16) - 1;
                                                }

                                                if((pat[selPatt].trk[selTrack].step[step].dot & DOT_GRID_MASK) == 0)
                                                {
                                                    pat[selPatt].trk[selTrack].step[step].dot |= 1;
                                                    bitSet(pattContent[selPatt], selTrack);
                                                }
                                            }
                                            else if // (bitRead(pat[selPatt].trk[selTrack].step[step].nChance, STEP_ON_BIT) == false &&
                                                    ((pat[selPatt].trk[selTrack].step[step].dot & DOT_GRID_MASK) == 1)
                                            {
                                                pat[selPatt].trk[selTrack].step[step].dot &= ~DOT_GRID_MASK;
                                            }
                                        }
                                    }
                                }

                                if(seq.playIng == false)
                                {
                                    seq.playSynth(gridKey[key].track, false);   // la nota sonó en el track de la pulsación
                                    writeTrigg();
                                }
                            }
                            else // if(state == true)
                            {
                                followPlayhead = false;
                                // ojo, con esto si hay microGrid la nota sonará aunque el step este off
                                if(seq.playIng == false /* && pat[selPatt].trk[selTrack].step[selStep].dot != 0 */)
                                {
                                    seq.note[selTrack] = quantize(pat[selPatt].trk[selTrack].step[selStep].note, projectScale[chan[selTrack].followProjectScale]);
                                    seq.velocity[selTrack] = pat[selPatt].trk[selTrack].step[selStep].vel;
                                    applyModLanes(selPatt, selTrack, selStep);
                                    seq.playSynth(selTrack, true);
                                    writeTrigg();
                                    // creo q esto podria quitarse...
                                    restoreLaneParams(/* selPatt, */ selTrack);
                                }
                            }
                            
                        }
                        else 
                        {
                            followPlayhead = false;
                            stepSelect(gridStep, state, buttonRef[BUTT_SELECT]);
                        }
                        
                        break;
                   
                    case TRACK_MENU: // ...REPEATS_NOTE_OFFSET:
                        if(state == true) 
                        {
                            selectTrack(buttonId - BUTT_GRID_1);
                            apply2All = true;
                        }
                        else
                        {
                            apply2All = false;
                        }

                        if(seq.liveRecord != LIVE_RECORD_OFF)
                        {
                            seq.record(buttonId - BUTT_GRID_1, state);
                        }
                        break;
                    case MUTE_MENU:
                        if(synchMutes == false || seq.playIng == false || buttonRef[BUTT_MUTE] == true)
                        {
                            if(state == true || buttonTimer[buttonId] > LONG_PRESS) // <- esto es para poder tener mutes temporales!
                            {
                                seq.toggleMute(buttonId - BUTT_GRID_1);
                                // un cambio inmediato (MUTE pulsado) cumple el pendiente de la pista: si no, seguiría
                                // parpadeando y al acabar el patrón del master volvería a cambiar
                                bitClear(updateMutes, buttonId - BUTT_GRID_1);
                            }
                        }
                        else if(state == true)
                        {
                            bitSwap(updateMutes, buttonId - BUTT_GRID_1);
                        }

                        break;
                    case SOLO_MENU:
                        if(state == true || buttonTimer[buttonId] > LONG_PRESS) // <- esto es para poder haver mutes temporales!
                        {
                            seq.toggleSolo(buttonId - BUTT_GRID_1);
                            selectTrack(buttonId - BUTT_GRID_1);
                        }
                        break;
                    case TRACK_MONITOR:
                        if(state == true || buttonTimer[buttonId] > LONG_PRESS)
                        {
                            selectTrack(buttonId - BUTT_GRID_1);
                            mainEdit(0, rawAmount, amount, TRACK_MONITOR);
                        }
                        break;
                    case FILL_MENU:
                        // al pulsar se selecciona el track (desde el master se sale bien de él: menú y controller)
                        if(state == true)
                        {
                            if(masterSelect == true) selectTrack(key);
                            else selTrack = key;
                        }
                        seq.fill[key] = state;
                        updateRawMute(key); // IS_RAW en mute: con fill suena
                        // aplicar forceRoll según fillType preseleccionado
                        seq.forceRoll[key] = (state == true && seq.fillType > 0);
                        break;
                    case MICRO_GRID:
                    MASTER_TRACK_BREAK
                        {
                            // mapeo: botones 0,1,2 y 4,5,6 → micro grid 0-5 (salta botón 3)
                            int btn = buttonId - BUTT_GRID_1;
                            int microIndex = (btn < 3) ? btn : (btn == 3) ? -1 : btn - 1;
                            if(microIndex >= 0 && microIndex < 6 && state == true)
                            {
                                backupSystem.autoBackupTrack(selTrack, selPatt);
                                bitSwap(pat[selPatt].trk[selTrack].step[selStep].dot, microIndex);
                                const uint8_t dotModel = pat[selPatt].trk[selTrack].step[selStep].dot & DOT_GRID_MASK;
                                const bool stepOnBitModel = dotModel != 0;
                                bitWrite(pat[selPatt].trk[selTrack].step[selStep].nChance, STEP_ON_BIT, stepOnBitModel);
                                for(int s = 0; s < MAX_STEPS; s++)
                                {
                                    if(bitRead(selectedSteps, s) == true) //  || s == selStep)
                                    {
                                        pat[selPatt].trk[selTrack].step[s].dot = (pat[selPatt].trk[selTrack].step[s].dot & ~DOT_GRID_MASK) | dotModel;
                                        bitWrite(pat[selPatt].trk[selTrack].step[s].nChance, STEP_ON_BIT, stepOnBitModel);
                                    }
                                }
                            }
                        }
                        break;
                    case CLOCK_DIV:
                    
                        if(state == true)
                        {
                            if(masterSelect == false)
                            {
                                backupSystem.autoBackupTrack(selTrack, selPatt);
                                pat[selPatt].trk[selTrack].div = buttonId - BUTT_GRID_1 + (selBank * 16);
                            }
                            else 
                            {
                                backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
                                pat[selPatt].master.div = buttonId - BUTT_GRID_1 + (selBank * 16);
                            }
                        }
                        break;
                    case SIZE:
                        if(state == true)
                        {
                            if(masterSelect == false)
                            {
                                backupSystem.autoBackupTrack(selTrack, selPatt);
                                pat[selPatt].trk[selTrack].size = buttonId - BUTT_GRID_1 + (selBank * 16);
                            }
                            else
                            {
                                backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
                                pat[selPatt].master.size = buttonId - BUTT_GRID_1 + (selBank * 16);
                            }
                        }
                        break;
                    case SCENE_MENU ...COPY_TRACK_TO_ALL_SCENES:
                        if(state == true)
                        {
                            setScene(buttonId - BUTT_GRID_1);
                        }
                        break;
                    case SHUFFLED_TRACKS:
                        if(state == true)
                        {
                            // poner aqui backup de project
                            bitSwap(prj.swingTracks, buttonId - BUTT_GRID_1);
                            seq.updateShuffledTracks();
                        }
                        break;
                    case CHORDS_TRACK:
                        stepSelect(gridStep, state, buttonRef[BUTT_SELECT]);
                        if(state == false && buttonTimer[buttonId] < LONG_PRESS && buttonRef[BUTT_SELECT] == false
                            // Y EN LOS OTROS MODOS DE CHORD TRACK NO PUEDO DESACTIVAR STEPS?
                            && prj.chordSystem == CHORD_TRACK_DEF)
                        {
                            bitSwap(pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[selStep], STEP_ON_BIT);
                                                            
                            if(bitRead(pat[seq.actPatt[MASTER_TRACK]].master.chordTrack[selStep], STEP_ON_BIT) == true) // &&
                            {
                                if(pat[seq.actPatt[MASTER_TRACK]].master.size < selStep)
                                {
                                    pat[seq.actPatt[MASTER_TRACK]].master.size = (((selStep / 16) + 1) * 16) - 1;
                                }
                            }
                        }
                        break;
                    case TRIPLETS:
                        if(state == true)
                        {
                            backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, seq.actPatt[MASTER_TRACK], selPart);
                            const uint8_t section = (buttonId - BUTT_GRID_1 + (selBank * 16)) / 4;
                            bitSwap(pat[selPatt].master.triplets, section);
                        }
                        break;
                }
                else if(state == true) // shift == true!
                switch(buttonId)
                {
                    case BUTT_GRID_1:
                        selLayer = PROB_LAYER;
                        if(selMenu == VELOCITY || selMenu == VEL_RANGE)
                            setMenu(VEL_PROB);
                        else if(selMenu == LENGTH || selMenu == LENGTH_RANGE)
                            setMenu(LENGTH_PROB);
                        else
                            setMenu(NOTE_PROB);
                        break;
                    case BUTT_GRID_2:
                        selLayer = RANGE_LAYER;
                        if(selMenu == VELOCITY || selMenu == VEL_PROB)
                            setMenu(VEL_RANGE);
                        else if(selMenu == LENGTH || selMenu == LENGTH_PROB)
                            setMenu(LENGTH_RANGE);
                        else
                            setMenu(NOTE_RANGE);
                        break;
                    case BUTT_GRID_3:
                        setMenu(REPEATS_MENU);
                        break;
                    case BUTT_GRID_4:
                        setMenu(CLOCK_DIV);
                        selParam = CLOCK_DIV_PARAM;
                        break;
                    case BUTT_GRID_5:
                        setMenu(TRIPLETS, true);
                        break;
                    case BUTT_GRID_6:
                        setMenu(SLIDE_CHANCE);
                        break;
                    case BUTT_GRID_7:
                        setMenu(ROLL_CHANCE);
                        break;
                    case BUTT_GRID_8:
                        setMenu(MICRO_GRID, true);
                        break;
                    case BUTT_GRID_9:
                        seq.forceTriplet = !seq.forceTriplet;
                        break;
                    case BUTT_GRID_10:
                        setMenu(FREEZE_TRACK);
                        askFreeze();
                        break;
                    case BUTT_GRID_11:
                        duplicate();
                        break;
                    case BUTT_GRID_12:
                        fillPattern();
                        break;
                    case BUTT_GRID_13:
                        if(seq.multiPattern == true) 
                        {
                            printMsg("Parts won't apply with multi-pattern", false);
                        }
                        else setMenu(PART_SELECT_MENU_NO_EDIT); // en realidad part select es part edit xD
                        break;
                    case BUTT_GRID_14:
                        if(seq.multiPattern == true) 
                        {
                            delay(1);
                            printMsg("Parts won't apply with multi-pattern", false);
                        }
                        else setMenu(PART_SELECT_MENU, true);
                        break;
                    case BUTT_GRID_15:
                        legato();
                        setMenu(LENGTH);
                        // printMsg("Legato applied", false);
                        break;
                    case BUTT_GRID_16:
                        selectTrack(MASTER_TRACK);
                        setMenu(CHORDS_TRACK, true);
                        selMenuControllerOld = selMenuController;
                        selMenuController = selMenu;
                        break;
                }
                break;
            }
            case ENC_NOTE: // 1er encoder del controller
                if(isEncoder == true)
                {
                    if(buttonRef[BUTT_SHIFT] == false)
                    {
                        if(selMenuController != CHORDS_TRACK)
                        switch(selLayer)
                        {
                            case VAL_LAYER:
                                mainEdit(0, rawAmount, amount, NOTE);
                                setMenu(NOTE);
                                selControlParam = NOTE_PARAM;
                                break;
                            case PROB_LAYER:
                                mainEdit(0, rawAmount, amount, NOTE_PROB);
                                setMenu(NOTE_PROB);
                                selControlParam = NOTE_PARAM;
                                break;
                            case RANGE_LAYER:
                                mainEdit(0, rawAmount, amount, NOTE_RANGE);
                                setMenu(NOTE_RANGE);
                                selControlParam = NOTE_PARAM;
                                break;
                        }
                        // CHORDS_TRACK deshabilitado en controller encoders
                    }
                    else // euclidean number
                    {
                        mainEdit(0, rawAmount, amount, EUCLIDEAN);
                        setMenu(EUCLIDEAN);
                        selParam = EUCL_NUM_PARAM;
                    }
                }
                else if(state == true) // encoder click:
                {
                    if(buttonRef[BUTT_SHIFT] == false)
                    {
                        if(selMenuController != CHORDS_TRACK)
                        {
                            switch(selLayer)
                            {
                                case VAL_LAYER:
                                setMenu(NOTE);
                                break;
                                case PROB_LAYER:
                                setMenu(NOTE_PROB);
                                break;
                                case RANGE_LAYER:
                                setMenu(NOTE_RANGE);
                                break;
                            }
                            selControlParam = NOTE_PARAM;

                        }
                        // CHORDS_TRACK deshabilitado en controller encoders
                    }
                    else
                    {
                        setMenu(EUCLIDEAN);
                        selParam = EUCL_NUM_PARAM;
                    }
                }
                break;
            case ENC_LENGTH: // 2º encoder del controller
                if(isEncoder == true)
                {
                    if(buttonRef[BUTT_SHIFT] == false)
                    {
                        if(selMenuController != CHORDS_TRACK)
                        switch(selLayer)
                        {
                            case VAL_LAYER:
                                mainEdit(0, rawAmount, amount, VELOCITY);
                                setMenu(VELOCITY);
                                break;
                            case PROB_LAYER:
                                mainEdit(0, rawAmount, amount, VEL_PROB);
                                setMenu(VEL_PROB);
                                break;
                            case RANGE_LAYER:
                                mainEdit(0, rawAmount, amount, VEL_RANGE);
                                setMenu(VEL_RANGE);
                                break;
                        }
                        // CHORDS_TRACK deshabilitado en controller encoders
                    }
                    else // EUCLIDEAN NUMBER
                    {
                        mainEdit(0, rawAmount, amount, ROTATION);
                        setMenu(ROTATION);
                        //===//
                    }
                }
                else if(state == true) // enc. click
                {
                    if(buttonRef[BUTT_SHIFT] == false)
                    {
                        switch(selLayer)
                        {
                            case VAL_LAYER:
                                setMenu(VELOCITY);
                                break;
                            case PROB_LAYER:
                                setMenu(VEL_PROB);
                                break;
                            case RANGE_LAYER:
                                setMenu(VEL_RANGE);
                                break;
                        }
                        
                    }
                    else
                    {
                        selParam = EUCL_ROT_PARAM; // esto podríamos incluirlo en setMenu...
                        setMenu(ROTATION); 
                        
                    }
                }
                break;
            case ENC_VELOCITY: // 3er encoder del controller
                if(isEncoder == true)
                {
                    if(buttonRef[BUTT_SHIFT] == false)
                    {
                        if(selMenuController != CHORDS_TRACK)
                        switch(selLayer)
                        {
                            case VAL_LAYER:
                                mainEdit(0, rawAmount, amount, LENGTH);
                                setMenu(LENGTH);
                                break;
                            case PROB_LAYER:
                                mainEdit(0, rawAmount, amount, LENGTH_PROB);
                                setMenu(LENGTH_PROB);
                                break;
                            case RANGE_LAYER:
                                mainEdit(0, rawAmount, amount, LENGTH_RANGE);
                                setMenu(LENGTH_RANGE);
                                break;
                        }
                        // CHORDS_TRACK deshabilitado en controller encoders
                    }
                    else
                    {
                        mainEdit(0, rawAmount, amount, SIZE);
                        setMenu(SIZE);
                    }
                }
                else if (state == true) // encoder click
                {
                    if(buttonRef[BUTT_SHIFT] == false)
                    {
                        if(selMenuController != CHORDS_TRACK)
                        switch(selLayer)
                        {
                            case VAL_LAYER:
                                setMenu(LENGTH);
                                break;
                            case PROB_LAYER:
                                setMenu(LENGTH_PROB);
                                break;
                            case RANGE_LAYER:
                                setMenu(LENGTH_RANGE);
                                break;
                        }
                        // CHORDS_TRACK deshabilitado en controller encoders
                    }
                    else // shift
                    {
                        selParam = SIZE_PARAM;
                        setMenu(SIZE);
                    }
                }
                break;
            case ENC_CHANCE:
                if(isEncoder == true)
                {
                    if(!buttonRef[BUTT_SHIFT])
                    switch(selMenuController)
                    {
                        // CHORDS_TRACK deshabilitado en controller encoders
                        case STEP_ON:
                        case TRACK_MENU:
                            mainEdit(0, rawAmount, amount, STEP_CHANCE);
                            setMenu(STEP_CHANCE);
                            break;
                        case SLIDE_ON:
                            mainEdit(0, rawAmount, amount, SLIDE_CHANCE);
                            setMenu(SLIDE_CHANCE);
                            break;
                        case ROLL_ON:
                            mainEdit(0, rawAmount, amount, ROLL_CHANCE);
                            setMenu(ROLL_CHANCE);
                            break;
                    }
                    else
                    {
                        mainEdit(0, rawAmount, amount, PLAY_MODE);
                        setMenu(PLAY_MODE);
                    }
                }
                else if(state == true) // encoder click:
                {
                    if(buttonRef[BUTT_SHIFT] == false)
                    switch(selMenuController)
                    {
                        // CHORDS_TRACK deshabilitado en controller encoders
                        
                        case SLIDE_ON:
                            setMenu(SLIDE_CHANCE);
                            break;
                        case ROLL_ON:
                            setMenu(ROLL_CHANCE);
                            break;
                        case STEP_ON:
                        case TRACK_MENU:
                        default:
                            setMenu(STEP_CHANCE);
                            break;
                    }
                    else
                    {
                        setMenu(PLAY_MODE);
                        selParam = PLAY_MODE_PARAM;
                    }
                }
                break;
            case BUTT_TRACK_SELECT: // no afecta al menu principal
                if(state == true)
                {
                    if(buttonRef[BUTT_SHIFT] == true)
                    {
                        setMenu(TRACK_MONITOR);
                        selMenuController = TRACK_MONITOR;
                    }
                    else
                    {
                        // TRACK estando ya en TRACK desarma la grabación
                        if(seq.liveRecord == LIVE_RECORD_ARM && selMenuController == TRACK_MENU)
                        seq.liveRecord = LIVE_RECORD_OFF;
                        if(heldModeButton(buttonId) == DUMB_MENU) selMenuControllerOld = selMenuController;   // solo el primero
                        selMenuController = TRACK_MENU;
                    }
                }
                else if(buttonTimer[BUTT_TRACK_SELECT] > LONG_PRESS)
                // en release volvemos al menu anterior con long press
                // como este solo cambia el controller no usamos setMenu:
                { const uint8_t m = heldModeButton(buttonId); selMenuController = (m != DUMB_MENU) ? m : selMenuControllerOld; }
                
                break;
            case BUTT_PATTERN:
                if(state == true)
                {
                    if(buttonRef[BUTT_SHIFT]) 
                    {
                        seq.multiPattern = !seq.multiPattern;
                        if(seq.multiPattern == false)
                        {
                            for(int i = 0; i < MAX_TRACKS; i++)
                            {
                                if(seq.actPatt[i] != seq.actPatt[MASTER_TRACK])
                                {
                                    seq.forcePattSync = true;
                                    break;
                                }
                            }
                        }
                    }
                    if(selMenuController != PATTERN_SELECT_MENU)
                    {
                        if(heldModeButton(buttonId) == DUMB_MENU) selMenuControllerOld = selMenuController;   // solo el primero
                        selMenuController = PATTERN_SELECT_MENU;
                    }
                    else setMenu(PATTERN_SELECT_MENU);

                    if(seq.liveRecord == LIVE_RECORD_ARM) seq.liveRecord = LIVE_RECORD_OFF;
                }
                else if(buttonTimer[BUTT_PATTERN] > LONG_PRESS) 
                {
                    // en release volvemos al menu anterior con long press
                    { const uint8_t m = heldModeButton(buttonId); selMenuController = (m != DUMB_MENU) ? m : selMenuControllerOld; }
                } // el core solo cambia al menu en release si es short
                break;
            case BUTT_STEP:
                if(state == true)
                {
                    selLayer = VAL_LAYER;
                    // el modo "steps" de la pista: en el master es CHORDS TRACK
                    const uint8_t stepMode = masterSelect ? CHORDS_TRACK : STEP_ON;
                    if(buttonRef[BUTT_SHIFT] == true)
                    {
                        setMenu(STEP_ON);
                        if(masterSelect == true) selMenuController = stepMode;
                    }
                    else if(seq.liveRecord > LIVE_RECORD_OFF)
                    {
                        if(selMenuController != ISO_MODE)
                        {
                            if(heldModeButton(buttonId) == DUMB_MENU) selMenuControllerOld = selMenuController;   // solo el primero
                            selMenuController = ISO_MODE;
                        }
                        else
                        {
                            selMenuController = stepMode;
                            seq.liveRecord = LIVE_RECORD_OFF;
                        }
                    }
                    else if(selMenuController != stepMode)
                    {
                        if(heldModeButton(buttonId) == DUMB_MENU) selMenuControllerOld = selMenuController;   // solo el primero
                        selMenuController = stepMode;
                    }
                    else
                    {
                        // segundo toque: el editor en el core
                        if(masterSelect == false) setMenu(STEP_MENU_JON);
                        else setMenu(CHORDS_TRACK, true);
                    }
                }
                else if(buttonTimer[BUTT_STEP] > LONG_PRESS)
                {
                    { const uint8_t m = heldModeButton(buttonId); selMenuController = (m != DUMB_MENU) ? m : selMenuControllerOld; }
                }
                
                break;
            case BUTT_FILL: // fill
                // FILL + REC (en cualquier orden): fill desde el teclado isomórfico. Soltar FILL no lo quita.
                // Si ya se estaba en ISO, el REC de la combinación lo acaba de desarmar: se vuelve a armar
                if(state == true && buttonRef[BUTT_REC] == true)
                {
                    seq.fillIso = true;
                    if(seq.liveRecord == LIVE_RECORD_OFF) seq.liveRecord = buttonRef[BUTT_SHIFT] ? LIVE_RECORD_ON : LIVE_RECORD_ARM;
                    selMenuController = ISO_MODE;
                    break;
                }
                if(state == false && seq.fillIso == true && seq.liveRecord != LIVE_RECORD_OFF) break;
                if(state == true)
                {
                    #ifdef CAPTURE_BITMAP
                    // capturar pantalla:
                    if(buttonRef[BUTT_SHIFT] == true)
                    {
                        takeScreenshot();
                    }
                    #endif
                    if(heldModeButton(buttonId) == DUMB_MENU) selMenuControllerOld = selMenuController;   // solo el primero
                    selMenuController = FILL_MENU;
                }
                else if(buttonTimer[BUTT_FILL] > LONG_PRESS)
                    { const uint8_t m = heldModeButton(buttonId); selMenuController = (m != DUMB_MENU) ? m : selMenuControllerOld; }

                if(seq.liveRecord == LIVE_RECORD_ARM) seq.liveRecord = LIVE_RECORD_OFF;
                break;
            case BUTT_REC:
                if(state == true)
                {
                    // en fill desde el teclado, REC (con o sin SHIFT) solo quita el fill: sigue el teclado, en ARM u ON
                    if(seq.fillIso && seq.liveRecord != LIVE_RECORD_OFF && buttonRef[BUTT_FILL] == false)
                    {
                        seq.fillIso = false;
                        selMenuController = ISO_MODE;
                    }
                    else
                    {
                    seq.fillIso = buttonRef[BUTT_FILL]; // con FILL pulsado: fill desde el teclado (ver BUTT_FILL)
                    if(buttonRef[BUTT_SHIFT] == true)
                    {
                        if(seq.liveRecord != LIVE_RECORD_ON)
                        {
                            seq.liveRecord = LIVE_RECORD_ON;
                            selMenuController = ISO_MODE;
                        }
                        else
                        {
                            seq.liveRecord = LIVE_RECORD_OFF;
                            // el STEP_ON del master es CHORDS TRACK
                            if(selMenuController == ISO_MODE) selMenuController = masterSelect ? CHORDS_TRACK : STEP_ON;
                        }
                    }
                    else
                    {
                        if(seq.liveRecord != LIVE_RECORD_ARM)
                        {
                            seq.liveRecord = LIVE_RECORD_ARM;
                            selMenuController = ISO_MODE;
                        }
                        else
                        {
                            seq.liveRecord = LIVE_RECORD_OFF;
                            if(selMenuController == ISO_MODE) selMenuController = masterSelect ? CHORDS_TRACK : STEP_ON;
                        }
                    }
                    }
                }
                else if(buttonTimer[buttonId] > LONG_PRESS)
                {
                    if(seq.liveRecord == LIVE_RECORD_ARM && seq.fillIso == false)
                        seq.liveRecord = LIVE_RECORD_OFF;

                }
                seq.lastGate_ = false;
                
                if((chan[selTrack].monitor & 1) == false)
                {
                    if(seq.liveRecord != LIVE_RECORD_OFF && chan[selTrack].trackInput >= SOURCE_LFO_1)
                    {
                        trackSource[selTrack] = chan[selTrack].trackInput;
                    }
                    else
                    {
                        trackSource[selTrack] = selTrack;
                    }
                }
                break;
            case BUTT_MUTE:
                
                if(state == true)
                {
                    if(heldModeButton(buttonId) == DUMB_MENU) selMenuControllerOld = selMenuController;   // solo el primero
                    if(buttonRef[BUTT_SHIFT] == false)
                        selMenuController = MUTE_MENU;
                    else
                        selMenuController = SOLO_MENU;

                    if(seq.liveRecord == LIVE_RECORD_ARM) seq.liveRecord = LIVE_RECORD_OFF;
                }
                else if(buttonTimer[BUTT_MUTE] > LONG_PRESS)
                    { const uint8_t m = heldModeButton(buttonId); selMenuController = (m != DUMB_MENU) ? m : selMenuControllerOld; }
                 
                break;
            case BUTT_SELECT: 
                if(state == true)
                {
                    if(buttonRef[BUTT_SHIFT] == true) 
                    {
                        selectedSteps = 0;
                        keyStepRef = 0;
                        selectTrack(selTrack);
                        apply2All = false;
                    }
                    else if(selMenuController == TRACK_MENU)
                    {
                        apply2AllTracks = ((selectedTracks & (selectedTracks - 1)) == 0);
                    } 
                    else apply2All = (selectedSteps == 0);
                }
                else 
                {
                    apply2All = false;
                    apply2AllTracks = false;
                }
                break;
            
            case BUTT_SHIFT:
                break;
            case HELLO_WORLD:
                writeControllerLed(LED_BRIGHTNESS, ledBright);
                printMsg("Control connected", false);
                #ifdef ARK_DEBUG
                Serial.println("control conected OK");
                #endif
                break;

            case ENTER_AUTO_CALIBRATION:
                universalTester();
                break;
        }
    
        if(buttonRef[BUTT_SHIFT] == true && isEncoder == false 
            && buttonId != BUTT_GRID_11 && buttonId != BUTT_GRID_12 && buttonId != BUTT_BANK_C && buttonId != BUTT_BANK_A)
        {
            if(state == true)
            shiftMsg(buttonId);
            // esto es necesario:
            else displayNeedsUpdate = false;
        }
        else if((messageOn == FAST_MESSAGE || messageOn == NORMAL_MESSAGE) && isEncoder == false && state == false)
        {
            displayNeedsUpdate = false;
        }
      
    
    }
    //============YES==============//
    else if((buttonId == ENC_VALUE || buttonId == ENC_CORE_4) && isEncoder == false) // los dos de la derecha
    {
        const bool wasAsking = (messageOn == YES_NO_MESSAGE);
        flashDialogButton(true);


        if(messageOn == BACKUP_MESSAGE)
        {
            if(backupSystem.restoreLastBackup())
            {
                printMsg("Undone!", false);
                return;
            }    
        } 
        else switch(selMenu) // yes no mesg?
        {
            case MOD_LANE_CLEAR:
            {
                // bit de trkScnLaned con parTrkScn (31 = sin trkScn: repeats, etc.)
                const uint8_t param = laneFlags[selTrack][selLane].param;
                if(param <= LFO_RESET_PARAM && parTrkScn[param] != 31)
                    bitClear(trkScnLaned[selTrack], parTrkScn[param]);
            }
                initLane(selLane, selPatt, selTrack);
                fillSingleFlag(selPatt, selTrack, selLane);
                printMsg("Plock lane cleared", false);
                return;

                break;
            case MOD_LANE_CLEAR_THIS_PATT:
                for(int i = 0; i < MAX_MOD_LANES; i++)
                {
                    const uint8_t param = laneFlags[selTrack][i].param;
                    if(param <= LFO_RESET_PARAM && parTrkScn[param] != 31)
                        bitClear(trkScnLaned[selTrack], parTrkScn[param]);
                }
                // los lanes HIGH_RES (CV grabada del CV Recorder) no son plocks: se mantienen
                for(int lane = 0; lane < MAX_MOD_LANES; lane++)
                {
                    if(pat[selPatt].trk[selTrack].laneMode[lane] != HIGH_RES_LANE)
                        initLane(lane, selPatt, selTrack);
                }
                fillFlags(selPatt, selTrack);
                printMsg("All plock lanes cleared", false);
                return;

                break;
            case COPY_TO_ALL_SCENES:
                copyToAllScenes();
                break;
            case COPY_TRACK_TO_ALL_SCENES:
                copyTrackToAllScenes();
                break;
            case CLEAR_PROJECT:
                destroyer();
                initSeqData();
                lastProject = 0;
                sprintf(prj.name, "PROJECT %d", findNextEmptyProject());
                break;
            case FREEZE_TRACK:
                freeze();
                break;
            case CV_OUT_CALIBRATION:
                initSeqData();
                prepareCalOut();
                break;
            case LOAD_PROJECT:
                {
                    if(loadProject(uiSelect + 1))
                    {
                        printMsg("Project loaded", false);
                        return;
                    }
                    else
                    {
                        initSeqData();
                        lastProject = 0;
                        sprintf(prj.name, "PROJECT %d", findNextEmptyProject());
                        printMsg("Load error", false);
                        return;
                    }
                }
                break;
            case SAVE_PROJECT:
                if(uiSelect + 1 != lastProject)
                {
                    // editor de nombres
                    lastProject = uiSelect + 1;
                    setMenu(PROJECT_NAME, true);
                    // esto debe estar después porque makeItSpecial
                    // con save project pone el uiSelect en el hueco o algo...
                    uiSelect = 0;
                }
                else
                {
                    if(saveProject(uiSelect + 1))
                    {
                        printMsg("Project saved", false);
                        setMenu(PROJECT_MENU);
                        return;
                    }
                    else
                    {
                        printMsg("Save error", false);
                        return;
                    }
                }
                break;
            case PROJECT_NAME:
                if(lastProject == 0) lastProject = findNextEmptyProject();
                if(saveProject(lastProject))
                {
                    printMsg("Project saved", false);
                    setMenu(PROJECT_MENU);    
                    return;
                }
                else
                {
                    printMsg("Save error", false);
                    setMenu(PROJECT_MENU); 
                    return;
                }
                break;

            case LOAD_TEMPLATE:
                {
                    if(loadTemplate(uiSelect + 1))
                    {
                        printMsg("Template loaded", false);
                        setMenu(PROJECT_MENU);    
                        return;
                    }
                    else
                    {
                        printMsg("Load error", false);
                        return;
                    }
                } // (( else empty_slot!))
                break;
            case ERASE_PROJECT:
                if(deleteProject(uiSelect + 1))
                {
                    printMsg("Project deleted", false);
                    setMenu(PROJECT_MENU);    
                    return;
                }
                else
                {
                    printMsg("Delete error", false);
                    return;
                }
                break;
            case DUPLICATE_TRACK:
                duplicateTrack();
                break;
            case ROUTING_MATRIX:
                routingAnswer(true);
                if(routingAskedAgain()) return; // ha dejado otra pregunta en pantalla
                break;
            case MAKE_BACKUP:
                seq.stop();
                backupToUSB();
                break;
            case RESTORE_BACKUP:
                seq.stop();
                restoreFromUSB();
                break;
            case CV_IN_CALIBRATION_2:
            {
                // 0 V de cada entrada: media de todas las tomas del ADC durante 300 ms (cvAdcAverage suma las
                // tomas en bruto a cada bloque de audio y divide al final; una sola media de bloque tiene mucho ruido)
                int avg[6];
                cvAdcAverage(300, avg);
                for(int i = 0; i < 6; i++)
                {
                    cvInOffset[i] = avg[i] - 170000;
                    #ifdef ARK_DEBUG
                    Serial.print(cvInOffset[i]);
                    Serial.print(", ");
                    #endif
                }
                #ifdef ARK_DEBUG
                Serial.println();
                #endif
            }
                break;
            case AUTOTEST_MENU:
                autoTest();
                break;
            case ADD_SAMPLES_USB:
                addFromUSB();
                break;
            case IMPORT_SAMPLES:
                accessUsbStorage();
                break;
            case UPDATE_SAMPLES:
                updateSamples();
                break;
            case WAVETABLE_LOAD:   // "Load before leave?": se queda la tabla que suena y sale a donde iba
            {
                const uint16_t to = wt::menuAnswer(true);
                if(to != wt::NO_LEAVE) setMenu(to & 0xFF, to >> 8);
                break;
            }
        }

        // Si la acción ha dejado un aviso con su resultado (error, completado...), se queda en
        // pantalla su tiempo: lo retira el bucle principal
        if(wasAsking && (messageOn == NORMAL_MESSAGE || messageOn == FAST_MESSAGE))
        {
            displayNeedsUpdate = false;
            return;
        }

        messageOn = NO_MESSAGE;
        displayNeedsUpdate = true;
    }
    //============NO==============//
    else if((buttonId == ENC_SELECT || buttonId == ENC_CORE_3) && isEncoder == false) // los dos de la izquierda
    {
        flashDialogButton(false);

        if(messageOn == YES_NO_MESSAGE)
        switch(selMenu)
        {
            case PROJECT_NAME:
                setMenu(PROJECT_MENU);
                break;
            case WAVETABLE_LOAD:   // "Load before leave?": vuelve a la tabla elegida y sale a donde iba
            {
                const uint16_t to = wt::menuAnswer(false);
                if(to != wt::NO_LEAVE) setMenu(to & 0xFF, to >> 8);
                break;
            }
            case ROUTING_MATRIX:
                routingAnswer(false);
                if(routingAskedAgain()) return; // ha dejado otra pregunta en pantalla
                break;
        }
        messageOn = NO_MESSAGE;
        displayNeedsUpdate = true;
    }
}

// Umbrales de aceleración (ms entre pasos). Más bajo = más difícil acelerar.
#define ENC_ACCEL_FAST   20   // giro muy decidido  -> x8
#define ENC_ACCEL_MED    40   // rápido             -> x4
#define ENC_ACCEL_SLOW   70   // medio              -> x2
// > ENC_ACCEL_SLOW ms  -> x1 (movimiento suave, sin aceleración)

void readEncoder() 
{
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
#ifdef ARK_DEBUG
            // Serial.print("encoder :");
            // Serial.println(encoderCount[i] - lastEncoderCount[i]);
#endif
            // Calcular aceleración basada en tiempo entre eventos
            uint32_t elapsed = encoderTimer[i];
            encoderTimer[i] = 0;

            int8_t accel = 1;
            if(elapsed < ENC_ACCEL_FAST)      accel = 8;
            else if(elapsed < ENC_ACCEL_MED)  accel = 4;
            else if(elapsed < ENC_ACCEL_SLOW) accel = 2;
            if(encoderCount[i] > lastEncoderCount[i])
            {
                processUI(ENC_SELECT - i, -accel, true);
                lastEncoderCount[i] += 4;
            }
            else if(encoderCount[i] < lastEncoderCount[i])
            {
                processUI(ENC_SELECT - i, accel, true);
                lastEncoderCount[i] -= 4;
            }
        }
    }
}

void readController()
{
    bool process = false;
    serialMsg serData_;
    // esta función lee el serial del controller, 
    // si el mensaje es válido lo procesa 
    // los push buttons vienen debounceados del core (a 15 en vez de 30 para mejor respuesta)
    if(controlConnect == CONTROL_SERIAL_OK || controlConnect == CONTROL_SERIAL_UNIVERSAL_TESTER_USB)
    {
        if ((unsigned int)Serial8.available() >= sizeof(serialMsg)) 
        {
            Serial8.readBytes((byte*)&serData_, sizeof(serData_));
            process = true;
        }
        // control en Serial8 + universal tester en USB: si no hay nada del control miramos el USB
        // (sin cambiar controlConnect, el control sigue en Serial8)
        else if(controlConnect == CONTROL_SERIAL_UNIVERSAL_TESTER_USB
            && (unsigned int)userial.available() >= sizeof(serialMsg))
        {
            userial.readBytes((byte*)&serData_, sizeof(serData_));
            process = true;
        }
    }
    // comento esto por el tester!
    else // if(controlConnect == CONTROL_USB_OK)
    {
        if ((unsigned int)userial.available() >= sizeof(serialMsg)) 
        {
            userial.readBytes((byte*)&serData_, sizeof(serData_));
            process = true;
            controlConnect = CONTROL_USB_OK;
        }
    }

    #ifdef TEST_SYSEX
    // eventos del controller simulados desde el test, por el mismo camino
    if(process == false && tsx::popCtrl(serData_)) process = true;
    #endif

    if(process == true)
    {
        int8_t chk = serData_.type + serData_.val;
        if(serData_.check == chk)
        {
            // solo procesamos los release del grid:
            if(serData_.val != BUTT_RELEASE || (
                    serData_.type < ENC_NOTE
                    && serData_.type != BUTT_SHIFT 
                )) 
            {
                // const bool isEncoder_ = (serData_.val == ENC_MINUS || serData_.val == ENC_PLUS);
                if(serData_.val == ENC_MINUS || serData_.val == ENC_PLUS)
                {
                    // Calcular aceleración basada en tiempo entre eventos
                    uint32_t elapsed = encoderTimer[7 + serData_.type - ENC_CHANCE];
                    encoderTimer[7 + serData_.type - ENC_CHANCE] = 0;

                    int8_t accel = 1;
                    if(elapsed < ENC_ACCEL_FAST)      accel = 8;
                    else if(elapsed < ENC_ACCEL_MED)  accel = 4;
                    else if(elapsed < ENC_ACCEL_SLOW) accel = 2;
                    if(serData_.val == ENC_MINUS) accel *= -1;
                    processUI(serData_.type, accel, true);
                }
                else
                {
                    const bool state_ = (serData_.val == BUTT_PRESS
                        );
                    // importante el timer para el PRESS solamente
                    // ya que el botton viene debounceado del controler
                    // y usamos el release para el estado del step etc...
                    if(
                        state_ == true) buttonTimer[serData_.type] = 0;
                    processUI(serData_.type, state_, false);
                }
            }

            if(serData_.val == BUTT_PRESS) {
                buttonRef[serData_.type] = true;
            }
            else if(serData_.val == BUTT_RELEASE) {
                buttonRef[serData_.type] = false;
            }

#ifdef ARK_DEBUG
            Serial.print("serData_.type:");
            Serial.print(serData_.type);
            Serial.print(",   serData_.val:");
            Serial.println(serData_.val);
#endif
        controlNeedsUpdate = true;
        }
        else  
        {
            #ifdef ARK_DEBUG
            Serial.print("serData_.type:");
            Serial.print(serData_.type);
            Serial.print(",   serData_.val:");
            Serial.print(serData_.val);
            Serial.print(",   serData_.check:");
            Serial.println(serData_.check);
            #endif

            printMsg("Control read error", false);
        }
    }
}

void readCoreButt()
{
    digitalWriteFast(buttSH, HIGH);
    for(int i = 0; i < 16; i++)
    {
        digitalWrite(buttCLK, LOW); 
        bitWrite(coreButtons, i, digitalRead(buttQH)); 
        digitalWrite(buttCLK, HIGH);
    }
    digitalWriteFast(buttSH, LOW);
    #ifdef TEST_SYSEX
    tsx::applyCoreMask();   // botones pulsados desde el test mandan sobre los reales
    #endif
}

void readUserInputs()
{
    // CORE BUTTONS
    if(buttonTimer[buttonId] > DEBOUNCE_LIMIT) // solo leemos si ha pasado un ratico
    {
        const bool readState_ = bitRead(coreButtons, buttonId - BUTT_TEMPO);
        if(buttonRef[buttonId] != readState_)
        {
            buttonRef[buttonId] = readState_;
            buttonTimer[buttonId] = 0;
            // el grid pinta los plocks del encoder mientras está pulsado
            if(buttonId >= ENC_CORE_4 && buttonId <= ENC_SELECT) controlNeedsUpdate = true;
            // solo procesa si es pulsado
            if(readState_ == true || (buttonId == BUTT_PREV || buttonId == BUTT_NEXT))
            {
                processUI(buttonId, readState_);
            }
        }
    }

    // funcion para leer botones del core:
    buttonId ++;
    if(buttonId > MAX_BUTTONS) 
    {
        buttonId = BUTT_TEMPO;
        readCoreButt();
    }
    // core encoders:
    readEncoder();

    readCoreEnc();

    // controller:
    // procesará cambios (tanto press como release para el grid 4x4)
    readController();

    // las entradas CV no se leen aquí: las lee el hardware (cvAdcDma.h) y cvAdcUpdate() hace la media
    // una vez por bloque de audio, desde el loop

}

FLASHMEM
void freeze()
{
    backupSystem.addBackup(BACKUP_TRACK, selTrack, seq.actPatt[selTrack], selPart);
    seq.freezeTrack(selTrack);
    printMsg("Freeze completed", false);
}
#endif