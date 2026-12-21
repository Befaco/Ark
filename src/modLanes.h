#ifndef mod_lane_h
#define mod_lane_h 1

// carriles de modulación para uso inmediato y puntual por patron, 
// 12 mod lanes x canal y patrón
// una resolcuón de 64 x patrón 
// con lo que tendríamos 12 parámetros normales o 2 high res (microsteps e interpolación)
// para el highRes tendríamos que hacer applyParam... ya vemos...

// enum lameMode
// {
//     OFF_LANE,
//     THIS_PATTERN_LANE,
//     THIS_STEPS_LANE,
//     LOW_RES_LANE,
//     HIGH_RES_LANE,
// };

FLASHMEM 
void prepareCvRecorderLanes(uint8_t track)
{
    // lanes 0-5: la CV grabada (uno por microstep); los 6-11 quedan como estén, para plocks.
    // Si en los 0-5 hay plocks de otros parámetros (fx, mixer...) se mueven a un lane libre
    // de los 6-11; solo se pierden si no hay sitio
    for(int p = 0; p < MAX_PATTERNS; p++) // pattern
    {
        auto& trk = pat[p].trk[track];
        for(int l = 0; l < CV_REC_LANES; l++) // lane
        {
            if(trk.paramId[l] != NO_PARAM && trk.paramId[l] != CV_REC_PARAM)
            {
                for(int free = CV_REC_LANES; free < MAX_MOD_LANES; free++)
                {
                    if(trk.laneMode[free] != OFF_LANE || trk.paramId[free] != NO_PARAM) continue;
                    trk.laneMode[free] = trk.laneMode[l];
                    trk.paramId[free] = trk.paramId[l];
                    for(int s = 0; s < MAX_STEPS; s++) trk.step[s].lanes[free] = trk.step[s].lanes[l];
                    break;
                }
            }
            trk.laneMode[l] = HIGH_RES_LANE;
            trk.paramId[l] = CV_REC_PARAM;
            for(int s = 0; s < MAX_STEPS; s++) // steps
            {
                trk.step[s].lanes[l] = USE_STORED_VALUE;
            }
        }
    }
    fillFlags(seq.actPatt[track], track); // la UI y applyModLanes ven ya los lanes nuevos
}

FLASHMEM  // init all lanes on a single step, para PASTE solamente

FLASHMEM // initialize a single lane for a given track & pattern
void initLane(uint8_t lane, uint8_t pat_ = selPatt, uint8_t track = selTrack)
{
    if(chan[track].device != CV_RECORDER || lane >= CV_REC_LANES)
    {
        pat[pat_].trk[track].laneMode[lane] = OFF_LANE; 
        pat[pat_].trk[track].paramId[lane] = NO_PARAM;
    }
    else
    {
        pat[pat_].trk[track].laneMode[lane] = HIGH_RES_LANE; 
        pat[pat_].trk[track].paramId[lane] = CV_REC_PARAM;
    }
    
    for(int step_ = 0; step_ < MAX_STEPS; step_++)
    {
        pat[pat_].trk[track].step[step_].lanes[lane] = USE_STORED_VALUE;
    }
    // lane borrado en el patrón activo: descartar el plock guardado en mute
    if(pat_ == seq.actPatt[track]) bitClear(muteLanePending[track], lane);
}

FLASHMEM // initialize all lanes for a given pattern and track
void initTrackLanes(uint8_t pat_ = selPatt, uint8_t track = selTrack)
{
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        initLane(lane, pat_, track);
    }
}

FLASHMEM // init a single master lane
void initSingleMasterLane(uint8_t lane, uint8_t pat_ = selPatt)
{
    pat[pat_].master.laneMode[lane] = OFF_LANE; 
    pat[pat_].master.paramId[lane] = NO_PARAM;
        
    for(int step_ = 0; step_ < MAX_STEPS; step_++)
    {
        pat[pat_].master.step[step_].lanes[lane] = USE_STORED_VALUE;
    }
}

FLASHMEM // init all master lanes on a given pattern
void initMasterLanes(uint8_t pat_)
{
    for(int lane = 0; lane  < MAX_MOD_LANES; lane++)
    {
        initSingleMasterLane(lane, pat_);
    }
}

FLASHMEM // init all lanes on all tracks & patterns

FLASHMEM 
uint8_t findLane(uint8_t pat_ = selPatt, uint8_t track = selTrack, uint8_t param = selParam)
{
    // buscar un carril asignado a un parámetro concreto
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if(pat[pat_].trk[track].paramId[lane] == param)
        {
            return lane; // carril encontrado
        }
    }
    return MAX_MOD_LANES; // no se ha encontrado el carril
}

FLASHMEM 
uint8_t findMasterLane(uint8_t pat_ = selPatt, uint8_t param = selParam)
{
    // buscar un carril asignado a un parámetro concreto
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if(pat[pat_].master.paramId[lane] == param)
        {
            return lane; // carril encontrado
        }
    }
    return MAX_MOD_LANES; // no se ha encontrado el carril
}

// ---- consultas de plocks para la interfaz (tft y leds del grid) ----
// El track o el master track se deciden por el parámetro: los globales van al master

// lane de un parámetro en el patrón que se edita, MAX_MOD_LANES si no tiene.
// No usa laneFlags: initLane() y otros sitios los dejan sin actualizar
FLASHMEM
uint8_t plockLane(uint8_t param)
{
    if(param >= PROJECT_TEMPO_PARAM) return findMasterLane(seq.actPatt[MASTER_TRACK], param);
    if(selTrack >= MAX_TRACKS) return MAX_MOD_LANES;
    return findLane(selPatt, selTrack, param);
}

// valor de un lane ya localizado en un step, USE_STORED_VALUE si no tiene plock
FLASHMEM
uint8_t plockLaneVal(uint8_t param, uint8_t lane, uint8_t step)
{
    if(param >= PROJECT_TEMPO_PARAM) return pat[seq.actPatt[MASTER_TRACK]].master.step[step].lanes[lane];
    return pat[selPatt].trk[selTrack].step[step].lanes[lane];
}

