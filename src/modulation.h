#ifndef modulation_h
#define modulation_h 1
#include <Arduino.h>

int calcMod(uint8_t track, uint8_t param, int val)
{
    // la modulación tal y como está ahora es para parámetros de 0 a 127,
    // para los parámetros tipo tabla no debería haber problema
    // para la panorámica estaba usando de 0 a +126
    // podríamos aumentar a 255 que es el doble de resolcuion
    if(chan[track].mod.p[param].source == NO_MODSOURCE || chan[track].mod.p[param].amount == 0)
    {
        return val;
    }
    else
    {
        int maxValue = maxVal[param];
        if(param >= DEV_1_PARAM && param <= DEV_8_PARAM)
        {
            maxValue = devMaxVar(track, param - DEV_1_PARAM);
        }
        else 
        if(param >= DEV_FX_1_PARAM && param <= DEV_FX_4_PARAM)
        {
            maxValue = fxMaxVar(track, param - DEV_FX_1_PARAM);
        }
        
        int modSourceVal;
        switch(chan[track].mod.p[param].source)
        {
            case CV_INPUT_1 ...CV_INPUT_6:
                modSourceVal = cvVal[chan[track].mod.p[param].source - CV_INPUT_1]; // de -63 a +127
                break;
            case MIDI_CC_0  ...MIDI_CC_127:
                modSourceVal = storeMidiCC[chan[track].mod.p[param].source - MIDI_CC_0]; // de 0 a 127
                break;
            case TRACK_NOTE_1 ...TRACK_NOTE_16:
                modSourceVal = note[chan[track].mod.p[param].source - TRACK_NOTE_1];
                // midi note como bipolar mod source:
                modSourceVal -= 60;
                break;
            case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                modSourceVal = velocity[chan[track].mod.p[param].source - TRACK_VELOCITY_1];
                break;
            case TRACK_OUT_1 ...TRACK_OUT_16:
                modSourceVal = trackOutCv[chan[track].mod.p[param].source - TRACK_OUT_1];
                break;
            case LFO_1 ...LFO_16:
                modSourceVal = lfo[chan[track].mod.p[param].source - LFO_1];
                break;
            case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                modSourceVal = macro[chan[track].mod.p[param].source - CONTROLLER_ENC_1];
                break;
            default:
                modSourceVal = 0;
                break;
        }
        val = val + (maxValue * modSourceVal * chan[track].mod.p[param].amount / (12700));
        if(val < 0)
        {
            val = 0;
        }
        else if(val > maxValue)
        {
            val = maxValue;
        }
        return val;
    }
}

uint8_t calcProbRange(uint8_t val, uint8_t probRange)
{
    uint8_t prob = READFROM(probRange, 0, 3);
    uint8_t range = READFROM(probRange, 3, 5);
    if(prob == 0 || range == 0)
    {
        return val;
    }
    else
    {
        if(random(7) < prob)
        {
            // repasar esta función x si se dan la vuelta el byte...
            val = constrain(val + random(-range, +range), 0, 127);
        }
        return val;
    }
}
/*
para el chance necesitamos 3 elementos:
- un contador de ciclos por pista
- un array de patrones
- un array de las medidas
*/
const uint8_t MAX_CHANCE = CHOKE_16;
const uint8_t CHANCE_YES = PROB_100 + 128; // LO HAGO ASI X SI CAMBIO ALGO DE LA LISTA ANTERIOR
const uint8_t DEFAULT_CHANCE_VALUE = PROB_100;

// reordenar como First y luego Last
// fix structural size tb


// no se esta comprobando si hay fill
// si el fill queda fuera se pierde la gerarkia de CHOKE
bool checkChance(uint8_t temp, uint8_t track)
{
    if(bitRead(temp, STEP_ON_BIT) == false)
    {
        return false;
    }
    else if(temp == CHANCE_YES)
    {
        return true;
    }
    else
    {
        bool result = false;
        bitClear(temp, STEP_ON_BIT);
        switch(temp)
        {
            case PROB_12 ...PROB_100:

                if((7 - temp) <= random(8)) result = true;
             
                break;
            case CHOKE_1 ...CHOKE_16:
                if(out[temp - CHOKE_1] == false) result = true;
                break;
            case STRCT_LAST_1_2 ...STRCT_FIRST_15_16:
            {
                const uint8_t s = temp - STRCT_LAST_1_2;
                if(bitRead(structural[s], cycleCounter[track] % structuralSize[s]))
                {
                    result = true;
                }
            }
                break;
        }

        return result;
    }
}

#endif