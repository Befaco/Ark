#ifndef SEQ_DATA_PROCESS_H
#define SEQ_DATA_PROCESS_H 1
#include "seqData.h"

FLASHMEM
void initStepData(uint8_t p, uint8_t t, uint8_t s)
{
    pat[p].trk[t].step[s].dot = 0; 
    pat[p].trk[t].step[s].note = 60; 
    pat[p].trk[t].step[s].vel = 100;
    pat[p].trk[t].step[s].leng = 3;
    pat[p].trk[t].step[s].noteProb = 96; // 12 << 3
    pat[p].trk[t].step[s].velProb = 216; // 27 << 3
    pat[p].trk[t].step[s].lengProb = 24; // 3 << 3
    pat[p].trk[t].step[s].nChance = PROB_100;  // sequencer::CHANCE_YES;
    pat[p].trk[t].step[s].rChance = PROB_100;
    pat[p].trk[t].step[s].sChance = PROB_100;
    pat[p].trk[t].step[s].lanes[0] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[1] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[2] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[3] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[4] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[5] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[6] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[7] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[8] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[9] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[10] = USE_STORED_VALUE;
    pat[p].trk[t].step[s].lanes[11] = USE_STORED_VALUE;
}

// function to initialize the data of one track & one pattern
FLASHMEM
void initTrackData(uint8_t p, uint8_t t)
{
    pat[p].trk[t].size = 15; // 16 steps
    pat[p].trk[t].div = 0;
    pat[p].trk[t].playMode = PLAY_FORWARD;
    pat[p].trk[t].euclDens = 0;
    pat[p].trk[t].euclRot = 0;
    // midi delay:
    pat[p].trk[t].del.bypass = true;
    pat[p].trk[t].del.minMicroSteps = 6;
    pat[p].trk[t].del.repeats = 3;
    pat[p].trk[t].del.microSteps = 6;
    pat[p].trk[t].del.microStepOffset = 0;
    pat[p].trk[t].del.noteOffset = 0;
    pat[p].trk[t].del.velOffset = -10;
    // arp:
    pat[p].trk[t].arp.lfoMode = 0;
    pat[p].trk[t].arp.lfoToNote = 12;
    pat[p].trk[t].arp.lfoToVelocity = 0;
    pat[p].trk[t].arp.lfoToLength = 0;
    // lanes:
    pat[p].trk[t].paramId[0] = NO_PARAM;
    pat[p].trk[t].laneMode[0] = OFF_LANE;
    pat[p].trk[t].paramId[1] = NO_PARAM;
    pat[p].trk[t].laneMode[1] = OFF_LANE;
    pat[p].trk[t].paramId[2] = NO_PARAM;
    pat[p].trk[t].laneMode[2] = OFF_LANE;
    pat[p].trk[t].paramId[3] = NO_PARAM;
    pat[p].trk[t].laneMode[3] = OFF_LANE;
    pat[p].trk[t].paramId[4] = NO_PARAM;
    pat[p].trk[t].laneMode[4] = OFF_LANE;
    pat[p].trk[t].paramId[5] = NO_PARAM;
    pat[p].trk[t].laneMode[5] = OFF_LANE;
    pat[p].trk[t].paramId[6] = NO_PARAM;
    pat[p].trk[t].laneMode[6] = OFF_LANE;
    pat[p].trk[t].paramId[7] = NO_PARAM;
    pat[p].trk[t].laneMode[7] = OFF_LANE;
    pat[p].trk[t].paramId[8] = NO_PARAM;
    pat[p].trk[t].laneMode[8] = OFF_LANE;
    pat[p].trk[t].paramId[9] = NO_PARAM;
    pat[p].trk[t].laneMode[9] = OFF_LANE;
    pat[p].trk[t].paramId[10] = NO_PARAM;
    pat[p].trk[t].laneMode[10] = OFF_LANE;
    pat[p].trk[t].paramId[11] = NO_PARAM;
    pat[p].trk[t].laneMode[11] = OFF_LANE;

    // steps:
    for(int s = 0; s < MAX_STEPS; s++)
    {
        initStepData(p, t, s);
    }
    // el track queda vacío (clear de track, de patrón, proyecto nuevo); el 64 es el buffer de FREEZE
    if(p < MAX_PATTERNS) bitClear(pattContent[p], t);
}