// valor del plock de un parámetro en un step, USE_STORED_VALUE si no tiene
FLASHMEM
uint8_t plockValue(uint8_t param, uint8_t step = selStep)
{
    const uint8_t lane = plockLane(param);
    if(lane >= MAX_MOD_LANES) return USE_STORED_VALUE;
    return plockLaneVal(param, lane, step);
}

// parámetro que edita un menú, NO_PARAM si no tiene plocks
FLASHMEM
uint8_t menuToParam(uint16_t menuId)
{
    switch(menuId)
    {
        case PROJECT_TEMPO:                     return PROJECT_TEMPO_PARAM;
        case PROJECT_KEY:                       return PROJECT_KEY_PARAM;
        case PROJECT_SCALE:                     return PROJECT_SCALE_PARAM;
        case SHUFFLE_AMOUNT:                    return SHUFFLE_AMOUNT_PARAM;
        case LFO_FREQUENCY ...LFO_PHASE:        return menuId - LFO_FREQUENCY + LFO_FREQUENCY_PARAM;
        case LFO_RANGE ...LFO_RESET:            return menuId - LFO_RANGE + LFO_RANGE_PARAM;
        case SLIDE_TIME:                        return SLIDE_TIME_PARAM;
        case REVERB_TIME ...DELAY_LP:           return menuId - REVERB_TIME + REVERB_TIME_PL;
        case SCENE_NUMBER:                      return LINK_SCENE_PARAM;
        case REPEATS_BYPASS ...REPEATS_NOTE_OFFSET: return menuId - REPEATS_BYPASS + REPEATS_BYPASS_PARAM;
    }
    return NO_PARAM;
}

struct LaneFlags
{
    uint8_t param = NO_PARAM;
    uint8_t laneMode = OFF_LANE;
};

LaneFlags laneFlags[MAX_TRACKS][MAX_MOD_LANES];
LaneFlags masterLaneFlags[MAX_MOD_LANES];

FLASHMEM
void fillSingleMasterFlag(uint8_t p, uint8_t lane)
{
    masterLaneFlags[lane].param = pat[p].master.paramId[lane];
    masterLaneFlags[lane].laneMode = pat[p].master.laneMode[lane];

#ifdef ARK_DEBUG
    Serial.print("master flag fill, mode: ");
    Serial.print(masterLaneFlags[lane].laneMode);
    Serial.print(", param: ");
    Serial.print(paramName[masterLaneFlags[lane].param]);
#endif
}

void fillMasterFlags(uint8_t p)
{
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        masterLaneFlags[lane].param = pat[p].master.paramId[lane];
        masterLaneFlags[lane].laneMode = pat[p].master.laneMode[lane];
    }
}

FLASHMEM
void fillSingleFlag(uint8_t p, uint8_t t, uint8_t lane)
{
    // rellenar un solo flag
    
    laneFlags[t][lane].param = pat[p].trk[t].paramId[lane];
    laneFlags[t][lane].laneMode = pat[p].trk[t].laneMode[lane];

#ifdef ARK_DEBUG
    Serial.print("single flag fill, mode: ");
    Serial.print(laneFlags[t][lane].laneMode);
    Serial.print(", param: ");
    Serial.print(paramName[laneFlags[t][lane].param]);
#endif

}

FLASHMEM
uint8_t assignMasterLane(uint8_t laneMode, uint8_t pat_ = selPatt, uint8_t param = selParam)
{   
    // comprobar si está ya asignado:
    uint8_t tempLane = findMasterLane(pat_, param);
    if(tempLane < MAX_MOD_LANES)
    {
        return tempLane;
    }
    
    // buscar un carril libre
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if(pat[pat_].master.laneMode[lane] == OFF_LANE)
        {
            pat[pat_].master.laneMode[lane] = laneMode;
            pat[pat_].master.paramId[lane] = param;
            fillSingleMasterFlag(pat_, lane);
            return lane;
        }
    }
    return MAX_MOD_LANES;
}

FLASHMEM
uint8_t assignLane(uint8_t laneMode, uint8_t pat_ = selPatt, uint8_t track = selTrack, uint8_t param = selParam)
{   
    // comprobar si está ya asignado:
    uint8_t tempLane = findLane(pat_, track, param);
    if(tempLane < MAX_MOD_LANES)
    {
        // si ya está asignado, no hacemos nada
        return tempLane; // retornamos el carril asignado
    }
    
    // EN ESTA FUNCIÓN VAMOS A DESAABILITAR LA ALTA RESOLUCIÓN DE MOMENTO...
    // si el primer carril esta en alta resolución y no coincide no hay más que hacer
    // if(modLane[pat][track].laneMode[0] == HIGH_RES_LANE && modLane[pat][track].paramId[0] != param)
    // {
    //     return MAX_MOD_LANES; // no hay carriles libres ni asignados
    // } 
        
    // buscar un carril libre
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        // if(modLane[pat][track].laneMode[lane] == OFF_LANE)
        if(pat[pat_].trk[track].laneMode[lane] == OFF_LANE)
        {
            // EN ESTA FUNCIÓN VAMOS A DESAABILITAR LA ALTA RESOLUCIÓN DE MOMENTO...
            // if(laneMode == HIGH_RES_LANE)
            // {
            //     if(lane != 0)
            //     {
            //         // añadir AQUI la posibilidad de cambiar el modo a low res si no estan todos libres
            //         return MAX_MOD_LANES; // no hay carriles libres 
            //     }
            //     else for (int i = 1; i < MAX_MOD_LANES; i++)
            //     {
            //         if(modLane[pat][track].laneMode[i] != OFF_LANE)
            //         {
            //             // añadir AQUI la posibilidad de cambiar el modo a low res si no estan todos libres
            //             return MAX_MOD_LANES; // no hay carriles libres
            //         }
            //     }
            // }

            pat[pat_].trk[track].laneMode[lane] = laneMode; // asignamos el modo de carril
            pat[pat_].trk[track].paramId[lane] = param; // asignamos el parámetro
            fillSingleFlag(pat_, track, lane);
            // aqui debemos grabar el valor real de ese parámetro:
            return lane; // carril asignado!
        }
    }
    return MAX_MOD_LANES; // no hay carriles libres ni asignados
}


