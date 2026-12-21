#ifndef sequencer_h
#define sequencer_h
#include <Arduino.h>

/*
esta clase tiene la gestión de la posicion de las pistas, cambios de patron etc
*/

#include "midiFilePlayer.h"
class sequencer
{
    private:
        // En la clase sequencer, sección private:
        MidiFilePlayer midiPlayer;  // Objeto directo, no puntero
        bool midiFileActive = false;
        uint32_t midiFileTick = 0;  // Contador global de ticks del archivo
    
    public:
    #ifdef TEST_SYSEX
    friend void tsxNotesText(char* s, size_t len);   // testSysex.h: lectura de notas y gates (NOTES)
    #endif
    
    ~sequencer(){};

    sequencer()
    {
        for(int i = 0; i < MAX_TRACKS; i++)
        {
            velocity[i] = 100;
            note[i] = 60;
        }
    };

    // En sequencer: MIDI file
    bool loadMidiFile(const char* filename) {
        
        // El clear() ahora se hace automáticamente dentro de loadMidiFile
        if (midiPlayer.loadMidiFile(filename)) {
            midiFileActive = true;
            midiFileTick = 0;
            return true;
        }
        
        // Si falla la carga, desactivar reproducción
        midiFileActive = false;
        return false;
    }


#include "modulation.h"

    void setTempo(float newTempo)
    {
        tempo = constrain(newTempo, 10.0, 300.0);
        ticMainRef = 2500000 / tempo; // prj.tempo; // semicorchea
        ticRef = ticMainRef ; // esto es para compatibilizar y LFO TEO
        ticSwingRef = (shuffleAmount * ticMainRef) / 300;

        // el delay sigue al tempo solo en Steps (fv bit 5 a 0); en Seconds no depende de él
        if(!bitRead(prj.fv, 5)) applyFxParams(DELAY_TIME_PARAM, prj.fxParams[DELAY_TIME_PARAM]);
        for(int t = 0; t < MAX_TRACKS; t++)
        {
            if(deviceInfo[t] & NEEDS_TEMPO)
            {
                waves[t]->setParam(SynthVoice::tempo__, constrain(tempo, 10, 255));
            }
        }
    }

    void clearTrigg(byte goTarget1 = TO_ALL)
    {
        if(goTarget1 > TO_STRAIGHT)
        {
            clockOutWrite(HIGH);
            if(prj.resetOutSettings >= RESET_PATTERN) resetOutWrite(HIGH);
        }

        for(int i = 0; i < MAX_TRACKS; i++)
        {
            // if((goTarget == TO_ALL || goTarget == bitRead(prj.swingTracks, i)) && lengControl[i] == 0 && outMon[i] == true)
            if((goTarget1 == TO_ALL || goTarget1 == bitRead(shuffledTrk, i)) && lengControl[i] == 0 && outMon[i] == true)
            {
                playSynth(i, false);
            }
        }
        writeTrigg();
    }

    // EUCLIDIANO
    // Modo de siempre (prj.fv bit 6 = 0): euclFunct escribe el ritmo en el patrón.
    // Modo máscara (bit 6 = 1, no destructivo): el ritmo se calcula aparte (euclMask) y se suma a los
    // steps del usuario al reproducir. Un golpe del euclidiano se puede borrar (STEP_ERASED_BIT en dot).
    // Esas marcas valen hasta el siguiente recálculo que cambie el ritmo: a mano se borran ya (UI); si lo
    // cambia la modulación (en el tic), el (pattern, track) se apunta en euclClearPending y dejan de contar
    // al momento sin tocar la PSRAM. Se borran de verdad en la UI (euclStepPress) o al guardar (flushEuclErased).
    inline bool euclErased(uint8_t p, uint8_t t, uint8_t s)
    {
        return bitRead(pat[p].trk[t].step[s].dot, STEP_ERASED_BIT) && !bitRead(euclClearPending[p], t);
    }

    FLASHMEM void clearEuclErased(uint8_t p, uint8_t t)
    {
        for(uint8_t s = 0; s < MAX_STEPS; s++) bitClear(pat[p].trk[t].step[s].dot, STEP_ERASED_BIT);
        bitClear(euclClearPending[p], t);
    }

    // borra las marcas pendientes de todos los patrones (antes de guardar o de cambiar de modo)
    FLASHMEM void flushEuclErased()
    {
        for(uint8_t p = 0; p <= MAX_PATTERNS; p++)
            while(euclClearPending[p] != 0) clearEuclErased(p, __builtin_ctz(euclClearPending[p]));
    }

    // lo que define el ritmo sin modulación: si no cambia, la máscara sigue valiendo
    inline uint32_t euclKeyOf(uint8_t t)
    {
        const tukraTrack& k = pat[actPatt[t]].trk[t];
        return k.euclDens | (k.euclRot << 8) | ((uint32_t)k.size << 16) | ((uint32_t)actPatt[t] << 24);
    }

    // edited = true cuando se ha cambiado a mano EUCLIDEAN, ROTATION o SIZE (desde la UI); en FLASHMEM, más abajo
    void euclFunct(byte track, bool edited = false); // euclidean calculator

    // euclidiano activo con modulación en EUCLIDEAN, ROTATION o SIZE: se recalcula en cada tic
    bool euclModulated(uint8_t t)
    {
        return (pat[actPatt[t]].trk[t].euclDens != 0)
            && ((chan[t].mod.p[EUCL_NUM_PARAM].source != 0 && chan[t].mod.p[EUCL_NUM_PARAM].amount != 0)
                || (chan[t].mod.p[EUCL_ROT_PARAM].source != 0  && chan[t].mod.p[EUCL_ROT_PARAM].amount != 0)
                || (chan[t].mod.p[SIZE_PARAM].source != 0 && chan[t].mod.p[SIZE_PARAM].amount != 0));
    }

    // modo máscara: ¿suena por el euclidiano el step actual del track? (euclMask ya al día)
    inline bool euclOn(uint8_t t)
    {
        return euclMaskMode() && pat[actPatt[t]].trk[t].euclDens != 0 && bitRead(euclMask[t], pos[t])
            && !euclErased(actPatt[t], t, pos[t]);
    }

    // chance del step actual; en modo máscara, con el euclidiano sumado (OR): el step del usuario manda
    uint8_t liveChance(uint8_t t)
    {
        uint8_t c = pat[actPatt[t]].trk[t].step[pos[t]].nChance;
        if(euclMaskMode() && pat[actPatt[t]].trk[t].euclDens != 0)
        {
            // sin modulación solo se recalcula si ha cambiado el patrón, EUCLIDEAN, ROTATION o SIZE
            // (con modulación ya lo ha hecho go() en este tic)
            if(!euclModulated(t) && euclKey[t] != euclKeyOf(t)) euclFunct(t);
            if(bitRead(euclMask[t], pos[t]) && !euclErased(actPatt[t], t, pos[t])) bitSet(c, STEP_ON_BIT);
        }
        return c;
    }

    // microGrid del step actual: un step que solo pone el euclidiano y no tiene dots suena en el primero
    inline uint8_t liveDot(uint8_t t)
    {
        const uint8_t d = pat[actPatt[t]].trk[t].step[pos[t]].dot & DOT_GRID_MASK;
        return (d == 0 && euclOn(t)) ? 1 : d;
    }

    // Nueva función: avance independiente del master track
    void advanceMasterTrack()
    {
        uint8_t mp = actPatt[MASTER_TRACK];
        
        if(divCount[MASTER_TRACK] < 0)
        {
            divCount[MASTER_TRACK] = pat[mp].master.div;
        }

        divCount[MASTER_TRACK]--;

        if(divCount[MASTER_TRACK] < 0)
        {
            pos[MASTER_TRACK]++;
            bool needToApplyModLanes = false;
            bool patternChanged = false;

            // tresillo: saltar el 4º golpe del grupo
            if(triplet && ((pos[MASTER_TRACK] + 1) % 4 == 0)) 
                pos[MASTER_TRACK]++;

            // --- CICLO COMPLETADO → cambio de patrón ---
            if(pos[MASTER_TRACK] > pat[mp].master.size)
            {
                pos[MASTER_TRACK] = 0;

                applyPendingMutes();

                if(prj.resetOutSettings == RESET_PATTERN)
                {
                    resetOutWrite(LOW);
                }

                pattCount++;

                // --- GESTIÓN DE PARTES ---
                if(pattCount > part[prj.actPart][PART_SIZE] - 1)
                {
                    if(nextPart != prj.actPart)
                    {
                        pattCount = 0;
                        prj.actPart = nextPart;
                    }
                    else if(prj.actPart != MAX_PARTS)
                    {
                        switch(part[prj.actPart][PART_PLAY_M])
                        {
                            case PART_PLAY_LOOP:
                                pattCount = 0;
                                break;
                            case PART_PLAY_LOOP_LAST:
                                pattCount--;
                                break;
                            case PART_PLAY_NEXT:
                                pattCount = 0;
                                nextPart = prj.actPart + 1;
                                if(nextPart >= MAX_PARTS) nextPart = 0;
                                prj.actPart = nextPart;
                                break;
                            case PART_PLAY_STOP:
                                stop();
                                return;
                        }
                    }
                    else pattCount = 0;
                }

                // --- CAMBIO DE PATRÓN ---
                if(multiPattern == false)
                {
                    // Calcular next_ (próximo patrón)
                    uint8_t next_;
                    if(pattCount + 1 < part[prj.actPart][PART_SIZE])
                    {
                        next_ = part[prj.actPart][pattCount + 1];
                    }
                    else if(nextPart != prj.actPart)
                    {
                        next_ = part[nextPart][0];
                    }
                    else if(part[prj.actPart][PART_PLAY_M] == PART_PLAY_LOOP)
                    {
                        next_ = part[prj.actPart][0];
                    }
                    else if(part[prj.actPart][PART_PLAY_M] == PART_PLAY_NEXT)
                    {
                        uint8_t tempNextPart = prj.actPart + 1;
                        if(tempNextPart >= MAX_PARTS) tempNextPart = 0;
                        next_ = part[tempNextPart][0];
                    }
                    else
                    {
                        next_ = part[prj.actPart][pattCount]; // LOOP_LAST o STOP: mismo patrón
                    }

                    if(part[prj.actPart][pattCount] != lastPatt || forcePattSync)
                    {
                        // forzamos el reset once en caso de que vengamos del multipattern:
                        if(forcePattSync == true)
                        {
                            lastPatt = MAX_PATTERNS;
                            forcePattSync = false;
                        }
                        restoreMasterLaneParams();
                        actPatt[MASTER_TRACK] = part[prj.actPart][pattCount];
                        fillMasterFlags(actPatt[MASTER_TRACK]);
                        needToApplyModLanes = true;
                        nextPatt[MASTER_TRACK] = next_;

                        for(int i = 0; i < MAX_TRACKS; i++)
                        {
                            restoreLaneParams(/* actPatt[i], */ i);
                            actPatt[i] = part[prj.actPart][pattCount];
                            echo[i].del = pat[actPatt[i]].trk[i].del;
                            fillFlags(actPatt[i], i);
                            endSlideIfEmpty(i);
                            tempDiv[i] = calcMod(i, CLOCK_DIV_PARAM, pat[actPatt[i]].trk[i].div);
                            playMode[i] = calcMod(i, PLAY_MODE_PARAM, pat[actPatt[i]].trk[i].playMode);
                            cycleCounter[i] = 0;
                            stepCounter[i] = 0;
                            nextPatt[i] = next_;
                        }
                    }
                    else if(next_ != actPatt[MASTER_TRACK])
                    {
                        nextPatt[MASTER_TRACK] = next_;
                        for(int i = 0; i < MAX_TRACKS; i++)
                        {
                            nextPatt[i] = next_;
                        }
                    }

                }
                else // multiPattern == true
                {
                    if(nextPatt[MASTER_TRACK] != actPatt[MASTER_TRACK])
                    {
                        restoreMasterLaneParams(/* actPatt[MASTER_TRACK] */);
                        actPatt[MASTER_TRACK] = nextPatt[MASTER_TRACK];
                        fillMasterFlags(actPatt[MASTER_TRACK]);
                        // applyMasterModLanes(actPatt[MASTER_TRACK], pos[MASTER_TRACK]);
                        // masterLanesApplied = true;
                        needToApplyModLanes = true;
                    }
                    //==================================//
                    // el siguiente bucle debería estar //
                    //dentro de los corchetes anteriores//
                    // si queremos que los tracks solo  //
                    // cambien de patron cuando lo haga //
                    //             el master            //
                    //==================================//
                    // pero enm realidad esta bien, solo cuando el master llega a su fin
                    // hay cambio de patron
                    for(int t = 0; t < MAX_TRACKS; t++)
                    {
                        if(nextPatt[t] != actPatt[t])
                        {
                            restoreLaneParams(/* actPatt[t], */ t);
                            actPatt[t] = nextPatt[t];
                            echo[t].del = pat[actPatt[t]].trk[t].del;
                            fillFlags(actPatt[t], t);
                            endSlideIfEmpty(t);
                            tempDiv[t] = calcMod(t, CLOCK_DIV_PARAM, pat[actPatt[t]].trk[t].div);
                            playMode[t] = calcMod(t, PLAY_MODE_PARAM, pat[actPatt[t]].trk[t].playMode);
                            cycleCounter[t] = 0;
                            stepCounter[t] = 0;
                        }
                    }
                   
                }

                // RESET si el patrón lo pide
                if(pat[actPatt[MASTER_TRACK]].master.masterReset == MASTER_RESET_ON ||
                   (pat[actPatt[MASTER_TRACK]].master.masterReset == MASTER_RESET_ONCE && actPatt[MASTER_TRACK] != lastPatt))
                {
                    resetSeq();
                    needToApplyModLanes = true;
                }

                patternChanged = (actPatt[MASTER_TRACK] != lastPatt);
                lastPatt = actPatt[MASTER_TRACK];
                // el patrón en cola ya ha entrado: la UI (editor de steps) debe mostrar el nuevo activo
                selPatt = masterSelect ? actPatt[MASTER_TRACK] : actPatt[selTrack];
            }

            // --- TRESILLOS (cada inicio de grupo de 4) ---
            if(pos[MASTER_TRACK] % 4 == 0)
            {
                if(bitRead(pat[actPatt[MASTER_TRACK]].master.triplets, pos[MASTER_TRACK] / 4) 
                    || forceTriplet == true)
                {
                    triplet = true;
                    ticCountMicro = 0;
                    ticCountTriplet = 0;
                    timerTriplet = 0;
                }
                else
                {
                    triplet = false;
                }
            }
        
            // if(masterLanesApplied == false)
            applyMasterModLanes(actPatt[MASTER_TRACK], pos[MASTER_TRACK]);

            // aplicar modLanes si hemos tenido reset o cambio de patrón:
            if(needToApplyModLanes == true)
            for(int t = 0; t < MAX_TRACKS; t++)
            {
                applyModLanes(actPatt[t], t, pos[t]);

                // comprobamos en trkScn por los plocks
                if(trkScn[t][TRKSCN_LFO_RESET] == LFO_RESET_TRACK)
                {
                    resetLfo[t] = true;
                }
            }

            // reset de LFOs ligado al master (comprobamos en trkScn por los plocks)
            if(pos[MASTER_TRACK] == 0)
            for(int t = 0; t < MAX_TRACKS; t++)
            {
                uint8_t lfoMode = trkScn[t][TRKSCN_LFO_RESET];
                if(lfoMode == LFO_RESET_PATTERN
                    || (lfoMode == LFO_RESET_ONCE && patternChanged == true))
                {
                    resetLfo[t] = true;
                }
            }
        }
    }