// function to init the track config data:
FLASHMEM
void initChan(uint8_t t)
{
    chan[t].gain = 0;
    chan[t].trackInput = t + SOURCE_MIDI_1;
    chan[t].monitor = 0;
    chan[t].mixOut = 0;
    chan[t].midiChannel = t + 1;
    chan[t].trigOut = t + 1;
    chan[t].device = 0; // NO_DEVICE;
    chan[t].devFx = 0; // NO_DEVICE;
    chan[t].mod.contModControl = 0xF000; // mixer en CONT por defecto (bits 12-15); device y fx los pone deviceConstructor
    sprintf(chan[t].devPresetName, "NO DEVICE");
    // esto no es necesario porq se ponen los default...
    for(int s = 0; s < 16; s++)
    {
        memset(chan[t].scn->deviceParams, 0, sizeof(chan[t].scn[s].deviceParams));
        // mixer
        chan[t].scn[s].mixerVol = 80;
        chan[t].scn[s].mixerPan = 63;
        chan[t].scn[s].mixerFx2 = 0;
        chan[t].scn[s].mixerFx1 = 0;

        for(int p = 0; p < MAX_MOD_PARAMS; p++)
        {
            chan[t].mod.p[p].amount = 100;
            chan[t].mod.p[p].source = NO_MODSOURCE;
        }
    }
    // podemos aqui update del mixer params x si acaso
    updateScene(TRKSCN_MIX_VOL, t);
    updateScene(TRKSCN_MIX_PAN, t);
    updateScene(TRKSCN_MIX_FX1, t);
    updateScene(TRKSCN_MIX_FX2, t);
    // update end

    chan[t].deviceOut = 0;
    chan[t].slideTime = 15;
    chan[t].followProjectScale = 1; // MAIN_SCALE; 
    // lfo 
    chan[t].lfoFreq = 16 + (t * 3);
    chan[t].lfoWave = t % 6; //LfoWaveform::LFO_TRIANGLE;
    chan[t].lfoAmp = 63;
    chan[t].lfoOffset = 127;
    chan[t].lfoPhase = 0;
    chan[t].lfoRange = 0;
    chan[t].lfoReset = LFO_RESET_FREE;

    memset(chan[t].samples, 0, sizeof(chan[t].samples));
}

FLASHMEM void initMasterTrack(uint8_t p)
{
    pat[p].master.div = 0;
    pat[p].master.size = 15;
    pat[p].master.triplets = 0;
    pat[p].master.masterReset = MASTER_RESET_ONCE;
    memset(pat[p].master.chordTrack, 0, sizeof(pat[p].master.chordTrack));
    initMasterLanes(p);
}

// init pattern (all tracks)
FLASHMEM
void initPattData(uint8_t p)
{
    initMasterTrack(p);
            
    for(int t = 0; t < MAX_TRACKS; t++)
    {
        initTrackData(p, t);
    }
}