void restoreMasterLaneParams(/* uint8_t p */)
{
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if(masterLaneFlags[lane].param == NO_PARAM) continue;
        // el parámetro ya no tiene un p-lock sonando (lo mira el undo del proyecto)
        bitClear(mstTrkScnLaned, masterLaneFlags[lane].param - PROJECT_TEMPO_PARAM);

        switch(masterLaneFlags[lane].param)
        {
            case PROJECT_TEMPO_PARAM:
                if(seq.clockSource == CLOCK_INTERNAL)
                    seq.setTempo(prj.tempo);
                break;
            case SHUFFLE_AMOUNT_PARAM:
                shuffleAmount = prj.swingAmount;
                seq.setTempo(tempo);
                break;
            case PROJECT_KEY_PARAM:
                key = prj.key;
                makeScale(MAIN_SCALE, key, mainScale);
                makeScale(AUX_SCALE, key, prj.scale2);
                break;
            case PROJECT_SCALE_PARAM:
                mainScale = prj.scale;
                makeScale(MAIN_SCALE, key, mainScale);
                break;
            // case LINK_SCENE_PARAM:
            //     setScene(prj.scene); // o el valor guardado que corresponda
            //     break;
            case REVERB_TIME_PL ... DELAY_LP_PL:
                applyFxParams(masterLaneFlags[lane].param - REVERB_TIME_PL, 
                              prj.fxParams[masterLaneFlags[lane].param - REVERB_TIME_PL]);
                break;
        }
    }
}

FLASHMEM// Restaura un solo parámetro master a su valor global
FLASHMEM void restoreSingleMasterParam(uint8_t param)
{
    switch(param)
    {
        case PROJECT_TEMPO_PARAM:
            if(seq.clockSource == CLOCK_INTERNAL)
                seq.setTempo(prj.tempo);
            break;
        case SHUFFLE_AMOUNT_PARAM:
            shuffleAmount = prj.swingAmount;
            seq.setTempo(tempo);
            break;
        case PROJECT_KEY_PARAM:
            key = prj.key;
            makeScale(MAIN_SCALE, key, mainScale);
            makeScale(AUX_SCALE, key, prj.scale2);
            break;
        case PROJECT_SCALE_PARAM:
            mainScale = prj.scale;
            makeScale(MAIN_SCALE, key, mainScale);
            break;
        case REVERB_TIME_PL ... DELAY_LP_PL:
            applyFxParams(param - REVERB_TIME_PL, 
                          prj.fxParams[param - REVERB_TIME_PL]);
            break;
    }
}

// Tras deshacer el proyecto (BACKUP_PROJECT), se aplica lo restaurado parámetro a parámetro.
// Los parámetros de master con un p-lock sonando (mstTrkScnLaned) no se tocan: al terminar el lock
// vuelven solos al valor de prj, que ya es el restaurado. Tempo y shuffle se recalculan cada uno con el
// valor actual del otro, así que también cuadra si solo uno de los dos está bloqueado.
FLASHMEM void applyProjectAfterUndo(uint8_t oldFv, uint8_t oldMixerMode)
{
    for(uint8_t param = PROJECT_TEMPO_PARAM; param <= DELAY_LP_PL; param++)
    {
        if(param > PROJECT_SCALE_PARAM && param < REVERB_TIME_PL) continue; // huecos del enum
        if(!bitRead(mstTrkScnLaned, param - PROJECT_TEMPO_PARAM)) restoreSingleMasterParam(param);
    }
    makeScale(AUX_SCALE, key, prj.scale2); // escala II: no tiene lanes
    applyMasterDynamics();
    applyMixerLevels();
    setFxPan();
    setDelayMode();
    // la reverb solo se rehace si ha cambiado su tipo (crea y borra objetos); las rutas de la matriz
    // se reconectan siempre: connectMasterMixer solo toca lo que ha cambiado
    if(((oldFv ^ prj.fv) & 0b11000) != 0)
    {
        if(bitRead(prj.fv, 3) == true) reverbType = REVERB_SC;
        else if(bitRead(prj.fv, 4) == true) reverbType = REVERB_PLATE;
        else reverbType = REVERB_OFF;
    }
    (void)oldMixerMode;
    connectMasterMixer();
}

// Tras deshacer el master track del patrón p: si es el que suena, los parámetros que bloqueaba un lane que
// ya no existe vuelven a su valor de prj, y masterLaneFlags se rellena con los lanes restaurados
FLASHMEM void refreshMasterLanesAfterUndo(uint8_t p)
{
    if(p != seq.actPatt[MASTER_TRACK]) return;
    for(uint8_t bit = 0; bit < 16; bit++)
    {
        if(!bitRead(mstTrkScnLaned, bit)) continue;
        const uint8_t param = PROJECT_TEMPO_PARAM + bit;
        bool stillLaned = false;
        for(int lane = 0; lane < MAX_MOD_LANES && !stillLaned; lane++) stillLaned = pat[p].master.paramId[lane] == param;
        if(stillLaned) continue; // el lane sigue: su valor se aplica en el próximo step
        restoreSingleMasterParam(param);
        bitClear(mstTrkScnLaned, bit);
    }
    fillMasterFlags(p);
}