    void resetSeq()
    {
        for(int t = 0; t < MAX_TRACKS; t++)
        {
            tempSize[t] = calcMod(t, SIZE_PARAM, pat[actPatt[t]].trk[t].size);
            playMode[t] = calcMod(t, PLAY_MODE_PARAM, pat[actPatt[t]].trk[t].playMode);

            if((playMode[t] == PLAY_BACKWARD) 
                || (playMode[t] == PLAY_BACKWARD_REPEAT))
            {
                pos[t] = tempSize[t];
            }
            else
            {
                pos[t] = 0;
                dir[t] = true;
            }
            divCount[t] = -1;
        }

        // master track reset:
        pos[MASTER_TRACK] = 0;
        divCount[MASTER_TRACK] = -1;
    }

    enum GoTarget
    {
        TO_STRAIGHT,
        TO_SWING,
        TO_ALL,
    };

    void advanceStep(uint8_t t)
    {
        playMode[t] = calcMod(t, PLAY_MODE_PARAM, pat[actPatt[t]].trk[t].playMode);
        switch (playMode[t])
        {
            case PLAY_FORWARD:
            case PLAY_FORWARD_REPEAT:
                pos[t]++;
                if (pos[t] > tempSize[t])
                {
                    pos[t] = 0;
                    cycleCounter[t]++;
                    if(trkScn[t][TRKSCN_LFO_RESET] == LFO_RESET_TRACK)
                    {
                        resetLfo[t] = true;
                    }
                }
                break;
            case PLAY_BACKWARD:
            case PLAY_BACKWARD_REPEAT: 
                pos[t]--;
                if (pos[t] < 0)
                {
                    pos[t] = tempSize[t];
                    cycleCounter[t]++;
                    if(trkScn[t][TRKSCN_LFO_RESET] == LFO_RESET_TRACK)
                    {
                        resetLfo[t] = true;
                    }
                }
                break;
            case PLAY_PENDULUM: 
            case PLAY_PENDULUM_REPEAT: 
                if (dir[t] == true)
                {
                    pos[t]++;
                    if (pos[t] > tempSize[t])
                    {
                        pos[t] = tempSize[t];
                        dir[t] = false;
                        cycleCounter[t]++;
                    }
                }
                else
                {
                    pos[t]--;
                    if (pos[t] < 0)
                    {
                        pos[t] = 0;
                        dir[t] = true;
                        cycleCounter[t]++;
                        if(trkScn[t][TRKSCN_LFO_RESET] == LFO_RESET_TRACK)
                        {
                            resetLfo[t] = true;
                        }
                    }
                }
                break;
            case PLAY_RANDOM: 
            case PLAY_RANDOM_REPEAT: 
                pos[t] = uint8_t(random(tempSize[t] + 1));
                // este no tiene control de cycleCounter!!
                // si tenemos algún contador de steps por track deberíamos usarlo aqui...
                stepCounter[t]++;
                if(stepCounter[t] > tempSize[t])
                {
                    stepCounter[t] = 0;
                    cycleCounter[t]++;
                    if(trkScn[t][TRKSCN_LFO_RESET] == LFO_RESET_TRACK)
                    {
                        resetLfo[t] = true;
                    }
                }
                break;
        }
    }