FLASHMEM
void initSeqData()
{
    prj.swingAmount = 0;
    prj.swingTracks = 0b1111111111111111;
    prj.key = 0;
    prj.scale = 0;
    prj.scale2 = 0;
    prj.chordSystem = 1; // CHORD_TRACK_DEF;

    prj.fxParams[REVERB_TIME_PARAM] = 105; // reverbTime
    prj.fxParams[REVERB_PREDELAY_PARAM] = 0; // reverbPredelay
    prj.fxParams[REVERB_LP_PARAM] = 20; // lowpass
    prj.fxParams[DELAY_TO_REVERB_PARAM] = 20; // lowpass
    prj.fxParams[DELAY_TIME_PARAM] = 3; // delayTime
    prj.fxParams[DELAY_FEEDBACK_PARAM] = 33; // delayFeedback;
    prj.fxParams[DELAY_LP_PARAM] = 107; // 
    prj.fxParams[DELAY_HP_PARAM] = 20; // 

    prj.clockInSelect = 3;
    prj.clockOutSelect = 3;
    clockInSettings = clockSettings[prj.clockInSelect];
    clockOutSettings = clockSettingsOut[prj.clockOutSelect];

    prj.masterMixerActive = MASTER_MIXER_ON;
    prj.compOn = true;
    prj.enableLimiter = true;
    prj.limiterGain = 100;
    // GLUE AGRESIVO (música electrónica)
    prj.compThreshold = 20; // - 4 dB // 60;  // -12 dB
    prj.compRatio = 40;      // 4:1
    prj.compAtack = 1;       // 2ms
    prj.compDecay = 12;      // 48ms

    prj.masterVol = 127;
    prj.revReturn = 127;
    prj.delReturn = 127;
    prj.delToRev = 0;

    prj.fv = 0b00001011;
    bitWrite(prj.fv, EUCL_MASK_BIT, euclDefaultMask); // euclidiano: el modo por defecto de GLOBAL CONFIG

    prj.muteMem = 0;

    memset(prj.trackOuts, 0, sizeof(prj.trackOuts));

    for(int t = 0; t < MAX_TRACKS; t++)
    {
        initChan(t);
    }

    for(int p = 0; p < MAX_PATTERNS; p++)
    {
        initPattData(p);
    }

    memset(part, 0, sizeof(part));
    resetExtra(); // EXTRA.DAT por defecto: los buses salen de MASTER_MIXER_ON
    setProject();
}

FLASHMEM
void initPart(uint8_t p)
{
    for(int i = 0; i < 65; i++)
    {
        part[p][i] = 0;
    }
}

FLASHMEM
uint8_t editNote(uint8_t note_, int8_t amount_, uint8_t q_) // válido para velocity y lenght
{
    int result_ = constrain(note_ + amount_, 0, 127);
    if(q_ != 0) // quantize:
    {
        int sign_ = (amount_ > 0) - (amount_ < 0);
        while(bitRead(projectScale[q_], result_ % 12) == false)
        {
            result_ += sign_;
            if(result_ < 0) {result_ += 12;} else if(result_ > 127) {result_ -= 12;}
        }
    }
    // si el resultado es diferente a la entrada lo pasamos al auto-backup antes de aplicar los cambios
    if(result_ != note_)
    {
        backupSystem.autoBackupTrack(selTrack, selPatt);
    }
    return result_;
}

FLASHMEM
void editParamBipolar(auto* val_, int amount_, int min_, int max_) // válido para velocity y lenght
{
    int result_ = constrain(*val_ + amount_, min_, max_);
    if(result_ != *val_)
    {
        *val_ = result_;
    }
}

FLASHMEM
uint8_t editParam(uint8_t val_, int8_t amount_, uint8_t max_) // válido para velocity y lenght
{
    int result_ = constrain(val_ + amount_, 0, max_);
    return result_;
}

FLASHMEM
uint8_t editTrackParam(uint8_t val_, int8_t amount_, uint8_t max_) // válido para velocity y lenght
{
    int result_ = constrain(val_ + amount_, 0, max_);
    if(result_ != val_)
    {
        backupSystem.autoBackupTrack(selTrack, selPatt);
    }
    return result_;
}

FLASHMEM
void editChanParam(uint8_t* val_, int8_t amount_, uint8_t max_) // válido para velocity y lenght
{
    int result_ = constrain(*val_ + amount_, 0, max_);
    if(result_ != *val_)
    {
        backupSystem.autoBackupChannel(selTrack, selPatt);
        *val_ = result_;
    }
}

FLASHMEM
uint8_t editProb(uint8_t prob_, int8_t amount_)
{
    uint8_t newProb = prob_;
    int result_ = READFROM(prob_, 0, 3) + amount_;
    result_ = constrain(result_, 0, 7);
    WRITETO(newProb, 0, 3, result_);
    if(newProb != prob_)
    {
        backupSystem.autoBackupTrack(selTrack, selPatt);
    }
    return newProb;
}