// antes de cambiar de patrón:
void restoreLaneParams(uint8_t t)
{
    // los plocks guardados en mute son del patrón que se deja: ya no valen
    muteLanePending[t] = 0;
    // restaurar los parámetros almacenados
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if(laneFlags[t][lane].param != NO_PARAM)
        {
            if(laneFlags[t][lane].param <= LFO_PHASE_PARAM)
            {
                // TODO contModLanes: si el parámetro tiene 'cont' activado y venía de un plock,
                // aquí trkScn se restaura pero el device mantiene el valor del plock
                // hasta el siguiente noteOn. Para aplicarlo: markContModLane(t, param) antes del bitClear
                bitClear(trkScnLaned[t], laneFlags[t][lane].param - DEV_1_PARAM);
                updateScene(laneFlags[t][lane].param - DEV_1_PARAM, t);
            }
            else if(laneFlags[t][lane].param == LFO_RANGE_PARAM)
            {
                bitClear(trkScnLaned[t], TRKSCN_LFO_RANGE);
                updateScene(TRKSCN_LFO_RANGE, t);
            }
            else if(laneFlags[t][lane].param == LFO_RESET_PARAM)
            {
                bitClear(trkScnLaned[t], TRKSCN_LFO_RESET);
                updateScene(TRKSCN_LFO_RESET, t);
            }
            
            switch(laneFlags[t][lane].param)
            {
                case DEV_1_PARAM ...MIXER_SEND2_PARAM:
                    break;
                case SLIDE_TIME_PARAM:
                    setSlideTime(chan[t].slideTime, t);
                    break;
                case LFO_FREQUENCY_PARAM:
                    lfoSys.getLfo(t).setFrequency(chan[t].lfoFreq);
                    break;
                case LFO_WAVEFORM_PARAM:
                    lfoSys.getLfo(t).setWaveform(chan[t].lfoWave);
                    break;
                case LFO_AMPLITUDE_PARAM:
                    lfoSys.getLfo(t).setAmplitude(chan[t].lfoAmp);
                    break;
                case LFO_OFFSET_PARAM:
                    lfoSys.getLfo(t).setAmplitudeOffset(chan[t].lfoOffset);
                    break;
                case LFO_PHASE_PARAM:
                    lfoSys.getLfo(t).setPhaseOffset(chan[t].lfoPhase);
                    break;
                case LFO_RANGE_PARAM:
                    lfoSys.getLfo(t).setRange(chan[t].lfoRange);
                    break;
                case LFO_RESET_PARAM:
                    // lfoSys.getLfo(t).setResetMode(chan[t].lfoReset);
                    break;

                case REPEATS_BYPASS_PARAM:
                    echo[t].del.bypass = pat[seq.actPatt[t]].trk[t].del.bypass;
                    break;
                case REPEATS_REPEATS_PARAM:
                    echo[t].del.repeats = pat[seq.actPatt[t]].trk[t].del.repeats;
                    break;
                case REPEATS_LENGTH_PARAM:
                    echo[t].del.microSteps = pat[seq.actPatt[t]].trk[t].del.microSteps;
                    break;
                case REPEATS_NO_MICROSTEPS_PARAM:
                    echo[t].del.minMicroSteps = pat[seq.actPatt[t]].trk[t].del.minMicroSteps;
                    break;
                case REPEATS_LENGTH_OFFSET_PARAM:
                    echo[t].del.microStepOffset = pat[seq.actPatt[t]].trk[t].del.microStepOffset;
                    break;
                case REPEATS_VEL_OFFSET_PARAM:
                    echo[t].del.velOffset = pat[seq.actPatt[t]].trk[t].del.velOffset;
                    break;
                case REPEATS_NOTE_OFFSET_PARAM:
                    echo[t].del.noteOffset = pat[seq.actPatt[t]].trk[t].del.noteOffset;
                    break;
            }
        }
    }
}

FLASHMEM FLASHMEM void restoreSingleParam(uint8_t param, uint8_t t)
{
    // Restaurar flags de scene si aplica
    if(param <= LFO_PHASE_PARAM)
    {
        // TODO contModLanes: si el parámetro tiene 'cont' activado y venía de un plock,
        // aquí trkScn se restaura pero el device mantiene el valor del plock
        // hasta el siguiente noteOn. Para aplicarlo: markContModLane(t, param) antes del bitClear
        bitClear(trkScnLaned[t], param - DEV_1_PARAM);
        updateScene(param - DEV_1_PARAM, t);
    }
    else if(param == LFO_RANGE_PARAM)
    {
        bitClear(trkScnLaned[t], TRKSCN_LFO_RANGE);
        updateScene(TRKSCN_LFO_RANGE, t);
    }
    else if(param == LFO_RESET_PARAM)
    {
        bitClear(trkScnLaned[t], TRKSCN_LFO_RESET);
        updateScene(TRKSCN_LFO_RESET, t);
    }

    switch(param)
    {
        case DEV_1_PARAM ... MIXER_SEND2_PARAM:
            break;
        case SLIDE_TIME_PARAM:
            setSlideTime(chan[t].slideTime, t);
            break;
        case LFO_FREQUENCY_PARAM:
            lfoSys.getLfo(t).setFrequency(chan[t].lfoFreq);
            break;
        case LFO_WAVEFORM_PARAM:
            lfoSys.getLfo(t).setWaveform(chan[t].lfoWave);
            break;
        case LFO_AMPLITUDE_PARAM:
            lfoSys.getLfo(t).setAmplitude(chan[t].lfoAmp);
            break;
        case LFO_OFFSET_PARAM:
            lfoSys.getLfo(t).setAmplitudeOffset(chan[t].lfoOffset);
            break;
        case LFO_PHASE_PARAM:
            lfoSys.getLfo(t).setPhaseOffset(chan[t].lfoPhase);
            break;
        case LFO_RANGE_PARAM:
            lfoSys.getLfo(t).setRange(chan[t].lfoRange);
            break;
        case LFO_RESET_PARAM:
            // lfoSys.getLfo(t).setResetMode(chan[t].lfoReset);
            break;
        case REPEATS_BYPASS_PARAM:
            echo[t].del.bypass = pat[seq.actPatt[t]].trk[t].del.bypass;
            break;
        case REPEATS_REPEATS_PARAM:
            echo[t].del.repeats = pat[seq.actPatt[t]].trk[t].del.repeats;
            break;
        case REPEATS_LENGTH_PARAM:
            echo[t].del.microSteps = pat[seq.actPatt[t]].trk[t].del.microSteps;
            break;
        case REPEATS_NO_MICROSTEPS_PARAM:
            echo[t].del.minMicroSteps = pat[seq.actPatt[t]].trk[t].del.minMicroSteps;
            break;
        case REPEATS_LENGTH_OFFSET_PARAM:
            echo[t].del.microStepOffset = pat[seq.actPatt[t]].trk[t].del.microStepOffset;
            break;
        case REPEATS_VEL_OFFSET_PARAM:
            echo[t].del.velOffset = pat[seq.actPatt[t]].trk[t].del.velOffset;
            break;
        case REPEATS_NOTE_OFFSET_PARAM:
            echo[t].del.noteOffset = pat[seq.actPatt[t]].trk[t].del.noteOffset;
            break;
    }
}