    void go(uint8_t goTarget = TO_ALL) // avanzar un step
    {
        if(todoList != TODO_NOTHING) 
        switch(todoList)
        {
            case TODO_SAMPLE_RATE:
                newSampleRate = constrain(newSampleRate, 23230, 176400);
                setSampleRate(newSampleRate);
                todoList = TODO_NOTHING;
                break;
            case TODO_LFO_1_FRQ ...TODO_LFO_16_FRQ:
                lfoSys.getLfo(todoList - TODO_LFO_1_FRQ).setFrequency(trkScn[todoList - TODO_LFO_1_FRQ][TRKSCN_LFO_FREQ]);
                todoList = TODO_NOTHING;
                break;
            case TODO_LFO_1_RNG ...TODO_LFO_16_RNG:
                lfoSys.getLfo(todoList - TODO_LFO_1_RNG).setRange(trkScn[todoList - TODO_LFO_1_RNG][TRKSCN_LFO_RANGE]);
                todoList = TODO_NOTHING;
                break;
            case TODO_LFO_1_PHS ...TODO_LFO_16_PHS:
                lfoSys.getLfo(todoList - TODO_LFO_1_PHS).setPhaseOffset(trkScn[todoList - TODO_LFO_1_PHS][TRKSCN_LFO_PHASE]);
                todoList = TODO_NOTHING;
                break;
            case TODO_LFO_1_WAV ...TODO_LFO_16_WAV:
                lfoSys.getLfo(todoList - TODO_LFO_1_WAV).setWaveform(trkScn[todoList - TODO_LFO_1_WAV][TRKSCN_LFO_WAVE]);
                todoList = TODO_NOTHING;
                break;
            default:
                break;
        }

        if(needReset)
        {
            resetSeq();
            needReset = false;
        }
        // no hay reset, calculando posicion de los play head:
        else for(int t = 0; t < MAX_TRACKS; t++)
        {
            if(goTarget == TO_ALL || bitRead(shuffledTrk, t) == goTarget)
            {
                if(euclModulated(t))
                {
                    // generar patron euclidiano (calcula modulacion ya el solito)
                    euclFunct(t);
                }
                else tempSize[t] = calcMod(t, SIZE_PARAM, pat[actPatt[t]].trk[t].size);

                // pasado dentro de if (divCount[t] < 0)
                // pasar lo anterior tambien??
                if(divCount[t] < 0)
                {
                    // calcular modulacion 
                    tempDiv[t] = calcMod(t, CLOCK_DIV_PARAM, pat[actPatt[t]].trk[t].div);
                    divCount[t] = tempDiv[t];

                }

                divCount[t]--;

                if (divCount[t] < 0)
                {
                    advanceStep(t);
                    // PROCESAR ESTO X SEPARADO PERDMITE TRESILLOS Y STEP INDEPENDIENTE X CANAL
                    if(triplet && ((pos[t] + 1) % 4 == 0)) advanceStep(t);
                    
                    // aqui vamos a aplicar el modLane ya q tenemos la nueva pos[t]
                    applyModLanes(actPatt[t], t, pos[t]);
                }
            } // final if goTarget == to_all
        }// track loop end
        
        // --- MASTER TRACK ---
        if(goTarget > TO_STRAIGHT)
        {
            advanceMasterTrack();

            stepCount++;
            // con el pop-up de ALL TRACKS se sigue repintando: va dentro de la propia pantalla
            if((messageOn == NO_MESSAGE || messageOn == ALL_TRACKS_MESSAGE) && 
                ((selMenu != SAVE_PROJECT && selMenu != LOAD_PROJECT 
                && selMenu != LOAD_TEMPLATE && selMenu != ERASE_PROJECT) || specialUi == false))
            {
                displayNeedsUpdate = true;
            }
        }

        // ACORDES
        if(prj.chordSystem == CHORD_TRACK_DEF 
            && bitRead(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]], STEP_ON_BIT) == true)
        {
            makeChord(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]]);
        }
        else if(prj.chordSystem == CHORD_TRACK_EXPERT 
            && pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]] != 0)
        {
            projectScale[CHORDS_SCALE] = READFROM(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]], 0, 12);
            notesOnScale[CHORDS_SCALE] = __builtin_popcount(projectScale[CHORDS_SCALE]);
            int bitPos = READFROM(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]], 12, 4);
            for(int g = 0; g < notesOnScale[CHORDS_SCALE]; g++)
            {
                while(bitRead(projectScale[CHORDS_SCALE], bitPos) == false)
                {
                    bitPos++;
                    if(bitPos > 11) bitPos = 0;
                }
                scaleNotes[CHORDS_SCALE][g] = bitPos;
                bitPos++;
                if(bitPos > 11) bitPos = 0;
            }
            makeChordDerived();
        }
    } // GO end

    void play() // para pasar de stop a play
    {
        memset(euclKey, 0xFF, sizeof(euclKey)); // máscaras por calcular: el primer cálculo no borra nada
        // esto nos pone en el primer patron de la parte, pero y si
        // necesitamos un bucle si no hay multipattern?
        playIng = true;

        // Resetear y reactivar MIDI file player al dar play
        if (midiPlayer.getTotalEvents() > 0) {
            midiPlayer.reset();
            midiFileTick = 0;
            midiFileActive = true;  // ← REACTIVAR aquí
        }

        // Master track init:
        actPatt[MASTER_TRACK] = part[prj.actPart][0]; // mismo patrón inicial
        nextPatt[MASTER_TRACK] = actPatt[MASTER_TRACK];
        fillMasterFlags(actPatt[MASTER_TRACK]);
        for(int i = 0; i < MAX_TRACKS; i++)
        {
            if(!multiPattern)
            {
                actPatt[i] = part[prj.actPart][0];
                nextPatt[i] = actPatt[i];
                echo[i].del = pat[actPatt[i]].trk[i].del;
            }
            else
            {
                nextPatt[i] = actPatt[i];
                echo[i].del = pat[actPatt[i]].trk[i].del;
            }
            // una vez que está definido el patron de cada pista
            // llenamos los flags
            fillFlags(actPatt[i], i);
            cycleCounter[i] = 0;
            stepCounter[i] = 0;
        }
        lastPatt = actPatt[MASTER_TRACK];
        pattCount = 0;
        resetSeq();
        // despues de reset ya tenemos el pos[t] y aplicamos el modlane:
        applyMasterModLanes(actPatt[MASTER_TRACK], pos[MASTER_TRACK]);
        // play desde el principio: los plocks guardados en mute de la vez anterior ya no valen
        memset(muteLanePending, 0, sizeof(muteLanePending));
        for(int t = 0; t < MAX_TRACKS; t++)
        {
            applyModLanes(actPatt[t], t, pos[t]);

            // bug tempDiv: porque tempDiv se calcula en GO y esto va a grid directamente!
            tempDiv[t] = calcMod(t, CLOCK_DIV_PARAM, pat[actPatt[t]].trk[t].div);
        }

        if ((bitRead(pat[actPatt[MASTER_TRACK]].master.triplets, pos[0] / 4)) || (forceTriplet == true))
        {
            triplet = true;
            // glitch microgrid en 1er step de triplet
            ticCountMicro = 0; // microGrid
            ticCountTriplet = 0;
            timerTriplet = 0;
        }
        else triplet = false;

        ticCounter = 0;
        clocInCounter = 0; // para ext synch
        ticCountSwing = 0;
        stepCount = 0;
      

        microClock[0] = 0;
        microClock[1] = 0;
        lastGate_ = false;

        lfoSys.resetAll();

        // el timer aqui para ser mas molonetas...
        timerMain = 0;
        // esto es para internal clock:
        timerMainInternal = 0;

        if(prj.resetOutSettings == GATE_ON_STOP)
        {
            resetOutWrite(HIGH);
        }
        else
        {
            resetOutWrite(LOW);
        }

        // llamadas a la clase hardware:
        MIDI.sendStart();
        MIDI.sendClock();
        // midi extra para versiones v8 o superior
        MIDI2.sendStart();
        MIDI2.sendClock();

        if(clockSource != CLOCK_MIDI_USB_DEV)
        {
            usbMIDI.sendStart();
            usbMIDI.sendClock();
        }
        if(clockSource != CLOCK_MIDI_USB_HOST)
        {
            usbHostMidi.sendRealTime(usbMIDI.Start);
            usbHostMidi.sendRealTime(usbMIDI.Clock);
        }
        // meter aqui la gestion de acordes...

        if(prj.chordSystem == CHORD_TRACK_DEF && bitRead(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]], STEP_ON_BIT) == true)
        {
            makeChord(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]]);
        }
        else if(prj.chordSystem == CHORD_TRACK_EXPERT && pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]] != 0)
        {
            projectScale[CHORDS_SCALE] = READFROM(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]], 0, 12);

            // necesitamos otros parámetros por los instrumentos polifónicos
            notesOnScale[CHORDS_SCALE] = __builtin_popcount(projectScale[CHORDS_SCALE]);

            // root: extraer la nota raíz del chordTrack
            int bitPos = READFROM(pat[actPatt[MASTER_TRACK]].master.chordTrack[pos[MASTER_TRACK]], 12, 4);
            for(int g = 0; g < notesOnScale[CHORDS_SCALE]; g++)
            {
                while(bitRead(projectScale[CHORDS_SCALE], bitPos) == false)
                {
                    bitPos++;
                    if(bitPos > 11) bitPos = 0;
                }

                scaleNotes[CHORDS_SCALE][g] = bitPos;
                bitPos++; // avanzar al siguiente bit
                if(bitPos > 11) bitPos = 0;
            }
            makeChordDerived();
        }

        grid();

        // R E S E T fix
        // esto no se de que va...
        resetInRef = readResetIn(); // lectura reset
        needReset = false;

    }

    void contPlay() // para pasar de stop a play
    {
        playIng = true;

        fillMasterFlags(actPatt[MASTER_TRACK]);

        for(int i = 0; i < MAX_TRACKS; i++)
        {
            if(!multiPattern)
            {
                // llenamos los flags
                fillFlags(actPatt[i], i);
            }
        }
        applyMasterModLanes(actPatt[MASTER_TRACK], pos[MASTER_TRACK]);
        for(int t = 0; t < MAX_TRACKS; t++)
        {
            applyModLanes(actPatt[t], t, pos[t]);
        }

        // el timer aqui para ser mas molonetas...
        timerMain = 0;
        // esto es para internal clock:
        timerMainInternal = 0;

        if(prj.resetOutSettings == GATE_ON_STOP)
        {
            resetOutWrite(HIGH);
        }
        else
        if(prj.resetOutSettings == GATE_ON_PLAY)
        {
            resetOutWrite(LOW);
        }

        // llamadas a la clase hardware:
        MIDI.sendContinue();
        // midi extra para versiones v8 o superior
        MIDI2.sendContinue();

        if(clockSource != CLOCK_MIDI_USB_DEV)
        {
            usbMIDI.sendContinue();
        }
        if(clockSource != CLOCK_MIDI_USB_HOST)
        {
            usbHostMidi.sendRealTime(usbMIDI.Continue);
        }

    }

    void pause(); // parada con clock externo (fuera de la clase)
    void endSlideIfEmpty(uint8_t t); // al entrar un patrón: slide sin nota a la que ir (fuera de la clase)

    // mutes sincronizados pendientes (updateMutes): se aplican al acabar el patrón del master y al parar
    FLASHMEM void applyPendingMutes()
    {
        for(uint8_t i = 0; i < MAX_TRACKS && updateMutes != 0; i++)
        {
            if(bitRead(updateMutes, i) == false) continue;
            toggleMute(i);
            bitClear(updateMutes, i);
        }
    }

    void stop()
    {
        // p-locks del master (key, escala, tempo, shuffle, fx) a su valor del proyecto, como los de los tracks
        // más abajo; antes de poner clockSource a CLOCK_UNDEF: el de tempo solo se restaura con reloj interno
        restoreMasterLaneParams();

        // MIDI:
        MIDI.sendStop();
        // midi extra para versiones v8 o superior
        MIDI2.sendStop();
    
        if(clockSource != CLOCK_MIDI_USB_DEV)
        {
            usbMIDI.sendStop();
        }
        if(clockSource != CLOCK_MIDI_USB_HOST)
        {
            usbHostMidi.sendRealTime(usbMIDI.Stop);
        }

        clockSource = CLOCK_UNDEF; // CLOCK_MIDI_TRS;
        playIng = false;
        skipFirstClock = false;

        lastGate_ = false;

        for(int i = 0; i < MAX_TRACKS; i++)
        {
            playSynth(i, false);
            bitClear(triggOut, i);
            restoreLaneParams(/* actPatt[i], */ i);
        }
        // el patrón elegido a mano que esperaba al fin de patrón entra al parar, como los mutes; el siguiente
        // de una parte no (sin multipattern, uno elegido a mano deja la parte MAX_PARTS solo con él: ver setPart;
        // con SELECT se le añaden patrones y es una cadena, así que hay que mirar también el tamaño)
        const bool handPicked = !multiPattern && prj.actPart == MAX_PARTS && part[MAX_PARTS][PART_SIZE] == 1
            && part[MAX_PARTS][0] != actPatt[MASTER_TRACK];
        if(multiPattern || handPicked)
        {
            if(handPicked) pattCount = 0;
            for(int t = 0; t <= MAX_TRACKS; t++)
            {
                const uint8_t p = handPicked ? part[MAX_PARTS][0] : nextPatt[t];
                nextPatt[t] = p;
                if(p == actPatt[t]) continue;
                actPatt[t] = p;
                if(t == MASTER_TRACK) { fillMasterFlags(p); continue; }
                fillFlags(p, t);
                cycleCounter[t] = 0;
                stepCounter[t] = 0;
            }
        }
        applyPendingMutes(); // los mutes sincronizados que esperaban se hacen al parar
        stopSdOneShots(CH_MASK);
        writeTrigg();

        if(prj.resetOutSettings == GATE_ON_STOP)
        {
            resetOutWrite(LOW);
        }
        else if(prj.resetOutSettings == GATE_ON_PLAY)
        {
            resetOutWrite(HIGH);
        }

    }

    // monitor tipo 1 ("In & Trk"): patrón y track source suenan a la vez, en vez de que uno reemplace al otro
    bool dualMonitor(uint8_t t)
    {
        return (chan[t].monitor & 1) == true && (chan[t].monitor >> 1) == 1;
    }

    // trackSource[t] cae en un rango que hoy REEMPLAZA por completo al patrón (MIDI en vivo o track anterior)
    bool fullOverrideSource(uint8_t t)
    {
        return trackSource[t] < t || (trackSource[t] >= SOURCE_MIDI_1 && trackSource[t] <= SOURCE_MIDI_16);
    }

    // monitor tipo 2 ("Traspose"): nota, velocidad y gate SIEMPRE del patrón; el track source solo aporta un delta a la nota
    bool traspose(uint8_t t)
    {
        return (chan[t].monitor & 1) == true && (chan[t].monitor >> 1) == 2;
    }

    // los triggers del track salen de los steps de su patrón (fuente propia o LFO, monitor dual con una
    // fuente que reemplaza, o traspose); si no, salen de la fuente (otro track, MIDI...)
    inline bool ownPatternTriggers(uint8_t t)
    {
        return trackSource[t] == t || trackSource[t] >= SOURCE_LFO_1
            || (dualMonitor(t) && fullOverrideSource(t)) || traspose(t);
    }

    // delta (bipolar) a sumar a la nota del patrón en modo traspose, según el rango de trackSource[t]:
    // las fuentes ya bipolares (CV en v/oct, LFO, TRACKOUT) se usan tal cual; las que son "una nota"
    // (MIDI, NOTE, track anterior) se bipolarizan restando 60; el resto (VELOCITY, CONTROLLER_ENC, MIDI_CC) va unipolar
    int16_t transposeDelta(uint8_t t)
    {
        const uint8_t src = trackSource[t];
        if(src < t) return note[src] - 60; // track anterior
        switch(src)
        {
            case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                return lastMidiNote[src - SOURCE_MIDI_1] - 60;
            case SOURCE_LFO_1 ...SOURCE_LFO_16:
                return lfo[src - SOURCE_LFO_1];
            case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                return note[src - SOURCE_NOTE_1] - 60;
            case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                return velocity[src - SOURCE_VELOCITY_1];
            case SOURCE_CV_1 ...SOURCE_CV_6:
                return cvVoct[src - SOURCE_CV_1];
            case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                return trackOutCv[src - SOURCE_TRACKOUT_1];
            case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                return macro[src - SOURCE_CONTROLLER_ENC_1];
            case SOURCE_MIDI_CC_0 ...SOURCE_MIDI_CC_127:
                return storeMidiCC[src - SOURCE_MIDI_CC_0];
        }
        return 0;
    }

    // combina dos trackActivity (patrón propio + track fuente) en el modo dual:
    // cada valor codifica "hubo note-off" + "hubo note-on (trigg o gate)", aquí juntamos ambos componentes
    uint8_t combineActivity(uint8_t a, uint8_t b)
    {
        const bool off    = (a == ACT_NOTE_OFF || a == ACT_NOTE_OFF_NOTE_ON_TRIGG || a == ACT_NOTE_OFF_NOTE_ON_GATE)
                          || (b == ACT_NOTE_OFF || b == ACT_NOTE_OFF_NOTE_ON_TRIGG || b == ACT_NOTE_OFF_NOTE_ON_GATE);
        const bool gateOn = (a == ACT_NOTE_ON_GATE || a == ACT_NOTE_OFF_NOTE_ON_GATE)
                          || (b == ACT_NOTE_ON_GATE || b == ACT_NOTE_OFF_NOTE_ON_GATE);
        const bool triggOn= (a == ACT_NOTE_ON_TRIGG || a == ACT_NOTE_OFF_NOTE_ON_TRIGG)
                          || (b == ACT_NOTE_ON_TRIGG || b == ACT_NOTE_OFF_NOTE_ON_TRIGG);

        if(off) return gateOn ? ACT_NOTE_OFF_NOTE_ON_GATE : triggOn ? ACT_NOTE_OFF_NOTE_ON_TRIGG : ACT_NOTE_OFF;
        return gateOn ? ACT_NOTE_ON_GATE : triggOn ? ACT_NOTE_ON_TRIGG : ACT_QUIET;
    }

    // tic en un ciclo de 3 negras desde el PLAY, 1..72: así cuadran con el reloj todas las divisiones
    // del granular SYNC, también la de 18 tics (3 semicorcheas). go() ya ha sumado stepCount en el
    // primer tic de la negra, así que stepCount 1..4 es la negra 0
    uint8_t tic72() const { return (((stepCount + 3) >> 2) + 2) % 3 * 24 + ticCounter + 1; }

    void microGrid(byte goTarget = TO_ALL) // usa ticCountMicro como contador de micropulsos
    {
        if(goTarget == TO_STRAIGHT || goTarget == TO_ALL) 
        {
            controlNeedsUpdate = true;
            lfoSys.tick();
            for(int i = 0; i < 16; i++)
            {
                if(resetLfo[i] == true)
                {
                    resetLfo[i] = false;
                    lfoSys.getLfo(i).retrigger();
                }
                lfo[i] = lfoSys.getValue(i);
                if(!(deviceInfo[i] & NEEDS_UPDATE)) continue;
                // mute (sin fill): sin update__. LFO y CV Recorder se quedan en su ultimo valor
                // (el CV Recorder tampoco graba) y MIDI CC no manda; al quitar el mute siguen
                if(bitRead(mute, i) == true && fill[i] == false) continue;
                // LFO, MIDI CC, PolyGrains (SYNC): val = tic en un ciclo de 3 negras, 1..72 (el CvRecorder necesita su valor)
                if(chan[i].device != CV_RECORDER) waves[i]->setParam(SynthVoice::param_::update__, tic72());
                // necesitamos saber la entrada de CV!! 
                else 
                {
                    if(liveRecord == LIVE_RECORD_ON && selTrack == i)
                    {
                        const uint8_t cvInput_ = trkScn[i][TRKSCN_DEV_1 + CvRecorder::param_::setInput];
                        pat[actPatt[i]].trk[i].step[pos[i]].lanes[ticCountMicro % 6] = cvVoct[cvInput_] + 60;
                        waves[i]->setParam(SynthVoice::param_::update__, cvVoct[cvInput_] + 60);
                    }
                    else
                    {
                        uint8_t cvOutVal = pat[actPatt[i]].trk[i].step[pos[i]].lanes[ticCountMicro % 6];
                        if(cvOutVal == USE_STORED_VALUE) 
                        {
                            const uint8_t cvInput_ = trkScn[i][TRKSCN_DEV_1 + CvRecorder::param_::setInput];
                            cvOutVal = cvVoct[cvInput_] + 60;
                        }
                        waves[i]->setParam(SynthVoice::param_::update__, cvOutVal);
                    }
                }
            }
        }

        if(ticCountMicro % clockOutSettings == 0 && goTarget > TO_STRAIGHT)
        {
            clockOutWrite(LOW);
        }

        // Procesar MIDI file en los ticks 1-5
        if (midiFileActive && goTarget > TO_STRAIGHT) {
            // Calcular el tick actual (1-5 dentro de la semicorchea)
            uint32_t currentTick = midiFileTick + 
                    ((ticCountMicro % 6) * midiPlayer.getTicksPerStep() / 6);

            MidiFilePlayer::MidiEvent* event;
            while ((event = midiPlayer.checkNextEvent(currentTick)) != nullptr) {
                processMidiFileEvent(event);
            }
        }

        for (byte i = 0; i < MAX_TRACKS; i++) // i es track!
        {
            if(goTarget == TO_ALL || bitRead(shuffledTrk, i) == goTarget)
            if(bitRead(mute, i) == false || roll[i] == true)
            {   
                // mientras se graba una nota pulsada, la pista no se toca:
                if(liveRecord == LIVE_RECORD_ON && i == selTrack && lastGate_ == true) continue;   

                trackActivity[i] = ACT_QUIET;
                bool playSynth_ = false;

                if(ownPatternTriggers(i))
                {
                    // si el step está activo ...ya se comprobaron las probabilidades en grid():
                    if ((out[i] == true) 
                        &&  (
                                ((roll[i] == true) && (bitRead(defRollPatt[defRoll], ticCountMicro % 6))) 
                                ||
                                (bitRead(liveDot(i), ticCountMicro % 6) == true)
                            )
                    )
                    {
                        // fill button recorded here:
                        if(liveRecord == LIVE_RECORD_ON && roll[i] == true)
                        {
                            backupSystem.autoBackupTrack(i, actPatt[i]);
                            // grabación literal en microGrid:
                            bitWrite(pat[actPatt[i]].trk[i].step[pos[i]].dot, ticCountMicro % 6, bitRead(defRollPatt[defRoll], ticCountMicro % 6));
                           
                        }

                        if(lengControl[i] > 0) 
                        {
                            lengControl[i]--;
                            playSynth(i, false);
                            
                            if(lengControl[i] > 0) 
                            {
                                trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_GATE;
                            }
                            else
                            {
                                trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_TRIGG;
                            }
                        }
                        else
                        {
                            trackActivity[i] = ACT_NOTE_ON_TRIGG;
                        }
                        // LFO ARP 
                        // hace sobreprocesamiento, deberíamos guardar los valores 
                        // antes de modificarlos para esto
                        // if(pat[actPatt[i]].trk[i].arp.lfoMode == true)
                        // {
                        //     if(pat[actPatt[i]].trk[i].arp.lfoToNote != 0)
                        //     {
                        //         note[i] = processArp(note[i], i);
                        //         // cuantizaremos la nota
                        //         if(chan[i].followProjectScale == true)
                        //         {
                        //             note[i] = quantize(note[i]);
                        //         }
                        //     }
                        //     if(pat[actPatt[i]].trk[i].arp.lfoToVelocity != 0)
                        //     {
                        //         velocity[i] = processArpVel(velocity[i], i);
                        //     }
                        //     if(pat[actPatt[i]].trk[i].arp.lfoToLength != 0)
                        //     {
                        //         lengControl[i] = processArpLengh(lengControl[i], i);
                        //     }
                        // }
                        
                        outMon[i] = true;
                        if(trkScn[i][TRKSCN_LFO_RESET] == LFO_RESET_STEP)
                        {
                            lfoSys.getLfo(i).retrigger();
                            lfoSys.getValue(i);
                        }
                        
                        if(traspose(i) == false)
                        {
                            switch(trackSource[i])
                            {
                                case SOURCE_CV_1 ...SOURCE_CV_6:
                                    // ajustar aqui para v/oct!!!
                                    note[i] = constrain(cvVoct[trackSource[i] - SOURCE_CV_1] + 60, 0, 127);
                                    break;
                                case SOURCE_LFO_1 ...SOURCE_LFO_16:
                                    // tomamos el rango bipolar del lfo:
                                    note[i] = constrain(lfo[trackSource[i] - SOURCE_LFO_1] + 63, 0, 127);
                                    break;
                                case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                                    note[i] = note[trackSource[i] - SOURCE_NOTE_1];
                                    break;
                                case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                                    note[i] = velocity[trackSource[i] - SOURCE_VELOCITY_1];
                                    break;
                                case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                                    note[i] = macro[trackSource[i] - SOURCE_CONTROLLER_ENC_1];
                                    break;
                                case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                                    // esta variable va de -127 a + 127, tomamos el rango bipolar central:
                                    note[i] = constrain(trackOutCv[trackSource[i] - SOURCE_TRACKOUT_1] + 63, 0, 127);
                                    break;
                                case SOURCE_MIDI_CC_0 ...SOURCE_MIDI_CC_127:
                                    note[i] = storeMidiCC[trackSource[i] - SOURCE_MIDI_CC_0];
                                    break;
                            }
                        }

                        playSynth_ = true;

                        inputDelay(echo[i], note[i], velocity[i], lengControl[i]);

                    }
                    else // no hay microSteps ni roll ...midi delay
                    {
                        midiNote tempNote = processDelay(echo[i], chan[i].followProjectScale);
                        if(tempNote.noteOn)
                        {
                            // si la nota anterior no ha terminado aún:
                            if(lengControl[i] > 0) 
                            {
                                // ajustes para tempNote.length
                                playSynth(i, false);

                                if(tempNote.length > 0) 
                                {
                                    trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_GATE;
                                }
                                else
                                {
                                    trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_TRIGG;
                                }
                            }
                            else
                            {
                                trackActivity[i] = ACT_NOTE_ON_TRIGG;
                            }

                            outMon[i] = true;
        
                            out[i] = true;
                            note[i] = tempNote.note;
                            velocity[i] = tempNote.vel;
                            lengControl[i] = tempNote.length;
                            playSynth_ = true;
                        }
                        else // es step no resulta activo:
                        {
                            if(lengControl[i] > 0)
                            {
                                lengControl[i]--;
                                if(lengControl[i] == 0)
                                {
                                    playSynth(i, false);
                                    trackActivity[i] = ACT_NOTE_OFF;
                                }
                                outMon[i] = false;
                            }
                            else outMon[i] = false;
                        }
                    }
                }
                if(trackSource[i] < i && traspose(i) == false)
                {
                    // en modo dual el bloque de patrón propio (arriba) ya dejó su propia actividad;
                    // la guardamos para combinarla al final en vez de que la fuente la pise sin más
                    const bool ownOut = out[i];
                    const bool ownOutMon = outMon[i];
                    const uint8_t ownActivity = trackActivity[i];

                    trackActivity[i] = trackActivity[trackSource[i]];
                    out[i] = out[trackSource[i]];
                    outMon[i] = outMon[trackSource[i]];

                    if(trackActivity[i] >= ACT_NOTE_OFF)
                    {
                        playSynth(i, false);
                    }

                    if(trackActivity[i] != ACT_NOTE_OFF && trackActivity[i] != ACT_QUIET)
                    {
                        note[i] = note[trackSource[i]];
                        velocity[i] = velocity[trackSource[i]];
                        lengControl[i] = lengControl[trackSource[i]];
                        playSynth_ = true;
                        // delay midi para external stuff
                        inputDelay(echo[i], note[i], velocity[i], lengControl[i]);
                    }
                    else{
                        midiNote tempNote = processDelay(echo[i], chan[i].followProjectScale);
                        if(tempNote.noteOn)
                        {
                            // si la nota anterior no ha terminado aún:
                            if(lengControl[i] > 0) 
                            {
                                // aqui tengo algunas dudas con el lengthcontrol...
                                // como viene p`rocesado del track anterior no hago --

                                playSynth(i, false);
                                if(tempNote.length > 0) 
                                {
                                    trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_GATE;
                                }
                                else
                                {
                                    trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_TRIGG;
                                }
                            }
                            else
                            {
                                trackActivity[i] = ACT_NOTE_ON_TRIGG;
                            }

                            outMon[i] = true;
        
                            out[i] = true;
                            note[i] = tempNote.note;
                            velocity[i] = tempNote.vel;
                            lengControl[i] = tempNote.length;
                            playSynth_ = true;
                        }
                    }

                    if(dualMonitor(i))
                    {
                        trackActivity[i] = combineActivity(ownActivity, trackActivity[i]);
                        out[i] = ownOut || out[i];
                        outMon[i] = ownOutMon || outMon[i];
                    }
                }

                if(playSynth_ == true)
                {
                    if(chan[i].followProjectScale != 0)
                    {
                        note[i] = quantize(note[i], projectScale[chan[i].followProjectScale]);
                    }
                    playSynth(i, true);
                }
            }
        }
        writeTrigg();
        if(goTarget == TO_ALL || goTarget == TO_STRAIGHT)
        {
            timerTrigger = 0;
            trigg = true;
        }
        if(goTarget == TO_ALL || goTarget == TO_SWING)
        {
            timerTriggerSwing = 0;
            triggSwing = true;
        }

        // MIDI file player
        // Al FINAL de microGrid(), cuando ticCountMicro llega a 5:
        if (ticCountMicro % 6 == 5 && midiFileActive) {
            midiFileTick += midiPlayer.getTicksPerStep();
        }
    }

    void grid(byte goTarget = TO_ALL)
    {
        if(goTarget == TO_STRAIGHT || goTarget == TO_ALL) 
        {
            controlNeedsUpdate = true;
            lfoSys.tick();
            for(int i = 0; i < MAX_TRACKS; i++)
            {
                if(resetLfo[i] == true)
                {
                    resetLfo[i] = false;
                    lfoSys.getLfo(i).retrigger();
                }
                lfo[i] = lfoSys.getValue(i);
                
                #ifdef ARK_DEBUG
                // if(i == 0) {
                //     Serial.print("LFO 1: ");
                //     Serial.println(lfo[i]);    
                // }
                #endif

                if(!(deviceInfo[i] & NEEDS_UPDATE)) continue;
                // mute (sin fill): sin update__. LFO y CV Recorder se quedan en su ultimo valor
                // (el CV Recorder tampoco graba) y MIDI CC no manda; al quitar el mute siguen
                if(bitRead(mute, i) == true && fill[i] == false) continue;
                // LFO, MIDI CC, PolyGrains (SYNC): val = tic en un ciclo de 3 negras, 1..72 (el CvRecorder necesita su valor)
                if(chan[i].device != CV_RECORDER) waves[i]->setParam(SynthVoice::param_::update__, tic72());
                else 
                {
                    if(liveRecord == LIVE_RECORD_ON && selTrack == i)
                    {
                        const uint8_t cvInput_ = trkScn[i][TRKSCN_DEV_1 + CvRecorder::param_::setInput];
                        pat[actPatt[i]].trk[i].step[pos[i]].lanes[ticCountMicro % 6] = cvVoct[cvInput_] + 60;
                        waves[i]->setParam(SynthVoice::param_::update__, cvVoct[cvInput_] + 60);
                    }
                    else
                    {
                        uint8_t cvOutVal = pat[actPatt[i]].trk[i].step[pos[i]].lanes[ticCountMicro % 6];
                        if(cvOutVal == USE_STORED_VALUE) 
                        {
                            const uint8_t cvInput_ = trkScn[i][TRKSCN_DEV_1 + CvRecorder::param_::setInput];
                            cvOutVal = cvVoct[cvInput_] + 60;
                        }
                        waves[i]->setParam(SynthVoice::param_::update__, cvOutVal);
                    }
                }
            }
        }

        if(prj.resetOutSettings >= RESET_CLOCK_DIVIDED && (stepCount % (prj.resetOutSettings - RESET_ONCE) == 0))
        {
            resetOutWrite(LOW);
        }

        if(goTarget > TO_STRAIGHT)
        {
            if (clockOutSettings >= 6) 
            {
                if (stepCount % (clockOutSettings / 6) == 0) 
                {
                    clockOutWrite(LOW);
                }
            }
            else
            {
                clockOutWrite(LOW); // Para valores < 24, se maneja en microGrid
            }
        }

        
        // Procesar MIDI file en el tick 0
        if (midiFileActive && goTarget > TO_STRAIGHT) {
            // Este es el tick 0 de la semicorchea
            uint32_t currentTick = midiFileTick;
            
            MidiFilePlayer::MidiEvent* event;
            while ((event = midiPlayer.checkNextEvent(currentTick)) != nullptr) {
                processMidiFileEvent(event);
            }
        }

        for (int i = 0; i < MAX_TRACKS; i++) // i es el track
        {   
            if(goTarget == TO_ALL || bitRead(shuffledTrk, i) == goTarget)
            if(bitRead(mute, i) == false || fill[i] == true)
            {
                // hacer que la grabacion borre...
                if(liveRecord == LIVE_RECORD_ON && i == selTrack && lastGate_ == true)
                {
                    if(pos[i] != lastPos_)
                    {
                        pat[actPatt[i]].trk[i].step[pos[i]].note = lastNote_;
                        pat[actPatt[i]].trk[i].step[pos[i]].nChance = 0;
                    }
                    continue;
                } 
                trackActivity[i] = ACT_QUIET;
                bool playSynth_ = false;

                // TRACK SOURCE
                if(ownPatternTriggers(i))
                {
                    // los parámetros de track son calculados aqui, una vez por step
                    // (los de audio a cada microStep si hay algo ahi...)
                    if((    
                        // esto popdríamos dejarlo porque haría que el setting de step repeat no fuese afectado por la modulacion del play mode
                            ((divCount[i] < 0) || pat[actPatt[i]].trk[i].playMode > PLAY_RANDOM) // -> step repeat

                            && 
                            (checkChance(liveChance(i), i) == true)
                        ) 
                        ||
                        (fill[i] == true)    
                    )
                    {
                        // solo si el paso cumple todas las normas:
                        out[i] = true;
                        // si la nota anterior no ha terminado aún:
                        if(lengControl[i] > 0)
                        {
                            playSynth(i, false);
                            trackActivity[i] = ACT_NOTE_OFF;
                        }
                        // comprobamos el dot 0:
                        if((fill[i] == true) || (liveDot(i) != 0))
                        {
                            const bool dot0 = (fill[i] == true) || bitRead(liveDot(i), 0);
                            
                            if(dot0)
                            {
                                outMon[i] = true; 
                                
                                if(trkScn[i][TRKSCN_LFO_RESET] == LFO_RESET_STEP)
                                {
                                    lfoSys.getLfo(i).retrigger();
                                    lfoSys.getValue(i);
                                }
                            }

                            if(fillIso && bitRead(rawLiveHeld, i))
                            {
                                // fill desde el teclado isomórfico: note[i] es la de la tecla, no la del step
                            }
                            else if(trackSource[i] == i || (dualMonitor(i) && fullOverrideSource(i)) || traspose(i))
                            {
                                note[i] = calcProbRange(pat[actPatt[i]].trk[i].step[pos[i]].note, pat[actPatt[i]].trk[i].step[pos[i]].noteProb); // refinar calcProbRange!!
                            }
                            else 
                            {
                                switch(trackSource[i])
                                {
                                    case SOURCE_CV_1 ...SOURCE_CV_6:
                                        // ajustar aqui para v/oct!!!
                                        note[i] = constrain(cvVoct[trackSource[i] - SOURCE_CV_1] + 60, 0, 127);
                                        break;
                                    case SOURCE_LFO_1 ...SOURCE_LFO_16:
                                        // tomamos el rango bipolar del lfo:
                                        note[i] = constrain(lfo[trackSource[i] - SOURCE_LFO_1] + 63, 0, 127);
                                        break;
                                    case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                                        note[i] = note[trackSource[i] - SOURCE_NOTE_1];
                                        break;
                                    case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                                        note[i] = velocity[trackSource[i] - SOURCE_VELOCITY_1];
                                        break;
                                    case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                                        note[i] = macro[trackSource[i] - SOURCE_CONTROLLER_ENC_1];
                                        break;
                                    case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                                        // esta variable va de -127 a + 127, tomamos el rango bipolar central:
                                        note[i] = constrain(trackOutCv[trackSource[i] - SOURCE_TRACKOUT_1] + 63, 0, 127);
                                        break;
                                    case SOURCE_MIDI_CC_0 ...SOURCE_MIDI_CC_127:
                                        note[i] = storeMidiCC[trackSource[i] - SOURCE_MIDI_CC_0];
                                        break;
                                }
                                
                                #ifdef ARK_DEBUG
                                // Serial.print("nota con CV número:");
                                // Serial.print(trackSource[i] - SOURCE_CV_1);
                                // Serial.print(", valor:");
                                // Serial.print(cvVoct[trackSource[i] - SOURCE_CV_1]);
                                // Serial.print(", note:");
                                // Serial.println(note[i]);
                                #endif
                            }

                            velocity[i] = calcProbRange(pat[actPatt[i]].trk[i].step[pos[i]].vel, pat[actPatt[i]].trk[i].step[pos[i]].velProb);
                            lengControl[i] = calcProbRange(pat[actPatt[i]].trk[i].step[pos[i]].leng, pat[actPatt[i]].trk[i].step[pos[i]].lengProb) 
                                                        * ((tempDiv[i] * (pat[actPatt[i]].trk[i].playMode < PLAY_FORWARD_REPEAT)) + 1); 
                            
                            // LFO ARP - esto  después de procesar la velocidad...
                            if(pat[actPatt[i]].trk[i].arp.lfoMode == true)
                            {
                                if(pat[actPatt[i]].trk[i].arp.lfoToNote != 0)
                                {
                                    note[i] = processArp(note[i], i);
                                }
                                if(pat[actPatt[i]].trk[i].arp.lfoToVelocity != 0)
                                {
                                    velocity[i] = processArpVel(velocity[i], i);
                                }
                                if(pat[actPatt[i]].trk[i].arp.lfoToLength != 0)
                                {
                                    lengControl[i] = processArpLengh(lengControl[i], i);
                                }
                            }

                            if(traspose(i))
                            {
                                note[i] = constrain((int16_t)note[i] + transposeDelta(i), 0, 127);
                            }

                            roll[i] = checkChance(pat[actPatt[i]].trk[i].step[pos[i]].rChance, i) || forceRoll[i];
                            // con roll (del step o del fill), la nota acaba antes del siguiente golpe: si no, el note off y
                            // el note on caen en el mismo tic y la salida de gate se queda ligada. Golpes cada 3, 2 o 1 tics
                            // (defRollPatt): duración máxima 2, 1 o 0 (trigger). Solo al reproducir; el slide 303 la alarga después
                            if(roll[i] == true)
                            {
                                if(lengControl[i] > 2 - defRoll) lengControl[i] = 2 - defRoll;
                            }
                            // fill sin roll: como mucho 5 tics (un step menos uno), para que cada golpe se oiga separado y al
                            // soltar FILL no quede la cola de una nota larga. El fill va siempre en la rejilla normal (cada 6
                            // tics), también con el tempo dividido, que solo multiplica la duración
                            else if(fill[i] == true && lengControl[i] > 5) lengControl[i] = 5;

                            if(dot0)
                            {
                                if(lengControl[i] > 0)
                                {
                                    trackActivity[i] += ACT_NOTE_ON_GATE;
                                }
                                else
                                {
                                    trackActivity[i] += ACT_NOTE_ON_TRIGG;
                                }
                            }
                            
                            
                            if(bitRead(prj.fv, 0) == false) // != SLIDE_MODE_303)
                            {
                                slide[i] = checkChance(pat[actPatt[i]].trk[i].step[pos[i]].sChance, i);
                            }
                            else
                            {
                                slide[i] = nextSlide[i];
                                nextSlide[i] = checkChance(pat[actPatt[i]].trk[i].step[pos[i]].sChance, i);
                                if(nextSlide[i] == true) lengControl[i] = 0b0111111111111111;
                            }

                            // fill button recorded here, roll recorded in microGrid():
                            if(liveRecord == LIVE_RECORD_ON) 
                            {
                                if(fill[i] == true)
                                {
                                    backupSystem.autoBackupTrack(i, actPatt[i]);

                                    bitSet(pat[actPatt[i]].trk[i].step[pos[i]].dot, 0);
                                    bitSet(pat[actPatt[i]].trk[i].step[pos[i]].nChance, STEP_ON_BIT);
                                    // desde el teclado isomórfico se graba también la nota de la tecla
                                    if(fillIso && bitRead(rawLiveHeld, i)) pat[actPatt[i]].trk[i].step[pos[i]].note = note[i];
                                }
                            }
                            
                            if(dot0)
                            {
                                playSynth_ = true;
                                inputDelay(echo[i], note[i], velocity[i], lengControl[i]);
                            }

              
                        }
                    }
                    else // no hay nota, pasamos al midi delay
                    {
                        midiNote tempNote = processDelay(echo[i], chan[i].followProjectScale);
                        if(tempNote.noteOn)
                        {
                            out[i] = true;
                            outMon[i] = true;
                            // si la nota anterior no ha terminado aún:
                            if(lengControl[i] > 0)
                            {
                                playSynth(i, false);
                                if(tempNote.length > 0)
                                {
                                    trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_GATE;
                                }
                                else trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_TRIGG;
                            }
                            else 
                            {
                                if(tempNote.length > 0)
                                trackActivity[i] = ACT_NOTE_ON_GATE;
                                else
                                trackActivity[i] = ACT_NOTE_ON_TRIGG;
                            }
                            note[i] = tempNote.note;
                            velocity[i] = tempNote.vel;
                            lengControl[i] = tempNote.length;
                            playSynth_ = true;
                        }
                        else // el step no resulta activo:
                        {
                            out[i] = false; 
                            if(lengControl[i] > 0)
                            {
                                lengControl[i]--;
                                if(lengControl[i] == 0)
                                {
                                    playSynth(i, false);
                                    trackActivity[i] = ACT_NOTE_OFF;
                                }
                                outMon[i] = false;
                            }
                            else outMon[i] = false;
                        }
                    }
                }

                if(trackSource[i] < i && traspose(i) == false)
                {
                    // en modo dual el bloque de patrón propio (arriba) ya dejó su propia actividad;
                    // la guardamos para combinarla al final en vez de que la fuente la pise sin más
                    const bool ownOut = out[i];
                    const bool ownOutMon = outMon[i];
                    const uint8_t ownActivity = trackActivity[i];

                    trackActivity[i] = trackActivity[trackSource[i]];
                    out[i] = out[trackSource[i]];
                    outMon[i] = outMon[trackSource[i]];

                    if(trackActivity[i] >= ACT_NOTE_OFF)
                    {
                        playSynth(i, false);
                    }

                    if(trackActivity[i] != ACT_NOTE_OFF && trackActivity[i] != ACT_QUIET)
                    {
                        note[i] = note[trackSource[i]];
                        velocity[i] = velocity[trackSource[i]];
                        lengControl[i] = lengControl[trackSource[i]];
                        playSynth_ = true;
                        inputDelay(echo[i], note[i], velocity[i], lengControl[i]);
                    }
                    else 
                    {
                        midiNote tempNote = processDelay(echo[i], chan[i].followProjectScale);
                        if(tempNote.noteOn)
                        {

                            out[i] = true;
                            outMon[i] = true;
                            // si la nota anterior no ha terminado aún:
                            if(lengControl[i] > 0)
                            {
                                playSynth(i, false);
                                if(tempNote.length > 0)
                                trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_GATE;
                                else
                                trackActivity[i] = ACT_NOTE_OFF_NOTE_ON_TRIGG;
                            }
                            else
                            {
                                if(tempNote.length > 0)
                                trackActivity[i] = ACT_NOTE_ON_GATE;
                                else
                                trackActivity[i] = ACT_NOTE_ON_TRIGG;
                            }
                            note[i] = tempNote.note;
                            velocity[i] = tempNote.vel;
                            lengControl[i] = tempNote.length;
                            playSynth_ = true;
                        }
                    }

                    if(dualMonitor(i))
                    {
                        trackActivity[i] = combineActivity(ownActivity, trackActivity[i]);
                        out[i] = ownOut || out[i];
                        outMon[i] = ownOutMon || outMon[i];
                    }
                }

                if(i == 0 && prj.chordSystem == CHORD_TRACK_FROM_1ST_TRACK && out[i] == true)
                {
                    // deberíamos cuantizar esta nota??
                    makeChord(note[i]);
                }
                // despues del acorde, por si tenemos chords device en trak1 y chords->master track...
                // tambien podriamos quiatarlo pata freeze...

                if(playSynth_ == true)
                {
                    if(chan[i].followProjectScale != 0)
                    {
                        note[i] = quantize(note[i], projectScale[chan[i].followProjectScale]);
                    }
                    playSynth(i, true);
                    contModLanes[i] = 0;
                }
                else if(contModLanes[i] != 0) applyContModLanes(i);
            }
        } // track loop end
        
        writeTrigg();
        if(goTarget == TO_ALL || goTarget == TO_STRAIGHT)
        {
            timerTrigger = 0;
            trigg = true;
        }
        if(goTarget == TO_ALL || goTarget == TO_SWING)
        {
            timerTriggerSwing = 0;
            triggSwing = true;

#ifdef ARK_DEBUG
            // Serial.print("cvMix (interpolacion de cv): ");
            // Serial.println(cvMix);
#endif
        }
        
    }

    inline void tickMicroClock(byte goTarget)
    {
        if(goTarget == TO_ALL) { microClock[0]++; microClock[1]++; }
        else microClock[goTarget]++;
    }

    void ticProcess() // procesar el tiempo de manera unificada (triplet/swing/normal)
    {
        if (ticCounter >= 24) // NEGRAS
        {
            ticCounter = 0; // midi counter
            ticCountSwing = 0;
            ticCountTriplet = 0;
            ticCountMicro = 0; // microGrid

            if(todoList != TODO_NOTHING)
            switch(todoList)
            {
                case TODO_HALF_TEMPO:
                    applyTempoX(true);
                    todoList = TODO_NOTHING;
                    break;
                case TODO_DOUBLE_TEMPO:
                    applyTempoX(false);
                    todoList = TODO_NOTHING;
                    break;
                case TODO_SHUFFLED_TRACKS:
                    shuffledTrk = prj.swingTracks;
                    break;
            }
        }

        if (triplet)
        {
            if (ticCounter % (8 * tempoCoef) == 0) // 16th
            { 
                ticCountMicro = 0; // microGrid
                ticCountTriplet = 0;
                ticTripletRef = timerTriplet;
                timerTriplet = 0;
                tickMicroClock(TO_ALL);
                go();
                grid();
            }
            else if(ticCounter % (4 * tempoCoef) == 0) // redoble sencillo
            {
                ticCountMicro = 3;
                ticCountTriplet = 3;
                ticTripletRef = timerTriplet;
                timerTriplet = 0;
                tickMicroClock(TO_ALL);
                microGrid();
            }
        }
        else if(shuffleAmount > 0) // con swing
        {
            if (ticCounter % (12 * tempoCoef) == 0) // 8th
            {
                ticCountMicro = 0; // microGrid
                ticCountSwing = ticCounter;
                tickMicroClock(TO_ALL);
                go();
                grid();
            }
            else // para canales sin swing
            if(ticCounter % (6 * tempoCoef) == 0) //16th
            {
                ticCountMicro = ticCounter / tempoCoef;
                tickMicroClock(TO_STRAIGHT);
                go(TO_STRAIGHT);
                grid(TO_STRAIGHT);
            }
            else if (ticCounter % tempoCoef == 0)
            {
                ticCountMicro = ticCounter / tempoCoef;
                tickMicroClock(TO_STRAIGHT);
                microGrid(TO_STRAIGHT); 
            }
        }
        else // no swing, no triplet
        {
            if (ticCounter % (6 * tempoCoef) == 0) // 16th
            {
                ticCountMicro = ticCounter / tempoCoef;
                ticCountSwing = ticCounter;
                tickMicroClock(TO_ALL);
                go();
                grid();
            }
            else if(ticCounter % tempoCoef == 0) // microGrid
            {
                ticCountMicro = ticCounter / tempoCoef;
                tickMicroClock(TO_ALL);
                microGrid();
            }
        }
    }
    
    void mainCheck()
    {
        // R E S E T check solo si el clock no es EXT

        bool tempB = readResetIn();
        // solo si ha cambiado :
        if(tempB != resetInRef)
        {
            resetInRef = tempB;
            
            switch(prj.resetInSettings)
            {
                case GATE_ON_PLAY:
                    if(resetInRef == true)
                    {
                        if(playIng == false) // && clockSource == CLOCK_UNDEF)
                        {
                            clockSource = CLOCK_INTERNAL;
                            play();
                        }
                    }
                    else if (clockSource == CLOCK_INTERNAL) // clockInRef == false
                    {
                        stop();
                        return;
                    }
                    break;
                case GATE_ON_STOP:
                    if(resetInRef == false)
                    {
                        if(playIng == false) // && clockSource == CLOCK_UNDEF)
                        {
                            clockSource = CLOCK_INTERNAL;
                            play();
                        }
                    }
                    else if (clockSource == CLOCK_INTERNAL) // clockInRef == true
                    {
                        stop();
                        return;
                    }
                    break;
                default: // RESET_PATTERN
                    needReset = resetInRef;
                    // esto sería hard reset
                    // if(resetInRef == true) resetSeq();
                    break;
            }
        }
        // }


        //==========================//
        //      Reloj Externo       //
        //==========================//
        // esta funcion serviría para todos los 'clock in set'
        if(clockSource == CLOCK_UNDEF || clockSource == CLOCK_EXTERNAL)
        {
            if (checkClockIn())
            {
                if(!playIng)
                {
                    if(clockSource == CLOCK_UNDEF)
                    {
                        clockSource = CLOCK_EXTERNAL;
                        play();
                    }
                    // else si el reloj es externo no hacemos nada
                }
                else // clockIn && playIng == true && CLOCK_EXTERNAL
                {
                    ticMainRef = timerMain;
                    timerMain = 0;
                    clocInCounter += (6 / clockInSettings);
                    ticCounter = clocInCounter; // este es el contador literal de la rejilla,
                    ticProcess();
                    if(clocInCounter >= 24)
                    {
                        clocInCounter = 0;
                    }
                    MIDI.sendClock();
                    // midi extra para versiones v8 o superior
                    MIDI2.sendClock();
    
                    usbMIDI.sendClock();
                    usbHostMidi.sendRealTime(usbMIDI.Clock);
                }
                
                ticRef = ticMainRef / (6 / clockInSettings);
                ticSwingRef = ((shuffleAmount * ticRef) / 300);
                // detector de tempo:
                smoothedTicRef = (smoothedTicRef * 0.9f ) + (ticRef * 0.1f); 
                float calculatedTempo = 60000000.0f / (smoothedTicRef * 24.0f);
                if(abs(tempo - calculatedTempo) >= 0.1) // sin histéresis
                {
                    setTempo(calculatedTempo);
                }
            }
            else if (clockSource == CLOCK_EXTERNAL) // && playIng == true) // el tempo no es interno, se lee la entrada del reloj
            {
                // cálculo de los glopes que NO vienen definidos por el trigger in:
                if (((ticCounter + 1) % (6 / clockInSettings) != 0) && (timerMain > ticRef * ((ticCounter + 1) % (6 / clockInSettings))))
                {
                    ticCounter++;
    
                    MIDI.sendClock();
                    // midi extra para versiones v8 o superior
                    MIDI2.sendClock();
    
                    usbMIDI.sendClock();
                    usbHostMidi.sendRealTime(usbMIDI.Clock);
    
                    ticProcess();
                }
            }   // fin external clock
        }
        //================================//
        //   R E L O G   I N T E R N O    //
        //================================//
        else if (clockSource == CLOCK_INTERNAL)
        {
            // cambio del reloj acumulativo, para que no se pare a los 70 minutos:
            if (timerMainInternal >= ticMainRef)
            {
                seqTimer = 0;
                ticCounter++;
                timerMain = 0;
                timerMainInternal -= ticMainRef;
                MIDI.sendClock();
                // midi extra para versiones v8 o superior
                MIDI2.sendClock();
    
                usbMIDI.sendClock();
                usbHostMidi.sendRealTime(usbMIDI.Clock);
                ticProcess();

            }
        }

        //===========================//
        //    M I D I   S Y N C H    //
        //===========================// 

        if(usbHostMidi.read()) 
        {
            if(midiMonitorActive == true)
            {
                logMidiMessage(PORT_USB_HOST, &usbHostMidi);
            }
        }
        if(usbMIDI.read())
        {
            if(midiMonitorActive == true)
            {
                logMidiMessage(PORT_USB_DEV, &usbMIDI);
            }
        }
        if(MIDI.read())
        {
            if(midiMonitorActive == true)
            {
                logMidiMessage(PORT_TRS, &MIDI);
            }
        }
        if(midiMonitorActive == true) updateMidiMonitorClock();
        MIDI2.read();
        
        //===================================//
        //  tresillos o swing (midi/int/ext) //
        //    y stop cuando no hay clock     //
        //===================================//
        if(playIng)
        {
            if(triplet)
            {
                if((ticCountTriplet % 3 != 2) && (timerTriplet > (ticTripletRef / 3) * ((ticCountTriplet % 3) + 1)))
                {
                    ticCountTriplet++ ;
                    ticCountMicro = ticCountTriplet;
                    tickMicroClock(TO_ALL);
                    microGrid();
                }
            }
            // CÁLCULO REJILLA SWING :
            else if (shuffleAmount > 0)
            {
                if ((ticCountSwing != 11) && (ticCountSwing != 23)) // 11 y 23, no hay nada que calcular,
                {
                    // simplificamos para 12 tics en vez de 24:
                    uint32_t ticCount_ = ticCountSwing % 12;
                    // número de temps_ transcurridos:
                    uint32_t elapsedTemps_ = (ticCounter % 12) * ticMainRef;
                    // elsapsed tic+swing:
                    uint32_t plusTics = ticCount_ + 1 - ((ticCount_ / 6) * ((ticCount_ % 6) + 1));
                    // elapsed tic-swing :
                    uint32_t minusTics = ticCount_ + 1 - plusTics;
                    // fórmula final:
                    if (timerMain + elapsedTemps_ > ((plusTics * (ticMainRef + ticSwingRef)) + (minusTics * (ticMainRef - ticSwingRef))))
                    {
                        ticCountSwing++;
                        // escritura de golpes: 
                        if (ticCountSwing % (6  * tempoCoef) == 0) // 16th 
                        {
                            ticCountMicro = 0; // microGrid
                            tickMicroClock(TO_SWING);
                            go(TO_SWING);
                            grid(TO_SWING);
                        }
                        else if (ticCountSwing % tempoCoef == 0) // microGrid
                        {
                            ticCountMicro = ticCountSwing / tempoCoef;
                            tickMicroClock(TO_SWING);
                            microGrid(TO_SWING);
                        }
                    }
                }
            } // fin swing
        
            const uint32_t timeMaxMult = ((6 / clockInSettings) * (clockSource == CLOCK_EXTERNAL)) + (clockSource != CLOCK_EXTERNAL);
            if(timerMain > 300000 * timeMaxMult) // 250.000 -> hemos dejado 50 ms de margen
            {
                stop(); // no hemos añadido excepcion para clock interno pero no 
                //deberia haber problema...
            }
        
        } 
        
        if ((trigg == true) && (timerTrigger >= TRIGGER_LENGTH)) 
        {                                                       
            clearTrigg(TO_STRAIGHT);
            trigg = false;
        }
        if ((triggSwing == true) && (timerTriggerSwing > TRIGGER_LENGTH)) 
        {                                                       
            clearTrigg(TO_SWING);
            triggSwing = false;
        }
        
    }
    
    void MidiSynch(uint8_t realtimebyte, uint8_t source)
    {
        // start define el clocksource
        if (realtimebyte == START && clockSource == CLOCK_UNDEF)// || realtimebyte == CONTINUE)
        {
            clockSource = source;
            // playIng = true;
            ticCountMicro = 0;
            play();
        }
        else if(clockSource == source) // solo hago caso de los mensajes del source pertinente
        {
            if (realtimebyte == CLOCK)
            {
                if(playIng)
                {
                    if(skipFirstClock == true)
                    {
                        ticRef = timerMain;
                        timerMain = 0;
                        ticCounter++;

                        // detector de tempo:
                        smoothedTicRef = (smoothedTicRef * 0.9f ) + (ticRef * 0.1f); 
                        float calculatedTempo = 60000000.0f / (smoothedTicRef * 24.0f);
                        if(abs(tempo - calculatedTempo) >= 0.1f) // como la entrada de reloj analógica (en float: un double no cabe en el ITCM)
                        {
                            setTempo(calculatedTempo);
                        }

                        ticProcess();
                    }
                    else
                    {
                        skipFirstClock = true;
                    }
                }
                MIDI.sendClock();
                // midi extra para versiones v8 o superior
                MIDI2.sendClock();
    
                if(clockSource != CLOCK_MIDI_USB_DEV)
                {
                    usbMIDI.sendClock();
                }
                // no ponemos else para poder unificar con trs...
                if(clockSource != CLOCK_MIDI_USB_HOST)
                {
                    usbHostMidi.sendRealTime(usbMIDI.Clock);
                }
            }
            else if (realtimebyte == STOP)
            {
                stop();

            }
        }
    }

    void rotateSeq(uint8_t t)
    {
        const uint8_t l = pat[actPatt[t]].trk[t].size;
        tukraStep s = pat[actPatt[t]].trk[t].step[l];
        for(int i = l; i > 0; i--)
        {
            pat[actPatt[t]].trk[t].step[i] = pat[actPatt[t]].trk[t].step[i - 1];
        }
        pat[actPatt[t]].trk[t].step[0] = s;
    }

    void rotateSeqNeg(uint8_t t)
    {
        const uint8_t l = pat[actPatt[t]].trk[t].size;
        tukraStep s = pat[actPatt[t]].trk[t].step[0];
        for(int i = 0; i < l; i++)
        {
            pat[actPatt[t]].trk[t].step[i] = pat[actPatt[t]].trk[t].step[i + 1];
        }
        pat[actPatt[t]].trk[t].step[l] = s;
    }

    void playSynth(uint8_t track, bool noteOn = true)
    {
        if(noteOn)
        {
            if (deviceInfo[track] & IS_DEVICE)
            {

                uint8_t val1;
                if(!(deviceInfo[track] & IS_CV))
                {
                    applyMixerParams(track);
                }

                // device params    
                for(int i = 0; i < 8; i++)
                {
                    val1 = calcMod(track, DEV_1_PARAM + i, trkScn[track][i]);
                    sendParam(track, i, val1);
                }
                waves[track]->noteOn(note[track], velocity[track], slide[track]);

                // pista de acordes desde el track 1 (CHORD_TRACK_FROM_1ST_TRACK): antes de llegar aquí
                // ya se ha hecho el Auto 3 de la nota; si el device del track 1 genera acordes,
                // la pista de acordes toma su acorde, con la nota más grave como fundamental (la inversión cuenta)
                if(track == 0 && prj.chordSystem == CHORD_TRACK_FROM_1ST_TRACK && (deviceInfo[0] & IS_CHORDS))
                    makeChordFromNotes(waves[0]->getChord());

                if(fxInfo[track] & IS_DEVICE)
                {

                    for(int i = 0; i < 4; i++)
                    {
                        val1 = calcMod(track, DEV_FX_1_PARAM + i, trkScn[track][i + TRKSCN_DEV_FX_1]);
                        sendParam(track, i + 8, val1);
                    }
                    wavesFx[track]->noteOn(note[track], velocity[track], slide[track]);
                }

            }
            // midi
            if(chan[track].midiChannel != 0)
            {
                #ifdef ARK_DEBUG
                // if(track == 0)
                // {
                //     Serial.print("MIDI note ON ");
                //     Serial.println(note[track]);
                // }
                #endif

                const uint8_t midiChannel_ = ((chan[track].midiChannel - 1) % 16) + 1;

                // slide a midi con CC5: velocidad del portamento
                // CC65 portamento on/off
                // MIDI.sendControlChange(65, 127 * slide[track], chan[track].midiChannel);
                // usbMIDI.sendControlChange(65, 127 * slide[track], chan[track].midiChannel);

                if(!(deviceInfo[track] & IS_CHORDS))
                {
                    // fix midi out poly:
                    if(lastGateMidiIn[track] == true)
                    {
                        if(chan[track].midiChannel < 17)
                        {
                            MIDI.sendNoteOff(lastNoteMidiIn[track], velocity[track], midiChannel_);
                        }
                        else if(chan[track].midiChannel < 33)
                            usbHostMidi.sendNoteOff(lastNoteMidiIn[track], velocity[track], midiChannel_);
                        else if(chan[track].midiChannel < 49)
                            usbMIDI.sendNoteOff(lastNoteMidiIn[track], velocity[track], midiChannel_);
                        // midi extra para versiones v8 o superior

                        else MIDI2.sendNoteOff(lastNoteMidiIn[track], velocity[track], midiChannel_);

                    }

                    if(chan[track].midiChannel < 17)
                    {
                        MIDI.sendNoteOn(note[track], velocity[track], midiChannel_);
                    }
                    else if(chan[track].midiChannel < 33)
                        usbHostMidi.sendNoteOn(note[track], velocity[track], midiChannel_);
                    else if(chan[track].midiChannel < 49)
                        usbMIDI.sendNoteOn(note[track], velocity[track], midiChannel_);
                    //midi extra para versiones v8 o superior

                    else MIDI2.sendNoteOn(note[track], velocity[track], midiChannel_);



                    lastGateMidiIn[track] = true;
                    lastNoteMidiIn[track] = note[track];
                }
                else
                {                    
                    chord4& chord = sentChord[track];
                    chord = waves[track]->getChord();

                    if(chan[track].midiChannel < 17)
                        for(int i = 0; i < chord.notesOnChord_; i++)
                        {
                            MIDI.sendNoteOn(chord.notes_[i], velocity[track], midiChannel_);
                            
                        }
                    else if(chan[track].midiChannel < 33)
                        for(int i = 0; i < chord.notesOnChord_; i++)
                        {
                            usbHostMidi.sendNoteOn(chord.notes_[i], velocity[track], midiChannel_);
                        }
                    else if(chan[track].midiChannel < 49)
                        for(int i = 0; i < chord.notesOnChord_; i++)
                        {
                            usbMIDI.sendNoteOn(chord.notes_[i], velocity[track], midiChannel_);
                        }
                    // midi extra para versiones v8 o superior

                    else for(int i = 0; i < chord.notesOnChord_; i++) 
                    {
                        MIDI2.sendNoteOn(chord.notes_[i], velocity[track], midiChannel_);
                    }

            }
                
            }
        
        
        }
        else // note off
        {
            if (deviceInfo[track] & IS_DEVICE)
            {
                if(waves[track] == NULL)
                {
                    #ifdef ARK_DEBUG
                    Serial.print("******* PUNTERO DEVICE CORRUPTO ******* TRACK: ");
                    Serial.println(track);
                    #endif
                    return;
                }
                waves[track]->noteOff();
            }
            // midi
            if(chan[track].midiChannel != 0)
            {
                #ifdef ARK_DEBUG
                // if(track == 0)
                // {
                //     Serial.print("MIDI note OFF ");
                //     Serial.println(note[track]);
                // }
                #endif

                const uint8_t midiChannel_ = ((chan[track].midiChannel - 1) % 16) + 1;
                
                if(!(deviceInfo[track] & IS_CHORDS))
                {
                    if(chan[track].midiChannel < 17)
                    {
                        MIDI.sendNoteOff(note[track], velocity[track], midiChannel_);
                    }
                    else if(chan[track].midiChannel < 33)
                        usbHostMidi.sendNoteOff(note[track], velocity[track], midiChannel_);
                    else if(chan[track].midiChannel < 49)
                        usbMIDI.sendNoteOff(note[track], velocity[track], midiChannel_);

                    // midi extra para versiones v8 o superior
                    else MIDI2.sendNoteOff(note[track], velocity[track], midiChannel_);

                    lastGateMidiIn[track] = false;
                }
                else
                {
                    chord4& chord = sentChord[track]; // las notas que sonaron, no el acorde actual
                    if(chan[track].midiChannel < 17)
                        for(int i = 0; i < chord.notesOnChord_; i++)
                        {
                            MIDI.sendNoteOff(chord.notes_[i], velocity[track], midiChannel_);
                        }
                    else if(chan[track].midiChannel < 33)
                        for(int i = 0; i < chord.notesOnChord_;i++)
                        {
                            usbHostMidi.sendNoteOff(chord.notes_[i], velocity[track], midiChannel_);
                        }
                    else if(chan[track].midiChannel < 49)
                        for(int i = 0; i < chord.notesOnChord_;i++)
                        {
                            usbMIDI.sendNoteOff(chord.notes_[i], velocity[track], midiChannel_);
                        }
                    // midi extra para versiones v8 o superior
                    else for(int i = 0; i < chord.notesOnChord_;i++)
                    {
                        MIDI2.sendNoteOff(chord.notes_[i], velocity[track], midiChannel_);
                    }
                }

            }

        }
        // trigger
        for(int i = 0; i < MAX_TRACKS; i++)
        {
            if((chan[i].devFx == SIDE_CHAIN || chan[i].devFx == GATER) 
                // cambiado a trckScn!!!
                && trkScn[i][SideChain::param_::setTrack_ + TRKSCN_DEV_FX_1] == track
            )
            {
                if(wavesFx[i] == NULL)
                {
                    #ifdef ARK_DEBUG
                    Serial.print("******* PUNTERO FX CORRUPTO ******* TRACK: ");
                    Serial.println(i);
                    #endif
                    return;
                }
                if(noteOn == true && velocity[track] > 0)
                wavesFx[i]->setParam(SynthVoice::param_::update__, velocity[track]);
                else
                wavesFx[i]->setParam(SynthVoice::param_::update__, noteOn);
            }
        }
        bitWrite(triggOut, track, noteOn);
    }
    
    void freezeTrack(uint8_t track);
    
    void tapTempo()
    {
        uint32_t currentInterval = tapTempoTimer;
        tapTempoTimer = 0;
        if (currentInterval > 6000000) 
        {
            tapCounter = 0;
            return;
        }

        tapMemory[tapCounter % 4] = currentInterval;
        tapCounter++;
        if(tapCounter > 3)
        {
            float newTempo = 60000000.0f /
            ((tapMemory[0] + tapMemory[1] + tapMemory[2] + tapMemory[3]) / 4.0f);
            setTempo(newTempo);
            prj.tempo = tempo;
        }
    }

    void tempoNudge(bool onOff)
    {
        setTempo(tempo + (onOff * 4.0f) - (!onOff * 4.0f));
    }

    void setPart(uint8_t pattern, bool add, bool directChange, uint8_t track )
    {
        if(!multiPattern)
        {
            if(!add) 
            {
                // single pattern
                for(int i = 0; i <= MAX_TRACKS; i++)
                {
                    nextPatt[i] = pattern;
                }
                nextPart = MAX_PARTS;
                prj.actPart = MAX_PARTS;
                part[MAX_PARTS][PART_SIZE] = 1;
                part[MAX_PARTS][0] = pattern;
                if(playIng == false) 
                {
                    for(int t = 0; t <= MAX_TRACKS; t++)
                    {
                        actPatt[t] = pattern;
                    }
                }
            } 
            else 
            {
                // add a pattern to the current part (máximo 64: la celda 64 es el tamaño)
                if(part[prj.actPart][PART_SIZE] < PART_SIZE)
                {
                    part[prj.actPart][part[prj.actPart][PART_SIZE]] = pattern;
                    part[prj.actPart][PART_SIZE]++;
                }
            }

            if(directChange && playIng) 
            {
                restoreMasterLaneParams(/* actPatt[MASTER_TRACK] */);
                actPatt[MASTER_TRACK] = pattern;
                fillMasterFlags(pattern);
                for(int i = 0; i < MAX_TRACKS; i++)
                {
                    restoreLaneParams(/* actPatt[i], */ i);
                    actPatt[i] = pattern;
                    fillFlags(actPatt[i], i);
                    endSlideIfEmpty(i);
                }
            }
        }
        else
        {
            nextPatt[track] = pattern;
            if(!playIng || directChange) 
            {
                if(track != MASTER_TRACK)
                {
                    restoreLaneParams(/* actPatt[track], */ track);
                    actPatt[track] = pattern;
                    fillFlags(actPatt[track], track);
                    endSlideIfEmpty(track);
                }
                else
                {
                    restoreMasterLaneParams(/* actPatt[MASTER_TRACK] */);
                    actPatt[MASTER_TRACK] = pattern;
                    fillMasterFlags(pattern);
                }
            }
        }
#ifdef ARK_DEBUG
        Serial.print("====> patron:");
        Serial.print(pattern);
        Serial.print("  actPart:");
        Serial.print(prj.actPart);
        Serial.print("   partSize:");
        Serial.println(part[prj.actPart][PART_SIZE]);
#endif
    }

    void selectPart(uint8_t p)
    {
        nextPart = p; 
        if(playIng == false)
        {
            prj.actPart = p;
        } 
    }
    
    void closeRecNote(uint8_t track_)
    {
        if(lastGate_ == false) return;
        lastGate_ = false;

        const uint8_t stream = bitRead(shuffledTrk, track_);
        int32_t raw = (int32_t)(microClock[stream] - lastTick_) + lastMicro_;
        int32_t len = raw / (int32_t)lastDivMult_;
        len = constrain(len, 1, 192);
        if(len * lastDivMult_ <= lastMicro_) len = (lastMicro_ / lastDivMult_) + 1;
        
        pat[lastPatt_].trk[track_].step[lastPos_].leng = len;
        lengControl[track_] = 0;
    }

    void record(uint8_t track_, bool gate_, uint8_t note_ = 128, uint8_t vel_ = 128)
    {
        // tocar en vivo no mira el mute (playSynth() suena igual): un IS_RAW en mute se abre mientras la nota
        // está pulsada, como si tuviera vca (ver PENDIENTES). Se suelta con la misma condición que las dos ramas.
        if(gate_ == true || note_ == lastNote_)
        {
            bitWrite(rawLiveHeld, track_, gate_);
            updateRawMute(track_);
        }

        if(playIng == true && liveRecord == LIVE_RECORD_ON)
        {
            backupSystem.autoBackupTrack(track_, actPatt[track_]);

            if(gate_ == true)
            {
                closeRecNote(track_);   // cierra la anterior si seguía abierta

                const uint8_t stream = bitRead(shuffledTrk, track_);
                // multiplicador de duración: espejo exacto de la línea 1318
                const uint8_t divMult = (tempDiv[track_]
                    * (pat[actPatt[track_]].trk[track_].playMode < PLAY_FORWARD_REPEAT)) + 1;
                // geometría del step: siempre tempDiv+1, el step repeat no la cambia
                const uint8_t stepMicros = (tempDiv[track_] + 1) * 6;
                const uint8_t stepPos16  = (divCount[track_] < 0) ? 0 : (tempDiv[track_] - divCount[track_]);
                const uint8_t inStep     = (stepPos16 * 6) + (ticCountMicro % 6);

                uint8_t pos_   = pos[track_];
                uint8_t micro_ = 0;
                bool    roundUp = false;

                if(quantizeRecord == false && stepPos16 == 0)
                {
                    micro_ = ticCountMicro % 6;      // offset exacto, representable en el dot
                }
                else
                {
                    roundUp = (inStep * 2 >= stepMicros);
                    if(roundUp)
                    {
                        pos_++;
                        if(pos_ > tempSize[track_]) pos_ = 0;
                    }
                }

                if(note_ < 128)
                {
                    note[track_] = note_;
                    pat[actPatt[track_]].trk[track_].step[pos_].note = note_;
                }
                else note[track_] = pat[actPatt[track_]].trk[track_].step[pos_].note;

                if(vel_ < 128)
                {
                    velocity[track_] = vel_;
                    pat[actPatt[track_]].trk[track_].step[pos_].vel = vel_;
                }
                else velocity[track_] = pat[actPatt[track_]].trk[track_].step[pos_].vel;

                pat[actPatt[track_]].trk[track_].step[pos_].nChance = CHANCE_YES;
                pat[actPatt[track_]].trk[track_].step[pos_].dot     = (1 << micro_);
                pat[actPatt[track_]].trk[track_].step[pos_].leng    = 1;   // provisional, nunca 128

                lastGate_    = true;
                lastPos_     = pos_;
                lastPatt_    = actPatt[track_];
                lastNote_    = note_;
                lastDivMult_ = divMult;
                lastTick_    = microClock[stream];
                lastMicro_ = micro_;

                // si hemos cuantizado, mover el origen al inicio real del step
                // para que la nota termine donde la soltaste:
                if(micro_ == 0)
                {
                    if(roundUp) lastTick_ += (stepMicros - inStep);
                    else        lastTick_ -= inStep;
                }

                if(track_ == 0 && prj.chordSystem == CHORD_TRACK_FROM_1ST_TRACK) makeChord(note[track_]);
                
                outMon[track_]      = false;   // que clearTrigg() no la mate
                lengControl[track_] = 0;
                if(chan[track_].followProjectScale != 0)
                note[track_] = quantize(note[track_], projectScale[chan[track_].followProjectScale]);
                playSynth(track_);
            }
            else // gate off
            {
                if(note_ == lastNote_)
                {
                    closeRecNote(track_);
                    playSynth(track_, false);
                }
            }
        }
        else // stop ... playSynth  (esta parte se queda exactamente como la tienes)
        {
            if(note_ < 128) 
            {
                note[track_] = note_;
            }
            if(vel_ < 128) 
            {
                velocity[track_] = vel_;
            }

            if(gate_ == true)
            {
                // Generar acorde si estamos en track 0 con CHORD_TRACK_FROM_1ST_TRACK
                if(track_ == 0 && prj.chordSystem == CHORD_TRACK_FROM_1ST_TRACK)
                {
                    makeChord(note[track_]);
                }
                if(chan[track_].followProjectScale != 0)
                note[track_] = quantize(note[track_], projectScale[chan[track_].followProjectScale]);
                playSynth(track_, gate_);
                writeTrigg();
                lastNote_ = note_;
            }
            else 
            {
                if(lastNote_ == note_) // overlap midi
                playSynth(track_, gate_);
                writeTrigg();
            }
        }
    }

    // port: por dónde llega la nota (enum MidiPort de midiMonitor.h, PORT_MIDI_FILE para el MIDI file del proyecto)
    // noinline: la llaman las 6 funciones de puerto de main.cpp; si no, cada una lleva una copia en ITCM
    __attribute__((noinline)) void handleNote(midi::Channel channel, byte note_, byte velocity_, bool onOff, uint8_t port)
    {
        const bool chordIn = prj.chordSystem >= CHORD_TRACK_EXPERT && chordInMatch(port, channel);
        // MIDI Perform (GLOBAL CONFIG): el puerto y canal elegidos editan steps, tocan (REC armado) o graban la pista seleccionada, o
        // hacen el acorde en INPUT si coinciden con Chords MIDI In (performNote, UI.h). Si la usa, no sigue
        if(midiPerform != 0 && port < PORT_MIDI_FILE)
        {
            const uint8_t sel = midiPerform - 1;   // puerto x 16 + canal
            if(port == sel / 16 && channel == (sel % 16) + 1 && performNote(note_, velocity_, onOff, chordIn)) return;
        }
        // Chords MIDI In por su cuenta: en INPUT la nota es solo para el acorde; en EXPERT sigue a las pistas
        if(chordIn)
        {
            displayNeedsUpdate = true;
            if(onOff == true)
            midiScaleNoteOn(channel + 1, note_, velocity_);
            else
            midiScaleNoteOff(); 


            // solo si estamos en input ese canal midi queda monopolizado por la pista de acordes
            if(prj.chordSystem > CHORD_TRACK_EXPERT)
            return;
        }

        channel--;
        // esto es para el monitor 'traspose':
        if(onOff == true) lastMidiNote[channel] = note_;

        for(int t = 0; t < 16; t++)
        {
            if((chan[t].trackInput == SOURCE_MIDI_1 + channel) && (liveRecord != LIVE_RECORD_OFF) && (selTrack == t))
            {
                // si estamos grabando, la entrada del canal coincide y el canal es el seleccionado:
                // if(onOff == true && lastGateMidiIn[channel] == true) playSynth(channel, false)
                record(t, onOff, note_, velocity_);
            } 
            else if(trackSource[t] == SOURCE_MIDI_1 + channel && traspose(t) == false) // monitor ON
            {
                if(onOff == true)
                {
                    note[t] = note_;
                    velocity[t] = velocity_;
                    if(chan[t].followProjectScale != 0)
                    {
                        note[t] = quantize(note[t], projectScale[chan[t].followProjectScale]);
                    }
                    playSynth(t, true);
                }
                else
                {
                    // comparamos con lastMidiNote (sin cuantizar), no con note[t] (que puede estar cuantizada)
                    if(lastMidiNote[channel] == note_) // con esto deberíamos resolver el overlap en midi con monitor ON!
                    playSynth(t, false);
                }
            }
        }

    }

    uint8_t processArp(uint8_t note1, uint8_t track) //, bool q)
    {

        int finalAmount = (lfo[track] * pat[actPatt[track]].trk[track].arp.lfoToNote) / 100;
        
        if(pat[actPatt[track]].trk[track].arp.minSemitones != 0)
        finalAmount -= (finalAmount % pat[actPatt[track]].trk[track].arp.minSemitones);
        // no usar editNote aqui...
        int result = constrain(note1 + finalAmount, 0, 127);
        // sin quantizador, esto se hace despues...
        
        return result;
    }

    uint8_t processArpVel(uint8_t vel, uint8_t track) 
    {
        int finalAmount = (lfo[track] * pat[actPatt[track]].trk[track].arp.lfoToVelocity) / 100;
        int result = constrain(vel + finalAmount, 0, 127);
        return result;
    }

    uint8_t processArpLengh(uint8_t length, uint8_t track) 
    {
        int finalAmount = (lfo[track] * pat[actPatt[track]].trk[track].arp.lfoToLength) / 100;
        int result = constrain(length + finalAmount, 0, 127);
        return result;
    }

    void updateShuffledTracks()
    {
        if(playIng == false)
        {
            shuffledTrk = prj.swingTracks;
        }
        else
        {
            todoList = TODO_SHUFFLED_TRACKS;
        }
    }
    
    void swapChannels(uint8_t t1, uint8_t t2);

    void recalcMute() {
        uint16_t prev = mute;

        if (solo) {
            mute = ~solo & CH_MASK;   // ya no OR con muteMem
        } else {
            mute = prj.muteMem;
        }

        uint16_t justMuted = mute & ~prev;
        const uint16_t changed = mute ^ prev;

        for (int i = 0; i < MAX_TRACKS; i++) {
            if (bitRead(justMuted, i)) {
                playSynth(i, false);
                out[i] = false;
            }
            if (bitRead(changed, i)) updateRawMute(i); // devices IS_RAW: cortar o abrir su salida
        }
        if (justMuted) stopSdOneShots(justMuted);
    }

    void toggleMute(int ch) {
        prj.muteMem ^= (1 << ch);
        if (solo) {
            if (bitRead(prj.muteMem, ch)) {
                // mute explícito cancela solo
                bitClear(solo, ch);
            } else {
                // unmute con solos activos → unir al grupo solo
                bitSet(solo, ch);
            }
        }
        recalcMute();
    }

    void toggleSolo(int ch) {
        solo ^= (1 << ch);
        recalcMute();
    }