FLASHMEM
uint8_t editRange(uint8_t prob_, int8_t amount_)
{
    uint8_t newProb = prob_;
    int result_ = READFROM(prob_, 3, 5) + amount_;
    result_ = constrain(result_, 0, 31);
    WRITETO(newProb, 3, 5, result_);
    if(newProb != prob_)
    {
        backupSystem.autoBackupTrack(selTrack, selPatt);
    }
    return newProb;
}

FLASHMEM
uint8_t editChance(uint8_t chance, int8_t amount)
{
    uint8_t newChance = chance;
    int result = READFROM(chance, 0, 7);
    result += amount;
    result = constrain(result, 0, CHOKE_16); // MAX_CHANCE);
    WRITETO(newChance, 0, 7, result);
    if(chance != newChance)
    {
        backupSystem.autoBackupTrack(selTrack, selPatt);
    }
    return newChance;
}

FLASHMEM
static bool stepIsEmpty(uint8_t p, uint8_t t, uint8_t s)
{
    if((pat[p].trk[t].step[s].dot & DOT_GRID_MASK) != 0) return false;
    for(uint8_t lane = 0; lane < sizeof(pat[p].trk[t].step[s].lanes); lane++)
    {
        if(pat[p].trk[t].step[s].lanes[lane] != USE_STORED_VALUE) return false;
    }
    return true;
}

// vacío: sin notas ni p-locks, y con el tamaño y el modo de reproducción por defecto
FLASHMEM static bool trackIsEmpty(uint8_t p, uint8_t t)
{
    const tukraTrack& trk = pat[p].trk[t];
    if(trk.size != 15 || trk.div != 0 || trk.playMode != PLAY_FORWARD || trk.euclDens != 0 || trk.euclRot != 0) return false;
    for(uint8_t lane = 0; lane < MAX_MOD_LANES; lane++) if(trk.paramId[lane] != NO_PARAM) return false;
    for(uint8_t s = 0; s < MAX_STEPS; s++) if(!stepIsEmpty(p, t, s)) return false;
    return true;
}

FLASHMEM static bool patternIsEmpty(uint8_t p)
{
    const masterTrack& master = pat[p].master;
    if(master.size != 15 || master.div != 0) return false;
    for(uint8_t lane = 0; lane < MAX_MOD_LANES; lane++) if(master.paramId[lane] != NO_PARAM) return false;
    for(uint8_t s = 0; s < MAX_STEPS; s++) if(master.chordTrack[s] != 0) return false;
    for(uint8_t t = 0; t < MAX_TRACKS; t++) if(!trackIsEmpty(p, t)) return false;
    return true;
}

// true si borrar en esta pantalla no cambiaría nada
FLASHMEM static bool nothingToClear(uint8_t selMenu_)
{
    switch(selMenu_)
    {
        case PART_SELECT_MENU:
            return part[prj.actPart][uiSelect] == 0;
        case PART_SELECT_MENU_NO_EDIT:
            for(uint8_t i = 0; i < 65; i++) if(part[selPart][i] != 0) return false;
            return true;
        case PATTERN_SELECT_MENU:
            return patternIsEmpty(selPatt);
        case TRACK_MENU:
            return trackIsEmpty(selPatt, selTrack);
        case STEP_ON:
            if(masterSelect == true)   // en el master: sus p-locks en los steps elegidos
            {
                for(uint8_t s = 0; s < MAX_STEPS; s++)
                {
                    if(selectedSteps != 0 && bitRead(selectedSteps, s) == false) continue;
                    for(uint8_t lane = 0; lane < MAX_MOD_LANES; lane++)
                        if(pat[selPatt].master.step[s].lanes[lane] != USE_STORED_VALUE) return false;
                }
                return true;
            }
            [[fallthrough]];
        case ISO_MODE:
        case ROLL_ON:
        case SLIDE_ON:
        case CHORDS_TRACK:
            for(uint8_t s = 0; s < MAX_STEPS; s++)
            {
                if(selectedSteps != 0 && bitRead(selectedSteps, s) == false) continue;
                if(selMenu_ == ROLL_ON) { if(pat[selPatt].trk[selTrack].step[s].rChance != 0) return false; }
                else if(selMenu_ == SLIDE_ON) { if(pat[selPatt].trk[selTrack].step[s].sChance != 0) return false; }
                else if(selMenu_ == CHORDS_TRACK) { if(pat[selPatt].master.chordTrack[s] != 0) return false; }
                else if(!stepIsEmpty(selPatt, selTrack, s)) return false;
            }
            return true;
        default:
            return false;
    }
}