// después del cambio de patrón:
// o cuando creeamos un modLane para un parámetro
void fillFlags(uint8_t p, uint8_t t)
{
    // rellenar los flags de carriles para un patrón y track
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        laneFlags[t][lane].param = pat[p].trk[t].paramId[lane];
        laneFlags[t][lane].laneMode = pat[p].trk[t].laneMode[lane];
    }
}

void applyMasterModLanes(uint8_t p, uint8_t s) // pattern / step
{
    uint8_t val;
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if(masterLaneFlags[lane].param == NO_PARAM) continue;
        
        if(pat[p].master.step[s].lanes[lane] == USE_STORED_VALUE)
        {
            if(pat[p].master.laneMode[lane] == THIS_PATTERN_LANE)
            {
                continue; // mantener el valor del pattern
            }
            
            // restaurar valor original
            switch(masterLaneFlags[lane].param)
            {
                case PROJECT_TEMPO_PARAM:
                    if(seq.clockSource == CLOCK_INTERNAL)
                        seq.setTempo(prj.tempo);
                    break;
                case SHUFFLE_AMOUNT_PARAM:
                    shuffleAmount = prj.swingAmount;
                    seq.setTempo(tempo);
                    break;
                case PROJECT_KEY_PARAM:
                    key = prj.key;
                    makeScale(MAIN_SCALE, key, mainScale);
                    makeScale(AUX_SCALE, key, prj.scale2);
                    break;
                case PROJECT_SCALE_PARAM:
                    mainScale = prj.scale;
                    makeScale(MAIN_SCALE, key, mainScale);
                    break;
                // case LINK_SCENE_PARAM:
                //     setScene(prj.scene);
                //     break;
                case REVERB_TIME_PL ... DELAY_LP_PL:
                    applyFxParams(masterLaneFlags[lane].param - REVERB_TIME_PL,
                                  prj.fxParams[masterLaneFlags[lane].param - REVERB_TIME_PL]);
                    break;
            }

            bitClear(mstTrkScnLaned, masterLaneFlags[lane].param - PROJECT_TEMPO_PARAM); 
            continue;
        }
        
        // aplicar valor del lane
        val = pat[p].master.step[s].lanes[lane];
        
        switch(masterLaneFlags[lane].param)
        {
            case PROJECT_TEMPO_PARAM:
                seq.setTempo(float(val + 10));
                break;
            case SHUFFLE_AMOUNT_PARAM:
                shuffleAmount = val;
                seq.setTempo(tempo);
                break;
            case PROJECT_KEY_PARAM:
                key = val;
                makeScale(MAIN_SCALE, key, mainScale);
                makeScale(AUX_SCALE, key, prj.scale2); // la escala II con la suya, como al restaurar
                break;
            case PROJECT_SCALE_PARAM:
                mainScale = val;
                makeScale(MAIN_SCALE, key, mainScale);
                break;
            case LINK_SCENE_PARAM:
                setScene(val);
                break;
            case REVERB_TIME_PL ... DELAY_LP_PL:
                applyFxParams(masterLaneFlags[lane].param - REVERB_TIME_PL, val);
                break;
        }

        bitSet(mstTrkScnLaned, masterLaneFlags[lane].param - PROJECT_TEMPO_PARAM); 

    }
}

// P.Locks de parámetros con modulación continua (device / devFx / mixer)
// pero sin modSource o sin modAmount (si tienen modulación ya los aplica continuousMod()):
// se marcan en contModLanes[] al leer los modLanes y se aplican en grid
// solo si el step no tiene noteOn (con noteOn ya los aplica playSynth)
// bits: bit 0 = DEV_1_PARAM ... bit 15 = MIXER_SEND2_PARAM (igual que contModControl)
void markContModLane(uint8_t t, uint8_t param)
{
    if(param < DEV_1_PARAM || param > MIXER_SEND2_PARAM) return;
    const uint8_t p = param - DEV_1_PARAM;
    if(bitRead(chan[t].mod.contModControl, p) == false) return;
    if(chan[t].mod.p[param].source != NO_MODSOURCE
    && chan[t].mod.p[param].amount != 0) return;

    bitSet(contModLanes[t], p);
}

void applyContModLanes(uint8_t t)
{
    const uint16_t mask = contModLanes[t];
    contModLanes[t] = 0; // solo se aplican una vez después de leer los modLanes
    if(mask == 0 || !(deviceInfo[t] & IS_DEVICE)) return;

    uint8_t val;
    for(int p = 0; p < 12; p++)
    {
        if(bitRead(mask, p) == false) continue;
        val = seq.calcMod(t, DEV_1_PARAM + p, trkScn[t][p]);
        if(p < 8) // devices
            sendParam(t, p, val);
        else if(fxInfo[t] & IS_DEVICE) // devFx
            sendParam(t, p, val);
    }
    // el mixer se aplica de una vez
    if((mask & 0xF000) != 0 && !(deviceInfo[t] & IS_CV))
        applyMixerParams(t);
}