private:
    uint32_t microClock[2];   // [TO_STRAIGHT] y [TO_SWING], en vez de uint32_t microClock
    uint32_t lastTick_;       // microClock del stream en el note on
    uint8_t  lastDivMult_;    // multiplicador de duración vigente en el note on
    uint8_t  lastMicro_;    // para compensar la duración con grabación si cuantizar
    
    static const uint16_t CH_MASK = 0xFFFF; // 16 canales
    uint8_t lastPos_;
    uint8_t lastPatt_;
    float smoothedTicRef = 0;
    uint16_t shuffledTrk;
    int8_t divCount[MAX_TRACKS + 1];    // DIVIDER COUNT, OJO va hacia atras!
    uint8_t tempDiv[MAX_TRACKS];    // igual esta nos la opodmos ahorrar? nu se...
    int16_t lengControl[MAX_TRACKS];    // para la duración de las notas
    uint8_t playMode[MAX_TRACKS] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t lastPatt;   // patron anterior...para snapshot & nondestruictive
    
    bool dir[MAX_TRACKS] = {true, true, true, true, true, true, true, true, 
                            true, true, true, true, true, true, true, true};// dirección de reproducción
    bool resetLfo[MAX_TRACKS] = {   false, false, false, false, false, false, false, false, 
                                    false, false, false, false, false, false, false, false};
    
    bool needReset = false;
    bool nonDestruct = false;
    bool triplet;
    // contadores de tics y cosas
    uint8_t ticCountSwing; 
    uint8_t ticCountTriplet;
    uint8_t clocInCounter; // depende del clock in setting
    bool skipFirstClock = false; // para saltar el primer clock midi
    uint32_t tapMemory[4];
    // TIMERS:
    elapsedMicros tapTempoTimer;
    elapsedMicros timerMain; // temp
    // version acumulativa para reloj interno
    elapsedMicros timerMainInternal; // acumulativo para internal clock
    // fin version acumulativa :-P
    elapsedMicros timerTriplet;
    elapsedMillis timerTrigger; // para el tamaño de los trigger
    elapsedMillis timerTriggerSwing; // para el tamaño de los trigger
    const uint32_t TRIGGER_LENGTH = 7;
    bool trigg, triggSwing;
    uint32_t cycleCounter[MAX_TRACKS]; // contador de ciclos para el CHANCE structural
    bool nextSlide[MAX_TRACKS] = {0};
    bool lastGateMidiIn[16] = {false, false, false, false, false, false, false, false, 
        false, false, false, false, false, false, false, false};
    uint8_t lastNoteMidiIn[16] = {0};

    