FLASHMEM void clear(uint8_t selMenu_)
{
    bool clearDone = true;
    const char* cleared = nullptr;

    // en la pista master, selTrack sigue en 0: no tocar la pista 1 sin que se vea
    // (STEP_ON con el master borra sus p-locks: ver el case)
    if(buttonRef[BUTT_DEVICE] == false && masterSelect == true
        && (selMenu_ == TRACK_MENU || selMenu_ == ISO_MODE || selMenu_ == ROLL_ON || selMenu_ == SLIDE_ON))
    {
        printMsg("Can't Clear here", false);
        return;
    }

    if(buttonRef[BUTT_DEVICE] == false && nothingToClear(selMenu_))
    {
        printMsg("Nothing to Clear", false);
        return;
    }

    if(buttonRef[BUTT_DEVICE] == false)
    // mirar si son los selmenucontroller correctos...
    switch(selMenu_)
    {
        case PART_SELECT_MENU:  
            cleared = "Part slot";
            backupSystem.autoBackup(BACKUP_PART, selTrack, selPatt, selPart);
            part[prj.actPart][uiSelect] = 0;
            if(part[prj.actPart][PART_SIZE] == uiSelect + 1) part[prj.actPart][PART_SIZE] --;
            break;
        case PART_SELECT_MENU_NO_EDIT:  
            cleared = "Part";
            backupSystem.autoBackup(BACKUP_PART, selTrack, selPatt, selPart);
            initPart(selPart);
            break;
        case PATTERN_SELECT_MENU: 
            cleared = "Pattern";
            backupSystem.autoBackup(BACKUP_PATTERN, selTrack, selPatt, selPart);
            initPattData(selPatt);
            break;
        case TRACK_MENU:
            cleared = "Track";
            backupSystem.autoBackupTrack(selTrack, selPatt);
            initTrackData(selPatt, selTrack);
            break;
        case STEP_ON:
            if(masterSelect == true)
            {
                // master: los p-locks de sus lanes en los steps elegidos (todos si no hay); los lanes se quedan
                cleared = selectedSteps == 0 ? "All master plocks" : "Master plocks";
                backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
                for(int s = 0; s < MAX_STEPS; s++)
                {
                    if(selectedSteps != 0 && bitRead(selectedSteps, s) == false) continue;
                    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
                        pat[selPatt].master.step[s].lanes[lane] = USE_STORED_VALUE;
                }
                break;
            }
            [[fallthrough]];
        case ISO_MODE:
            cleared = selectedSteps == 0 ? "All steps" : "Steps";
            backupSystem.autoBackupTrack(selTrack, selPatt);

            for(int s = 0; s < MAX_STEPS; s++)
            {
                if(selectedSteps == 0 || bitRead(selectedSteps, s) == true)
                {
                    initStepData(selPatt, selTrack, s);
                }
            }
            break;
        case ROLL_ON:
            cleared = "Rolls";
            backupSystem.autoBackupTrack(selTrack, selPatt);
            for(int i = 0; i < MAX_STEPS; i++)
            {
                if(selectedSteps == 0 || bitRead(selectedSteps, i) == true)
                pat[selPatt].trk[selTrack].step[i].rChance = 0;
            }
            break;
        case SLIDE_ON:
            cleared = "Slides";
            backupSystem.autoBackupTrack(selTrack, selPatt);
            for(int i = 0; i < MAX_STEPS; i++)
            {
                if(selectedSteps == 0 || bitRead(selectedSteps, i) == true)
                pat[selPatt].trk[selTrack].step[i].sChance = 0;
            }
            break;
        case CHORDS_TRACK:
            cleared = "Chords";
            backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
            for(int i = 0; i < MAX_STEPS; i++)
            {
                if(selectedSteps == 0 || bitRead(selectedSteps, i) == true)
                pat[selPatt].master.chordTrack[i] = 0;
            }
            break;

            default:
                printMsg("Can't Clear here", false);
                clearDone = false;
                break;
    }
    else
    {
        if(masterSelect == true) 
        {
            printMsg("Can't Clear here", false);
            return;
        }
        if(chan[selTrack].device != 0 || chan[selTrack].devFx != 0)
        {
            backupSystem.autoBackup(BACKUP_CHANNEL, selTrack, selPatt, selPart);
            chan[selTrack].device = 0; 
            chan[selTrack].devFx = 0;
            deviceConstructor(selTrack, false, false);
            cleared = "Device & FX";
        }
        else
        {
            printMsg("Nothing to Clear", false);
            clearDone = false;
        }
    }

    if(clearDone == true)
    {
        shiftMsg(BUTT_BANK_C, cleared);
    }

}