// PARA USAR DENTRO DEL SECUENCIADOR:
void applyModLanes(uint8_t p, uint8_t t, uint8_t s) // pattern / track / step
{
    // track en mute (sin fill): no se aplican sus plocks. Los de lanes THIS_PATTERN_LANE se
    // guardan para aplicarlos al quitar el mute, como si hubieran sonado.
    // Al cambiar de patrón restoreLaneParams() restaura igualmente los del patrón anterior
    if(bitRead(seq.mute, t) == true && seq.fill[t] == false)
    {
        for(int lane = 0; lane < MAX_MOD_LANES; lane++)
        {
            if(laneFlags[t][lane].param == NO_PARAM
            || pat[p].trk[t].laneMode[lane] != THIS_PATTERN_LANE) continue;
            const uint8_t v = pat[p].trk[t].step[s].lanes[lane];
            if(v == USE_STORED_VALUE) continue;
            muteLaneVal[t][lane] = v;
            bitSet(muteLanePending[t], lane);
        }
        return;
    }
    // al quitar el mute: los plocks guardados se aplican en los lanes que no tengan plock en este step
    const uint16_t pending = muteLanePending[t];
    muteLanePending[t] = 0;

    uint8_t val;
    for(int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        // lanes HIGH_RES (CV Recorder): los lee el secuenciador en cada microstep, no son plocks
        if(laneFlags[t][lane].laneMode == HIGH_RES_LANE) continue;
        // definicion de val:
        if(laneFlags[t][lane].param != NO_PARAM)
        {
            uint8_t stepVal = pat[p].trk[t].step[s].lanes[lane];
            if(stepVal == USE_STORED_VALUE && bitRead(pending, lane))
                stepVal = muteLaneVal[t][lane];

            if(stepVal == USE_STORED_VALUE)
            {
                if(pat[p].trk[t].laneMode[lane] == THIS_PATTERN_LANE)
                {
                    continue;
                }
                
                // restaurar los parámetros almacenados
                // si el valor es el de almacenado, usamos el valor del parámetro
                
                if( // laneFlags[t][lane].param >= DEV_1_PARAM &&
                    laneFlags[t][lane].param <= LFO_PHASE_PARAM) // MIXER_SEND2_PARAM)
                {
                    // solo el primer 'use stored value' después de un plock
                    // (si el bit ya estaba a 0 el parámetro ya tiene el valor almacenado)
                    if(bitRead(trkScnLaned[t], parTrkScn[laneFlags[t][lane].param]) == true)
                        markContModLane(t, laneFlags[t][lane].param);

                    bitClear(trkScnLaned[t], parTrkScn[laneFlags[t][lane].param]);
                    updateScene(parTrkScn[laneFlags[t][lane].param], t);
                    continue;
                }

                // restaurar REPEATS params
                switch(laneFlags[t][lane].param)
                {
                    case REPEATS_BYPASS_PARAM:
                        echo[t].del.bypass = pat[p].trk[t].del.bypass;
                        break;
                    case REPEATS_REPEATS_PARAM:
                        echo[t].del.repeats = pat[p].trk[t].del.repeats;
                        break;
                    case REPEATS_LENGTH_PARAM:
                        echo[t].del.microSteps = pat[p].trk[t].del.microSteps;
                        break;
                    case REPEATS_NO_MICROSTEPS_PARAM:
                        echo[t].del.minMicroSteps = pat[p].trk[t].del.minMicroSteps;
                        break;
                    case REPEATS_LENGTH_OFFSET_PARAM:
                        echo[t].del.microStepOffset = pat[p].trk[t].del.microStepOffset;
                        break;
                    case REPEATS_VEL_OFFSET_PARAM:
                        echo[t].del.velOffset = pat[p].trk[t].del.velOffset;
                        break;
                    case REPEATS_NOTE_OFFSET_PARAM:
                        echo[t].del.noteOffset = pat[p].trk[t].del.noteOffset;
                        break;
                }
                continue;
            }
            else
            {
                // si no, usamos el valor del carril
                val = stepVal;

                if(
                    laneFlags[t][lane].param <= LFO_PHASE_PARAM
                    || laneFlags[t][lane].param == LFO_RANGE_PARAM
                    || laneFlags[t][lane].param == LFO_RESET_PARAM
                ) 
                {
                    bitSet(trkScnLaned[t], parTrkScn[laneFlags[t][lane].param]);
                    trkScn[t][parTrkScn[laneFlags[t][lane].param]] = val;
                    markContModLane(t, laneFlags[t][lane].param);
                }
            }

            switch(laneFlags[t][lane].param)
            {
                case DEV_1_PARAM ...DEV_8_PARAM:
                    // los devices DIRECT_PLOCKS no usan noteon para actualizar
                    // pero esto es necesario para los plocks
                    if(deviceInfo[t] & DIRECT_PLOCKS)
                    {
                        sendParam(t, laneFlags[t][lane].param - DEV_1_PARAM, seq.calcMod(t, laneFlags[t][lane].param, val)); // con su modulación
                    }
                    break;
                case DEV_FX_1_PARAM ...MIXER_SEND2_PARAM:
                    break;
                case SLIDE_TIME_PARAM:
                    setSlideTime(val, t);
                    break;
                case LFO_FREQUENCY_PARAM:
                    lfoSys.getLfo(t).setFrequency(val);
                    break;
                case LFO_WAVEFORM_PARAM:
                    lfoSys.getLfo(t).setWaveform(val);
                    break;
                case LFO_AMPLITUDE_PARAM:
                    lfoSys.getLfo(t).setAmplitude(val);
                    break;
                case LFO_OFFSET_PARAM:
                    lfoSys.getLfo(t).setAmplitudeOffset(val);
                    break;
                case LFO_PHASE_PARAM:
                    lfoSys.getLfo(t).setPhaseOffset(val);
                    break;
                case LFO_RANGE_PARAM:
                    lfoSys.getLfo(t).setRange(val);
                    break;
                case LFO_RESET_PARAM:
                    // lfoSys.getLfo(t).setResetMode(val);
                    break;

                case REPEATS_BYPASS_PARAM:
                    echo[t].del.bypass = val;
                    break;
                case REPEATS_REPEATS_PARAM:
                    echo[t].del.repeats = val + 1;
                    break;
                case REPEATS_LENGTH_PARAM:
                    echo[t].del.microSteps = val + 1;
                    break;
                case REPEATS_NO_MICROSTEPS_PARAM:
                    echo[t].del.minMicroSteps = val + 1;
                    break;
                case REPEATS_LENGTH_OFFSET_PARAM:
                    echo[t].del.microStepOffset = val - 96;
                    break;
                case REPEATS_VEL_OFFSET_PARAM:
                    echo[t].del.velOffset = val - 64;
                    break;
                case REPEATS_NOTE_OFFSET_PARAM:
                    echo[t].del.noteOffset = val - 60;
                    break;
                default:
                    break;
            }
        }
    }
}