public:
    uint8_t lastMidiNote[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    // acorde enviado por midi en el note on de los devices IS_CHORDS: el note off apaga
    // estas notas aunque el acorde del device haya cambiado mientras tanto.
    // No se borra en el note off: queda el último acorde tocado (para pintarlo, p. ej. un pianito)
    chord4 sentChord[MAX_TRACKS] = {};
    // quantizeRecord ahora es global en eepromManager.h (se guarda en EEPROM)
    const uint8_t defRollPatt[3] = {  0b00001001, 0b00010101, 0b00111111 };
    uint32_t stepCount; // contador de pulsos, este cuenta los pulsos desde q pulsas PLAY
                        // para el clock out clock divider y reset
    uint8_t stepCounter[MAX_TRACKS]; // contador de steps, solo usado en play mode random
    uint8_t ticCountMicro; // ticCount, contador de los ppq que utiliza el rollOn()
    uint8_t tempoCoef = 1; // 2 es half tempo, el doble no puedo usarlo con midi :-(
    // HALF/DOUB con clock interno: veces que se ha doblado (+) o dividido (-) el tempo desde
    // tempoXBase. Si el tempo cambia por otra vía deja de cuadrar y se toma el nuevo como base
    int8_t tempoXSteps = 0;
    float tempoXBase = 0;

    bool tempoXInternal() { return clockSource == CLOCK_INTERNAL || clockSource == CLOCK_UNDEF; }

    void tempoXSync()
    {
        if(tempo != ldexpf(tempoXBase, tempoXSteps))
        {
            tempoXBase = tempo;
            tempoXSteps = 0;
        }
    }

    // clock interno: half/double sin salir de 10..300 BPM. Clock externo: hasta dos half
    // (tempoCoef 1, 2, 4) y double solo deshace los half
    bool canTempoX(bool half)
    {
        if(tempoXInternal()) return half ? tempo >= 20.0f : tempo <= 150.0f;
        return half ? tempoCoef < 4 : tempoCoef > 1;
    }

    void applyTempoX(bool half)
    {
        if(canTempoX(half) == false) return;
        if(tempoXInternal())
        {
            tempoXSync();
            setTempo(half ? tempo / 2.0f : tempo * 2.0f);
            tempoXSteps += half ? -1 : 1;
        }
        else if(half) tempoCoef *= 2;
        else tempoCoef /= 2;
    }

    // tempo del proyecto manteniendo el half/double hecho (al dar a play), si cabe en 10..300
    void setProjectTempoKeepX()
    {
        tempoXSync();
        int8_t steps = tempoXSteps;
        float t = ldexpf(prj.tempo, steps);
        if(t < 10.0f || t > 300.0f)
        {
            t = prj.tempo;
            steps = 0;
        }
        setTempo(t);
        tempoXBase = prj.tempo;
        tempoXSteps = steps;
    }

    // sin half/double (al cargar un proyecto)
    void resetTempoX()
    {
        tempoCoef = 1;
        tempoXSteps = 0;
        tempoXBase = prj.tempo;
        setTempo(prj.tempo);
    }

    // para la barra de HALF/DOUB: pasos dados y cuántos caben hacia abajo y hacia arriba
    // desde el tempo sin half/double
    void tempoXRange(int8_t& steps, int8_t& down, int8_t& up)
    {
        if(tempoXInternal())
        {
            tempoXSync();
            steps = tempoXSteps;
            down = 0;
            up = 0;
            for(float t = tempoXBase; t >= 20.0f; t /= 2.0f) down++;
            for(float t = tempoXBase; t <= 150.0f; t *= 2.0f) up++;
        }
        else
        {
            steps = -(tempoCoef / 2); // 1, 2, 4 -> 0, -1, -2
            down = 2;
            up = 0;
        }
    }
    int8_t defRoll;
    uint8_t pattCount;            // contador patrones para parte
    uint8_t actScene = 0; // scenes are like global presets for device & mixer params
    uint8_t note[MAX_TRACKS];
    uint8_t velocity[MAX_TRACKS];
    bool roll[MAX_TRACKS];
    bool slide[MAX_TRACKS];
    uint32_t ticMainRef = 1500000; // puede estar relacionado con clockInSettings, deducido a partir de tempo, lo q debe durar timerMain
    uint32_t ticRef; // duracion de single tic, se usa en CLOCK_MIDI_TRS
    uint32_t ticSwingRef; // 24ppq pulsos por negra
    uint32_t ticTripletRef; // duración en microsegundos del tic cuando hay tresillos, descalzadoras...
    uint8_t ticCounter; // contador principal  de tics 24 PPQN
    uint8_t clockSource = CLOCK_UNDEF;
    int8_t pos[MAX_TRACKS + 1];        // posicion
    uint8_t actPatt[MAX_TRACKS + 1];    // patron actual
    uint8_t nextPatt[MAX_TRACKS + 1];   // patron en cola
    uint8_t tempSize[MAX_TRACKS];   // valores modulados
    uint64_t euclMask[MAX_TRACKS] = {0}; // ritmo euclidiano calculado (no se guarda)
    uint32_t euclKey[MAX_TRACKS]; // euclKeyOf() con el que se calculó euclMask (0xFFFFFFFF = por calcular)
    uint16_t euclClearPending[MAX_PATTERNS + 1] = {0}; // (pattern, track) con borrados que ya no cuentan
    uint8_t trackActivity[MAX_TRACKS] = {0};
    uint8_t nextPart = MAX_PARTS;  // siguiente parte
    uint8_t liveRecord = 0;
    uint8_t tapCounter;
    uint8_t lastNote_;
    bool forceTriplet;
    bool playIng = false;
    // opcion sencilla de escribir y leer:
    uint16_t mute;
    uint16_t solo;
    bool fill[MAX_TRACKS];
    bool forceRoll[MAX_TRACKS];
    // fill desde el teclado isomórfico (FILL + REC): la tecla pone fill[t] y su nota en note[t]; el fill la
    // redispara en cada step con esa nota en vez de la del patrón (el track lo marca rawLiveHeld)
    bool fillIso = false;
    uint8_t fillType = 0; // 0=fill normal, 1=roll tipo 0, 2=roll tipo 1, 3=roll tipo 2 (máximo)
    bool out[MAX_TRACKS]; // true4 si el step resulta ON
    bool outMon[MAX_TRACKS];// sirve para monitorizar las salidas
    bool multiPattern = false;
    bool lastGate_;
    bool forcePattSync = false;


};