FLASHMEM
void clearChordTrack()
{
    for(int p = 0; p < MAX_PATTERNS; p++)
    {
        // poner chordTrack a cero:
        memset(pat[p].master.chordTrack, 0, sizeof(pat[p].master.chordTrack));
    }
}

// de momento el uso sería: si hay nota se pasa al delay, si no hay nota se procesa el delay
// midiNote processDelay(midiDelay &echo, uint8_t q, midiDelayParams &delPar) // process every microStep
midiNote processDelay(midiDelay &echo, uint8_t q) // process every microStep
{
    midiNote result;
    if(echo.delUse.bypass == false && (echo.repeatCount < echo.delUse.repeats || echo.delUse.repeats >= 255))
    {
        echo.microStepCount++;
        if(echo.microStepCount >= echo.modMicroSteps) 
        {
            if(echo.microStepCount % echo.delUse.minMicroSteps == 0)
            {
                // note output:
                int note_ = constrain(echo.note + echo.delUse.noteOffset, 0, 127);
                if(q != 0) // quantize:
                {
                    int sign_ = (echo.delUse.noteOffset > 0) - (echo.delUse.noteOffset < 0);
                    // fix cuelgue de repeats?:
                    if(sign_ == 0) sign_ = 1;
                    
                    while(bitRead(projectScale[q], note_ % 12) == false)
                    {
                        note_ += sign_;
                        if(note_ < 0) {note_ += 12;} else if(note_ > 127) {note_ -= 12;}
                    }
                }
                echo.note = note_;
                echo.vel = editParam(echo.vel, echo.delUse.velOffset, 127);
                result.noteOn = true;
                result.note = echo.note;
                result.vel = echo.vel;
                // midiDelay counters:
                echo.repeatCount++;
                echo.microStepCount = 0;
                echo.modMicroSteps += echo.delUse.microStepOffset;
                echo.modMicroSteps = constrain(echo.modMicroSteps, 1, 96);
                // para length recortamos a la distancia de la proxima repeticion:
                result.length = constrain(echo.length, 0, echo.modMicroSteps);
            }
        }
    }
    return result;
}


FLASHMEM
void copyTrackToAllScenes()
{
    // restoreLaneParams(selPatt, selTrack, true); // ya no hace falta con trkScn
    tukraScene scn = chan[selTrack].scn[selScene];
    for(int i = 0; i < MAX_SCENES; i++)
    {
        chan[selTrack].scn[i] = scn;
    }
    // hay parámetros que podrían cambiar hasta q pase x la nota q los activa
}