FLASHMEM
void addValToMasterLane(uint8_t p, uint8_t lane, int val)
{
    int newValue;
    uint8_t maxValue;
    uint8_t param = masterLaneFlags[lane].param;
    if(param == NO_PARAM) return;

    if(seq.liveRecord != LIVE_RECORD_ON || seq.playIng == false)
    {
        for(int i = 0; i < MAX_STEPS; i++)
        {
            if(bitRead(selectedSteps, i) == true || apply2All == true)
            {
                if(pat[p].master.step[i].lanes[lane] == USE_STORED_VALUE)
                {
                    switch(param)
                    {
                        case PROJECT_TEMPO_PARAM:
                            if(val == 100) val = 1;
                            else if(val == -100) val = -1;
                            newValue = constrain(prj.tempo - 10, 0, 254);
                            break;
                        case SHUFFLE_AMOUNT_PARAM:
                            newValue = prj.swingAmount;
                            break;
                        case PROJECT_KEY_PARAM:
                            newValue = prj.key;
                            break;
                        case PROJECT_SCALE_PARAM:
                            newValue = prj.scale;
                            break;
                        case LINK_SCENE_PARAM:
                            newValue = selScene; // ajustar según tu getter
                            break;
                        case REVERB_TIME_PL ... DELAY_LP_PL:
                            newValue = prj.fxParams[param - REVERB_TIME_PL];
                            break;
                        default:
                            continue;
                    }
                }
                else
                {
                    newValue = pat[p].master.step[i].lanes[lane];
                }

                if(param == PROJECT_TEMPO_PARAM)
                {
                    if(val == 100) val = 1;
                    else if(val == -100) val = -1;
                }
                
                maxValue = maxVal[param];
                newValue = constrain(newValue + val, 0, maxValue);
                pat[p].master.step[i].lanes[lane] = newValue;
            }
        }
    }
    
    // si estábamos haciendo plocks en un parámetro global seleccionamos el track master:
    // pero mantenemos la visualización del banco:

    if(masterSelect == false)
    {
        const uint8_t b = selBank;
        selectTrack(MASTER_TRACK);
        selBank = b;
    }
}

FLASHMEM
void addValToLane(uint8_t p, uint8_t t, uint8_t lane, int val)
{
    int newValue;
    uint8_t maxValue;
    uint8_t param = laneFlags[t][lane].param;
    if(pat[p].trk[t].paramId[lane] != NO_PARAM)
    {
        if(seq.liveRecord != LIVE_RECORD_ON || seq.playIng == false)
        for(int i = 0; i < MAX_STEPS; i++)
        {
            if(bitRead(selectedSteps, i) == true || apply2All == true)
            {
                // si el valor de ese step es 255 tomamos la referencia, 
                if(pat[p].trk[t].step[i].lanes[lane] == USE_STORED_VALUE)
                {
                    switch(param)
                    {
                        case DEV_1_PARAM ...MIXER_SEND2_PARAM:
                        {
                            uint8_t* scnData = (uint8_t*)&chan[t].scn[selScene];
                            newValue = scnData[param - DEV_1_PARAM];
                        }
                            break;
                        case SLIDE_TIME_PARAM:
                            newValue = chan[t].slideTime;
                            break;
                        case LFO_FREQUENCY_PARAM:
                            newValue = chan[t].lfoFreq;
                            break;
                        case LFO_WAVEFORM_PARAM:
                            newValue = chan[t].lfoWave;
                            break;
                        case LFO_AMPLITUDE_PARAM:
                            newValue = chan[t].lfoAmp;
                            break;
                        case LFO_OFFSET_PARAM:
                            newValue = chan[t].lfoOffset;
                            break;
                        case LFO_PHASE_PARAM:
                            newValue = chan[t].lfoPhase;
                            break;
                        case LFO_RANGE_PARAM:
                            newValue = chan[t].lfoRange;
                            break;
                        case LFO_RESET_PARAM:
                            newValue = chan[t].lfoReset;
                            break;
                        case REPEATS_BYPASS_PARAM:
                            newValue = pat[seq.actPatt[t]].trk[t].del.bypass;
                            break;
                        case REPEATS_REPEATS_PARAM:
                            newValue = pat[seq.actPatt[t]].trk[t].del.repeats - 1;
                            break;
                        case REPEATS_LENGTH_PARAM:
                            newValue = pat[seq.actPatt[t]].trk[t].del.microSteps - 1;
                            break;
                        case REPEATS_NO_MICROSTEPS_PARAM:
                            newValue = pat[seq.actPatt[t]].trk[t].del.minMicroSteps - 1;
                            break;
                        case REPEATS_LENGTH_OFFSET_PARAM:
                            newValue = pat[seq.actPatt[t]].trk[t].del.microStepOffset + 96;
                            break;
                        case REPEATS_VEL_OFFSET_PARAM:
                            newValue = pat[seq.actPatt[t]].trk[t].del.velOffset + 64;
                            break;
                        case REPEATS_NOTE_OFFSET_PARAM:
                            newValue = pat[seq.actPatt[t]].trk[t].del.noteOffset + 60;
                            break;
                    }
                } 
                // si no el del step            
                else newValue = pat[p].trk[t].step[i].lanes[lane];

                if(
                    param > DEV_FX_4_PARAM )
                {
                    maxValue = maxVal[param];
                }
                else if(param > DEV_8_PARAM)
                { 
                    maxValue = fxMaxVar(t, param - DEV_FX_1_PARAM);
                }
                else maxValue = devMaxVar(t, param - DEV_1_PARAM);
                
                // poner aqui excepciones para mínimos como lfo freq..y no se cual mas...
  
                if(param == LFO_FREQUENCY_PARAM) val *= -1;

                newValue = constrain(newValue + val, 0, maxValue);
                pat[p].trk[t].step[i].lanes[lane] = newValue;

            }
        }
        else // live record!!
        {
            switch(param)
            {
                case DEV_1_PARAM ...DEV_8_PARAM:
                    maxValue = devMaxVar(t, param - DEV_1_PARAM);
                    newValue = trkScn[t][parTrkScn[param]];
                    break;
                case DEV_FX_1_PARAM ...DEV_FX_4_PARAM:
                    maxValue = fxMaxVar(t, param - DEV_FX_1_PARAM);
                    newValue = trkScn[t][parTrkScn[param]];
            
                    break;
                case MIXER_VOL_PARAM  ...LFO_PHASE_PARAM:
                    maxValue = maxVal[param];
                    newValue = trkScn[t][parTrkScn[param]];
              
                    break;
                default:
                    return;
                    break;
            }
            newValue = constrain(newValue + val, 0, maxValue);
            pat[p].trk[t].step[seq.pos[t]].lanes[lane] = newValue;
            trkScn[t][parTrkScn[param]] = newValue;
          
        }
    }

}