// edited = true cuando se ha cambiado a mano EUCLIDEAN, ROTATION o SIZE (desde la UI)
FLASHMEM void sequencer::euclFunct(byte track, bool edited) // euclidean calculator
{
    const uint8_t p = actPatt[track];
    // calcular modulacion de los parámetros euclidianos:
    byte tempEucl = calcMod(track, EUCL_NUM_PARAM, pat[p].trk[track].euclDens - 1);
    byte tempEucRot = calcMod(track, EUCL_ROT_PARAM, pat[p].trk[track].euclRot);
    tempSize[track] = calcMod(track, SIZE_PARAM, pat[p].trk[track].size);
    const uint64_t mask = euclPattern(tempEucl, tempEucRot, tempSize[track]);

    if(euclMaskMode() == false) // modo de siempre: se escribe en el patrón
    {
        for(int i = 0; i < tempSize[track] + 1; i++)
        {
            bitWrite(pat[p].trk[track].step[i].nChance, STEP_ON_BIT, bitRead(mask, i));
            // si no hay microGrid ponemos el primero:
            if((pat[p].trk[track].step[i].dot & DOT_GRID_MASK) == 0) pat[p].trk[track].step[i].dot |= 1;
        }
        return;
    }
    // el ritmo ha cambiado en el mismo patrón: los golpes borrados ya no valen
    if(edited) clearEuclErased(p, track);
    else if(mask != euclMask[track] && (euclKey[track] >> 24) == p) bitSet(euclClearPending[p], track);
    euclMask[track] = mask;
    euclKey[track] = euclKeyOf(track);
}