FLASHMEM
void copyToAllScenes()
{
    for(int t = 0; t < MAX_TRACKS; t++)
    {
        // revertimos los modLane para copiar lo correcto
        // restoreLaneParams(selPatt, selTrack, true); trkScene!!
        tukraScene scn = chan[t].scn[selScene];
        for(int i = 0; i < MAX_SCENES; i++)
        {
            chan[t].scn[i] = scn;
        }
    }
    // hay parámetros que podrían cambiar hasta q pase x la nota q los activa
}
 
FLASHMEM
void fillPattern()
{
    backupSystem.autoBackup(BACKUP_PATTERN, selTrack, selPatt, selPart);
    for(int t = 0; t < MAX_TRACKS; t++)
    {
        int s = pat[selPatt].trk[t].size + 1;
        int i = 0;
        while(s < MAX_STEPS)
        {
            pat[selPatt].trk[t].step[s] = pat[selPatt].trk[t].step[i];
            s++;
            i++;
            if(i > pat[selPatt].trk[t].size) i = 0;
        }
        pat[selPatt].trk[t].size = MAX_STEPS - 1;
    }

    printFilledMsg("PATTERN");
}

FLASHMEM
void fillTrack() // esta funcion deberia llenar el patron con lo q tenga
{
    if(masterSelect == true)
    {
        // master track: repite sus steps (acordes y plocks de sus lanes) hasta llenar los 64
        backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, selPatt, selPart);
        masterTrack& m = pat[selPatt].master;
        const int len = m.size + 1;
        for(int s = len; s < MAX_STEPS; s++)
        {
            m.chordTrack[s] = m.chordTrack[s % len];
            m.step[s] = m.step[s % len];
        }
        // triplets: un bit cada 4 steps; solo se repiten si el master ocupa grupos de 4 enteros
        if(len % 4 == 0)
            for(int g = len / 4; g < MAX_STEPS / 4; g++)
                bitWrite(m.triplets, g, bitRead(m.triplets, g % (len / 4)));
        m.size = MAX_STEPS - 1;
        printFilledMsg("MASTER");
        return;
    }
    backupSystem.autoBackup(BACKUP_TRACK, selTrack, selPatt, selPart);
    int s = pat[selPatt].trk[selTrack].size + 1;
    int i = 0;
    while(s < MAX_STEPS)
    {
        pat[selPatt].trk[selTrack].step[s] = pat[selPatt].trk[selTrack].step[i];
        s++;
        i++;
        if(i > pat[selPatt].trk[selTrack].size) i = 0;
    }
    pat[selPatt].trk[selTrack].size = MAX_STEPS - 1;
    printFilledMsg("TRACK");
}

FLASHMEM
void legato()
{
    uint8_t lastStep = 0;
    uint8_t length = 0;
    bool noteOn = false;
    bool hasSelection = (selectedSteps != 0);

    for(int i = 0; i <= pat[selPatt].trk[selTrack].size; i++)
    {
        length++;
        if(bitRead(pat[selPatt].trk[selTrack].step[i].nChance, STEP_ON_BIT) == true)
        {
            if(noteOn == true)
            {
                // si hay seleccion, solo aplicar legato a los steps seleccionados
                if(!hasSelection || bitRead(selectedSteps, lastStep))
                {
                    pat[selPatt].trk[selTrack].step[lastStep].leng = constrain((length * 6) - 1, 5, maxVal[LENGTH_PARAM]);
                }
            }
            noteOn = true;
            lastStep = i;
            length = 0;
        }
    }
    // esta es la parte que define el length del ultimo beat
    if(noteOn == true)
    {
        length++;
        // si hay seleccion, solo aplicar legato a los steps seleccionados
        if(!hasSelection || bitRead(selectedSteps, lastStep))
        {
            pat[selPatt].trk[selTrack].step[lastStep].leng = constrain((length * 6) - 1, 5, maxVal[LENGTH_PARAM]);
        }
    }
}

#endif