static uint8_t selLane;

// función para colocar en mainEdit
FLASHMEM
bool autoParamLock(int8_t amount)
{
    const bool selected = selectedSteps != 0 || apply2All == true 
                          || (seq.liveRecord == LIVE_RECORD_ON && seq.playIng == true);
    if(!selected) return false; // esto está bién pero gastaría recursos con parámetros globales
    // si no hay selección y estamos en rec, ya que no graban en tiempò real
    // pero lo dejamos por si implementamos grabación de parametros globales in real time yeah baby!!

    uint8_t param = selParam;
    uint8_t lane;
    
    // --- GLOBAL PARAMS → master lane ---
    if(param >= PROJECT_TEMPO_PARAM)
    {
        uint8_t masterPatt = seq.actPatt[MASTER_TRACK]; // o selPatt según tu lógica

        lane = assignMasterLane(THIS_PATTERN_LANE, masterPatt, param);
        if(lane == MAX_MOD_LANES) return false;

        backupSystem.autoBackup(BACKUP_MASTER_TRACK, 0, masterPatt, selPart); // ajustar tipo de backup
        
        // de momento quitamos la grabacion en tiempo real
        // const uint64_t memSelect = selectedSteps;
        // if(seq.liveRecord == LIVE_RECORD_ON && seq.playIng == true)
        // {
        //     pat[masterPatt].master.laneMode[lane] = THIS_PATTERN_LANE;
        //     selectedSteps = 0;
        //     bitSet64(selectedSteps, seq.pos[MASTER_TRACK]);
        // }
        addValToMasterLane(masterPatt, lane, amount);
        // selectedSteps = memSelect;
        return true;
    }
    
    uint8_t track = selTrack;
    uint8_t laneMode = THIS_STEPS_LANE;
    if((param >= LFO_FREQUENCY_PARAM && param <= LFO_PHASE_PARAM)
        || param == LFO_RANGE_PARAM || param == LFO_RESET_PARAM) 
        laneMode = THIS_PATTERN_LANE;

    lane = assignLane(laneMode, selPatt, track, param);
    if(lane == MAX_MOD_LANES) return false;

    backupSystem.autoBackup(BACKUP_TRACK, track, selPatt, selPart);
    const uint64_t memSelect = selectedSteps;
    if(seq.liveRecord == LIVE_RECORD_ON && seq.playIng == true)
    {
        pat[seq.actPatt[track]].trk[track].laneMode[lane] = THIS_PATTERN_LANE;
        selectedSteps = 0;
        bitSet64(selectedSteps, seq.pos[track]);
    }
    addValToLane(selPatt, track, lane, amount);
    selectedSteps = memSelect;
    return true;
}


FLASHMEM
void clearDeviceLanes(uint8_t t = selTrack)
{
    // función para cuando cambiamos de device
    // si estamos en play, para evitar que restoreLaneParams nos joda:
    // también los lanes del CV Recorder (CV_REC_PARAM), para que el device nuevo tenga plocks
    for (int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if( 
            laneFlags[t][lane].param <= DEV_8_PARAM || laneFlags[t][lane].param == CV_REC_PARAM)
        {
            laneFlags[t][lane].param = NO_PARAM;
            laneFlags[t][lane].laneMode = OFF_LANE;
        }
    }
    // y aqui la limpieza (initLane mira el device: se llama antes de cambiarlo)
    for (int p = 0; p < MAX_PATTERNS; p++)
    {
        for(int lane = 0; lane < MAX_MOD_LANES; lane++)
        {
            const uint8_t param = pat[p].trk[t].paramId[lane];
            if(param == CV_REC_PARAM)
            {
                pat[p].trk[t].laneMode[lane] = OFF_LANE;
                pat[p].trk[t].paramId[lane] = NO_PARAM;
                for(int s = 0; s < MAX_STEPS; s++)
                    pat[p].trk[t].step[s].lanes[lane] = USE_STORED_VALUE;
            }
            else if( 
                param <= DEV_8_PARAM)
            {
                initLane(lane, p, t);
            }
        }
    }
}

FLASHMEM
void clearDevFxLanes(uint8_t t = selTrack)
{
    // función para cuando cambiamos de device
    // si estamos en play, para evitar que restoreLaneParams nos joda:
    for (int lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        if( laneFlags[t][lane].param >= DEV_FX_1_PARAM &&
            laneFlags[t][lane].param <= DEV_FX_4_PARAM)
            laneFlags[t][lane].param = NO_PARAM;
    }
    // y aqui la limpieza
    for (int p = 0; p < MAX_PATTERNS; p++)
    {
        for(int lane = 0; lane < MAX_MOD_LANES; lane++)
        {
            if(pat[p].trk[t].paramId[lane] >= DEV_FX_1_PARAM 
                && pat[p].trk[t].paramId[lane] <= DEV_FX_4_PARAM)
            {
                initLane(lane, p, t);
            }
        }
    }
}

#endif