FLASHMEM void sequencer::freezeTrack(uint8_t track)
{
    const bool slideMode = bitRead(prj.fv, 0);
    bitClear(prj.fv, 0);
    uint8_t div_ = pat[actPatt[track]].trk[track].div;

    // === INICIALIZACIÓN similar a play() ===
    for(int i = 0; i < MAX_TRACKS; i++)
    {
        cycleCounter[i] = 0;
        stepCounter[i] = 0;
    }
    resetSeq();

    // aplicar modLanes como hace play()
    applyMasterModLanes(actPatt[MASTER_TRACK], pos[MASTER_TRACK]);
    for(int t = 0; t < MAX_TRACKS; t++)
    {
        applyModLanes(actPatt[t], t, pos[t]);
        tempDiv[t] = calcMod(t, CLOCK_DIV_PARAM, pat[actPatt[t]].trk[t].div);
    }

    // reset LFOs como hace play()
    lfoSys.resetAll();

    // usamos el pattern64 como buffer para grabar:
    initPattData(64);

    uint stepY = 0;

    // === PRIMER STEP: igual que play() llama grid() después de reset ===
    ticCountMicro = 0;
    grid();

    // grabar primer step
    if(out[track] == true)
    {
        pat[64].trk[track].step[stepY].nChance = CHANCE_YES;
        pat[64].trk[track].step[stepY].note = note[track];
        pat[64].trk[track].step[stepY].vel = velocity[track];
        if(roll[track] == true)
        {
            pat[64].trk[track].step[stepY].rChance = CHANCE_YES;
        }
        if(slide[track] == true)
        {
            pat[64].trk[track].step[stepY].sChance = CHANCE_YES;
        }
    }
    pat[64].trk[track].step[stepY].leng = lengControl[track];
    bitWrite(pat[64].trk[track].step[stepY].dot, 0, outMon[track]);

    for(int m = 1; m < 6; m++)
    {
        ticCountMicro = m;
        microGrid();
        bitWrite(pat[64].trk[track].step[stepY].dot, ticCountMicro, outMon[track]);
    }
    stepY++;

    // === RESTO DE STEPS: igual que ticProcess() llama go() y luego grid() ===
    while(stepY < MAX_STEPS)
    {
        ticCountMicro = 0;
        go();
        grid();

        // solo grabamos cuando el track avanza (divCount < 0)
        if(divCount[track] < 0)
        {
            if(out[track] == true)
            {
                pat[64].trk[track].step[stepY].nChance = CHANCE_YES;
                pat[64].trk[track].step[stepY].note = note[track];
                pat[64].trk[track].step[stepY].vel = velocity[track];
                if(roll[track] == true)
                {
                    pat[64].trk[track].step[stepY].rChance = CHANCE_YES;
                }
                if(slide[track] == true)
                {
                    pat[64].trk[track].step[stepY].sChance = CHANCE_YES;
                }
            }

            pat[64].trk[track].step[stepY].leng = lengControl[track];
            bitWrite(pat[64].trk[track].step[stepY].dot, 0, outMon[track]);

            // microGrids: avanzan LFO y capturamos los dots
            for(int m = 1; m < 6; m++)
            {
                ticCountMicro = m;
                microGrid();
                bitWrite(pat[64].trk[track].step[stepY].dot, m, outMon[track]);
            }

            #ifdef ARK_DEBUG
            Serial.print("FREEZE stepY:");
            Serial.print(stepY);
            Serial.print(" pos[track]:");
            Serial.print(pos[track]);
            Serial.println();
            #endif

            stepY++;
        }
        else
        {
            // aunque no grabemos, hay que avanzar el LFO con los microGrids
            for(int m = 1; m < 6; m++)
            {
                ticCountMicro = m;
                microGrid();
            }
        }
    }
    
    // en vez de copiar el track completo
    // hacemos un bucle para no quitar los P.Locks
    for(int i = 0; i < MAX_STEPS; i++)
    {
        pat[actPatt[track]].trk[track].step[i].dot = pat[64].trk[track].step[i].dot;
        pat[actPatt[track]].trk[track].step[i].leng = pat[64].trk[track].step[i].leng;
        pat[actPatt[track]].trk[track].step[i].lengProb = pat[64].trk[track].step[i].lengProb;
        pat[actPatt[track]].trk[track].step[i].nChance = pat[64].trk[track].step[i].nChance;
        pat[actPatt[track]].trk[track].step[i].note = pat[64].trk[track].step[i].note;
        pat[actPatt[track]].trk[track].step[i].noteProb = pat[64].trk[track].step[i].noteProb;
        pat[actPatt[track]].trk[track].step[i].rChance = pat[64].trk[track].step[i].rChance;
        pat[actPatt[track]].trk[track].step[i].sChance = pat[64].trk[track].step[i].sChance;
        pat[actPatt[track]].trk[track].step[i].vel = pat[64].trk[track].step[i].vel;
        pat[actPatt[track]].trk[track].step[i].velProb = pat[64].trk[track].step[i].velProb;
    }
    pat[actPatt[track]].trk[track].del.bypass = true;
    pat[actPatt[track]].trk[track].arp.lfoMode = false;
    pat[actPatt[track]].trk[track].size = MAX_STEPS - 1;
    pat[actPatt[track]].trk[track].playMode = PLAY_FORWARD;
    pat[actPatt[track]].trk[track].euclDens = 0;
    pat[actPatt[track]].trk[track].euclRot = 0;
    pat[actPatt[track]].trk[track].div = div_;

    bitWrite(prj.fv, 0, slideMode);
}

FLASHMEM void sequencer::swapChannels(uint8_t t1, uint8_t t2)
{
    std::swap(divCount[t1], divCount[t2]);
    std::swap(tempSize[t1], tempSize[t2]);
    std::swap(tempDiv[t1], tempDiv[t2]);
    std::swap(lengControl[t1], lengControl[t2]);
    std::swap(dir[t1], dir[t2]);
    std::swap(cycleCounter[t1], cycleCounter[t2]);
    std::swap(stepCounter[t1], stepCounter[t2]);
    std::swap(nextSlide[t1], nextSlide[t2]);
    std::swap(note[t1], note[t2]);
    std::swap(velocity[t1], velocity[t2]);
    std::swap(roll[t1], roll[t2]);
    std::swap(slide[t1], slide[t2]);
    std::swap(pos[t1], pos[t2]);
    std::swap(actPatt[t1], actPatt[t2]);
    std::swap(nextPatt[t1], nextPatt[t2]);
    std::swap(trackActivity[t1], trackActivity[t2]);
    std::swap(echo[t1], echo[t2]);
    std::swap(lfoSys.getLfo(t1), lfoSys.getLfo(t2));
    bool mute_ = bitRead(mute, t1);
    bitWrite(mute, t1, bitRead(mute, t2));
    bitWrite(mute, t2, mute_);
    mute_ = bitRead(solo, t1);
    bitWrite(solo, t1, bitRead(solo, t2));
    bitWrite(solo, t2, mute_);
    mute_ = bitRead(prj.muteMem, t1);
    bitWrite(prj.muteMem, t1, bitRead(prj.muteMem, t2));
    bitWrite(prj.muteMem, t2, mute_);
    // shuffle por track: el guardado y el que suena
    mute_ = bitRead(prj.swingTracks, t1);
    bitWrite(prj.swingTracks, t1, bitRead(prj.swingTracks, t2));
    bitWrite(prj.swingTracks, t2, mute_);
    mute_ = bitRead(shuffledTrk, t1);
    bitWrite(shuffledTrk, t1, bitRead(shuffledTrk, t2));
    bitWrite(shuffledTrk, t2, mute_);
    std::swap(fill[t1], fill[t2]);
    std::swap(forceRoll[t1], forceRoll[t2]);
    std::swap(outMon[t1], outMon[t2]);
    std::swap(out[t1], out[t2]);
}

// Slide 303 al entrar un patrón: la nota se ha alargado esperando a la siguiente (lengControl a tope).
// Si el patrón nuevo de este track no tiene ningún step encendido, esa nota no llegará nunca: se corta.
// Si tiene alguno, el slide espera a la siguiente nota, esté donde esté. Los golpes del euclidiano en
// modo máscara también son notas. Con otra fuente (otro track, MIDI) las notas no salen de este patrón.
FLASHMEM void sequencer::endSlideIfEmpty(uint8_t t)
{
    if(nextSlide[t] == false || !ownPatternTriggers(t)) return;
    const tukraTrack& trk = pat[actPatt[t]].trk[t];
    if(euclMaskMode() && trk.euclDens > 1) return;
    for(int s = 0; s <= trk.size; s++)
        if(bitRead(trk.step[s].nChance, STEP_ON_BIT)) return;
    nextSlide[t] = false;
    lengControl[t] = 0;
    playSynth(t, false);
    writeTrigg();
}

// Parada con clock externo (PR #272): el secuenciador se queda donde está (no vuelve al principio),
// pero cierra las notas y gates que sonaban; si no, se quedarían abiertos toda la pausa
FLASHMEM void sequencer::pause()
{
    playIng = false;
    for(int i = 0; i < MAX_TRACKS; i++)
    {
        if(lengControl[i] > 0 || bitRead(triggOut, i) || lastGateMidiIn[i])
        {
            playSynth(i, false);
            bitClear(triggOut, i);
        }
        lengControl[i] = 0;
        nextSlide[i] = false;
    }
    writeTrigg();
}


#endif