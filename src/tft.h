#ifndef TFT_H
#define TFT_H 1
// TUKRA MKII
// DISPLAY FUNCTIONS

// using namespace newdigate; // for AudioEventResponder
elapsedMillis buttLedTimer;

const uint32_t TFT_REFRESH = 40; // refresh every 40 milliseconds = 25Hz
const uint32_t BUTT_LED_REFRESH = 10;  // refresh every 10 milliseconds = 100Hz

PROGMEM const char keyName[48][8] = {   "C  ", "C#", "D  ", "D#", "E  ", "F  ", "F#", "G  ", "G#", "A  ", "A#", "B  ", // sharp
                                        "C  ", "Db", "D  ", "Eb", "E  ", "F  ", "Gb", "G  ", "Ab", "A  ", "Bb", "B  ", // flat
                                        "C  ", "C#", "D  ", "Eb", "E  ", "F  ", "F#", "G  ", "Ab", "A  ", "Bb", "B  ", // mixed
                                        "C  ", "C#", "D  ", "Eb", "E  ", "F  ", "F#", "G  ", "G#", "A  ", "Bb", "B"}; // mixed2
           
FLASHMEM bool masterCheck()
{
    if(masterSelect == true)
    {
        printDialogNotice("Not available on master track");
        return true;
    }
    else return false;
}

#define MASTER_TRACK_CHECK if(masterCheck()) return;

// Función auxiliar que comprueba si un parámetro tiene parameter lock asignado
// y cambia el color del texto a Cyan si es así
FLASHMEM
bool checkPlocksParam(uint8_t param)
{
    if(param != NO_PARAM && plockLane(param) < MAX_MOD_LANES)
    {
        tft.setTextColor(Cyan);
        return true;
    }
    return false;
}

// Versión que recibe el MenuId
FLASHMEM
bool checkPlocks(uint16_t MenuId)
{
    return checkPlocksParam(menuToParam(MenuId));
}

FLASHMEM
/**
 * Dibuja una barra vertical de navegación en el lado derecho del TFT
 * @param totalItems Número total de elementos en la lista
 * @param selectedItem Posición del elemento actualmente seleccionado (0-indexed)
 * @param visibleItems Número de elementos visibles en pantalla
 */
void drawScrollArrows(bool moreAbove, bool moreBelow, int16_t topTipY = 29, int16_t bottomTipY = 125)
{
    // solo aparecen si hay más contenido en esa dirección
    if(moreAbove) tft.fillTriangle(152, topTipY + 3, 158, topTipY + 3, 155, topTipY, UiLight);
    if(moreBelow) tft.fillTriangle(152, bottomTipY - 3, 158, bottomTipY - 3, 155, bottomTipY, UiLight);
}

static const int16_t capInset[] = {2, 1, 0, 0};

inline int16_t getColInset(int col, int totalW)
{
    int leftDist  = min(col, 3);
    int rightDist = min(totalW - 1 - col, 3);
    return capInset[min(leftDist, rightDist)];
}

// Bipolar: col 0 = center side (flat), col totalW-1 = tip (rounded)
inline int16_t getColInsetBipolar(int col, int totalW)
{
    int tipDist = min(totalW - 1 - col, 3);
    return capInset[tipDist];
}

// Fondo gris de Chord, MOD y Monitor: en los temas oscuros baja al 75%
FLASHMEM
uint16_t darkBarTrack()
{
    const bool darkTheme = (UiHeader >> 11) < 8;  // cabecera oscura
    return darkTheme ? ((UiTrack >> 1) & 0x7BEF) + ((UiTrack >> 2) & 0x39E7) : UiTrack;
}

FLASHMEM
void drawParamBar(int16_t x, int16_t y, int16_t w, int16_t h, 
                  int16_t val, int16_t maxVal, uint16_t color, 
                  uint8_t mode = 0, uint8_t radius = 3, uint16_t track)
{
    uint16_t dim = (color >> 1) & 0x7BEF;

    tft.fillRoundRect(x, y, w, h, radius, track ? track : UiTrack);

    if(mode == 1) // Bipolar
    {
        int16_t center = maxVal / 2;
        int16_t barWidth = w - 2;
        int16_t centerX = x + 1 + barWidth / 2;

        if(val < center)
        {
            int16_t halfW = centerX - x;
            int16_t fillW = (center - val) * halfW / center;
            int16_t fillW_prev = (val < center - 1) 
                ? (center - (val + 1)) * halfW / center : -1;

            if(fillW >= 5)
            {
                tft.fillRoundRect(centerX - fillW, y, fillW, h, radius, color);
                // Flatten center-side corners (3 top + 3 bottom)
                int16_t edgeX = centerX - 1;
                tft.drawPixel(edgeX,     y,         color);
                tft.drawPixel(edgeX,     y + 1,     color);
                tft.drawPixel(edgeX,     y + h - 2, color);
                tft.drawPixel(edgeX,     y + h - 1, color);
                tft.drawPixel(edgeX - 1, y,         color);
                tft.drawPixel(edgeX - 1, y + h - 1, color);

                // Sub-pixel dim at tip
                if(fillW == fillW_prev)
                {
                    int16_t tipX = centerX - fillW - 1;
                    tft.drawFastVLine(tipX, y + 2, h - 4, dim);
                    tft.drawPixel(tipX + 1, y + 1,     dim);
                    tft.drawPixel(tipX + 1, y + h - 2, dim);
                    tft.drawPixel(tipX + 2, y,          dim);
                    tft.drawPixel(tipX + 2, y + h - 1,  dim);
                }
            }
            else if(fillW > 0)
            {
                // col 0 = nearest center (flat), col fillW-1 = tip (rounded)
                for(int col = 0; col < fillW; col++)
                {
                    int16_t inset = getColInsetBipolar(col, fillW);
                    tft.drawFastVLine(centerX - 1 - col, y + inset, h - 2 * inset, color);
                }

                // Sub-pixel dim: diff between fillW+1 shape and current
                if(fillW == fillW_prev)
                {
                    int16_t nextW = fillW + 1;
                    for(int col = 0; col < nextW; col++)
                    {
                        int16_t nextInset = getColInsetBipolar(col, nextW);
                        int16_t px = centerX - 1 - col;
                        if(col >= fillW)
                        {
                            tft.drawFastVLine(px, y + nextInset, h - 2 * nextInset, dim);
                        }
                        else
                        {
                            int16_t curInset = getColInsetBipolar(col, fillW);
                            if(nextInset < curInset)
                            {
                                tft.drawFastVLine(px, y + nextInset, curInset - nextInset, dim);
                                tft.drawFastVLine(px, y + h - curInset, curInset - nextInset, dim);
                            }
                        }
                    }
                }
            }
            else // fillW == 0 but val < center: pure dim (e.g. val=62)
            {
                int16_t inset = capInset[0];
                tft.drawFastVLine(centerX - 1, y + inset, h - 2 * inset, dim);
            }
        }
        else if(val > center)
        {
            int16_t halfW = x + w - 1 - centerX;
            int16_t fillW = (val - center) * halfW / center;
            int16_t fillW_prev = (val > center + 1) 
                ? ((val - 1) - center) * halfW / center : -1;

            if(fillW >= 5)
            {
                tft.fillRoundRect(centerX + 1, y, fillW, h, radius, color);
                // Flatten center-side corners
                int16_t edgeX = centerX + 1;
                tft.drawPixel(edgeX,     y,         color);
                tft.drawPixel(edgeX,     y + 1,     color);
                tft.drawPixel(edgeX,     y + h - 2, color);
                tft.drawPixel(edgeX,     y + h - 1, color);
                tft.drawPixel(edgeX + 1, y,         color);
                tft.drawPixel(edgeX + 1, y + h - 1, color);

                // Sub-pixel dim at tip
                if(fillW == fillW_prev)
                {
                    int16_t tipX = centerX + 1 + fillW;
                    tft.drawFastVLine(tipX, y + 2, h - 4, dim);
                    tft.drawPixel(tipX - 1, y + 1,     dim);
                    tft.drawPixel(tipX - 1, y + h - 2, dim);
                    tft.drawPixel(tipX - 2, y,          dim);
                    tft.drawPixel(tipX - 2, y + h - 1,  dim);
                }
            }
            else if(fillW > 0)
            {
                // col 0 = nearest center (flat), col fillW-1 = tip (rounded)
                for(int col = 0; col < fillW; col++)
                {
                    int16_t inset = getColInsetBipolar(col, fillW);
                    tft.drawFastVLine(centerX + 1 + col, y + inset, h - 2 * inset, color);
                }

                if(fillW == fillW_prev)
                {
                    int16_t nextW = fillW + 1;
                    for(int col = 0; col < nextW; col++)
                    {
                        int16_t nextInset = getColInsetBipolar(col, nextW);
                        int16_t px = centerX + 1 + col;
                        if(col >= fillW)
                        {
                            tft.drawFastVLine(px, y + nextInset, h - 2 * nextInset, dim);
                        }
                        else
                        {
                            int16_t curInset = getColInsetBipolar(col, fillW);
                            if(nextInset < curInset)
                            {
                                tft.drawFastVLine(px, y + nextInset, curInset - nextInset, dim);
                                tft.drawFastVLine(px, y + h - curInset, curInset - nextInset, dim);
                            }
                        }
                    }
                }
            }
            else // fillW == 0 but val > center: pure dim (e.g. val=64)
            {
                int16_t inset = capInset[0];
                tft.drawFastVLine(centerX + 1, y + inset, h - 2 * inset, dim);
            }
        }

        tft.drawFastVLine(centerX, y, h, White);
    }
    else // Unipolar
    {
        int16_t fillW = val * w / maxVal;
        int16_t fillW_prev = (val > 0) ? (val - 1) * w / maxVal : -1;

        if(fillW >= 5)
            tft.fillRoundRect(x, y, fillW, h, radius, color);
        else if(fillW > 0)
        {
            for(int col = 0; col < fillW; col++)
            {
                int16_t inset = getColInset(col, fillW);
                tft.drawFastVLine(x + col, y + inset, h - 2 * inset, color);
            }
        }

        if(val > 0 && fillW == fillW_prev)
        {
            int16_t nextW = fillW + 1;
            for(int col = 0; col < nextW; col++)
            {
                int16_t nextInset = getColInset(col, nextW);
                if(col >= fillW)
                {
                    tft.drawFastVLine(x + col, y + nextInset, h - 2 * nextInset, dim);
                }
                else
                {
                    int16_t curInset = getColInset(col, fillW);
                    if(nextInset < curInset)
                    {
                        tft.drawFastVLine(x + col, y + nextInset, curInset - nextInset, dim);
                        tft.drawFastVLine(x + col, y + h - curInset, curInset - nextInset, dim);
                    }
                }
            }
        }
    }
}
// ```

// La clave de la unipolar para valores pequeños: el `for` con `min(leftDist, rightDist)` genera automáticamente formas capsulares correctas:
// ```
// fillW=1: [8]              una columna de 8px centrada
// fillW=2: [8, 8]           dos columnas iguales
// fillW=3: [8, 10, 8]       crece en el medio
// fillW=4: [8, 10, 10, 8]   simétrica
// fillW=5: fillRoundRect     ya funciona bien

// Parámetro como barra de 9 px; y es su centro. Con modulación, un círculo de 5 px dentro de la barra
// marca el valor que suena. mode: 0 unipolar, 1 bipolar (parte del centro, con una marca de la altura de la barra).
FLASHMEM
void drawParamLine(int16_t x, int16_t y, int16_t w, int16_t val, int16_t maxVal, uint16_t color,
                   uint8_t mode, bool hasMod, int16_t modVal)
{
    drawParamBar(x, y - 4, w, 9, val, maxVal, color, mode);

    if(mode == 1)
    {
        tft.drawFastVLine(x + 1 + (w - 2) / 2, y - 4, 9, DarkGrey);
    }

    if(hasMod)
    {
        const int16_t modX = constrain(x + constrain(modVal, 0, maxVal) * (w - 1) / maxVal, x + 3, x + w - 4);
        tft.fillCircle(modX, y, 2, UiModMark);
    }
}

FLASHMEM
void printNoteToBuffer(char* buffer, uint8_t note, int8_t octShift)
{
    sprintf(buffer, "%s%d", keyName[note % 12 + (accidentalMode * 12)], (note / 12) - 1 + octShift);
}

FLASHMEM
void printProbToBuffer(char* buffer, uint8_t prob_)
{
   const uint8_t p = READFROM(prob_, 0, 3);
   sprintf(buffer, "%.1f %%", (100.0 / 7.0) * p);
}

FLASHMEM
void printRangeToBuffer(char* buffer, uint8_t prob_)
{
   const uint8_t r = READFROM(prob_, 3, 5);
   sprintf(buffer, "%d", r);
}


FLASHMEM
void printModSourceToBuffer(char* buffer, uint8_t modSource, bool index = false)
{
    if(!index) {
        switch(modSource)
        {
            case NO_MODSOURCE:
                strcpy(buffer, "empty");
                break;
            case CV_INPUT_1 ...CV_INPUT_6:
                strcpy(buffer, "CV IN ");
                break;
            case LFO_1 ...LFO_16:
                strcpy(buffer, "LFO ");
                break;
            case TRACK_NOTE_1 ...TRACK_NOTE_16:
                strcpy(buffer, "NOTE ");
                break;
            case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                strcpy(buffer, "VELOCITY ");
                break;

            case TRACK_OUT_1 ...TRACK_OUT_16: // sin espacio al final
                switch(chan[modSource - TRACK_OUT_1].device)
                {
                    case ENVELOPE ...LFO_DEVICE:
                    case CV_RECORDER:
                        strcpy(buffer, chan[modSource - TRACK_OUT_1].devPresetName);
                        break;
                    default:
                        strcpy(buffer, "TRK OUT ");
                        break;
                }
                break;

            case MIDI_CC_0 ...MIDI_CC_127:
                strcpy(buffer, "MIDI CC ");
                break;
            case MIDI_LEARN:
                strcpy(buffer, "MIDI learn");
                break;
            case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                strcpy(buffer, "MACRO ");
                break;
        }
    }
    else
    {
        switch(modSource)
        {
            case CV_INPUT_1 ...CV_INPUT_6:
                sprintf(buffer, "%c", 'A' + (modSource - CV_INPUT_1));
                break;
            case LFO_1 ...LFO_16:
                sprintf(buffer, "%d", modSource - LFO_1 + 1);
                break;
            case TRACK_NOTE_1 ...TRACK_NOTE_16:
                sprintf(buffer, "%d", modSource - TRACK_NOTE_1 + 1);
                break;
            case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                sprintf(buffer, "%d", modSource - TRACK_VELOCITY_1 + 1);
                break;
            case TRACK_OUT_1 ...TRACK_OUT_16: 
                sprintf(buffer, "%d", modSource - TRACK_OUT_1 + 1);
                break;
            case MIDI_CC_0 ...MIDI_CC_127:
                sprintf(buffer, "%d", modSource - MIDI_CC_0);
                break;
            case MIDI_LEARN:
                buffer[0] = '\0'; // String vacío
                break;
            case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                sprintf(buffer, "%d", modSource - CONTROLLER_ENC_1 + 1);
                break;
            default:
                buffer[0] = '\0'; // String vacío para casos no manejados
                break;
        }
    }
}

FLASHMEM
void printSourceToBuffer(char* buffer, uint8_t source, bool index = false)
{
    if(!index)
    {
        switch(source)
        {
            case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                strcpy(buffer, "TRACK ");
                break;
            case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                strcpy(buffer, "MIDI CH ");
                break;
            case SOURCE_LFO_1 ...SOURCE_MIDI_CC_127:
                printModSourceToBuffer(buffer, source - 31, false); // 'LFO '
                break;
        }
    }
    else
    {
        switch(source)
        {
            case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                sprintf(buffer, "%d", source - SOURCE_TRACK_1 + 1);
                break;
            case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                sprintf(buffer, "%d", source - SOURCE_MIDI_1 + 1);
                break;
            case SOURCE_LFO_1 ...SOURCE_MIDI_CC_127:
                printModSourceToBuffer(buffer, source - 31, true);   // '3'
                break;
        }
    }
}


FLASHMEM
void printResetSettingsToBuffer(char* buffer, uint8_t settings)
{
   switch(settings)
   {
       case GATE_ON_PLAY:
           strcpy(buffer, "Play Gate");
           break;
       case GATE_ON_STOP:
           strcpy(buffer, "Stop Gate");
           break;
       case RESET_PATTERN:
           strcpy(buffer, "Pattern RST");
           break;
       case RESET_ONCE:
           strcpy(buffer, "Play Trigger");
           break;
       case RESET_CLOCK_DIVIDED:
       default:
           sprintf(buffer, "/%d STPS", settings - RESET_ONCE);
           break;
   }
}

FLASHMEM
void printWaveform2ToBuffer(char* buffer, uint8_t w) // version for the LFO wavforms names
{
   switch(w)
   {
       case 0:
           strcpy(buffer, "TRIANGLE");
           break;
       case 1:
           strcpy(buffer, "SAW");
           break;
       case 2:
           strcpy(buffer, "RAMP");
           break;
       case 3:
           strcpy(buffer, "SQUARE");
           break;
       case 4:
           strcpy(buffer, "RANDOM");
           break;
       case 5:
           strcpy(buffer, "SAMPLE&HOLD");
           break;
   }
}

FLASHMEM
void printWaveformToBuffer(char* buffer, uint8_t w)
{
    switch(w)
    {
        case 0:
            strcpy(buffer, "SINE");
            break;
        case 1:
            strcpy(buffer, "TRIANGLE");
            break;
        case 2:
            strcpy(buffer, "SAW");
            break;
        case 3:
            strcpy(buffer, "SQUARE");
            break;
        default:
            strcpy(buffer, "Unknown");
            break;
    }
}

FLASHMEM
void printLfo(uint8_t cycles = 2)
{
    // Generar gráfico
    const int8_t center = DISPLAY_OFFSET + 26;
    tft.drawRect(0, DISPLAY_OFFSET + 1, 160, 50, UiScopeBorder);
    tft.drawFastHLine(1, center, 158, UiScopeBorder);
    // division de compases:
    // for(int i = 1; i < cycles; i++)
    // {
    //     tft.drawFastVLine((160 / cycles) * i, DISPLAY_OFFSET,  50, DarkGrey);
    // }
    int8_t graphData[158];
    tempLfo.generatePreview(graphData, 158, cycles);
    int8_t y = (-graphData[0] / 5) + center;
    if(y > center)
    {
        tft.drawFastVLine(0, center, y - center, UiLfoStart);
        tft.drawFastVLine(1, center, y - center, UiLfoStart);
    }
    else if(y < center)
    {
        tft.drawFastVLine(0, y, center - y, UiLfoStart);
        tft.drawFastVLine(1, y, center - y, UiLfoStart);
    }
    int8_t y2;
    for(int i = 0; i < 157; i++)
    {
        y2 = (-graphData[i + 1] / 5) + center;
        tft.drawLine(i + 1, y, i + 2, y2, UiScope);
        y = y2;
    }
}

const int zoomLevel = 4; // esta invertido, 1 seria zoom maximo

FLASHMEM
void printSampleName(bool melodic_sample_player = false)
{
    uint8_t bank_;
    uint8_t sample_;

    if(melodic_sample_player == true)
    {
        // en loopPlacer aka Slicer el mismo parámetro es sample select (es el 0)
        int sampleId = chan[selTrack].samples[trkScn[selTrack][samplePlayerMelodic::param_::setSample]];
        // nuevo sistema
        bank_ = sampleId / 128;
        sample_ = sampleId % 128;
    }
    else
    {
        // el sample que suena, con modulación:
        bank_ = liveValue(selTrack, samplePlayer::param_::setSampleBank);
        sample_ = liveValue(selTrack, samplePlayer::param_::setSample);
        sample_ = constrain (sample_, 0, maxWav[bank_] - 1);
    }
    char* sampleName = audioTable[bank_][sample_].fileName;
    char buffer[26];
    int longitud = strlen(sampleName);
    snprintf(buffer, sizeof(buffer), "%.*s", longitud - 4, sampleName);

    tft.setCursor(80, DISPLAY_OFFSET + 10, true);
    tft.setTextColor(LightGrey, Black);
    tft.setFont(Arial_8);
    tft.print(buffer);
    tft.setTextColor(White);
    tft.setFont(Arial_10);
}


const int16_t zoomLento = 16;
const int16_t limiteLento = zoomLento * 157;

FLASHMEM void printSlowOsc()
{
    uint8_t x = 1;
    int16_t y;
    int16_t y2;
    // marco del osciloscopio 
    tft.drawRect(0, DISPLAY_OFFSET + 1, 160, 50, UiScopeBorder);
    while(oscilloscope.available())
    {
        oscPos++;
        if(oscPos > limiteLento) oscPos = 0;

        int16_t *buffer = oscilloscope.readBuffer();
        if(oscPos % zoomLento == 0)
        {
            oscArray[oscPos / zoomLento] = buffer[0]; // >> 8;
        }

        oscilloscope.freeBuffer();
    }

    // version scroll lateral
    int16_t pos = (oscPos / zoomLento) + 1;
    y = (oscArray[pos % 158] / 1311) + DISPLAY_OFFSET + 25;
    for(int i = 0; i < 157; i++)
    {
        pos++;
        y2 = (oscArray[pos % 158] / 1311) + DISPLAY_OFFSET + 25;
        tft.drawLine(x, y, x + 1, y2, UiScope);
        x++;
        y = y2;
    }

    // version sin scroll horizontal, linea verde
    // y = (oscArray[0] / 1311) + DISPLAY_OFFSET + 25;
    // for(int i = 0; i < 157; i++)
    // {
    //     y2 = (oscArray[i + 1] / 1311) + DISPLAY_OFFSET + 25;
    //     tft.drawLine(x, y, x + 1, y2, Orange);
    //     x++;
    //     y = y2;
    // }
    // tft.drawFastVLine((oscPos / zoomLento) + 1, DISPLAY_OFFSET + 2, 48, Green);
}

FLASHMEM
void printOsc(bool zero = false)
{
    // marco del osciloscopio 
    tft.drawRect(0, DISPLAY_OFFSET + 1, 160, 50, UiScopeBorder);

    uint8_t x = 1;
    int16_t y;
    int16_t y2;
    int16_t tempArray[AUDIO_BLOCK_SAMPLES];
    bool initOsc = false;
    int startIndex = 0;
    
    while(x < 153)
    {
        if(oscilloscope.available())
        {
            memcpy(tempArray, oscilloscope.readBuffer(), AUDIO_BLOCK_SAMPLES * 2);
            oscilloscope.freeBuffer();
            
            // Búsqueda del zero crossing solo una vez
            if(!zero) {
                for(int i = 0; i < AUDIO_BLOCK_SAMPLES - 1; i++) {
                    if(tempArray[i] >= 0 && tempArray[i + 1] < 0) {
                        zero = true;
                        startIndex = i + 1;
                        break;
                    }
                }
                
                if(!zero) continue;
            }
            else {
                // Para bloques posteriores, mantenemos la coherencia del zoom
                startIndex = startIndex % zoomLevel;
            }
            
            // Inicialización del primer punto (solo la primera vez)
            if(initOsc == false) {
                y = (tempArray[startIndex] / 1311) + DISPLAY_OFFSET + 25;
                initOsc = true;
            }
            else {
                // Para bloques posteriores, conectamos desde el punto correcto según startIndex
                y2 = (tempArray[startIndex] / 1311) + DISPLAY_OFFSET + 25;
                tft.drawLine(x, y, x + 1, y2, UiScope);
                x++;
                y = y2;
            }
            
            // Dibujo normal con zoom manteniendo el offset del zero crossing
            for(int i = startIndex; i + zoomLevel < AUDIO_BLOCK_SAMPLES; i += zoomLevel) {
                y2 = (tempArray[i + zoomLevel] / 1311) + DISPLAY_OFFSET + 25;
                tft.drawLine(x, y, x + 1, y2, UiScope);
                x++;
                y = y2;
            }
        }
        else 
        {
            // pintar aqui lo que falte de linea
            tft.drawFastHLine(x, DISPLAY_OFFSET + 25, 159 - x, UiScope);
            break;
        }
    }
    
    oscilloscope.clear();

    if(chan[selTrack].device == SAMPLE_PLAYER && popUpTimer > devicePopUp)
    {
        printSampleName();
    }
}


FLASHMEM
void printBoolToBuffer(char* buffer, bool b)
{
   if(b == true)
   {
       strcpy(buffer, "ON");
   }
   else strcpy(buffer, "OFF");
}

FLASHMEM void printDecayToBuffer(char* buffer, float f)
{
    if(f < 10.0f)
    {
        // milisegundos con 2 decimales
        sprintf(buffer, "%.2f ms", f);
    }
    else if (f < 100.0f)
    {
        // milisegundos 1 decimal
        sprintf(buffer, "%.1f ms", f);
    }
    else if (f < 1000.0f)
    {
        // milisegundos 0 decimales
        sprintf(buffer, "%.0f ms", f);
    }
    else if (f < 10000.0f)
    {
        // segundos con 2 decimales
        sprintf(buffer, "%.2f s", f / 1000.0f);
    }
    else
    {
        // segundos 1 decimale
        sprintf(buffer, "%.1f s", f / 1000.0f);
    }
}

// 0..127 como porcentaje 0.0..100.0
FLASHMEM void printPercentToBuffer(char* buffer, uint8_t val)
{
    sprintf(buffer, "%.1f%%", val * (100.0f / 127.0f));
}

FLASHMEM
void printDeviceParamToBuffer(char* buffer, uint8_t track, uint8_t param)
{
    // trkScn
    uint8_t val = trkScn[track][param];

    if(selectedSteps != 0 || apply2All == true)
    {
        const uint8_t newVal = plockValue(param + DEV_1_PARAM);
        if(newVal != USE_STORED_VALUE)
        {
            val = newVal;
            tft.setTextColor(Cyan, Black);
        }
    } else tft.setTextColor(Green, Black); // Yellow);

    switch(chan[track].device)
    {
        case KICK_DRUM:
            switch(param)
            {
                case KickDrum::param_::freq:
                    printNoteToBuffer(buffer, val);
                    break;
                case KickDrum::param_::waveform:
                    printWaveformToBuffer(buffer, val);
                    break;
                case KickDrum::param_::ampEnvDecay:
                case KickDrum::param_::modEnvDecay:
                    // sprintf(buffer, "%.1fms", decayTable[val]);
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case KickDrum::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTable[val]);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case ANALOG_SNARE_PLAITS:
            switch(param)
            {
                case AnalogSnareDrum::param_::freq:
                    printNoteToBuffer(buffer, val);
                    break;
                case AnalogSnareDrum::param_::decay:
                case AnalogSnareDrum::param_::tone:
                case AnalogSnareDrum::param_::pitchEnv:
                case AnalogSnareDrum::param_::accent:
                case AnalogSnareDrum::param_::noiseDecay:
                case AnalogSnareDrum::param_::snappy:
                    printPercentToBuffer(buffer, val);
                    break;
                case AnalogSnareDrum::param_::noiseColor:
                    sprintf(buffer, "%.1f%%", val / 0.9f);
                    break;
            }
            break;
        case MIDI_CC:
            switch(param)
            {
                case MidiCC::param_::cc1Number:
                case MidiCC::param_::cc2Number:
                case MidiCC::param_::cc3Number:
                case MidiCC::param_::cc4Number:
                    if(val == 0) sprintf(buffer, "OFF");
                    else sprintf(buffer, "CC %d", val - 1);
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case CHORD_MIDI:
            switch(param)
            {
                case ChordMidi::param_::chordType:
                    if(val == 0) strcpy(buffer, "C.TRACK");
                    else strcpy(buffer, chordList[val - 1].shortName);
                    break;
                case ChordMidi::param_::octave:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case ChordMidi::param_::cc1Number:
                case ChordMidi::param_::cc2Number:
                    if(val == 0) sprintf(buffer, "OFF");
                    else sprintf(buffer, "CC %d", val - 1);
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case POLY_GRAINS:
            switch(param)
            {
                case PolyGrains::param_::chordType:
                    if(val == 0) strcpy(buffer, "C.TRACK");
                    else strcpy(buffer, chordList[val - 1].shortName);
                    break;
                case PolyGrains::param_::setSample: // 16..31: el mismo slot con SYNC
                {
                    uint16_t sampleId = chan[selTrack].samples[val & 15];
                    uint8_t bank_ = sampleId / 128;
                    uint8_t sample_ = sampleId % 128;
                    snprintf(buffer, 20, "%s%s", val > 15 ? "SYNC " : "", audioTable[bank_][sample_].fileName); // 20: el buffer más corto de los que llaman
                }
                    break;
                case PolyGrains::param_::envelope: // A:ataque / D:release
                {
                    char a[12], r[12];
                    printDecayToBuffer(a, decayTable[PolyGrains::envAttackIndex(val)]);
                    printDecayToBuffer(r, decayTable[PolyGrains::envReleaseIndex(val)]);
                    sprintf(buffer, "A:%s / D:%s", a, r);
                }
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case FM_SYNTH:
            switch(param)
            {
                case FmSynth::param_::mode:   // la posición; algoritmo, onda y LPG los enseña printFmMode
                    sprintf(buffer, "%d", val + 1);
                    break;
                case FmSynth::param_::ratio: // el nombre (la parte musical) o, si no tiene, "1:3"
                {
                    const FmPair& p = fmPairs[min(val, uint8_t(FM_PAIRS - 1))];
                    if(p.name[0]) strcpy(buffer, p.name);
                    else sprintf(buffer, "%.3g:%.3g", p.a, p.b);
                }
                    break;
                case FmSynth::param_::modDecay:
                    if(val >= 127) strcpy(buffer, "HOLD");
                    else printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case FmSynth::param_::modAttack:
                case FmSynth::param_::ampEnvAttack:
                case FmSynth::param_::ampEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case WAVETABLE:
            switch(param)
            {
                case WavetableSynth::param_::envFilt:   // bipolar, como ENV>SCAN
                case WavetableSynth::param_::envScan:
                    sprintf(buffer, "%d%%", int(map(val, 0, 126, -100, 100)));
                    break;
                case WavetableSynth::param_::wave:
                {
                    // wave number with its morph towards the next one: 1.0 .. waves
                    const wt::Table* t = (deviceInfo[track] & IS_DEVICE) ? static_cast<WavetableSynth*>(waves[track])->getTable() : nullptr;
                    if(t) sprintf(buffer, "%.1f", 1.0f + val * (t->waves - 1) / 254.0f);
                    else strcpy(buffer, "NO TABLE");
                }
                    break;
                case WavetableSynth::param_::width:
                    if(val == 0) strcpy(buffer, "OFF");
                    else sprintf(buffer, "%d%%", val * 100 / 127);
                    break;
                case WavetableSynth::param_::attack:
                case WavetableSynth::param_::decay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case WavetableSynth::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTableLadder[val]);
                    break;
                case WavetableSynth::param_::filtRes:
                    printPercentToBuffer(buffer, val);
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case HARMONIC_OSCILLATOR: // harmonic oscillator!
            switch(param)
            {
                case MultiOsc::param_::oct:
                    sprintf(buffer,"%d", val - 5);
                    break;
                case MultiOsc::param_::amount:
                    sprintf(buffer, "%.1f%%", (2 * val - 127) * (100.0f / 127.0f));
                    break;
                case MultiOsc::param_::attack:
                case MultiOsc::param_::decay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case MultiOsc::param_::harmonics:
                    switch(val)
                    {
                        case 0:
                            sprintf(buffer, "NATURAL");
                            break;
                        case 1:
                            sprintf(buffer, "ODD");
                            break;
                        case 2:
                            sprintf(buffer, "ODD FOLD");
                            break;
                        case 3:
                            sprintf(buffer, "ULTRA FOLD");
                            break;
                        case 4:
                            sprintf(buffer, "FIBONACCI");
                            break;
                        case 5:
                            sprintf(buffer, "STRINGS");
                            break;
                        case 6:
                            sprintf(buffer, "OCT&FIFTH");
                            break;
                        case 7:
                            sprintf(buffer, "BELL");
                            break;
                        case 8:
                            sprintf(buffer, "PRIMES");
                            break;
                        case 9:
                            sprintf(buffer, "POWERS");
                            break;
                        case 10:
                            sprintf(buffer, "RANDOM");
                            break;

                    }
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case FM_PERC_OK:
            switch(param)
            {
                case HiHat::param_::ampEnvDecay:
                case HiHat::param_::modEnvDecay:
                case HiHat::param_::noiseEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case HiHat::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTable[val]);
                    break;
                case HiHat::param_::freq:
                    // printNoteToBuffer(buffer, val);
                    sprintf(buffer, "%d ST", val - 63);
                    break;
                default:
                    printPercentToBuffer(buffer, val);    
                    break;
            }
            break;
        case BELLS:
            switch(param)
            {
                case Bells::param_::octave:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case Bells::param_::fmAmount:
                    sprintf(buffer, "%.1f%%", volumeTable[val] * 100.0f);
                    break;
                case Bells::param_::ampEnvDecay:
                case Bells::param_::modEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case Bells::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTable[val]);
                    break;
                case Bells::param_::modToFilter:
                case Bells::param_::modToPhase:
                    sprintf(buffer, "%.1f%%", volumeTableBipolar[val] * 100.0f);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case ENVELOPE:
            switch(param)
            {
                case Envelope::param_::attack:
                case Envelope::param_::decay:
                case Envelope::param_::release:
                case Envelope::param_::envDelay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case Envelope::param_::amplitude:
                    sprintf(buffer, "%.1f%%", (2 * val - 127) * (100.0f / 127.0f));
                    break;
                case Envelope::param_::offset:
                    sprintf(buffer, "%d%%", int(map(val, 0, 126, -100, 100)));
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case SAMPLE_PLAYER:
            switch(param)
            {
                case samplePlayer::param_::setSample:
                    {
                        uint8_t bank_ = trkScn[selTrack][samplePlayer::param_::setSampleBank];
                        // el nombre depende también del banco, que puede tener su propio p-lock
                        if(selectedSteps != 0 || apply2All == true)
                        {
                            const uint8_t bankVal = plockValue(DEV_2_PARAM);
                            if(bankVal != USE_STORED_VALUE) bank_ = bankVal;
                        }
                        const char* name = audioTable[bank_][val].fileName;
                        int len = strlen(name) - 4;
                        if (len > 0) snprintf(buffer, len + 1, "%s", name);
                        else sprintf(buffer, "%s", name);
                    }
                    break;
                case samplePlayer::param_::setSampleBank:
                    sprintf(buffer, "%d-%s", val + 1, sampleBankName[val]);
                    break;
                case samplePlayer::param_::setDecay:
                    if(trkScn[track][samplePlayer::param_::setMode] % 3 != samplePlayer::ONE_SHOT) // release
                    printDecayToBuffer(buffer, decayTable[val]);
                    else if(val < 127)
                    printDecayToBuffer(buffer, decayTable[val + 1]);
                    else
                    sprintf(buffer, "INFINITE");
                    break;
                case samplePlayer::param_::setMode:
                    {
                        static const char modeName[][17] PROGMEM = {"ONE SHOT", "GATE", "LOOP", "REVERSE ONE SHOT", "REVERSE GATE", "REVERSE LOOP"};
                        strcpy(buffer, modeName[val <= samplePlayer::REV_LOOP ? val : 0]);
                    }
                    break;
                case samplePlayer::param_::setPitch:
                    sprintf(buffer, "%d st", val - 60);
                    break;
                case samplePlayer::param_::setCutoff:
                    if(val < 63)
                    sprintf(buffer, "LP %.1fHz", filterTable[(val * 2) + 3]);
                    else if(val > 63)
                    sprintf(buffer, "HP %.1fHz", filterTable[(val - 64) * 2]);
                    else
                    sprintf(buffer, "OFF");
                    break;
                
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case SAMPLE_PLAYER_MELODIC: 
            switch(param)
            {
                case samplePlayerMelodic::param_::setSample:
                {
                    uint16_t sampleId = chan[selTrack].samples[val];
                    uint8_t bank_ = sampleId / 128;
                    uint8_t sample_ = sampleId % 128;
                    // el nombre puede tener 29 caracteres y algunos buffers solo 20: se corta a 15
                    snprintf(buffer, 16, "%s", audioTable[bank_][sample_].fileName);
                }
                    break;
                case samplePlayerMelodic::param_::attack:
                case samplePlayerMelodic::param_::decay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case samplePlayerMelodic::param_::setPitch:
                    sprintf(buffer, "%d st", val - 60);
                    break;
                case samplePlayerMelodic::param_::setLoopType:
                    switch(val)
                    {
                        case 0:
                            strcpy(buffer, "ONE SHOT");
                            break;
                        case 1:
                            strcpy(buffer, "GATE");
                            break;
                        case 2:
                            strcpy(buffer, "LOOP");
                            break;
                        case 3:
                            strcpy(buffer, "PINGPONG");
                            break;                        
                        case 4:
                            strcpy(buffer, "S.ONE SHOT");
                            break;
                        case 5:
                            strcpy(buffer, "S.GATE");
                            break;
                        case 6:
                            strcpy(buffer, "S.LOOP");
                            break;
                        case 7:
                            strcpy(buffer, "S.PINGPONG");
                            break;                        
                    }
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case CHORDS2:
            switch(param)
            {
                case Chords2::param_::chordType:
                    if(val == 0)
                    strcpy(buffer, "C.TRACK");
                    else
                    strcpy(buffer, chordList[val - 1].shortName);
                    break;
                case Chords2::param_::inversion:
                    sprintf(buffer, "%d", val);
                    break;
                case Chords2::param_::attack:
                case Chords2::param_::decay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case Chords2::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTableCv[val]);
                    break;
                case Chords2::param_::waveform:
                    printWaveformToBuffer(buffer, val);
                    break;
      
                case Chords2::param_::filtRes:
                    printPercentToBuffer(buffer, val); 
                    break;
                case Chords2::param_::envToFilt:
                    sprintf(buffer, "%.1f%%", (val - 63) / 0.63f);
                    break;
            }
            break;
        case PAD:
            switch(param)
            {
                case AmbientPad::param_::chordType:
                    if(val == 0)
                    strcpy(buffer, "C.TRACK");
                    else
                    strcpy(buffer, chordList[val - 1].shortName);
                    break;
                case AmbientPad::param_::inversion:
                    sprintf(buffer, "%d", val); 
                    break;
                case AmbientPad::param_::attackTime:
                case AmbientPad::param_::releaseTime:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case AmbientPad::param_::filtCutoff:
                    sprintf(buffer, "%.1fHz", filterTable[val]);
                    break;

                case AmbientPad::param_::lfoRate:
                case AmbientPad::param_::lfoToFilter:
                    printPercentToBuffer(buffer, val); 
                    break;
                case AmbientPad::param_::filtEnvAmt: // chorus depth
                    sprintf(buffer, "%.1f%%", (val - 63) / 0.63f);
                    break;
            }
            break;
        case RUBBER_SYNTH:
            switch(param)
            {
                case RubberSynth::param_::oct:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case RubberSynth::param_::waveform:
                    printWaveformToBuffer(buffer, val);
                    break;
                case RubberSynth::param_::ampEnvAttack:
                case RubberSynth::param_::ampEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case RubberSynth::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTableCv[val]);
                    break;
                case RubberSynth::param_::envToShape:
                    printPercentToBuffer(buffer, val);
                    break;
                case RubberSynth::param_::filtAperture:
                    sprintf(buffer, "%.2f Oct", (8.6f * val) / 127.0f);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case STEREO_SUPER_SAW:
            switch(param)
            {
                case StereoSuperSaw::param_::freq:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case StereoSuperSaw::param_::waveform:
                    printWaveformToBuffer(buffer, val);
                    break;
                case StereoSuperSaw::param_::ampEnvAttack:
                case StereoSuperSaw::param_::ampEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case StereoSuperSaw::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTableCv[val]);
                    break;
                case StereoSuperSaw::param_::filtMode:
                    sprintf(buffer, "%.1f%%", val / 1.26f);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case LFO_DEVICE:
            switch(param)
            {
                case LfoDev::param_::slew:
                    printBoolToBuffer(buffer, val);
                    break;
                case LfoDev::param_::mode:
                    if(val == 0)
                        strcpy(buffer, "NORMAL");
                    else
                        strcpy(buffer, "S&H");
                    break;
                case LfoDev::param_::chan:
                    sprintf(buffer, "%d", val + 1);
                    break;
                default:
                    strcpy(buffer, "");
                    break;
            }
            break;
        case VOCT:
            switch(param)
            {
                case Voct::param_::octave:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case Voct::param_::slew:
                    sprintf(buffer, "%dms", val * 8);
                    break;
                case Voct::param_::Source:
                    switch(val)
                    {
                        case Voct::source_::midi_note:
                        sprintf(buffer, "NOTE");
                        break;
                        case Voct::source_::midi_velocity:
                        sprintf(buffer, "VELOCITY");
                        break;
                        case Voct::source_::project_key:
                        sprintf(buffer, "PROJ.KEY");
                        break;
                        case Voct::source_::chords_root:
                        sprintf(buffer, "CHRD.ROOT");
                        break;
                    }
                    break;
                case Voct::param_::slewMode:
                    if(val == 0) strcpy(buffer, "LIN");
                    else strcpy(buffer, "EXP");
                    break;
                case Voct::param_::vibrato_amount:
                    printPercentToBuffer(buffer, val);
                    break;
                case Voct::param_::vibrato_freq:
                    sprintf(buffer, "%.1fHz", val / 4.0f);
                    break;
                case Voct::param_::vibrato_attack:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case Voct::param_::vibrato_decay:
                    if(val == 127)
                    strcpy(buffer, "INFINITE");
                    else
                    printDecayToBuffer(buffer, decayTable[val + 1]);
                    break;
            }
            break;
        case LADDER_SYNTH:
            switch(param)
            {
                case LadderSynth::param_::freq:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case LadderSynth::param_::waveform:
                    printWaveformToBuffer(buffer, val % 4);
                    if(val < 4)
                    strcat(buffer, " SUB");
                    else if (val < 8)
                    strcat(buffer, " DTN");
                    else if(val < 12)
                    strcat(buffer, " SUB II");
                    else // if (val < 16)
                    strcat(buffer, " DTN II");
                    break;
                case LadderSynth::param_::ampEnvAttack:
                case LadderSynth::param_::ampEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case LadderSynth::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTableLadder[val]);
                    break;
                case LadderSynth::param_::modToFilt:
                    sprintf(buffer, "%.1f%%", (val - 63) / 0.63f);
                    break;
                case LadderSynth::param_::level:
                    if(trkScn[selTrack][LadderSynth::param_::waveform] < 4)
                    sprintf(buffer, "%.1f%%", val / 1.26f);
                    else
                    sprintf(buffer, "%.1f%%", (val - 63) / 0.63f);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case RAW_OSCILLATOR:
            switch(param)
            {
                case RawOscillator::param_::oct:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case RawOscillator::param_::waveform:
                case RawOscillator::param_::waveform2:
                case RawOscillator::param_::waveform3:
                    printWaveformToBuffer(buffer, val);
                    break;
                case RawOscillator::param_::level2:
                case RawOscillator::param_::level3:
                    printPercentToBuffer(buffer, val);
                    break;
                case RawOscillator::param_::pitch2:
                    sprintf(buffer, "%d st", val - 12);
                    break;
                case RawOscillator::param_::slewTime:
                    sprintf(buffer, "%dms", val * 2);
                    break;
               
            }
            break;
        case CYMBAL:
            switch(param)
            {
                case Cymbal::param_::freq:
                    sprintf(buffer, "%.1fHz", eighth_tone_table[val] * 2000.0f);
                    break;
                case Cymbal::param_::spread:
                case Cymbal::param_::noise:
                case Cymbal::param_::filtRes:
                case Cymbal::param_::amp:
                    printPercentToBuffer(buffer, val);
                    break;
                case Cymbal::param_::ampEnvDecay:
                case Cymbal::param_::ampEnvAttack:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case Cymbal::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTable[val + 27]);
                    break;
            }
            break;
        case VOICE:
            switch(param)
            {
                case VosimSynth::param_::octave:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case VosimSynth::param_::attackTime:
                case VosimSynth::param_::releaseTime:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;    
            }
            break;
        case SYNTH303:
            switch(param)
            {
                case Synth303::param_::octave:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case Synth303::param_::waveform:
                case Synth303::param_::overdrive:
                case Synth303::param_::modToFilt:
                case Synth303::param_::filtRes:
                    printPercentToBuffer(buffer, val);
                    break;
                case Synth303::param_::filtertype:
                {
                    // continuo: 0 = LP, 63-64 = BP, 127 = HP, y mezcla entre medias
                    const int bp = abs(val - 64) <= 2;
                    if(val <= 1) sprintf(buffer, "LOW PASS");
                    else if(val >= 126) sprintf(buffer, "HIGH PASS");
                    else if(bp) sprintf(buffer, "BAND PASS");
                    else if(val < 64) sprintf(buffer, "LP>BP %d%%", (val * 100) / 64);
                    else sprintf(buffer, "BP>HP %d%%", ((val - 64) * 100) / 63);
                    break;
                }
                case Synth303::param_::EnvDecay:
                    printPercentToBuffer(buffer, val);
                
                    break;
                case Synth303::param_::filtFrq:
                {
                    float kf = pow(2.0f, val/127.0f * 7.0f - 7.0f);
                    float hz = kf * 7023.0f; // 44100/(2*pi) ≈ 7023
                    sprintf(buffer, (hz >= 1000) ? "%.2fkHz" : "%.0fHz", (hz >= 1000) ? hz/1000 : hz);
                }
                    break;
            }
            break;
        case RAW_COMPLEX:
            switch(param)
            {
                case ComplexRaw::param_::oct:
                    sprintf(buffer, "%d", val - 5);
                    break;

                case ComplexRaw::param_::waveform:
                    printWaveformToBuffer(buffer, val);
                    break;

                case ComplexRaw::param_::modType:
                    switch(val)
                    {
                        case ComplexRaw::modTypes::pitch_modulation:
                            sprintf(buffer, "FREQUENCY");
                            break;

                        case ComplexRaw::modTypes::phase_modulation:
                            sprintf(buffer, "PHASE");
                            break;    

                        case ComplexRaw::modTypes::timbre_modulation:
                            sprintf(buffer, "TIMBRE");
                            break;    

                        case ComplexRaw::modTypes::ring_modulation:
                            sprintf(buffer, "RING");
                            break;    
                    }
                    break;
                
                case ComplexRaw::param_::osc2Pitch:
                    sprintf(buffer, "%d st", val - 60);
                    break;
                
                case ComplexRaw::param_::timbre:
                    printPercentToBuffer(buffer, val);
                    break;
                
                case ComplexRaw::param_::modAttack:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case ComplexRaw::param_::modDecay:
                    if(val == 127)
                    sprintf(buffer, "INFINITE");
                    else
                    printDecayToBuffer(buffer, decayTable[val + 1]);
                    break;
                
                default:
                    sprintf(buffer, "%d", val);    
                    break;
            }
            break;
        case CV_RECORDER:
            switch(param)
            {
                case CvRecorder::param_::setInput:
                    sprintf(buffer, "%c", 'A' + (val));
                    break;
                case CvRecorder::param_::mode:
                    printBoolToBuffer(buffer, val);
                    break;
                case CvRecorder::param_::inputRange:
                    if(val == 0) sprintf(buffer, "-5V / +5V");
                    else if(val == 1) sprintf(buffer, "0V / +5V");
                    else sprintf(buffer, "0V / 10V");
                    break;
                case CvRecorder::param_::midiCcOut:
                    if(val == 0) sprintf(buffer, "OFF");
                    else sprintf(buffer, "CC %d", val - 1);
                    break;
                    
                default:
                    sprintf(buffer, "%d", val);    
                    break;
            }
            break;
        case PLUCK2:
            switch(param)
            {
                case PluckSynth2::param_::oct:
                    sprintf(buffer, "%d", val - 5);
                    break;
                case PluckSynth2::param_::mode:
                    if(val == 0)
                    sprintf(buffer, "DUOPHONIC");
                    else if(val == 1)
                    sprintf(buffer, "HARMONIC");
                    else if(val == 2)
                    sprintf(buffer, "H.GATED");
                    break;
                case PluckSynth2::param_::stereo:
                    sprintf(buffer, "%.1f %%", ((val / 63.0f) - 1.0f) * 100.0f);
                    break;
                case PluckSynth2::param_::harmonicNumber:
                    sprintf(buffer, "%d", val + 1);
                    break;
                case PluckSynth2::param_::HarmonicLevel:
                case PluckSynth2::param_::damp:
                    sprintf(buffer, "%.1f %%", val * (100.0f / 127.0f));
                    break;
                case PluckSynth2::param_::decay:
                    printDecayToBuffer(buffer, decayTable[val] * 5.0f);
                    break;
                case PluckSynth2::param_::release:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                
            }
            break;
        case SLICER:
            switch(param)
            {
                case loopPlayer::param_::setSample:
                {
                    uint16_t sampleId = chan[selTrack].samples[val];
                    uint8_t bank_ = sampleId / 128;
                    uint8_t sample_ = sampleId % 128;
                    // el nombre puede tener 29 caracteres y algunos buffers solo 20: se corta a 15
                    snprintf(buffer, 16, "%s", audioTable[bank_][sample_].fileName);
                }
                    break;
                case loopPlayer::param_::setMaxSlices:
                case loopPlayer::param_::selectSlice:
                    sprintf(buffer, "%d", val + 1);
                    break;    
                case loopPlayer::param_::attack: // ojo, este no hace nada
                    sprintf(buffer, "%d", val);    
                    break;    
                case loopPlayer::param_::selectLoopPlayMode:
                    switch(val)
                    {
                        case 0:
                            strcpy(buffer, "RESET");
                            break;
                        case 1:
                            strcpy(buffer, "FORWARD");
                            break;
                        case 2:
                            strcpy(buffer, "BACKWARD");
                            break;
                        case 3:
                            strcpy(buffer, "RANDOM");
                            break;
                        case 4:
                            strcpy(buffer, "REPEAT");
                            break;
                    }
                    break;   
                case loopPlayer::param_::setPitch:
                    sprintf(buffer, "%d st", val -60);
                    break;  
                case loopPlayer::param_::decay:
                    sprintf(buffer, "%d%%", val);
                    break;  
                case loopPlayer::param_::djFilter:
                    if(val < 63)
                    sprintf(buffer, "LP %.1fHz", filterTable[(val * 2) + 3]);
                    else if(val > 63)
                    sprintf(buffer, "HP %.1fHz", filterTable[(val - 64) * 2]);
                    else
                    sprintf(buffer, "OFF");
                    break;
            }
            break;
        case KICK_SYNTH_PLAITS:
            switch(param)
            {
                case BassDrumVoice::param_::freq:
                    printNoteToBuffer(buffer, val);
                    break;
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case TOM2:
            switch(param)
            {
                case TomDrumNew::param_::freq:
                    printNoteToBuffer(buffer, val);
                    break;
                case TomDrumNew::param_::ampEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val + 7]);
                    break;
                case TomDrumNew::param_::modToFreq:
                    sprintf(buffer, "%d%%", ((val - 63) * 100) / 63);
                    break;
                
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case NOISE_SYNTH:
            switch(param)
            {
                case NoiseSynth::param_::filtFrq:
                    sprintf(buffer, "%.1fHz", filterTable[val]);
                    break;
                case NoiseSynth::param_::filtRes:
                    printPercentToBuffer(buffer, val);
                    break;
                case NoiseSynth::param_::modToFilt:
                    sprintf(buffer, "%.1f%%", volumeTableBipolar[val]);
                    break;
                case NoiseSynth::param_::filtMode:
                    sprintf(buffer, "%.1f%%", val / 1.26f);
                    break;
                case NoiseSynth::param_::ampEnvAttack:
                case NoiseSynth::param_::ampEnvDecay:
                case NoiseSynth::param_::modEnvAttack:
                case NoiseSynth::param_::modEnvDecay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
            }
            break;
        case GRANULAR_SYNTH:
            switch(param)
            {
                case 0: // 16..31: el mismo slot con SYNC
                {
                    uint16_t sampleId = chan[selTrack].samples[val & 15];
                    uint8_t bank_ = sampleId / 128;
                    uint8_t sample_ = sampleId % 128;
                    snprintf(buffer, 20, "%s%s", val > 15 ? "SYNC " : "", audioTable[bank_][sample_].fileName); // 20: el buffer más corto de los que llaman
                }
                    break;
                default:
                    sprintf(buffer, "%d", val);    
                break;
            }
            break;
        case RESONATOR:
        default:
            sprintf(buffer, "%d", val);    
            break;
    }
}

FLASHMEM
void printDevFxParamToBuffer(char* buffer, uint8_t track, uint8_t param)
{   // esta funcion deberia esperar que el parámetrto sea de 0 a 3
    // trkScn
    uint8_t val = trkScn[track][param + TRKSCN_DEV_FX_1];
    
    if(selectedSteps != 0 || apply2All == true)
    {
        const uint8_t newVal = plockValue(param + DEV_FX_1_PARAM);
        if(newVal != USE_STORED_VALUE)
        {
            val = newVal;
            tft.setTextColor(Cyan);
        }
    }
    else tft.setTextColor(Green); // Yellow);

    switch(chan[track].devFx)
    {
        case BIT_CRUSHER:
            switch(param)
            {
                case Bitcrusher::param_::bitRed:
                    sprintf(buffer, "%d bits", val + 1);
                    break;
                
                case Bitcrusher::param_::freqRed:
                    sprintf(buffer, "%.1f kHz", sample_rate_table[val] / 1000);
                    break;
                
                case Bitcrusher::param_::filtFreq:
                    if(val != 127)
                    sprintf(buffer, "%.1f kHz", fullFreqTable[val + 1]);
                    else
                    sprintf(buffer, "BYPASS");
                    break;
                
                case Bitcrusher::param_::filtFreqHp:
                    if(val != 0)
                    sprintf(buffer, "%.1f kHz", fullFreqTable[val]);
                    else
                    sprintf(buffer, "BYPASS");
                    break;
                
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case SIDE_CHAIN:
            switch(param)
            {
                case SideChain::param_::setDelay:
                case SideChain::param_::setAttack:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;            
                
                case SideChain::param_::setTrack_:
                    sprintf(buffer, "%d", val + 1);
                    break;            
                
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case GATER:
            switch(param)
            {
                case Gater::param_::polarity:
                    if(val == 0)
                    sprintf(buffer, "NORMAL");
                    else if(val == 1)
                    sprintf(buffer, "DYNAMIC");
                    else
                    sprintf(buffer, "INVERTED");
                    break;
                case Gater::param_::setAmount:
                case Gater::param_::slew:         
                    printPercentToBuffer(buffer, val);
                    break;
                case Gater::param_::setTrack:
                    sprintf(buffer, "%d", val + 1);
                    break;            
            }
            break;
        case DELAY_PAN:
            switch(param)
            {
                case DelPanner::param_::setPan:
                    sprintf(buffer, "%d", val);
                    break;                   
                
                default:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case METALIZER:
            printPercentToBuffer(buffer, val);
            break;
        case STEREO_MAKER:
            switch(param)
            {
                case StereoMaker::param_::freq:
                    sprintf(buffer, "%.1fHz", filterTable[val]);
                    break;
                case StereoMaker::param_::delayTime:
                case StereoMaker::param_::feedback:
                case StereoMaker::param_::dryWet:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case FX_CUT:
            switch(param)
            {
                case EffectCut::param_::filtFreqHp:
                case EffectCut::param_::filtFreqLp:
                    sprintf(buffer, "%.1f Hz", fullFreqTable[val]);
                    break;
                case EffectCut::param_::HpPoles:
                case EffectCut::param_::LpPoles:
                    if(val != 0)
                    sprintf(buffer, "%d dB/Oct", (val) * 12);
                    else
                    sprintf(buffer, "BYPASS");
                    break;
            }
            break;
        case LP_GATE:
            switch(param)
            {
                case LowPassGate::param_::attack:
                case LowPassGate::param_::decay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case LowPassGate::param_::cutoff:
                    sprintf(buffer, "%.1fHz", filterTableCv[val]);
                    break;
                case LowPassGate::param_::envToFilt:
                    printPercentToBuffer(buffer, val);
                    break;
            }
            break;
        case DECAPITATOR:
            switch(param)
            {
                case Decapitator::param_::setDrive:
                case Decapitator::param_::setMix:
                case Decapitator::param_::setTone:
                    printPercentToBuffer(buffer, val);
                    break;                   
                case Decapitator::param_::setStyle:
                    switch(val)
                    {
                        case 0:
                            sprintf(buffer, "CLEAN");
                            break;
                        case 1:
                            sprintf(buffer, "WARM");
                            break;
                        case 2:
                            sprintf(buffer, "CRUNCH");
                            break;
                        case 3:
                            sprintf(buffer, "DISTORT");
                            break;
                        case 4:
                            sprintf(buffer, "DESTROY");
                            break;
                    }
                    break;
                    
                    
                }
                break;
        case RING_MOD:
            switch(param)
            {
                case RingMod::param_::amount:
                    printPercentToBuffer(buffer, val);
                    break;
                case RingMod::param_::pitch:
                    printNoteToBuffer(buffer, val);
                    break;
                case RingMod::param_::wave:
                    printWaveformToBuffer(buffer, val);
                    break;
                case RingMod::param_::slew:
                    sprintf(buffer, "%dms", val * 8);   // = slew_ de RingMod
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case FOLDER:
            switch(param)
            {
                case Folder::param_::amount:
                    sprintf(buffer, "x%.1f", Folder::gainOf(val));
                    break;
                case Folder::param_::symmetry:
                    if(val == 0) strcpy(buffer, "NORMAL");
                    else sprintf(buffer, "%.0f%%", Folder::symmetryOf(val) * 100.0f);
                    break;
                case Folder::param_::decay:
                    printDecayToBuffer(buffer, decayTable[val]);
                    break;
                case Folder::param_::envFold:
                    sprintf(buffer, "%+d%%", (val - 63) * 100 / 63);
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case NOTCH:
            switch(param)
            {
                case NotchFx::param_::freq:
                    printNoteToBuffer(buffer, val, -5);   // = tuneTable / 32 en NotchFx
                    break;
                case NotchFx::param_::amount:
                    printPercentToBuffer(buffer, val);
                    break;
                case NotchFx::param_::manual:
                    sprintf(buffer, "%.1fHz", filterTable[val]);
                    break;
                case NotchFx::param_::mode:
                    printPercentToBuffer(buffer, val);
                    break;
                default:
                    sprintf(buffer, "%d", val);
                    break;
            }
            break;
        case FREQ_SHIFT:
            switch(param)
            {
                case FreqShifter::param_::shift:
                {
                    const float hz = FreqShifter::shiftOf(val);
                    if(hz >= 1000.0f || hz <= -1000.0f) sprintf(buffer, "%+.2fkHz", hz * 0.001f);
                    else sprintf(buffer, "%+.1fHz", hz);
                    break;
                }
                case FreqShifter::param_::feedback:
                case FreqShifter::param_::dryWet:
                    printPercentToBuffer(buffer, val);
                    break;
                case FreqShifter::param_::stereo:
                    strcpy(buffer, val ? "MIRROR" : "SAME");
                    break;
            }
            break;
            case FX_REVERB:
                if(param == FdnReverb::param_::tone)
                {
                    if(val == 63) sprintf(buffer, "FLAT");
                    else if(val < 63) sprintf(buffer, "DARK %d%%", (63 - val) * 100 / 63);
                    else sprintf(buffer, "BRIGHT %d%%", (val - 63) * 100 / 63);
                }
                else printPercentToBuffer(buffer, val);
                break;
            default:
                sprintf(buffer, "%d" ,val);
                break;
    }
}

FLASHMEM
void printChanceToBuffer(char* buffer, uint8_t val)
{
    bitClear(val, STEP_ON_BIT);
    switch(val)
    {
        // case PROB_100 ...PROB_12:
        case PROB_12 ...PROB_100:
            sprintf(buffer, "%.1f %%", 12.5 * (val + 1));
            break;
        case STRCT_LAST_1_2 ...STRCT_FIRST_15_16:
            strcpy(buffer, structuralNames[val - STRCT_LAST_1_2]);
            break;
        case CHOKE_1 ...CHOKE_16:
            sprintf(buffer, "Choke %d", val - CHOKE_1 + 1);
            break;
    }
} 

FLASHMEM
void printChanceToBufferShort(char* buffer, uint8_t val)
{
    bitClear(val, STEP_ON_BIT);
    switch(val)
    {
        // case PROB_100 ...PROB_12:
        case PROB_12 ...PROB_100:
            {
                int p = (125 * (val + 1)) / 10;
                sprintf(buffer, "%d", p);
            }
            break;
        case STRCT_LAST_1_2 ...STRCT_FIRST_15_16:
            strcpy(buffer, structuralNamesShort[val - STRCT_LAST_1_2]);
            break;
        case CHOKE_1 ...CHOKE_16:
            sprintf(buffer, "CH%d", val - CHOKE_1 + 1);
            break;
    }
}

FLASHMEM
void printModSource(uint8_t modSource, bool index = false)
{
    if(!index) {
        switch(modSource)
        {
            case NO_MODSOURCE:
                tft.print("No mod source");
                break;
            case CV_INPUT_1 ...CV_INPUT_6:
                tft.print("CV in ");
                break;
            case LFO_1 ...LFO_16:
                tft.print("LFO ");
                break;
            case TRACK_NOTE_1 ...TRACK_NOTE_16:
                tft.print("Note ");
                break;
            case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                tft.print("Velocity ");
                break;
            case TRACK_OUT_1 ...TRACK_OUT_16:
                switch(chan[modSource - TRACK_OUT_1].device)
                {
                    case ENVELOPE ...LFO_DEVICE:
                    case CV_RECORDER:
                        tft.print(chan[modSource - TRACK_OUT_1].devPresetName);
                        break;
                    default:
                        tft.print("Trk out ");
                        break;
                }
                break;
            case MIDI_CC_0 ...MIDI_CC_127:
                tft.print("MIDI CC ");
                break;
            case MIDI_LEARN:
                tft.print("MIDI CC learn");
                break;
            case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                tft.print("Macro ");
                break;
        }
    }
    else
    {
        switch(modSource)
        {
            case CV_INPUT_1 ...CV_INPUT_6:
                tft.print((char)('A' + (modSource - CV_INPUT_1)));
                break;
            case LFO_1 ...LFO_16:
                tft.print(modSource - LFO_1 + 1);
                break;
            case TRACK_NOTE_1 ...TRACK_NOTE_16:
                tft.print(modSource - TRACK_NOTE_1 + 1);
                break;
            case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                tft.print(modSource - TRACK_VELOCITY_1 + 1);
                break;
            case TRACK_OUT_1 ...TRACK_OUT_16:
                tft.print(modSource - TRACK_OUT_1 + 1);
                break;
            case MIDI_CC_0 ...MIDI_CC_127:
                tft.print(modSource - MIDI_CC_0);
                break;
            case MIDI_LEARN:
                break;
            case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                tft.print(modSource - CONTROLLER_ENC_1 + 1);
                break;
        }

    }
}

// Cabecera de casi todas las pantallas: alto, fila central del texto y fuente
const int16_t HEADER_H = 17;
const int16_t HEADER_TEXT_Y = 9;
// El texto oscuro sobre cabecera clara pierde fuerza con la fuente fina: ahí va en negrita
// Con la negrita del tema activada (uiBold) todo va en negrita.
#define HEADER_FONT ((uiBold || UiHeaderText == Black) ? Arial_12_Bold : Arial_12)
// Nombres de parametros y valores de devices, MOD, Monitor, Mixer, Chord y compresor
#define PARAM_FONT (uiBold ? Arial_9_Bold : Arial_9)
// Selector S&H / CONT de MOD
#define MOD_SMALL_FONT (uiBold ? Arial_8_Bold : Arial_8)

// Qué cuadro de diálogo hay dibujado en el buffer. No depende de messageOn, que processUI y el loop
// apagan antes de que el cuadro desaparezca de la pantalla.
//   DLG_NONE: ninguno (printHeader acaba de limpiar todo)
//   DLG_OTHER: uno cualquiera (drawDialogFrame)
//   DLG_NUDGE: el del micro nudge; el siguiente tick lo redibuja encima sin repintar la pantalla
//   DLG_NOTICE: un aviso de printMsg; si se repite el mismo texto (noticeHash), se redibuja encima
//               (p.ej. al girar un encoder en un parámetro no permitido)
enum : uint8_t { DLG_NONE, DLG_OTHER, DLG_NUDGE, DLG_NOTICE };
uint8_t dialogShown = DLG_NONE;
uint16_t noticeHash = 0;

// hash corto de un texto (h * 31 + c): distingue el orden de las letras
inline uint16_t textHash(const char* s)
{
    uint16_t h = 0;
    while(*s) h = h * 31 + (uint8_t)*s++;
    return h;
}

FLASHMEM
void printHeader()
{
    // Las 2 filas de arriba son para la barra de progreso: todo lo demás se dibuja 2 px más abajo
    tft.setOrigin(0, 0);
    tft.fillRect(0, 0, 160, 128, Black);// limpiar pantalla
    dialogShown = DLG_NONE;
    tft.setOrigin(0, 2);

    // aviso activo (CPU, memoria...): ocupa toda la cabecera
    if(headerWarning[0] != '\0')
    {
        tft.fillRect(0, 0, 160, HEADER_H, Red);
        tft.setTextColor(White);
        tft.setFont(Arial_12_Bold);
        tft.setCursor(80, HEADER_TEXT_Y, true);
        tft.print(headerWarning);
        tft.setTextColor(UiHeaderText);
        return;
    }

    // cabecera, con el color del tema (también la de la matriz de ruteo)
    tft.fillRect(0, 0, 160, HEADER_H, UiHeader);

    uint8_t trk = masterSelect ? MAX_TRACKS : selTrack;
    uint8_t progress = ((seq.pos[MASTER_TRACK] + 1) * 160) / (pat[seq.actPatt[MASTER_TRACK]].master.size + 1);
    if(seq.liveRecord == LIVE_RECORD_ON)
    {
        tft.fillRect(0, 0, progress, HEADER_H, UiWarningBg);
    }
    else if(seq.actPatt[trk] != seq.nextPatt[trk])
    {
        tft.fillRect(0, 0, progress, HEADER_H, UiHeaderPending);
    }
    else 
    {
        tft.setOrigin(0, 0);
        tft.drawFastHLine(0, 0, progress, Green);
        tft.drawFastHLine(0, 1, progress, Green);
        tft.setOrigin(0, 2);
    }


    char buffer[20];

    tft.setTextColor(UiHeaderText);
    tft.setFont(HEADER_FONT);
    switch(selMenu)
    {
        case DEVICE_SETTINGS ...DEVICE_OUT:
        case DEVICE_MENU:
        case MIXER_MENU:
        case MOD_MENU ...MOD_AMOUNT:
        case MONITOR_MENU ...TRACK_MONITOR:
            tft.drawFastVLine(39, 0, HEADER_H, Black);
            tft.setCursor(20, HEADER_TEXT_Y, true);

            if(masterSelect == false)
            sprintf(buffer, "T%02d", selTrack + 1);  // Resultado: "T07"
            else 
            {
                sprintf(buffer, "MST");  // Resultado: "MST"
            }
            tft.print(buffer);
            tft.setCursor(99, HEADER_TEXT_Y, true);

            if(masterSelect == false)
            {
                // nombre del device fx: en su página del DEVICE MENU, y en MOD con uno de sus parámetros
                // elegido (si la pista tiene fx); si no, el del device
                const bool fxInDevice = selMenu == DEVICE_MENU && selPage == 2;
                const bool fxInMod = selMenu >= MOD_MENU && selMenu <= MOD_AMOUNT
                    && selParam >= DEV_FX_1_PARAM && selParam <= DEV_FX_4_PARAM && (fxInfo[selTrack] & IS_DEVICE);
                if(fxInDevice || fxInMod)
                tft.print(devFxName[chan[selTrack].devFx]);
                else
                tft.printf("%.10s", chan[selTrack].devPresetName);
            }
            else 
            {
                if(selMenu != DEVICE_MENU)
                tft.print("MASTER TRK");
                else
                {
                    tft.setCursor(159 - tft.strPixelLen("COMPRESSOR"), 3, false); // ancho según la fuente del tema
                    tft.print("COMPRESSOR");
                }
            }
            break;

        case PROJECT_MENU ...PROJECT_NAME:
        case SEQUENCER_MENU:
            tft.drawFastVLine(39, 0, HEADER_H, Black);
            tft.setCursor(19, HEADER_TEXT_Y, true);

            if(lastProject != 0)
            sprintf(buffer, "%03d", lastProject);  // Resultado: "007"
            else sprintf(buffer, "---");
            tft.print(buffer);
            tft.setCursor(99, HEADER_TEXT_Y, true);
            tft.printf("%.10s", prj.name);
            break;

        case PART_SELECT_MENU:
            tft.setCursor(80, HEADER_TEXT_Y, true);
            if(prj.actPart < MAX_PARTS)
            sprintf(buffer, "EDIT PART %02d", prj.actPart + 1);
            else sprintf(buffer, "EDIT PART --");
            tft.print(buffer);

            break;
        case MACRO_MENU:
            // track y patrón, como en la cabecera general, y MACROS en lo que queda
            tft.drawFastVLine(39, 0, HEADER_H, Black);
            tft.drawFastVLine(79, 0, HEADER_H, Black);
            tft.setCursor(20, HEADER_TEXT_Y, true);
            if(masterSelect == false) sprintf(buffer, "T%02d", selTrack + 1);
            else sprintf(buffer, "MST");
            tft.print(buffer);
            tft.setCursor(59, HEADER_TEXT_Y, true);
            sprintf(buffer, "P%02d", seq.actPatt[masterSelect ? MASTER_TRACK : selTrack] + 1);
            tft.print(buffer);
            tft.setCursor(119, HEADER_TEXT_Y, true);
            tft.print("MACROS");
            break;
        case ROUTING_MATRIX:
            drawRoutingHeader();
            break;

        default:
            if(clusterMode == true)
            {
                tft.setCursor(80, HEADER_TEXT_Y, true);
                MenuItem* currentMenu = menu.getCurrentMenu();
                if(currentMenu->id == FX_SEND_MENU)
                {
                    switch(clusterPage)
                    {
                        case 0: // DELAY_TIME ...DELAY_LP:
                            tft.print("DELAY");
                            break;
                        case 1: // REVERB_TIME ...DELAY_TO_REVERB:
                            tft.print("REVERB");
                            break;
                    }
                }
                else if(currentMenu->id == MIXER_CONFIG)
                {
                    tft.print("MIXER CONFIG");
                }
                else if(currentMenu->id == LFO_MENU)
                {
                    tft.drawFastVLine(39, 0, HEADER_H, Black);
                    tft.setCursor(20, HEADER_TEXT_Y, true);
                    
                    if(masterSelect == false)
                    sprintf(buffer, "T%02d", selTrack + 1);  // Resultado: "T07"
                    else sprintf(buffer, "MST");  // Resultado: "MST"

                    tft.print(buffer);
                    tft.setCursor(99, HEADER_TEXT_Y, true);
                    tft.print("LFO / ARP");
                }
                else if(currentMenu->id == TEMPO_MENU)
                {
                    tft.drawFastVLine(39, 0, HEADER_H, Black);
                    tft.drawFastVLine(79, 0, HEADER_H, Black);
                    tft.drawFastVLine(119, 0, HEADER_H, Black);
                    tft.setCursor(20, HEADER_TEXT_Y, true);

                    if(masterSelect == false)
                    sprintf(buffer, "T%02d", selTrack + 1);  // Resultado: "T07"
                    else sprintf(buffer, "MST");  // Resultado: "MST"

                    tft.print(buffer);
                    tft.setCursor(59, HEADER_TEXT_Y, true);
                    sprintf(buffer, "P%02d", seq.actPatt[selTrack + ((masterSelect == true) * MASTER_TRACK)] + 1);
                    tft.print(buffer);
                    tft.setCursor(99, HEADER_TEXT_Y, true);
                    sprintf(buffer, "S%02d", selStep + 1);
                    tft.print(buffer);
                    tft.setCursor(139, HEADER_TEXT_Y, true);
                    sprintf(buffer, "X%02d", selScene + 1);
                    tft.print(buffer);
                }
            }
            else if ((selMenu == SAMPLES_ON_MICROSD || selMenu == SAMPLES_ON_MICROSD_2) && specialUi == true)
            {
                tft.setCursor(80, HEADER_TEXT_Y, true);
                sprintf(buffer, "BANK %d %s", selSampleBank + 1, sampleBankName[selSampleBank]);
                tft.print(buffer);
            }
            else if (selMenu == SCOPE_MENU && specialUi == true)
            {
                drawScopeHeader(HEADER_TEXT_Y);
            }
            else if (selMenu == TUNER_MENU && specialUi == true)
            {
                // TUNER a la izquierda y, a la derecha, el La de Global Pitch: A4=440
                const int16_t titleW = tft.strPixelLen("TUNER");
                tft.setCursor(4 + titleW / 2, HEADER_TEXT_Y, true);
                tft.print("TUNER");
                sprintf(buffer, "%.1f", tunerReferenceA());
                const size_t refLen = strlen(buffer);
                if(refLen > 2 && strcmp(buffer + refLen - 2, ".0") == 0) buffer[refLen - 2] = '\0'; // 440 en vez de 440.0
                char reference[20];
                snprintf(reference, sizeof(reference), "A4=%s", buffer);
                tft.setFont(Arial_10);
                const int16_t refW = tft.strPixelLen(reference);
                tft.setCursor(156 - refW / 2, HEADER_TEXT_Y, true);
                tft.print(reference);
            }
            else if (selMenu == MIDI_MONITOR && specialUi == true)
            {
                tft.setCursor(80, HEADER_TEXT_Y, true);
                tft.print(midiMonitorStopped ? "MIDI STOPPED" : "MIDI MONITOR");
            }
            else
            {
                tft.drawFastVLine(39, 0, HEADER_H, Black);
                tft.drawFastVLine(79, 0, HEADER_H, Black);
                tft.drawFastVLine(119, 0, HEADER_H, Black);
                tft.setCursor(20, HEADER_TEXT_Y, true);
                
                if(masterSelect == false)
                sprintf(buffer, "T%02d", selTrack + 1);  // Resultado: "T07"
                else sprintf(buffer, "MST");  // Resultado: "MST"

                tft.print(buffer);
                tft.setCursor(59, HEADER_TEXT_Y, true);
                sprintf(buffer, "P%02d", seq.actPatt[selTrack + ((masterSelect == true) * MASTER_TRACK)] + 1);
                tft.print(buffer);
                tft.setCursor(99, HEADER_TEXT_Y, true);
                sprintf(buffer, "S%02d", selStep + 1);
                tft.print(buffer);
                tft.setCursor(139, HEADER_TEXT_Y, true);
                sprintf(buffer, "X%02d", selScene + 1);
                tft.print(buffer);
            }
            break;
    }

    tft.setFont(Arial_10);
}

// Constantes para mixer
const int16_t MIXER_CHANNEL_SPACE = 20;
const int16_t MIXER_FADER_WIDTH = 9;
const int16_t MIXER_FADER_POS_Y = DISPLAY_OFFSET + 51;
const int16_t MIXER_FADER_HEIGHT = 60;
const int16_t MIXER_POT_RADIUS = 7;
const float volProp = 127.0 / (MIXER_FADER_HEIGHT - 2);


FLASHMEM void printCirclePage(uint8_t currentPage, uint8_t pages)
{
    const int16_t dotStep = 9;
    // The screen and the parameter bars are centred on 79.5, between two pixels.
    // With 5 px dots an even number of dots is centred exactly; an odd number
    // has an odd total width and sits half a pixel to the left.
    const int16_t dotSize = 5;
    const int16_t dotRadius = 2;
    const int16_t y = 121;
    int16_t x = (160 - (pages * dotStep + dotSize)) / 2;
    for(int i = 0; i <= pages; i++)
    {
        if(i != currentPage)
        {
            tft.fillRoundRect(x, y, dotSize, dotSize, dotRadius, Black);
            tft.drawRoundRect(x, y, dotSize, dotSize, dotRadius, UiPageDot);
        }
        else
        tft.fillRoundRect(x, y, dotSize, dotSize, dotRadius, UiPageDot);

        x += dotStep;
    }
}

const uint8_t MACRO_TRACE_W = 44;

// Tarjeta de una macro: barra vertical con su nivel y, al lado, nombre, recorrido reciente y valor
FLASHMEM
void drawMacroCard(uint8_t id, int16_t x, int16_t y, const uint8_t* history, uint8_t newest)
{
    const int16_t CARD_W = 77;
    const int16_t CARD_H = 49;
    const int16_t value = constrain((int16_t)macro[id], 0, 127);
    char label[5];

    // la caja es el color de celda del tema al 75 %
    const uint16_t cardColor = ((UiCell >> 1) & 0x7BEF) + ((UiCell >> 2) & 0x39E7);
    tft.fillRoundRect(x, y, CARD_W, CARD_H, 5, cardColor);

    // barra que sube y baja
    const int16_t BAR_X = x + 7;
    const int16_t BAR_Y = y + 6;
    const int16_t BAR_W = 13;
    const int16_t BAR_H = CARD_H - 12;
    const int16_t level = value * BAR_H / 127;
    tft.fillRoundRect(BAR_X, BAR_Y, BAR_W, BAR_H, 3, UiMacroTrack);
    // el relleno es la barra entera recortada a su nivel: el tope es plano y solo se redondea arriba del todo
    if(level > 0)
    {
        tft.setClipRect(BAR_X, BAR_Y + BAR_H - level, BAR_W, level);
        tft.fillRoundRect(BAR_X, BAR_Y, BAR_W, BAR_H, 3, UiMacroAccent);
        tft.setClipRect();
    }
    // valor medio (64): línea fina dentro de la barra; justo en el centro, de 2 px y en color
    const int16_t midY = BAR_Y + BAR_H / 2;
    if(value == 64) tft.fillRect(BAR_X, midY, BAR_W, 2, UiModMark);
    else tft.drawFastHLine(BAR_X, midY, BAR_W, White);

    // nombre
    const int16_t traceX = x + 27;
    tft.setFont(Arial_8_Bold);
    tft.setTextColor(LightGrey);
    sprintf(label, "M%d", id + 1);
    tft.setCursor(traceX, y + 3);
    tft.print(label);

    // recorrido
    const int16_t traceBottom = y + 33;
    const int16_t traceH = 19;
    tft.drawFastHLine(traceX, traceBottom, MACRO_TRACE_W, UiMacroTrack);
    for(uint8_t i = 1; i < MACRO_TRACE_W; i++)
    {
        const uint8_t a = history[(newest + i) % MACRO_TRACE_W];
        const uint8_t b = history[(newest + 1 + i) % MACRO_TRACE_W];
        tft.drawLine(traceX + i - 1, traceBottom - a * traceH / 127, traceX + i, traceBottom - b * traceH / 127, UiMacroAccent);
    }

    // valor, debajo de la gráfica
    tft.setFont(Arial_9_Bold);
    tft.setTextColor(White);
    sprintf(label, "%d", value);
    tft.setCursor(traceX + MACRO_TRACE_W / 2, y + 41, true);
    tft.print(label);
}

// las barras pintan el valor suavizado (macro[]): mientras alguno no ha llegado a su destino, la pantalla
// MACRO se sigue repintando (lo mira el loop al pintar); si no, un salto grande se veía una acción tarde
inline bool macrosMoving()
{
    for(uint8_t m = 0; m < 4; m++) if(macro[m] != macros[m].getTarget()) return true;
    return false;
}

FLASHMEM
void printMacros()
{
    static uint8_t history[4][MACRO_TRACE_W];
    static uint8_t newest = 0;
    static elapsedMillis sampleTimer;

    // unos 2 segundos de recorrido
    if(sampleTimer >= 50)
    {
        sampleTimer = 0;
        newest = (newest + 1) % MACRO_TRACE_W;
        for(uint8_t m = 0; m < 4; m++)
        {
            history[m][newest] = constrain((int16_t)macro[m], 0, 127);
        }
    }

    const int16_t x1 = 2;
    const int16_t x2 = 81;
    const int16_t y1 = DISPLAY_OFFSET + 2;
    const int16_t y2 = y1 + 51;
    drawMacroCard(0, x1, y1, history[0], newest);
    drawMacroCard(1, x2, y1, history[1], newest);
    drawMacroCard(2, x1, y2, history[2], newest);
    drawMacroCard(3, x2, y2, history[3], newest);

    printCirclePage(0, 1);
}

const int16_t vuY = DISPLAY_OFFSET;// + 7; // Empezar desde donde empiezan los pots
// Posición X del VU meter (donde iría el 8vo canal)
const int16_t vuX = 7 * MIXER_CHANNEL_SPACE + 5;
const int16_t vuWidth = MIXER_CHANNEL_SPACE - 5; // Más ancho
const int16_t vuBarWidth = (vuWidth - 3) / 2; // Ancho de cada barra (L y R)
// Altura completa del mixer
const int16_t vuHeight = 111; // - 7; // Toda la altura disponible del mixer
const int16_t centerLine = vuX + vuWidth / 2;

static float vuHolder[18]; // 16 canales + master LR
FLASHMEM
void processVuHolder(uint8_t vuNumber, float newVal)
{
    if(newVal > vuHolder[vuNumber])
    {
        vuHolder[vuNumber] = newVal;
    }
    // caida de picos
    else if(vuHolder[vuNumber] > 0.0)
    {
        // caída expo:
        vuHolder[vuNumber] *= 0.85f;   // caída exponencial
        if(vuHolder[vuNumber] < 0.001f) vuHolder[vuNumber] = 0.0f;
    }
}

// ─── Vúmetros de LEDs pintados por capas ──────────────────────────────────
// En vez de un fillRect por LED: franjas verde / amarilla / roja de fondo, un rectángulo del color
// apagado desde el nivel hasta el final, y líneas negras para los huecos. LEDs de 2 px con paso de 3 px.
// Encienden round(nivel * LEDs). Un LED s (0 = el primero) es amarillo si (s + 1) / LEDs > 0,7 y rojo si > 0,9:
// eso da s >= 7 * LEDs / 10 y s >= 9 * LEDs / 10 en enteros, así que los colores cambian siempre en LEDs enteros.
const int16_t VU_SEG_STEP = 3;

FLASHMEM
int16_t vuLitLeds(float level, int16_t leds)
{
    return constrain((int16_t)(level * leds + 0.5f), 0, leds);
}

// Horizontales, de izquierda a derecha. Las franjas pueden cubrir varias barras a la vez (h total).
FLASHMEM
void drawVuBandsH(int16_t x, int16_t y, int16_t w, int16_t h)
{
    const int16_t leds = w / VU_SEG_STEP;
    const int16_t yellowFrom = 7 * leds / 10;
    const int16_t redFrom = 9 * leds / 10;
    tft.fillRect(x, y, yellowFrom * VU_SEG_STEP, h, UiVuGreen);
    tft.fillRect(x + yellowFrom * VU_SEG_STEP, y, (redFrom - yellowFrom) * VU_SEG_STEP, h, UiVuYellow);
    tft.fillRect(x + redFrom * VU_SEG_STEP, y, (leds - redFrom) * VU_SEG_STEP, h, UiVuRed);
}

FLASHMEM
void drawVuUnlitH(int16_t x, int16_t y, int16_t w, int16_t h, float level, uint16_t unlitColor)
{
    const int16_t leds = w / VU_SEG_STEP;
    const int16_t lit = vuLitLeds(level, leds);
    if(lit < leds) tft.fillRect(x + lit * VU_SEG_STEP, y, (leds - lit) * VU_SEG_STEP - 1, h, unlitColor);
}

FLASHMEM
void drawVuGapsH(int16_t x, int16_t y, int16_t w, int16_t h)
{
    const int16_t leds = w / VU_SEG_STEP;
    for(int16_t s = 0; s < leds; s++) tft.drawFastVLine(x + s * VU_SEG_STEP + 2, y, h, Black);
}

// Verticales, de abajo arriba. Las franjas y los huecos pueden cubrir varias barras a la vez (w total).
#define VU_SEG_TOP(y, h, s) ((y) + (h) - 2 - (s) * VU_SEG_STEP) // fila superior del LED s

FLASHMEM
void drawVuBandsV(int16_t x, int16_t y, int16_t w, int16_t h)
{
    const int16_t leds = h / VU_SEG_STEP;
    const int16_t yellowFrom = 7 * leds / 10;
    const int16_t redFrom = 9 * leds / 10;
    // cada franja va desde el hueco de encima de su LED más alto hasta el final de su LED más bajo
    tft.fillRect(x, y, w, VU_SEG_TOP(y, h, redFrom) + 2 - y, UiVuRed);
    tft.fillRect(x, VU_SEG_TOP(y, h, redFrom - 1) - 1, w, (redFrom - yellowFrom) * VU_SEG_STEP, UiVuYellow);
    tft.fillRect(x, VU_SEG_TOP(y, h, yellowFrom - 1) - 1, w, yellowFrom * VU_SEG_STEP, UiVuGreen);
}

FLASHMEM
void drawVuUnlitV(int16_t x, int16_t y, int16_t w, int16_t h, float level, uint16_t unlitColor)
{
    const int16_t leds = h / VU_SEG_STEP;
    const int16_t lit = vuLitLeds(level, leds);
    if(lit >= leds) return;
    const int16_t top = VU_SEG_TOP(y, h, leds - 1);
    tft.fillRect(x, top, w, VU_SEG_TOP(y, h, lit) + 2 - top, unlitColor);
}

FLASHMEM
void drawVuGapsV(int16_t x, int16_t y, int16_t w, int16_t h)
{
    const int16_t leds = h / VU_SEG_STEP;
    for(int16_t s = 0; s < leds; s++) tft.drawFastHLine(x, VU_SEG_TOP(y, h, s) - 1, w, Black);
}

FLASHMEM
void printHorizontalVu(const char * text1, const char * text2, float v1, float v1b, float v2, float v2b)
{
    const int16_t LABEL_COLUMN = 38; // nombres centrados en esta columna
    const int16_t xOffset = LABEL_COLUMN;
    const int16_t vuWidth = 159 - xOffset;
    const int16_t barH = 10;

    // entrada y salida, L y R: cada par junto y con más aire entre pares
    const int16_t BAR_Y[4] = {DISPLAY_OFFSET + 3, DISPLAY_OFFSET + 14, DISPLAY_OFFSET + 28, DISPLAY_OFFSET + 39};
    const float level[4] = {v1, v1b, v2, v2b};
    const int16_t blockH = BAR_Y[3] + barH - BAR_Y[0];
    const int16_t ledsW = (vuWidth / VU_SEG_STEP) * VU_SEG_STEP;
    // por capas: franjas de las cuatro barras a la vez, parte apagada de cada una, huecos entre LEDs y entre barras
    drawVuBandsH(xOffset, BAR_Y[0], vuWidth, blockH);
    for(int i = 0; i < 4; i++) drawVuUnlitH(xOffset, BAR_Y[i], vuWidth, barH, level[i], DarkerGrey);
    drawVuGapsH(xOffset, BAR_Y[0], vuWidth, blockH);
    tft.fillRect(xOffset, BAR_Y[0] + barH, ledsW, BAR_Y[1] - BAR_Y[0] - barH, Black);
    tft.fillRect(xOffset, BAR_Y[1] + barH, ledsW, BAR_Y[2] - BAR_Y[1] - barH, Black);
    tft.fillRect(xOffset, BAR_Y[2] + barH, ledsW, BAR_Y[3] - BAR_Y[2] - barH, Black);

    // cada nombre, centrado respecto a su pareja de barras
    tft.setFont(Arial_10_Bold);
    tft.setTextColor(UiMacroAccent);
    tft.setCursor(LABEL_COLUMN / 2, DISPLAY_OFFSET + 13, true);
    tft.print(text1);
    tft.setCursor(LABEL_COLUMN / 2, DISPLAY_OFFSET + 38, true);
    tft.print(text2);
}


// Salida de la curva del compresor para una entrada, todo en amplitud de 0 a 1
FLASHMEM
float compressorCurveOutput(float input, float thresholdLinear, float thresholdDb, float ratio)
{
    if(input <= thresholdLinear) return input;
    const float inputDb = 20.0f * log10f(input + 0.0001f);
    const float outputDb = thresholdDb + (inputDb - thresholdDb) / ratio;
    return constrain(powf(10.0f, outputDb / 20.0f), 0.0f, 1.0f);
}

// Gráfica de transferencia: retícula, referencia 1:1, threshold punteado y lectura del nivel actual
FLASHMEM
void drawCompressorCurve(int16_t x, int16_t y, int16_t w, int16_t h, float inputLevel)
{
    const float thresholdDb = -prj.compThreshold * 0.2f;
    const float thresholdLinear = powf(10.0f, thresholdDb / 20.0f);
    const float ratio = prj.compRatio * 0.1f;

    // la forma de la curva solo cambia con los parámetros: no se recalcula en cada fotograma
    static int8_t curveTop[120];
    static float cachedThreshold = -1.0f;
    static float cachedRatio = -1.0f;
    static int16_t cachedW = 0;
    static int16_t cachedH = 0;
    if(cachedThreshold != thresholdDb || cachedRatio != ratio || cachedW != w || cachedH != h)
    {
        for(int16_t col = 0; col < w && col < 120; col++)
        {
            const float output = compressorCurveOutput((float)col / (w - 1), thresholdLinear, thresholdDb, ratio);
            curveTop[col] = (h - 1) - (int16_t)(output * (h - 1));
        }
        cachedThreshold = thresholdDb;
        cachedRatio = ratio;
        cachedW = w;
        cachedH = h;
    }

    // retícula de medida: divisiones cada cuarto y referencia 1:1 punteadas
    for(int8_t div = 1; div < 4; div++)
    {
        const int16_t gridX = x + (w - 1) * div / 4;
        const int16_t gridY = y + (h - 1) * div / 4;
        for(int16_t i = 0; i < h; i += 2) tft.drawPixel(gridX, y + i, DarkerGrey);
        for(int16_t i = 0; i < w; i += 2) tft.drawPixel(x + i, gridY, DarkerGrey);
    }
    for(int16_t col = 0; col < w; col += 3) tft.drawPixel(x + col, y + (h - 1) - col * (h - 1) / (w - 1), DarkGrey);

    const int16_t thresholdY = y + (h - 1) - (int16_t)(constrain(thresholdLinear, 0.0f, 1.0f) * (h - 1));
    tft.fillRect(x, thresholdY, w, min(2, y + h - thresholdY), Red);

    for(int16_t col = 0; col < w && col < 120; col++)
    {
        tft.drawPixel(x + col, y + curveTop[col], UiMacroAccent);
        if(col > 0)
        {
            // 2 px de grosor; la segunda línea no se sale por debajo del marco
            tft.drawLine(x + col - 1, y + curveTop[col - 1], x + col, y + curveTop[col], UiMacroAccent);
            tft.drawLine(x + col - 1, y + min(curveTop[col - 1] + 1, h - 1), x + col, y + min(curveTop[col] + 1, h - 1), UiMacroAccent);
        }
    }

    // marco del color de la cuadrícula, con las esquinas muy poco redondeadas; lo que sobresale de ellas se limpia antes
    const int16_t right = x + w - 1;
    const int16_t bottom = y + h - 1;
    tft.drawPixel(x + 1, y + 1, Black);
    tft.drawPixel(right - 1, y + 1, Black);
    tft.drawPixel(x + 1, bottom - 1, Black);
    tft.drawPixel(right - 1, bottom - 1, Black);
    for(int8_t i = 0; i < 3; i++)
    {
        tft.drawPixel(x + i, y, Black);
        tft.drawPixel(right - i, y, Black);
        tft.drawPixel(x + i, bottom, Black);
        tft.drawPixel(right - i, bottom, Black);
        tft.drawPixel(x, y + i, Black);
        tft.drawPixel(right, y + i, Black);
        tft.drawPixel(x, bottom - i, Black);
        tft.drawPixel(right, bottom - i, Black);
    }
    tft.drawRoundRect(x, y, w, h, 3, DarkerGrey);

    const float level = constrain(inputLevel, 0.0f, 1.0f);
    const float levelOut = compressorCurveOutput(level, thresholdLinear, thresholdDb, ratio);
    const int16_t dotX = x + (int16_t)(level * (w - 1));
    const int16_t dotY = y + (h - 1) - (int16_t)(levelOut * (h - 1));
    // cruz de lectura del nivel actual hasta los ejes
    for(int16_t i = dotY + 2; i < y + h - 1; i += 2) tft.drawPixel(dotX, i, LightGrey);
    for(int16_t i = x + 1; i < dotX - 1; i += 2) tft.drawPixel(i, dotY, LightGrey);
    tft.fillCircle(dotX, dotY, 2, Green);
}

FLASHMEM
void printDynamics()
{
    // vu pre dynamics:
    processVuHolder(0, masterMixer.getBusPeakL(0));
    processVuHolder(1, masterMixer.getBusPeakR(0));
    // vu post dynamics
    processVuHolder(2, vuMeter[0].read());
    processVuHolder(3, vuMeter[1].read());

    const int16_t TOP = DISPLAY_OFFSET + 13; // debajo de los nombres
    const int16_t METER_H = 36;
    const int16_t BAR_W = 6;
    // 16 px entre elementos y 8 px a los lados
    const int16_t IN_X = 8;
    const int16_t GR_X = 38;
    const int16_t GR_W = 8;
    const int16_t CURVE_X = 60;
    const int16_t CURVE_W = 64;
    const int16_t OUT_X = 138;
    const int16_t LABEL_Y = DISPLAY_OFFSET + 7;

    // vúmetros por capas: franjas de cada pareja, parte apagada de cada barra, huecos entre LEDs y entre L y R.
    // Los huecos cruzan de IN a OUT de una vez: en medio solo hay fondo, y GR y la gráfica se pintan encima después.
    const int16_t PAIR_W = BAR_W * 2 + 2;
    drawVuBandsV(IN_X, TOP, PAIR_W, METER_H);
    drawVuBandsV(OUT_X, TOP, PAIR_W, METER_H);
    drawVuUnlitV(IN_X, TOP, BAR_W, METER_H, vuHolder[0], UiMacroTrack);
    drawVuUnlitV(IN_X + BAR_W + 2, TOP, BAR_W, METER_H, vuHolder[1], UiMacroTrack);
    drawVuUnlitV(OUT_X, TOP, BAR_W, METER_H, vuHolder[2], UiMacroTrack);
    drawVuUnlitV(OUT_X + BAR_W + 2, TOP, BAR_W, METER_H, vuHolder[3], UiMacroTrack);
    drawVuGapsV(IN_X, TOP, OUT_X + PAIR_W - IN_X, METER_H);
    tft.fillRect(IN_X + BAR_W, TOP, 2, METER_H, Black);
    tft.fillRect(OUT_X + BAR_W, TOP, 2, METER_H, Black);

    // la reducción de ganancia cuelga desde arriba; ya trae su propio 'release'
    tft.fillRect(GR_X, TOP, GR_W, METER_H, UiMacroTrack);
    const int16_t grHeight = constrain((int16_t)((1.0f - masterMixer.getCompressorGainReduction()) * METER_H), 0, METER_H);
    tft.fillRect(GR_X, TOP, GR_W, grHeight, UiMacroAccent);

    // la gráfica no lleva nombre encima: sube hasta la cabecera y termina a ras de los vúmetros
    const int16_t CURVE_H = 47;
    drawCompressorCurve(CURVE_X, TOP + METER_H - CURVE_H, CURVE_W, CURVE_H, masterMixer.getCompressorEnvelope());

    // en gris para no confundirlos con los parámetros de abajo
    tft.setFont(Arial_8_Bold);
    tft.setTextColor(DarkGrey);
    tft.setCursor(IN_X + BAR_W + 1, LABEL_Y, true);
    tft.print("IN");
    tft.setCursor(GR_X + GR_W / 2, LABEL_Y, true);
    tft.print("GR");
    tft.setCursor(OUT_X + BAR_W + 1, LABEL_Y, true);
    tft.print("OUT");
}

FLASHMEM
void printMixer()
{
    uint16_t color; 
    const int16_t channelWith = 9;
    const int16_t channelHeight = 50;

    float vol_;
    uint8_t v2;

    // canales sin device: LEDs apagados aún más oscuros, para distinguirlos de un vistazo
    const uint16_t noDeviceUnlit = (DarkerGrey >> 1) & 0x7BEF;
    // mute: amarillo del tema mezclado a partes iguales con gris, para que no sea estridente
    const uint16_t mutedUnlit = ((Yellow >> 1) & 0x7BEF) + ((DarkerGrey >> 1) & 0x7BEF);

    // Vúmetros por capas (drawVuBandsV / drawVuUnlitV / drawVuGapsV):
    // 1) franjas verde / amarilla / roja de fondo para todo el mixer,
    // 2) por canal, el color de LED apagado desde su nivel hasta arriba,
    // 3) líneas negras para los huecos entre LEDs y entre canales,
    // 4) encima, líneas de volumen, mod y recuadro de selección.
    const int16_t METER_Y = DISPLAY_OFFSET + 2;
    const int16_t METER_H = channelHeight - 2;      // 16 LEDs
    const int16_t METER_W = 159;                    // hasta la columna 158 (la 159 queda de fondo)
    const int16_t MASTER_X = 145;

    // 1)
    drawVuBandsV(0, METER_Y, METER_W, METER_H);

    uint8_t modValue[MAX_TRACKS];
    uint16_t modMask = 0;

    // 2) parte apagada de cada canal
    for(int i = 0; i < MAX_TRACKS; i++)
    {
        const bool hasDevice = (deviceInfo[i] & IS_DEVICE) && !(deviceInfo[i] & IS_CV);
        const bool muted = bitRead(seq.mute, i);

        // trkScn y mod
        if(chan[i].mod.p[MIXER_VOL_PARAM].source != NO_MODSOURCE && chan[i].mod.p[MIXER_VOL_PARAM].amount != 0)
        {
            v2 = liveValue(i, MIXER_VOL_PARAM - DEV_1_PARAM);
            modValue[i] = v2;
            bitSet(modMask, i);
            vol_ = (masterMixer.getChannelPeak(i) * gainTable[chan[i].gain] * v2) / 127.0f;
        }
        else
        {
            vol_ = (masterMixer.getChannelPeak(i) * gainTable[chan[i].gain] * trkScn[i][TRKSCN_MIX_VOL]) / 127.0f;
        }

        if(vol_ > 1.0f) vol_ = 1.0f;
        processVuHolder(i, vol_);

        drawVuUnlitV(i * channelWith + 1, METER_Y, channelWith - 2, METER_H, vuHolder[i], muted ? mutedUnlit : (hasDevice ? DarkerGrey : noDeviceUnlit));
    }

    // master: los LEDs apagados de L y R forman una sola barra, para que se vean juntos
    processVuHolder(16,  vuMeter[0].read());
    processVuHolder(17,  vuMeter[1].read());
    drawVuUnlitV(MASTER_X, METER_Y, 6, METER_H, vuHolder[16], DarkerGrey);
    drawVuUnlitV(MASTER_X + 6, METER_Y, 2, METER_H, 0.0f, DarkerGrey);
    drawVuUnlitV(MASTER_X + 8, METER_Y, 6, METER_H, vuHolder[17], DarkerGrey);

    // 3) huecos entre LEDs, y columnas negras entre canales y antes del master
    drawVuGapsV(0, METER_Y, METER_W, METER_H);
    tft.drawFastVLine(0, METER_Y, METER_H, Black);
    for(int i = 0; i < MAX_TRACKS - 1; i++)
    {
        tft.fillRect(i * channelWith + channelWith - 1, METER_Y, 2, METER_H, Black);
    }
    const int16_t lastGapX = MAX_TRACKS * channelWith - 1;
    tft.fillRect(lastGapX, METER_Y, MASTER_X - lastGapX, METER_H, Black);

    // 4) encima de los LEDs
    for(int i = 0; i < MAX_TRACKS; i++)
    {
        const bool hasDevice = (deviceInfo[i] & IS_DEVICE) && !(deviceInfo[i] & IS_CV);
        const int16_t channelX = i * channelWith;
        const bool muted = bitRead(seq.mute, i);
        if(muted)
        {
            color = White; // negro se confundiría con los huecos entre LEDs
        }
        else if(i == selTrack && masterSelect == false)
        {
            // color = White;
            color = Orange;
        }
        else if(hasDevice)
        {
            color = White;
        }
        else
        {
            color = DarkerGrey;
        }

        // línea de volumen, solo en canales con device
        if(hasDevice)
        {
            tft.fillRect(channelX + 1, DISPLAY_OFFSET + 2 + (map(trkScn[i][TRKSCN_MIX_VOL], 0, 127, 48, 0)), channelWith - 2, 2, color);
            // fader cap mod:
            if(bitRead(modMask, i))
            tft.drawFastHLine(channelX + 1, DISPLAY_OFFSET + 2 + (map(modValue[i], 0, 127, 48, 0)), channelWith - 2, Red);
        }
        // el canal seleccionado se marca con su recuadro
        if(i == selTrack && masterSelect == false)
        {
            tft.drawRect(channelX, DISPLAY_OFFSET + 1, channelWith, channelHeight, Orange);
        }
    }

    // línea de volumen del master, siempre visible
    tft.fillRect(145, DISPLAY_OFFSET + 2 + map(prj.masterVol, 0, 127, 48, 0), 14, 2, White);
    if(masterSelect == true)
    {
        tft.drawRect(144, DISPLAY_OFFSET + 1, 16, 50, Orange);
    }
    // parámetros para print mixer params:
    int16_t x;
    int16_t y;
    int16_t val;
    uint8_t mixerParam; 
    const int16_t w = 75;  // ancho de cada barra
    const int16_t h = 26;
    const int16_t screenWidth = 160;
    bool biPolar = false;
    // const int16_t spacing = (screenWidth - (2 * w)) / 1;  // espacio entre las dos barras del medio

    tft.setFont(PARAM_FONT);

    for(int i = 0; i < 4; i++)
    {
        mixerParam = MIXER_SEND2_PARAM - i;
        
        // Calcular posiciones: barras pegadas a los laterales
        if(i % 2 == 0) // barras izquierdas (0, 2)
            x = 0;
        else // barras derechas (1, 3)  
            x = screenWidth - w;
            
        y = DISPLAY_OFFSET + 53 + (i / 2 * h);
        
        if(selParam != mixerParam)
        {
            if(masterSelect == false)
            {
                if(!checkPlocksParam(mixerParam))
                tft.setTextColor(White);
            }
            else tft.setTextColor(White);
        }
        else 
        {
            tft.setTextColor(Orange);
        }

        
        if(masterSelect == false)
        { 
            // Centrar el nombre del parámetro respecto a la barra
            uint16_t textWidth = tft.strPixelLen(paramName[mixerParam]);
            int16_t textX = x + (w - textWidth) / 2;
            
            // Asegurar que el texto no se salga de los límites
            if(textX + textWidth > x + w) textX = x + w - textWidth;
            
            tft.setCursor(textX, y + 2);
            tft.print(paramName[mixerParam]);
            color = Green; 
            // trkScn
            val = trkScn[selTrack][TRKSCN_MIX_FX2 - i];
            if(bitRead(trkScnLaned[selTrack], TRKSCN_MIX_FX2 - i) == true)
                color = Cyan;
            bool stepVal = false; // valor del step seleccionado, no el que suena ahora

            if(selectedSteps != 0 || apply2All == true)
            {
                const uint8_t newVal = plockValue(mixerParam);
                if(newVal != USE_STORED_VALUE)
                {
                    val = newVal;
                    color = Cyan;
                    stepVal = true;
                }
            }

            biPolar = (i == 2);
            
            const bool hasMod = chan[selTrack].mod.p[mixerParam].source != NO_MODSOURCE
                && chan[selTrack].mod.p[mixerParam].amount != 0;
            const int16_t modVal = hasMod ? (stepVal ? seq.calcMod(selTrack, mixerParam, val) : liveValue(selTrack, mixerParam - DEV_1_PARAM)) : 0;
            drawParamLine(i % 2 == 0 ? x + 3 : x + 2, y + 18, 70, val, maxVal[mixerParam], color, biPolar, hasMod, modVal);

        }
        else
        {
            const char* mixerNames[] = {"DEL RTRN", "REV RTRN", "DEL>REV", "MST VOL"};

            switch(i)
            {
                case 0: val = prj.delReturn;    break;
                case 1: val = prj.revReturn;    break;
                case 2: val = prj.delToRev;     break;
                case 3: val = prj.masterVol;    break;
            }

            // Centrar el nombre del parámetro respecto a la barra
            uint16_t textWidth = tft.strPixelLen(mixerNames[i]);
            int16_t textX = x + (w - textWidth) / 2;

            // Asegurar que el texto no se salga de los límites
            if(textX + textWidth > x + w) textX = x + w - textWidth;

            tft.setCursor(textX, y + 2);
            tft.print(mixerNames[i]);

            drawParamLine(i % 2 == 0 ? x + 3 : x + 2, y + 18, 70, val, 127, Green, 0, false, 0);
        } 
    }
}

// Constantes para el piano
const byte PIANO_Y = DISPLAY_OFFSET + 60;
const byte WHITE_KEY_WIDTH = 20;
const byte KEY_SPACING = 22;
const byte BLACK_KEY_WIDTH = 16;
const byte WHITE_KEY_HEIGHT = 50;
const byte BLACK_KEY_HEIGHT = 30;
const byte SELECTOR_SIZE = 10;

// Calcular offset para centrar el piano
const byte PIANO_TOTAL_WIDTH = 154; // 7 teclas * 22 spacing + ajuste final
const byte PIANO_OFFSET_X = (160 - PIANO_TOTAL_WIDTH) / 2; // Centrado horizontal

// Struct para definir una tecla
struct PianoKey {
    byte x;
    byte y;
    byte width;
    byte height;
    bool isBlack;
    byte scaleIndex;
};

// Datos precalculados para las teclas (con offset aplicado)
PROGMEM
const PianoKey whiteKeys[] = {
    {PIANO_OFFSET_X + 0,   PIANO_Y, WHITE_KEY_WIDTH, WHITE_KEY_HEIGHT, false, 0},
    {PIANO_OFFSET_X + 22,  PIANO_Y, WHITE_KEY_WIDTH, WHITE_KEY_HEIGHT, false, 2},
    {PIANO_OFFSET_X + 44,  PIANO_Y, WHITE_KEY_WIDTH, WHITE_KEY_HEIGHT, false, 4},
    {PIANO_OFFSET_X + 66,  PIANO_Y, WHITE_KEY_WIDTH, WHITE_KEY_HEIGHT, false, 5},
    {PIANO_OFFSET_X + 88,  PIANO_Y, WHITE_KEY_WIDTH, WHITE_KEY_HEIGHT, false, 7},
    {PIANO_OFFSET_X + 110, PIANO_Y, WHITE_KEY_WIDTH, WHITE_KEY_HEIGHT, false, 9},
    {PIANO_OFFSET_X + 132, PIANO_Y, WHITE_KEY_WIDTH, WHITE_KEY_HEIGHT, false, 11}
};

PROGMEM
const PianoKey blackKeys[] = {
    {PIANO_OFFSET_X + 13,  PIANO_Y, BLACK_KEY_WIDTH, BLACK_KEY_HEIGHT, true, 1},
    {PIANO_OFFSET_X + 35,  PIANO_Y, BLACK_KEY_WIDTH, BLACK_KEY_HEIGHT, true, 3},
    {PIANO_OFFSET_X + 79,  PIANO_Y, BLACK_KEY_WIDTH, BLACK_KEY_HEIGHT, true, 6},
    {PIANO_OFFSET_X + 101, PIANO_Y, BLACK_KEY_WIDTH, BLACK_KEY_HEIGHT, true, 8},
    {PIANO_OFFSET_X + 123, PIANO_Y, BLACK_KEY_WIDTH, BLACK_KEY_HEIGHT, true, 10}
};

const byte KEY_CORNER_RADIUS = 3;

// Rectángulo de tecla con solo las esquinas inferiores redondeadas
FLASHMEM
void fillKeyShape(int16_t x, int16_t y, int16_t w, int16_t h, int8_t radius, uint16_t color)
{
    tft.fillRect(x, y, w, h - (radius - 1), color);
    for(int8_t inset = 1; inset < radius; inset++)
    {
        tft.drawFastHLine(x + inset, y + h - radius + inset, w - inset * 2, color);
    }
}

FLASHMEM
void drawKey(const PianoKey& key, bool isActive, bool isSelected) {
    const int16_t keyY = key.y - 2; // 2 px más arriba para que entre entero en la pantalla
    // Dibujar tecla base
    uint16_t color = isActive ? Orange : (key.isBlack ? Black : White);
    fillKeyShape(key.x, keyY, key.width, key.height, KEY_CORNER_RADIUS, color);

    // Si es tecla negra activa, dibujar con borde negro
    if(key.isBlack && isActive) {
        fillKeyShape(key.x, keyY, key.width, key.height, KEY_CORNER_RADIUS, Black);
        fillKeyShape(key.x + 2, keyY, key.width - 4, key.height - 2, KEY_CORNER_RADIUS - 1, Orange);
    }

    // Dibujar selector si está seleccionada
    if(isSelected) {
        uint16_t selectorColor = key.isBlack ? White : Black;
        byte selectorY = keyY + (key.isBlack ? 17 : 34);
        byte selectorX = key.x + (key.isBlack ? 3 : 5);
        tft.fillRect(selectorX, selectorY, SELECTOR_SIZE, SELECTOR_SIZE, selectorColor);
    }
}

// Versión con offset Y para dibujar el piano en posición personalizada
FLASHMEM
void drawKeyAtY(const PianoKey& key, int8_t yOffset, bool isActive) {
    byte y = key.y + yOffset;
    // más bajo que en el editor de escalas, para dejar margen con la cabecera y las etiquetas
    const byte height = key.height - (key.isBlack ? 4 : 6);
    uint16_t color = isActive ? Orange : (key.isBlack ? Black : White);
    fillKeyShape(key.x, y, key.width, height, KEY_CORNER_RADIUS, color);

    if(key.isBlack && isActive) {
        fillKeyShape(key.x, y, key.width, height, KEY_CORNER_RADIUS, Black);
        fillKeyShape(key.x + 2, y, key.width - 4, height - 2, KEY_CORNER_RADIUS - 1, Orange);
    }
}

// Dibuja el piano completo con offset Y
FLASHMEM
void drawPianoAtY(uint16_t chordScale, int8_t yOffset) {
    for(const auto& key : whiteKeys) {
        bool isActive = bitRead(chordScale, key.scaleIndex);
        drawKeyAtY(key, yOffset, isActive);
    }
    for(const auto& key : blackKeys) {
        bool isActive = bitRead(chordScale, key.scaleIndex);
        drawKeyAtY(key, yOffset, isActive);
    }
}

void drawMenuLineIcon(MenuLineKind kind, uint16_t color);

FLASHMEM
void printScale() {
    if(uiSelect > 13) uiSelect = 13;

    uint8_t& scale = (selMenu == SCALE_EDITOR_2) ? prj.scale2 : prj.scale;

    tft.setFont(Arial_11_Bold);
    tft.setTextColor(White);
    tft.setCursor(80, DISPLAY_OFFSET + 10, true);
    tft.println("SCALE EDITOR");
    tft.setFont(Arial_10);

    // misma forma que las listas de menú: nombre, puntos y valor; acción con su icono
    const int16_t scaleRowX = 3;
    const int16_t scaleRowY = DISPLAY_OFFSET + 20;
    const int16_t scaleValueX = 72; // cabe el nombre de escala más largo
    const uint16_t scaleColor = uiSelect == 0 ? UiMenuSelected : UiMenuText;
    tft.setTextColor(scaleColor);
    tft.setCursor(scaleRowX, scaleRowY);
    tft.print("SCALE");
    tft.setTextColor(Green);
    tft.setCursor(scaleValueX, scaleRowY);
    tft.print(scaleName[scale]);

    const uint16_t saveColor = uiSelect == 1 ? UiMenuSelected : UiMenuText;
    tft.setTextColor(saveColor);
    tft.setCursor(scaleRowX, scaleRowY + 14);
    tft.print("SAVE SCALES");
    drawMenuLineIcon(MENU_LINE_RUN, saveColor);

    for(const auto& key : whiteKeys) {
        bool isActive = bitRead(myScales[scale], key.scaleIndex);
        bool isSelected = (key.scaleIndex == uiSelect - 2);
        drawKey(key, isActive, isSelected);
    }

    for(const auto& key : blackKeys) {
        bool isActive = bitRead(myScales[scale], key.scaleIndex);
        bool isSelected = (key.scaleIndex == uiSelect - 2);
        drawKey(key, isActive, isSelected);
    }
}

// Nueva interfaz de CHORDS_TRACK con piano arriba y 4 parámetros abajo
FLASHMEM
void printChordTrack()
{
    const uint8_t step_ = (selectedSteps != 0) ? selStep : 255;
    uint16_t chordScale;
    uint8_t root;
    uint8_t chordType = 0;

    // Obtener valores actuales (copiado de printChord original)
    if(selectedSteps == 0 || prj.chordSystem == CHORD_TRACK_INPUT)
    {
        chordScale = projectScale[CHORDS_SCALE];
        root = scaleNotes[CHORDS_SCALE][0] % 12;
        chordType = lastChordType;
    }
    else
    {
        switch(prj.chordSystem)
        {
            case CHORD_TRACK_DEF:
            {
                if(step_ != 255)
                {
                    root = READFROM(pat[selPatt].master.chordTrack[selStep], 0, 7);
                    chordType = READFROM(pat[selPatt].master.chordTrack[selStep], 8, 8);
                    chordScale = makeChordScaleOnly(root, chordType);
                }
                else
                {
                    chordScale = projectScale[CHORDS_SCALE];
                    root = lastChordRoot;
                    chordType = lastChordType;
                }
                break;
            }
            case CHORD_TRACK_EXPERT:
                chordScale = READFROM(pat[selPatt].master.chordTrack[selStep], 0, 12);
                root = READFROM(pat[selPatt].master.chordTrack[selStep], 12, 4);
                break;
            case CHORD_TRACK_FROM_1ST_TRACK:
                root = pat[selPatt].trk[0].step[selStep].note % 12;
                chordScale = makeChordScaleOnly(root, CHORD_AUTO_3);
                break;
            default:
                chordScale = projectScale[CHORDS_SCALE];
                root = scaleNotes[CHORDS_SCALE][0] % 12;
                break;
        }
    }

    // Dibujar piano en la parte superior (offset -56 para mover de Y=77 a Y=21)
    drawPianoAtY(chordScale, -56);

    // Parámetros: ROOT, CHORD, SIZE, CLK DIV
    const char* paramNames[4] = {"ROOT", "CHORD", "MST SIZE", "MST DIV"};
    const uint8_t barW = 78; // lo más ancho posible con las cuatro barras iguales y 4 px de separación
    const uint8_t h = 29;
    uint8_t x, y;
    char buffer[16];

    tft.setFont(PARAM_FONT);

    for(int i = 0; i < 4; i++)
    {
        // Posiciones igual que en device
        x = (i % 2 == 0) ? 0 : 160 - barW;

        y = DISPLAY_OFFSET + 53 + (i / 2 * h);

        // Color del nombre según si está seleccionado
        if(selParam == DEV_1_PARAM + i)
            tft.setTextColor(Orange);
        else
            tft.setTextColor(White);

        // Nombre del parámetro
        tft.setCursor(x + barW / 2, y + 7, true);
        tft.print(paramNames[i]);

        // Barra gris de fondo (mismo estilo que device/mixer)
        tft.fillRoundRect(x, y + 14, barW, 13, 3, darkBarTrack());

        // Texto del valor centrado dentro de la barra
        tft.setTextColor(Green);
        tft.setCursor(x + barW / 2, y + 20, true);

        switch(i)
        {
            case 0: // ROOT
                tft.print(keyName[root + (accidentalMode * 12)]);
                break;
            case 1: // CHORD
            {
                const char* chordText = "1ST TRACK";
                if(prj.chordSystem == CHORD_TRACK_DEF) chordText = chordList[chordType].longName;
                else if(prj.chordSystem == CHORD_TRACK_EXPERT) chordText = "EXPERT";
                else if(prj.chordSystem == CHORD_TRACK_INPUT) chordText = "INPUT";

                // posición fija: centrar por el texto subiría los nombres con letras como la j
                tft.setCursor(x + (barW - tft.strPixelLen(chordText)) / 2, y + 15);
                tft.print(chordText);
                break;
            }
            case 2: // SIZE
                sprintf(buffer, "%d", pat[seq.actPatt[MASTER_TRACK]].master.size + 1);
                tft.print(buffer);
                break;
            case 3: // CLK DIV
                sprintf(buffer, "%d", pat[seq.actPatt[MASTER_TRACK]].master.div + 1);
                tft.print(buffer);
                break;
        }
    }
}

static int displayPresetOffset;

FLASHMEM
void makeItSpecial()
{
    switch(selMenu)
    {
        case SAVE_PROJECT:
            if(lastProject != 0)
            uiSelect = lastProject - 1;
            else uiSelect = findNextEmptyProject() - 1;
            break;
        case LOAD_PROJECT:
        case LOAD_TEMPLATE:
        case ERASE_PROJECT:
            if(lastProject != 0)
            uiSelect = lastProject - 1;
            else uiSelect = 0;
            break;
        case DEVICE_ADD:
            uiSelect = 0;
            for(uint i = 0; i < sizeof(deviceList); i++)
            {
                if(chan[selTrack].device == deviceList[i])
                {
                    uiSelect = i;
                    break;
                }
            }
            break;
        case DEVICE_FX_ADD:
            uiSelect = 0;
            for(int i = 0; i < MAX_DEV_FX; i++)
            {
                if(chan[selTrack].devFx == devFxList[i])
                {
                    uiSelect = i;
                    break;
                }
            }
            break;
        case ROUTING_MATRIX:
            routingEnter();
            break;
        case LOAD_DEVICE_2:
            if(specialUi == false) uiSelect = 0;
            break;
        case WAVETABLE_LOAD:
            if(specialUi == false) wt::menuEnter();
            break;
        case MOD_SOURCE:
            selModSource = chan[selTrack].mod.p[selParam].source;
            break;
        case PROJECT_NAME:
        case SAVE_DEVICE:
        case DEVICE_NAME:
            uiSelect = 0;
            nameNavIndex = DICE_NAME_INDEX; // al entrar, el dado seleccionado
            break;
        case MIDI_THING_CONFIGURATOR:
            uiSelect = 0;
            break;
    }
    specialUi = true;
}

FLASHMEM
int16_t getModEntry()
{
    int16_t return_ = 0;
    maxModEntry = 0;

    for(int source = 1; source < MAX_MOD_SOURCES; source++)
    {
        for (int trk = 0; trk < MAX_TRACKS; trk++)
        {
            for(int param = 0; param < MAX_MOD_PARAMS; param++)
            {
                if(chan[trk].mod.p[param].source == source && chan[trk].mod.p[param].amount != 0)
                {
                    if(trk == selTrack && param == selParam)
                    {
                        return_ = maxModEntry;
                    }
                    maxModEntry++;
                }
            }
        }
    }

    if(maxModEntry > 0) maxModEntry--;
    return return_;

}

FLASHMEM void findModEntry()
{
    int16_t modEntry = 0;

    for(int source = 1; source < MAX_MOD_SOURCES; source++)
    {
        for (int trk = 0; trk < MAX_TRACKS; trk++)
        {
            for(int param = 0; param < MAX_MOD_PARAMS; param++)
            {
                if(chan[trk].mod.p[param].source == source && chan[trk].mod.p[param].amount != 0)
                {
                    if(modEntry == uiSelect)
                    {
                        selectTrack(trk);
                        selParam = param;
                        setMenu(MOD_MENU);
                        return;
                    }
                    modEntry++;
                }
            }
        }
    }
}

FLASHMEM void displayModList()
{
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.setCursor(8, 22);
    tft.print("MOD LIST");
    tft.fillRect(0, 38, 158, 14, UiHeader);
    tft.setTextColor(UiHeaderText);
    tft.setFont(Arial_8_Bold);
    tft.setCursor(8, 41);
    tft.print("SOURCE");
    tft.setCursor(69, 41);
    tft.print("TARGET");
    tft.setCursor(125, 41);
    tft.print("T");
    tft.setCursor(156 - tft.strPixelLen("%"), 41);
    tft.print("%");

    tft.drawLine(59, 52, 59, 127, UiTableLine);
    tft.drawLine(136, 52, 136, 127, UiTableLine);
    tft.drawLine(120, 52, 120, 127, UiTableLine);

    tft.drawLine(59, 51, 59, 38, UiTableHeadLine);
    tft.drawLine(120, 51, 120, 38, UiTableHeadLine);
    tft.drawLine(136, 51, 136, 38, UiTableHeadLine);

    tft.setFont(Arial_8);
    int modEntry = 0;
    uint8_t printedModEntry = 0;
    tft.setCursor(2, 56);
    // necesitamos saber por medio de uiSelect por donde vamos:
    for(int source = 1; source <= MAX_MOD_SOURCES; source++)
    {
        for (int trk = 0; trk < MAX_TRACKS; trk++)
        {
            for(int param = 0; param < MAX_MOD_PARAMS; param++)
            {
                if(chan[trk].mod.p[param].source == source && chan[trk].mod.p[param].amount != 0)
                {
                    if(modEntry >= (uiSelect - 3)) 
                    {
                        printedModEntry++;
                        if(printedModEntry > 6)
                        {
                            drawScrollArrows(uiSelect > 3, true);
                            return;
                        }

                        if(modEntry == uiSelect) tft.setTextColor(Orange);
                        else tft.setTextColor(White);

                        tft.setCursor(2, tft.getCursorY());
                        printModSource(chan[trk].mod.p[param].source, false);                     
                        printModSource(chan[trk].mod.p[param].source, true);

                        tft.setCursor(123, tft.getCursorY());
                        if(trk < 9) 
                        tft.print('0');
                        tft.print(trk + 1);
                        tft.setCursor(63, tft.getCursorY());

                        if(param >= DEV_1_PARAM && param <= DEV_8_PARAM && (deviceInfo[trk] & IS_DEVICE))
                            tft.print(devParamName(trk, param - DEV_1_PARAM));
                        else if(param >= DEV_FX_1_PARAM && param <= DEV_FX_4_PARAM && (fxInfo[trk] & IS_DEVICE))
                            tft.print(fxParamName(trk, param - DEV_FX_1_PARAM));
                        else 
                            tft.print(paramName[param]);

                        // columna de % alineada a la derecha
                        char amountText[6];
                        sprintf(amountText, "%d", (int)chan[trk].mod.p[param].amount);
                        tft.setCursor(156 - tft.strPixelLen(amountText), tft.getCursorY());
                        tft.println(amountText);
                    }
                    modEntry++;
                }
            }
        }
    }
    drawScrollArrows(uiSelect > 3, false);
    printCirclePage(1, 1);

}

// SAMPLE POOL, SELECT SAMPLE y WAVETABLES con el aspecto de los menús: título arriba, filas de 14 px con
// franjas alternas (la del cursor a media luz, como en los menús) y el número en gris pequeño a la izquierda.
// Lo que está en uso (la tabla del track, los samples cargados en el pool) lleva una marca a la izquierda.
const int16_t FILE_LIST_TOP = 43;
const int16_t FILE_LIST_ROW_H = 14;
const uint8_t FILE_LIST_ROWS = 6;
const uint8_t SAMPLE_LIST_ROWS = 5;   // listas de samples: abajo va el volumen del preview
const int16_t FILE_LIST_MARK_X = 2;   // la marca de "en uso", delante del número
const int16_t FILE_LIST_NAME_X = 34;  // deja sitio a la marca y a un número de 3 cifras, con aire entre los dos
const int16_t FILE_LIST_NAME_END = 149; // antes de las flechas de scroll

FLASHMEM
void printFileListTitle(const char* title)
{
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.setCursor(80, 30, true);
    tft.print(title);
    tft.setFont(Arial_10);
}

// volumen del preview en las listas de samples (5-70 %, encoders de la derecha): altavoz y barra verde abajo a la
// derecha, bajo las 5 filas de la lista (acaba en y = 110; la flecha de scroll de abajo, en 111-114)
FLASHMEM
void drawPreviewVolume()
{
    const int16_t x = 66, y = 117;
    // altavoz de 5x7: caja de 2x3 y cono
    tft.fillRect(x, y + 2, 2, 3, Green);
    tft.drawFastVLine(x + 2, y + 2, 3, Green);
    tft.drawFastVLine(x + 3, y + 1, 5, Green);
    tft.drawFastVLine(x + 4, y, 7, Green);
    // barra de 80x5
    const int16_t bx = 78, by = y + 1, bw = 80, bh = 5;
    const int vol = (int)(masterMixer.getPreviewVolume() * 100.0f + 0.5f);
    const int16_t w = constrain(((vol - 5) * (bw - 1)) / 65 + 1, 1, bw);
    tft.fillRect(bx, by, bw, bh, DarkerGrey);
    tft.fillRect(bx, by, w, bh, Green);
}

// primera fila visible: la ventana solo se mueve cuando el cursor llega a un borde
FLASHMEM
int16_t fileListFirstRow(int16_t count, int16_t rows = FILE_LIST_ROWS)
{
    displayPresetOffset = constrain(displayPresetOffset, uiSelect - (rows - 1), uiSelect);
    displayPresetOffset = constrain(displayPresetOffset, 0, max(0, count - rows));
    return displayPresetOffset;
}

// marca de "en uso": un visto de 7x6 px de dos píxeles de grueso
FLASHMEM
void drawInUseMark(int16_t x, int16_t y, uint16_t color)
{
    for(int16_t d = 0; d < 2; d++)
    {
        tft.drawLine(x, y + 2 + d, x + 2, y + 4 + d, color);
        tft.drawLine(x + 2, y + 4 + d, x + 6, y + d, color);
    }
}

// fondo, número y color del texto de una fila; devuelve la y del texto
FLASHMEM
int16_t drawFileListRow(int16_t i, int16_t first, bool selected, bool dim, const char* num, int16_t top = FILE_LIST_TOP)
{
    const int16_t y = top + (i - first) * FILE_LIST_ROW_H;
    if(selected) tft.fillRect(0, y - 2, 160, FILE_LIST_ROW_H, (DarkerGrey >> 1) & 0x7BEF);
    else if(i & 1) tft.fillRect(0, y - 2, 160, FILE_LIST_ROW_H, (DarkerGrey >> 2) & 0x39E7);
    tft.setFont(Arial_8_Bold);
    tft.setTextColor(selected ? UiMenuSelected : DarkGrey);
    tft.setCursor(FILE_LIST_NAME_X - 4 - tft.strPixelLen(num), y + 2);
    tft.print(num);
    tft.setFont(Arial_10);
    tft.setTextColor(selected ? UiMenuSelected : (dim ? DarkGrey : UiMenuText));
    tft.setCursor(FILE_LIST_NAME_X, y);
    return y;
}

// nombre del fichero sin la extensión, cortado para que no pise las flechas de scroll
FLASHMEM
void printFileListName(const char* fileName)
{
    char name[30];
    strncpy(name, fileName, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    char* dot = strrchr(name, '.');
    if(dot != nullptr) *dot = '\0';
    const int16_t maxW = FILE_LIST_NAME_END - FILE_LIST_NAME_X;
    for(size_t len = strlen(name); len > 0 && tft.strPixelLen(name) > maxW; len--) name[len - 1] = '\0';
    tft.print(name);
}

// el pool de la pista: sampler, slicer y granular
FLASHMEM
SamplePoolManager* trackSamplePool(uint8_t t)
{
    if(chan[t].device == SAMPLE_PLAYER_MELODIC) return &static_cast<samplePlayerMelodic*>(waves[t])->myPool;
    if(chan[t].device == SLICER) return &static_cast<loopPlayer*>(waves[t])->myPool;
    if(chan[t].device == GRANULAR_SYNTH || chan[t].device == POLY_GRAINS) return &static_cast<samplePlayerGranular*>(waves[t])->myPool;
    return nullptr;
}

RELATED_TO(SAMPLE_LOADER)
FLASHMEM
void printSamplePool()
{
    printFileListTitle("SAMPLE POOL");
    MASTER_TRACK_CHECK
    SamplePoolManager* pool = (deviceInfo[selTrack] & IS_PSRAM_SAMPLER) ? trackSamplePool(selTrack) : nullptr;
    if(pool == nullptr)
    {
        // como masterCheck(), sin salir del menu para poder seguir navegando pistas
        printDialogNotice("No sample player on this track");
        return;
    }
    const int16_t count = 16;
    uiSelect = constrain(uiSelect, 0, count - 1);
    drawPreviewVolume();
    const int16_t first = fileListFirstRow(count, SAMPLE_LIST_ROWS);
    for(int16_t i = first; i < first + SAMPLE_LIST_ROWS; i++)
    {
        const bool loaded = pool->isSlotLoaded(i);
        char num[4];
        sprintf(num, "%d", i + 1);
        drawFileListRow(i, first, i == uiSelect, !loaded, num);
        if(loaded)
        {
            const uint16_t id = chan[selTrack].samples[i];
            printFileListName(audioTable[id / 128][id % 128].fileName);
        }
        else tft.print("empty");
    }
    drawScrollArrows(first > 0, first + SAMPLE_LIST_ROWS < count, 38, 114);
}

// SAMPLES ON SD (para escuchar) y, desde SAMPLE POOL, para elegir el sample del slot. El banco va en la cabecera.
RELATED_TO(SAMPLES_ON_MICROSD)
FLASHMEM
void printSampleSelect()
{
    const bool forSlot = selMenu == SAMPLES_ON_MICROSD_2;
    printFileListTitle(forSlot ? "SELECT SAMPLE" : "SAMPLES ON SD");
    const int16_t count = maxWav[selSampleBank];
    if(count == 0)
    {
        uiSelect = 0;
        printDialogNotice("No samples in this bank");
        return;
    }
    uiSelect = constrain(uiSelect, 0, count - 1);
    drawPreviewVolume();
    // los samples de este banco cargados en cualquier slot del pool de la pista
    SamplePoolManager* pool = (!masterSelect && (deviceInfo[selTrack] & IS_PSRAM_SAMPLER)) ? trackSamplePool(selTrack) : nullptr;
    auto inPool = [&](int16_t sample) {
        if(pool == nullptr) return false;
        for(uint8_t s = 0; s < 16; s++)
            if(chan[selTrack].samples[s] == selSampleBank * 128 + sample && pool->isSlotLoaded(s)) return true;
        return false;
    };
    const int16_t first = fileListFirstRow(count, SAMPLE_LIST_ROWS);
    for(int16_t i = first; i < count && i < first + SAMPLE_LIST_ROWS; i++)
    {
        char num[4];
        sprintf(num, "%d", i + 1);
        const int16_t y = drawFileListRow(i, first, i == uiSelect, false, num);
        printFileListName(audioTable[selSampleBank][i].fileName);
        if(inPool(i)) drawInUseMark(FILE_LIST_MARK_X, y + 2, i == uiSelect ? UiMenuSelected : UiHighlight);
    }
    drawScrollArrows(first > 0, first + SAMPLE_LIST_ROWS < count, 38, 114);
}

RELATED_TO(WAVETABLE_LOAD)
FLASHMEM
void printWavetableList()
{
    printFileListTitle("WAVETABLES");
    if(!wt::menuTrackOk())
    {
        printDialogNotice("Track has no wavetable");
        return;
    }
    const int16_t count = wt::slotCount;
    if(count == 0)
    {
        printDialogNotice("No files in wavetables folder");
        return;
    }
    uiSelect = constrain(uiSelect, 0, count - 1);
    const uint8_t cur = chan[selTrack].mixOut;
    const int16_t first = fileListFirstRow(count);
    for(int16_t i = first; i < count && i < first + FILE_LIST_ROWS; i++)
    {
        const uint8_t slot = wt::slotList[i];
        char num[4];
        sprintf(num, "%03u", slot);
        const int16_t y = drawFileListRow(i, first, i == uiSelect, false, num);
        printFileListName(wt::slotNames[slot]);
        if(slot == cur) drawInUseMark(FILE_LIST_MARK_X, y + 2, i == uiSelect ? UiMenuSelected : UiHighlight);
    }
    drawScrollArrows(first > 0, first + FILE_LIST_ROWS < count, 38);
}

// LOAD, SAVE y ERASE PROJECT y LOAD TEMPLATE: 7 huecos sin título, con el proyecto abierto
// en color y con visto, y los vacíos en gris
RELATED_TO(LOAD_PROJECT)
FLASHMEM
void printProjectList()
{
    const int16_t count = 255;
    const int16_t ROWS = 7, TOP = 25;
    uiSelect = constrain(uiSelect, 0, count - 1);
    const int16_t first = fileListFirstRow(count, ROWS);
    for(int16_t i = first; i < first + ROWS; i++)
    {
        char name[16];
        const bool used = readProjectName(i + 1, name, sizeof(name));
        char num[4];
        sprintf(num, "%d", i + 1);
        const bool selected = i == uiSelect;
        const int16_t y = drawFileListRow(i, first, selected, !used, num, TOP);
        const bool loaded = selMenu != LOAD_TEMPLATE && lastProject == i + 1;
        if(loaded) tft.setTextColor(Green); // también bajo el cursor
        if(!used && name[0] == '<') tft.print("empty");
        else
        {
            // sin printFileListName: un nombre de proyecto puede llevar puntos
            for(size_t len = strlen(name); len > 0 && tft.strPixelLen(name) > FILE_LIST_NAME_END - FILE_LIST_NAME_X; len--) name[len - 1] = '\0';
            tft.print(name);
        }
        if(loaded) drawInUseMark(FILE_LIST_MARK_X, y + 2, Green);
    }
    drawScrollArrows(first > 0, first + ROWS < count, 20, 124);
}

// MOVE TRACK: la lista de pistas con el aspecto de los menús, corrida a la derecha. La pista que se mueve va sobre
// la franja gris del cursor y una flecha gruesa a la izquierda va de ella a la vecina con la que se cambia
// (uiSelect: la de arriba o la de abajo). El click hace el cambio y la flecha sigue en el mismo sentido.
RELATED_TO(MOVE_TRACK)
FLASHMEM
void printMoveTrack()
{
    printFileListTitle("MOVE TRACK");
    // destino: la vecina de arriba o la de abajo; en un extremo, la única que hay
    if(uiSelect != selTrack - 1 && uiSelect != selTrack + 1) uiSelect = selTrack > 0 ? selTrack - 1 : selTrack + 1;
    if(uiSelect < 0 || uiSelect >= MAX_TRACKS) uiSelect = selTrack > 0 ? selTrack - 1 : selTrack + 1;

    const int16_t NUM_RIGHT = 32;  // los números acaban aquí
    const int16_t NAME_X = 36;
    const int16_t ARROW_X = 9;     // centro de la flecha
    const int16_t first = constrain(selTrack - 2, 0, MAX_TRACKS - FILE_LIST_ROWS);
    for(int16_t i = first; i < first + FILE_LIST_ROWS; i++)
    {
        const int16_t y = FILE_LIST_TOP + (i - first) * FILE_LIST_ROW_H;
        const bool moving = i == selTrack;
        if(moving) tft.fillRect(0, y - 2, 160, FILE_LIST_ROW_H, (DarkerGrey >> 1) & 0x7BEF);
        else if(i & 1) tft.fillRect(0, y - 2, 160, FILE_LIST_ROW_H, (DarkerGrey >> 2) & 0x39E7);
        char num[4];
        sprintf(num, "%02d", i + 1);
        tft.setFont(Arial_8_Bold);
        tft.setTextColor((moving || i == uiSelect) ? UiMenuSelected : DarkGrey);
        tft.setCursor(NUM_RIGHT - tft.strPixelLen(num), y + 2);
        tft.print(num);
        tft.setFont(Arial_10);
        tft.setTextColor(moving ? UiMenuSelected : UiMenuText);
        tft.setCursor(NAME_X, y);
        char name[MAX_PROJECT_NAME_LENGTH + 1];
        strncpy(name, chan[i].devPresetName, sizeof(name) - 1);
        name[sizeof(name) - 1] = '\0';
        for(size_t len = strlen(name); len > 0 && tft.strPixelLen(name) > 150 - NAME_X; len--) name[len - 1] = '\0';
        tft.print(name);
    }

    // flecha de 3 px con punta de 11 px, del centro de la fila de la pista al centro de la de destino
    const int16_t from = FILE_LIST_TOP + (selTrack - first) * FILE_LIST_ROW_H + 5;
    const int16_t to = FILE_LIST_TOP + (uiSelect - first) * FILE_LIST_ROW_H + 5;
    const int16_t HEAD = 6; // filas de la punta (11 px de ancho)
    if(to < from)
    {
        tft.fillRect(ARROW_X - 1, to + HEAD, 3, from - to - HEAD + 1, UiMenuSelected);
        for(int16_t r = 0; r < HEAD; r++) tft.drawFastHLine(ARROW_X - r, to + r, 2 * r + 1, UiMenuSelected);
    }
    else
    {
        tft.fillRect(ARROW_X - 1, from, 3, to - from - HEAD + 1, UiMenuSelected);
        for(int16_t r = 0; r < HEAD; r++) tft.drawFastHLine(ARROW_X - r, to - r, 2 * r + 1, UiMenuSelected);
    }
    drawScrollArrows(first > 0, first + FILE_LIST_ROWS < MAX_TRACKS, 38);
}

FLASHMEM
void displayList()
{
    tft.setCursor(0, DISPLAY_OFFSET + 4);
    uint8_t maxListed = 254; // 255 antes
    uint8_t itemsPerScreen = 7; // Número de items que se muestran en pantalla
    uint8_t minimum = 0;
    // 7 para 1 cifra
    // 17 para 2 cifras
    // 18 para 3 cifras pequeñas
    // 23 para 3 cifras grandes
    int16_t numTextMargin = 7; 
    // SELECT FX, SAMPLE POOL, SAMPLES ON SD, MOVE TRACK y las de proyectos tienen su propia pantalla (displayUI): aquí no llegan
    switch(selMenu)
    {
        case CV_OUT_CALIBRATION:
            maxListed = 7;
            break;
    }

    // if(uiSelect > maxListed) {uiSelect = maxListed;}
    // hacer esto en la ui no me convence...
    uiSelect = constrain(uiSelect, minimum, maxListed);

    displayPresetOffset = constrain(displayPresetOffset, uiSelect - (itemsPerScreen - 1), uiSelect);
    if(minimum == 1) {displayPresetOffset = constrain(displayPresetOffset, minimum, displayPresetOffset);}
    int limit = constrain(displayPresetOffset + itemsPerScreen, 0, maxListed);
    uint16_t color;
    for(int i = displayPresetOffset; i <= limit; i++)
    {

        if(i == uiSelect) 
        {
            color = Orange;
            tft.setTextColor(color);
        } 
        else 
        {
            color = White;
            tft.setTextColor(Green); // (Yellow);
        }

        // Obtener ancho del número
        char numStr[5];
        sprintf(numStr, "%d", i + 1);
        uint16_t numWidth = tft.strPixelLen(numStr);
        tft.setCursor(numTextMargin - numWidth, tft.getCursorY());
        tft.print(numStr);
        // tft.print(i + 1);
        tft.print(" ");
        tft.setTextColor(color);
        switch(selMenu)
        {
            case CV_OUT_CALIBRATION:
                if(i == uiSelect)
                {
                    if(seq.note[i] == 60) tft.setTextColor(Green);
                    tft.print("0V:");
                    tft.print(-calibZero[i]);   
                    if(i == uiSelect && seq.note[i] == 120) tft.setTextColor(Green);
                    else tft.setTextColor(Orange);
                    tft.print("    +5V:");
                    tft.println(-calibPlusFive[i]);
                } 
                else
                {
                    tft.print("0V:");
                    tft.print(-calibZero[i]);
                    tft.print("    +5V:");
                    tft.println(-calibPlusFive[i]);
                }
                break;
        }
    }


    drawScrollArrows(displayPresetOffset > minimum, limit < maxListed);

}

FLASHMEM
void printLengthToBuffer(char* buffer, int l)
{
   sprintf(buffer, "%d S %d uS ", l / 6, l % 6);
}

FLASHMEM void printParamToBuffer(char* buffer, uint16_t param, int val)
{
    if(param == NO_PARAM)
    strcpy(buffer, "undefined");
    else
    switch(param)
    {
        case DEV_1_PARAM ... DEV_8_PARAM:
            printDeviceParamToBuffer(buffer, selTrack, param - DEV_1_PARAM);
            break;
        case DEV_FX_1_PARAM ... DEV_FX_4_PARAM:
            printDevFxParamToBuffer(buffer, selTrack, param - DEV_FX_1_PARAM);
            break;
        case MIXER_VOL_PARAM ...MIXER_SEND2_PARAM:
            sprintf(buffer, "%d", val);
            break;
        case SLIDE_TIME_PARAM:
            sprintf(buffer, "%dms", val * 8);
            break;
        case LFO_FREQUENCY_PARAM:
            sprintf(buffer, "%d steps", val);
            break;
        case LFO_WAVEFORM_PARAM:
            printWaveform2ToBuffer(buffer, val);
            break;
        case LFO_AMPLITUDE_PARAM:
            sprintf(buffer, "%d", val);
            break;
        case LFO_OFFSET_PARAM:
            sprintf(buffer, "%d", val - 127);
            break;
        case LFO_PHASE_PARAM:
            sprintf(buffer, "%d", val);
            break;
        case LFO_RANGE_PARAM:
            sprintf(buffer, "X%d", val + 1);
            break;
        case LFO_RESET_PARAM:
            switch(val)
            {
                case LFO_RESET_FREE:
                    sprintf(buffer, "FREE");
                    break;
                case LFO_RESET_ONCE: // al cambiar de patrón
                    sprintf(buffer, "ONCE");
                    break;
                case LFO_RESET_PATTERN: // con el master track
                    sprintf(buffer, "PATTERN");
                    break;
                case LFO_RESET_TRACK: // con el size de su pista
                    sprintf(buffer, "TRACK");
                    break;
                case LFO_RESET_STEP: // con cada step activo
                    sprintf(buffer, "STEP");
                    break;
            }
            sprintf(buffer, "X%d", val + 1);
            break;
        case PROJECT_TEMPO_PARAM:
            sprintf(buffer, "%.1fBPM", float(val));
            break;
        case SHUFFLE_AMOUNT_PARAM:
            sprintf(buffer, "%d %%", val);
            break;
        case PROJECT_KEY_PARAM:
            strcpy(buffer, keyName[val + (accidentalMode * 12)]);
            break;
        case PROJECT_SCALE_PARAM:
            strcpy(buffer, scaleName[val]);
            break;
        case LINK_SCENE_PARAM:
            sprintf(buffer, "%d", val + 1);
            break;
        case REVERB_TIME_PL:
        case REVERB_PREDELAY_PL:
        case DELAY_TO_REVERB_PL:
        case DELAY_TIME_PL:
        case DELAY_FEEDBACK_PL:
            sprintf(buffer, "%d", val);
            break;
        case REVERB_LP_PL:
        case DELAY_LP_PL:
        case DELAY_HP_PL:
            printPercentToBuffer(buffer, val);
            break; 
        case REPEATS_BYPASS_PARAM:
            printBoolToBuffer(buffer, !val);
            break;
        case REPEATS_REPEATS_PARAM:
            if(val + 1 < 255)
                sprintf(buffer, "%d", val + 1);
            else
                sprintf(buffer, "infinite");
            break;
        case REPEATS_LENGTH_PARAM:
            printLengthToBuffer(buffer, val + 1);
            break;
        case REPEATS_NO_MICROSTEPS_PARAM:
            printLengthToBuffer(buffer, val + 1);
            break;
        case REPEATS_LENGTH_OFFSET_PARAM:
            printLengthToBuffer(buffer, val - 96);
            break;
        case REPEATS_VEL_OFFSET_PARAM:
            sprintf(buffer, "%d", val - 64);
            break;
        case REPEATS_NOTE_OFFSET_PARAM:
            sprintf(buffer, "%d", val - 60);
            break;
        default:
            sprintf(buffer, "%d", val);
            break;
    }
}

#define MASTER_TRACK_DISPLAY_FIX if(masterSelect == true) {sprintf(buffer, "--");return;}

FLASHMEM
void printMasterToBuffer(char* buffer, uint16_t MenuId) //, bool pl = false, uint8_t v = 0)
{
    bool ext = false; // indicador de usar la  variable externa
    int val = 0; // variable para sustitutir el valor por defecto
    bool hasMod = false;
    int modVal = 0;
    
    const uint8_t param = menuToParam(MenuId);

    // esto no me vale ...
    if(param != NO_PARAM)
    {
        if (param <= MAX_MOD_PARAMS)
        {
            if(chan[selTrack].mod.p[param].source != NO_MODSOURCE
                && chan[selTrack].mod.p[param].amount != 0)
                {
                    hasMod = true;
                }
        }

        if(selectedSteps != 0 || apply2All == true)
        {
            const uint8_t newVal = plockValue(param);
            if(newVal != USE_STORED_VALUE)
            {
                val = newVal;
                ext = true;
                tft.setTextColor(Cyan);
                if(param == PROJECT_TEMPO_PARAM) val += 10;
            }
        }
    }

    switch(MenuId)
    {
        case PROJECT_TEMPO:
            if(!ext) 
            sprintf(buffer, "%.2f", tempo); // prj.tempo);
            else
            sprintf(buffer, "%.2f", float(val));
            break;
        case CLOCK_IN_SET:
            sprintf(buffer, "1/%d %dppqn", clockInSettings * 16, clockInSettings * 4);
            break;
        case CLOCK_OUT_SET:
            if(clockOutSettings <= 24)
            sprintf(buffer, "1/%d %dppqn", 96 / clockOutSettings, 24 / clockOutSettings);
            else
            if(clockOutSettings <= 96)
            sprintf(buffer, "1/%d", 96 / clockOutSettings);
            else
            sprintf(buffer, "%d/1", clockOutSettings / 96);
            // sprintf(buffer, "%d PPQN", clockOutSettings * 4);
            break;
        case RESET_IN_SET:
            printResetSettingsToBuffer(buffer, prj.resetInSettings);
            break;
        case RESET_OUT_SET:
            printResetSettingsToBuffer(buffer, prj.resetOutSettings);
            break;
        case EUCLIDEAN:
            MASTER_TRACK_DISPLAY_FIX
           
            if(pat[selPatt].trk[selTrack].euclDens == 0)
            {
                sprintf(buffer, "OFF");    
            }
            else
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].euclDens - 1);
            
            break;
        case ROTATION:
            MASTER_TRACK_DISPLAY_FIX
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].euclRot);
            break;
        case PLAY_MODE:
            MASTER_TRACK_DISPLAY_FIX
            switch(pat[selPatt].trk[selTrack].playMode)
            {
                case PLAY_FORWARD:
                    strcpy(buffer, "FWD");  
                    break;
                case PLAY_FORWARD_REPEAT:
                    strcpy(buffer, "FWD REP");
                    break;
                case PLAY_BACKWARD:
                    strcpy(buffer, "BWD");
                    break;
                case PLAY_BACKWARD_REPEAT:
                    strcpy(buffer, "BWD REP");
                    break;
                case PLAY_PENDULUM:
                    strcpy(buffer, "PEND");
                    break;
                case PLAY_PENDULUM_REPEAT:
                    strcpy(buffer, "PEND REP");
                    break;
                case PLAY_RANDOM:
                    strcpy(buffer, "RND");
                    break;
                case PLAY_RANDOM_REPEAT:
                    strcpy(buffer, "RND REP");
                    break;
            }
            break;
        case SIZE:
            if(masterSelect == false)
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].size + 1);
            else // master track:
            sprintf(buffer, "%d", pat[seq.actPatt[MASTER_TRACK]].master.size + 1);
            break;
        case CLOCK_DIV:
            if(masterSelect == false)
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].div + 1);
            else // master track:
            sprintf(buffer, "%d", pat[seq.actPatt[MASTER_TRACK]].master.div + 1);
            break;
        
        case NOTE:
            MASTER_TRACK_DISPLAY_FIX
            printNoteToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].note);
            break;
        case MICRO_GRID:
            sprintf(buffer, " "); // para q no pinte cosas raras
            break;
        case VELOCITY:
            MASTER_TRACK_DISPLAY_FIX
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].step[selStep].vel);
            break;
        case MASTER_RESET:
            switch(pat[selPatt].master.masterReset)
            {
                case MASTER_RESET_OFF:
                    sprintf(buffer, "OFF");
                    break;
                case MASTER_RESET_ONCE:
                    sprintf(buffer, "ONCE");
                    break;
                case MASTER_RESET_ON:
                    sprintf(buffer, "ON");
                    break;
            }
            break;
        case FIRMWARE_VERSION:
            sprintf(buffer, "%.2f", firmwareVersion / 100.0);
            break;
        case SAMPLES_ON_MICROSD:
            {
                int totalSamples = 0;
                for(int i = 0; i < MAX_SAMPLE_BANKS; i++)
                {
                    totalSamples += maxWav[i]; 
                }
                sprintf(buffer, "%d", totalSamples);
            }
            break; 
        case PROJECT_NAME:
            strcpy(buffer, " ");
            break; 
        case PROJECT_KEY:

            if(!ext) 
            sprintf(buffer, keyName[key + (accidentalMode * 12)]); 
            else
            sprintf(buffer, keyName[val + (accidentalMode * 12)]); 

            break; 
        case PROJECT_SCALE:
            val = (ext == false) ? mainScale : val;
            strcpy(buffer, scaleName[val]);
            break; 
        case PROJECT_SCALE_2:
            val = (ext == false) ? prj.scale2 : val;
            strcpy(buffer, scaleName[val]);
            break; 
        case SLIDE_MODE:
            if(bitRead(prj.fv, 0) == false)
            strcpy(buffer, "Normal Mode");
            else
            strcpy(buffer, "303 Mode");
            break;
        case EUCLID_MODE:
            strcpy(buffer, euclMaskMode() ? "Additive" : "Destructive");
            break;
        case DELAY_MODE:
            if(bitRead(prj.fv, 1) == false)
            strcpy(buffer, "Stereo");
            else
            strcpy(buffer, "Pingpong");
            break;
        case DELAY_CONTROL_MODE:
            if(bitRead(prj.fv, 5) == false)
            strcpy(buffer, "Steps");
            else
            strcpy(buffer, "Seconds");
            break;
        
        case REVERB_MODE:
            if(reverbType == 0) 
            strcpy(buffer, "Hall");
            else if(reverbType == 1) 
            strcpy(buffer, "Plate");
            else if(reverbType == REVERB_FDN) 
            strcpy(buffer, "Room");
            else
            strcpy(buffer, "Off");
            break;
        case INVERT_FX_PAN:
            if(bitRead(prj.fv, 2) == false)
            strcpy(buffer, "Normal");
            else
            strcpy(buffer, "Inverted");
            break;
            break;
        case CHORDS_MODE:
            switch(prj.chordSystem)
            {
                case CHORD_TRACK_DEF:
                    strcpy(buffer, "Chords Trk");
                    break; 
                case CHORD_TRACK_FROM_1ST_TRACK:
                    strcpy(buffer, "1st Trk");
                    break; 
                case CHORD_TRACK_EXPERT:
                    strcpy(buffer, "Expert");
                    break; 
                case CHORD_TRACK_INPUT:
                    strcpy(buffer, "Input");
                    break; 
            }
            break;
        case SHUFFLE_AMOUNT:
            val = (ext == false) ? shuffleAmount : val;
            sprintf(buffer, "%d %%", val);
            break; 
        case STEP_CHANCE:
            MASTER_TRACK_DISPLAY_FIX
            printChanceToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].nChance);
            break;
        case SLIDE_CHANCE:
            MASTER_TRACK_DISPLAY_FIX
            printChanceToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].sChance);
            break;
        case ROLL_CHANCE:
            MASTER_TRACK_DISPLAY_FIX
            printChanceToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].rChance);
            break;
        //============================//
        //       para mod & lfo no    //
        // comprobamos porque no se   //
        //     pintan                 //
        //============================//
        case MOD_PARAM:
            if(selParam >= DEV_1_PARAM && selParam <= DEV_8_PARAM)
            {
                const int id_ = selParam - DEV_1_PARAM;
                strcpy(buffer, devParamName(selTrack, id_));
            }
            else
            if(selParam >= DEV_FX_1_PARAM && selParam <= DEV_FX_4_PARAM)
            {
                const int id_ = selParam - DEV_FX_1_PARAM;
                strcpy(buffer, fxParamName(selTrack, id_));
            }
            else
                strcpy(buffer, paramName[selParam]);
            break;
        case MOD_SOURCE:
            printModSourceToBuffer(buffer, chan[selTrack].mod.p[selParam].source);
            break;
        case MOD_SOURCE_INDEX:
            printModSourceToBuffer(buffer, chan[selTrack].mod.p[selParam].source, true);
            break;
        case MOD_AMOUNT:
            sprintf(buffer, "%d %%", chan[selTrack].mod.p[selParam].amount);
            break;

        case LFO_FREQUENCY:
            if (!ext) val = trkScn[selTrack][TRKSCN_LFO_FREQ];
            sprintf(buffer, "%d steps", val + 1);
            tempLfo.setFrequency(val);
            break;
        case LFO_WAVEFORM:
            if (!ext) val = trkScn[selTrack][TRKSCN_LFO_WAVE];
            printWaveform2ToBuffer(buffer, val);
            tempLfo.setWaveform(val);
            break;
        case LFO_AMPLITUDE:
            if (!ext) val = trkScn[selTrack][TRKSCN_LFO_AMP];
            sprintf(buffer, "%d", val);
            tempLfo.setAmplitude(val);
            break;
        case LFO_OFFSET:
            if (!ext) val = trkScn[selTrack][TRKSCN_LFO_OFFSET];
            sprintf(buffer, "%d", val - 127);
            tempLfo.setAmplitudeOffset(val);
            break;
        case LFO_PHASE:
            if (!ext) val = trkScn[selTrack][TRKSCN_LFO_PHASE];
            sprintf(buffer, "%d", val);
            tempLfo.setPhaseOffset(val);
            break;
        case LFO_RANGE:
            if (!ext) val = trkScn[selTrack][TRKSCN_LFO_RANGE];
            sprintf(buffer, "%d", val + 1);
            tempLfo.setRange(val);
            break;
        case LFO_RESET:
            if (!ext) val = trkScn[selTrack][TRKSCN_LFO_RESET];
            switch(val)
            {
                case LFO_RESET_FREE:
                    sprintf(buffer, "FREE");
                    break;
                case LFO_RESET_ONCE:
                    sprintf(buffer, "ONCE");
                    break;
                case LFO_RESET_PATTERN:
                    sprintf(buffer, "PATTERN");
                    break;
                case LFO_RESET_TRACK:
                    sprintf(buffer, "TRACK");
                    break;
                case LFO_RESET_STEP:
                    sprintf(buffer, "STEP");
                    break;
            }
            tempLfo.setRange(val);
            break;

        case LFO_ARP_MODE:
            printBoolToBuffer(buffer, pat[selPatt].trk[selTrack].arp.lfoMode);
            break;
        case LFO_TO_NOTE:
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].arp.lfoToNote);
            break;
        case LFO_TO_NOTE_INTERVAL:
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].arp.minSemitones);
            break;
        case LFO_TO_VELOCITY:
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].arp.lfoToVelocity);
            break;
        case LFO_TO_LENGTH:
            sprintf(buffer, "%d", pat[selPatt].trk[selTrack].arp.lfoToLength);
            break;
        case NOTE_PROB:
            MASTER_TRACK_DISPLAY_FIX
            printProbToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].noteProb);
            break;
        case LENGTH_PROB:
            MASTER_TRACK_DISPLAY_FIX
            printProbToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].lengProb);
            break;
        case VEL_PROB:
            MASTER_TRACK_DISPLAY_FIX
            printProbToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].velProb);
            break;
        case NOTE_RANGE:
            MASTER_TRACK_DISPLAY_FIX
            printRangeToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].noteProb);
            break;
        case LENGTH_RANGE:
            MASTER_TRACK_DISPLAY_FIX
            printRangeToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].lengProb);
            break;
        case VEL_RANGE:
            MASTER_TRACK_DISPLAY_FIX
            printRangeToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].velProb);
            break;
        case LENGTH:
            MASTER_TRACK_DISPLAY_FIX
            printLengthToBuffer(buffer, pat[selPatt].trk[selTrack].step[selStep].leng);
            break;
        case STEP_ON:
            MASTER_TRACK_DISPLAY_FIX
            printBoolToBuffer(buffer, bitRead(pat[selPatt].trk[selTrack].step[selStep].nChance, STEP_ON_BIT));
            break;
        case SLIDE_ON:
            MASTER_TRACK_DISPLAY_FIX
            printBoolToBuffer(buffer, bitRead(pat[selPatt].trk[selTrack].step[selStep].sChance, STEP_ON_BIT));
            break;
        case ROLL_ON:
            MASTER_TRACK_DISPLAY_FIX
            printBoolToBuffer(buffer, bitRead(pat[selPatt].trk[selTrack].step[selStep].rChance, STEP_ON_BIT));            
            break;  

        case REPEATS_BYPASS:
            MASTER_TRACK_DISPLAY_FIX
            if(!ext) val = pat[selPatt].trk[selTrack].del.bypass;
            printBoolToBuffer(buffer, !val);
            break;              
        case REPEATS_LENGTH:
            MASTER_TRACK_DISPLAY_FIX
            val++;
            if(!ext) val = pat[selPatt].trk[selTrack].del.microSteps;
            printLengthToBuffer(buffer, val);
            break;              
        case REPEATS_LENGTH_OFFSET:
            MASTER_TRACK_DISPLAY_FIX
            val -= 96;
            if(!ext) val = pat[selPatt].trk[selTrack].del.microStepOffset;
            printLengthToBuffer(buffer, val);
            break;              
        case REPEATS_NO_MICROSTEPS:
            MASTER_TRACK_DISPLAY_FIX
            val++;
            if(!ext) val = pat[selPatt].trk[selTrack].del.minMicroSteps;
            printLengthToBuffer(buffer, val);
            break;              
        case REPEATS_NOTE_OFFSET:
            MASTER_TRACK_DISPLAY_FIX
            val -= 60;
            if(!ext) val = pat[selPatt].trk[selTrack].del.noteOffset;
            sprintf(buffer, "%d", val);
            break;              
        case REPEATS_REPEATS:
            MASTER_TRACK_DISPLAY_FIX
            val++;
            if(!ext) val = pat[selPatt].trk[selTrack].del.repeats;
            if(val < 255)
            sprintf(buffer, "%d", val);
            else
            sprintf(buffer, "infinite");
            break;              
        case REPEATS_VEL_OFFSET:
            MASTER_TRACK_DISPLAY_FIX
            val -= 64;
            if(!ext) val = pat[selPatt].trk[selTrack].del.velOffset;
            sprintf(buffer, "%d", val);
            break;  

        case MIDI_TRS_THRU:
            printBoolToBuffer(buffer, midiThru);
            break;   
        case MIDI_PERFORM:
            if(midiPerform == 0) strcpy(buffer, "OFF");
            else
            {
                const uint8_t sel = midiPerform - 1;
                sprintf(buffer, "%s %d", getPortName((MidiPort)(sel / 16)), (sel % 16) + 1);
            }
            break;
        case MIDI_PERFORM_EDIT:
            strcpy(buffer, midiEdit == PERFORM_EDIT_NOTE ? "NOTE" : midiEdit == PERFORM_EDIT_VEL ? "N+VEL" : "OFF"); // N+VEL: NOTE+VEL no cabe en la columna (48 px)
            break;
        case CHORDS_MIDI_CHANNEL:
            if(chordsMidiChannel <= 16) sprintf(buffer, "ANY %d", chordsMidiChannel);
            else
            {
                const uint8_t sel = chordsMidiChannel - 17;
                sprintf(buffer, "%s %d", getPortName((MidiPort)(sel / 16)), (sel % 16) + 1);
            }
            break;
        case CHORDS_LIVE_OFFSET:
            sprintf(buffer, "%d", chordsLiveOffset);
            break;
        case SYNCH_MUTES:
            printBoolToBuffer(buffer, synchMutes);
            break;
        case FOLLOW_ON_TRACK_CHANGE:
            printBoolToBuffer(buffer, followOnTrackChange);
            break;             
        case GLOBAL_PITCH:
            sprintf(buffer, "%.1f", (440.0 * newSampleRate) / 44100);
            {
                // sin decimal si es exacto: 440 en vez de 440.0
                const size_t pitchLen = strlen(buffer);
                if(pitchLen > 2 && strcmp(buffer + pitchLen - 2, ".0") == 0) buffer[pitchLen - 2] = '\0';
            }
            break;   
        case CONTROLLER_LED_BRIGHTNESS:
            sprintf(buffer, "%d", ledBright * 2);
            break;   
        case ACCIDENTALS_DISPLAY:
            switch(accidentalMode)
            {
                case 0:
                    sprintf(buffer, "#");
                    break;
                case 1:
                    sprintf(buffer, "b");
                    break;
                case 2:
                    sprintf(buffer, "2#3b"); // mix
                    break;
                case 3:
                    // sprintf(buffer, "# / b"); // both
                    sprintf(buffer, "3#2b"); // mix2
                    break;
            }
            break;
        case QUANTIZE_RECORD_TO_GRID:
            printBoolToBuffer(buffer, quantizeRecord);
            break;
        case EUCLID_DEFAULT:
            strcpy(buffer, euclDefaultMask ? "Add." : "Destr."); // abreviado: Destructive no cabe en la columna (48 px)
            break;
        case CPU_OVERCLOCK:
            switch(cpuMode)
            {
                case 0:
                    sprintf(buffer, "Safe");
                    break;
                case 1:
                    sprintf(buffer, "Medium");
                    break;
                case 2:
                    sprintf(buffer, "Turbo");
                    break;
            }
            break;
        case UI_THEME:
            sprintf(buffer, "%s", uiThemes[uiTheme].name);
            break;
        case ENABLE_LIMITER:
            printBoolToBuffer(buffer, prj.enableLimiter);
            break;   
        case ENABLE_COMP:
            printBoolToBuffer(buffer, prj.compOn);
            break;
        case LIMITER_GAIN:
            sprintf(buffer, "%d%%", prj.limiterGain);
            break;  
        case COMP_THRESHOLD:
            sprintf(buffer, "%.1fdB", -prj.compThreshold * 0.2f);  
            break;
        case COMP_RATIO:
            sprintf(buffer, "%.1f:1", prj.compRatio * 0.1f);
            break;
        case COMP_ATTACK:
        {
            float atkMs = 0.2f * powf(350.0f, prj.compAtack / 250.0f);
            if(atkMs < 10.0f) sprintf(buffer, "%.2fms", atkMs);
            else              sprintf(buffer, "%.1fms", atkMs);
        }
            break;
        case COMP_DECAY:
        {
            float relMs = 38.0f * powf(36.842f, prj.compDecay / 250.0f);
            if(relMs < 1000.0f) sprintf(buffer, "%.1fms", relMs);
            else                sprintf(buffer, "%.2fs", relMs * 0.001f);
        }
            break;
        case COMP_MIX:
            sprintf(buffer, "%d%%", compMix());
            break;
        case COMP_SC:
            if(compSc() == 0) sprintf(buffer, "OFF");
            else if(compSc() == COMP_SC_SUB) sprintf(buffer, "SUB MIX");
            else sprintf(buffer, "TRACK %d", compSc());
            break;
        case COMP_SC_HP:
            if(compScHp() == 0) strcpy(buffer, "OFF");
            else sprintf(buffer, "%dHz", compScHpTable[compScHp()]);
            break;
        case COMP_MAKEUP: // en AUTO, el valor que ha calculado el mixer
            if(compMakeup() == 0) sprintf(buffer, "AUTO %.1fdB", masterMixer.getCompressorMakeup());
            else sprintf(buffer, "%.1fdB", (compMakeup() - 1) * 0.5f);
            break;

        case DELAY_TO_REVERB:
            if(!ext) val = prj.fxParams[MenuId - REVERB_TIME];
            printPercentToBuffer(buffer, val);
            break;
        case DELAY_TIME:
            if(!ext) val = prj.fxParams[MenuId - REVERB_TIME];
            if(bitRead(prj.fv, 5)) // en tiempo (DELAY_CONTROL_MODE)
            {
                const float ms = delayTimes[val];
                if(ms >= 1000.0f) sprintf(buffer, "%.2fs", ms / 1000.0f);
                else if(ms >= 100.0f) sprintf(buffer, "%.0fms", ms);
                else sprintf(buffer, "%.1fms", ms);
            }
            else sprintf(buffer, "%d STEPS", min(val, delayStepsMax())); // los que suenan: como mucho 2 s
            break;
        case REVERB_TIME:
        case REVERB_PREDELAY:
        case DELAY_FEEDBACK:
            if(!ext) val = prj.fxParams[MenuId - REVERB_TIME];
            printPercentToBuffer(buffer, val);
            break;   
        case REVERB_LP:
        case DELAY_LP:
        case DELAY_HP:
            if(!ext) val = prj.fxParams[MenuId - REVERB_TIME];
            printPercentToBuffer(buffer, val);
            break;   
        case CONNECT_TO_MIDI:
            MASTER_TRACK_DISPLAY_FIX
            if(chan[selTrack].midiChannel == 0)
            {
                strcpy(buffer, "OFF");
            }
            else
            {
                uint8_t channel = ((chan[selTrack].midiChannel - 1) % 16) + 1;
                
                if(chan[selTrack].midiChannel < 17)
                {
                    sprintf(buffer, "%d TRS", channel);
                }
                else if(chan[selTrack].midiChannel < 33)
                {
                    sprintf(buffer, "%d USB Host", channel);
                }
                else if(chan[selTrack].midiChannel < 49)
                {
                    sprintf(buffer, "%d USB Dev.", channel);
                }
                else 
                {
                    sprintf(buffer, "%d Thingy", channel);
                }
            } 
            break;
        case TRACK_SOURCE:
        case TRACK_SOURCE_INDEX:
        {
            MASTER_TRACK_DISPLAY_FIX
            // en gris si la fuente es un track que se procesa después (o el propio, en NOTE/VELOCITY):
            // se puede elegir, pero llega tarde (step anterior) o, en transposición con TRACK, no hace nada
            const uint8_t src = chan[selTrack].trackInput;
            bool late = false;
            switch(src)
            {
                case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                    late = (src - SOURCE_TRACK_1) > selTrack;
                    break;
                case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                    late = (src - SOURCE_NOTE_1) >= selTrack;
                    break;
                case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                    late = (src - SOURCE_VELOCITY_1) >= selTrack;
                    break;
            }
            if(late) tft.setTextColor(DarkGrey);
            printSourceToBuffer(buffer, src, MenuId == TRACK_SOURCE_INDEX);
        }
            break;
        case TRACK_MONITOR:
            MASTER_TRACK_DISPLAY_FIX
            printBoolToBuffer(buffer, chan[selTrack].monitor & 1);
            break;
        case TRACK_MONITOR_MODE:
            MASTER_TRACK_DISPLAY_FIX
            switch(chan[selTrack].monitor >> 1)
            {
                case 0:
                    sprintf(buffer, "INPUT");
                    break;
                case 1:
                    sprintf(buffer, "IN & TRK");
                    break;
                case 2:
                    sprintf(buffer, "TRANSP");
                    break;
            }
            break;

        case SLIDE_TIME:
            MASTER_TRACK_DISPLAY_FIX
            if (!ext) val = trkScn[selTrack][TRKSCN_SLIDE_TIME];
            sprintf(buffer, "%dms", val * 8);
            break;
        case TRACK_GAIN:
            MASTER_TRACK_DISPLAY_FIX
            switch(chan[selTrack].gain)
            {
                case 0: 
                    sprintf(buffer, "0dB");
                    break;
                case 1: 
                    sprintf(buffer, "+2dB");
                    break;
                case 2: 
                    sprintf(buffer, "+4dB");
                    break;
                case 3: 
                    sprintf(buffer, "+6dB");
                    break;
                case 4: 
                    sprintf(buffer, "+8dB");
                    break;
                case 5: 
                    sprintf(buffer, "+10dB");
                    break;
                case 6: 
                    sprintf(buffer, "+12dB");
                    break;
            }
            
            break;
        case FOLLOW_PROJECT_SCALE:
            MASTER_TRACK_DISPLAY_FIX
            switch(chan[selTrack].followProjectScale)
            {
                case NO_SCALE:
                    strcpy(buffer, "OFF");
                    break;
                case MAIN_SCALE:
                    strcpy(buffer, "Scale I");
                    break;
                case AUX_SCALE:
                    strcpy(buffer, "Scale II");
                    break;
                case CHORDS_SCALE:
                    strcpy(buffer, "Chords");
                    break;
                case CHORD_ROOT_SCALE:
                    strcpy(buffer, "Chrds Root");
                    break;
                case CHORD_NO_ROOT_SCALE:
                    strcpy(buffer, "Chrds no Rt");
                    break;
                case CHORD_BASS_SCALE:
                    strcpy(buffer, "Chrds Bass");
                    break;
                
            }
            break;
        case SCENE_NUMBER:
            if(!ext) val = selScene;
            sprintf(buffer, "%d", val + 1);
            break;
        case LINK_TO_SCENE:
        {
            // plock de cambio de escena en el primer step del master track (el que crea linkScene)
            const uint8_t linked = plockValue(LINK_SCENE_PARAM, 0);
            if(linked == USE_STORED_VALUE) strcpy(buffer, "OFF");
            else sprintf(buffer, "%d", linked + 1);
        }
            break;
        case MOD_LANE_NUMBER:
            sprintf(buffer, "%d", selLane + 1);
            break;
        case MOD_LANE_TYPE:
            if(masterSelect == false)
            {
                if(laneFlags[selTrack][selLane].laneMode == THIS_PATTERN_LANE)
                {
                    strcpy(buffer, "Pattern");
                }
                else if(laneFlags[selTrack][selLane].laneMode == HIGH_RES_LANE)
                {
                    strcpy(buffer, "High Res");
                }
                else
                {
                    strcpy(buffer, "Step");
                }
            }
            else strcpy(buffer, "Pattern");
            break;
        case MOD_LANE_PARAM:
        if(masterSelect == false)
        {
            const uint8_t param = laneFlags[selTrack][selLane].param;
            if(param == NO_PARAM)
            {
                strcpy(buffer, "undefined");
            }
            else if(param >= DEV_1_PARAM && param <= DEV_8_PARAM)
            {
                const int id_ = param - DEV_1_PARAM;
                strcpy(buffer, devParamName(selTrack, id_));
            }
            else if(param >= DEV_FX_1_PARAM && param <= DEV_FX_4_PARAM)
            {
                const int id_ = param - DEV_FX_1_PARAM;
                strcpy(buffer, fxParamName(selTrack, id_));
            }
            else
            {
                strcpy(buffer, paramName[param]);
            }
        }
        else
        {
            const uint8_t param = masterLaneFlags[selLane].param;
            if(param == NO_PARAM)
            {
                strcpy(buffer, "undefined");
            }
            else
            {
                strcpy(buffer, paramName[param]);
            }

        }
            break;  
        case MOD_LANE_VAL:
            if(masterSelect == false)
            {
                if(pat[selPatt].trk[selTrack].step[selStep].lanes[selLane] == USE_STORED_VALUE)
                sprintf(buffer, "---");
                else
                printParamToBuffer(buffer, pat[selPatt].trk[selTrack].paramId[selLane],
                        pat[selPatt].trk[selTrack].step[selStep].lanes[selLane]);
            }
            else
            {
                if(pat[seq.actPatt[MASTER_TRACK]].master.step[selStep].lanes[selLane] == USE_STORED_VALUE)
                sprintf(buffer, "---");
                else
                printParamToBuffer(buffer, pat[seq.actPatt[MASTER_TRACK]].master.paramId[selLane],
                        pat[seq.actPatt[MASTER_TRACK]].master.step[selStep].lanes[selLane]);
            }
            break;
        case PATTERN_SELECT_MENU:
        {
            uint8_t trk = (selTrack * (masterSelect == false)) + (MASTER_TRACK * (masterSelect == true));
            if(seq.actPatt[trk] != seq.nextPatt[trk] /* && blink == false */)
            {
                sprintf(buffer, "%d -> %d", seq.actPatt[trk] + 1, seq.nextPatt[trk] + 1);
            }
            else sprintf(buffer, "%d", seq.actPatt[trk] + 1);

        }

            break;
        case PART_SELECT_MENU_NO_EDIT:
        {
            if(prj.actPart != seq.nextPart)
            {
                if(prj.actPart == MAX_PARTS && seq.nextPart == MAX_PARTS)
                    strcpy(buffer, "None");
                else if(prj.actPart == MAX_PARTS)
                    sprintf(buffer, "None->%d", seq.nextPart + 1);
                else if(seq.nextPart == MAX_PARTS)
                    sprintf(buffer, "%d->None", prj.actPart + 1);
                else
                    sprintf(buffer, "%d->%d", prj.actPart + 1, seq.nextPart + 1);
            }
            else
            {
                if(prj.actPart == MAX_PARTS)
                    strcpy(buffer, "None");
                else
                    sprintf(buffer, "%d", prj.actPart + 1);
            }
        }

            break;
            
        case PART_PLAY_MODE:
            switch(part[prj.actPart][PART_PLAY_M])
            {
                case PART_PLAY_LOOP:
                    strcpy(buffer, "Loop");
                    break;
                case PART_PLAY_LOOP_LAST:
                    strcpy(buffer, "Loop Last");
                    break;
                case PART_PLAY_NEXT:
                    strcpy(buffer, "Play Next");
                    break;
                case PART_PLAY_STOP:
                    strcpy(buffer, "Stop");
                    break;
            }
            break;
        case LINK_SCENE_TO_PATTERN:
            {
                const uint8_t linkedScene = plockValue(LINK_SCENE_PARAM, 0);
                if(linkedScene < MAX_SCENES)
                {
                    sprintf(buffer, "%d", linkedScene + 1);
                }
                else
                strcpy(buffer, "OFF");
            }
            break;
        case DEVICE_NAME:
            if(masterSelect == false)
            strcpy(buffer, chan[selTrack].devPresetName);
            break;
        default:
            buffer[0] = '\0'; // String vacío para casos no manejados
            break; 
    };
}

// con hijos siempre abre otro menú, aunque no lo indique su definición
FLASHMEM
MenuLineKind menuLineKind(const MenuItem* item)
{
    if(item->kind == MENU_LINE_PLAIN && item->childCount > 0) return MENU_LINE_OPENS;
    return item->kind;
}

// Ancho del icono sin contar la separación de 3 con el título
FLASHMEM
int16_t menuLineIconWidth(MenuLineKind kind)
{
    switch(kind)
    {
        case MENU_LINE_OPENS:
            return 4;
        case MENU_LINE_RUN:
        case MENU_LINE_ASK:
            return 9;
        default:
            return 0;
    }
}

// Icono de 9 de alto a la altura de Arial_10, tras el cursor de texto, según lo que hace la línea
FLASHMEM
void drawMenuLineIcon(MenuLineKind kind, uint16_t color)
{
    const int16_t x = tft.getCursorX() + 3;
    const int16_t y = tft.getCursorY();
    switch(kind)
    {
        case MENU_LINE_OPENS: // triángulo de 4 x 7: abre otro menú o pantalla
            // centrado en las 9 filas que ocupan los botones
            for(int8_t row = 0; row < 7; row++)
            {
                tft.drawFastHLine(x, y + 1 + row, 4 - abs(row - 3), color);
            }
            break;
        case MENU_LINE_RUN: // botón: aro y punto, actúa directamente
        case MENU_LINE_ASK: // el mismo botón: la confirmación ya la avisa el diálogo
            tft.drawCircle(x + 4, y + 4, 4, color);
            tft.fillCircle(x + 4, y + 4, 2, color);
            break;
        default:
            return;
    }
    tft.setCursor(x + menuLineIconWidth(kind), y);
}

const int16_t MENU_LIST_LEFT = 3;
const int16_t MENU_LIST_VALUE_GAP = 5;
const int16_t MENU_LIST_RIGHT = 157; // mismo margen que a la izquierda

struct MenuListLayout
{
    int16_t left;   // inicio de los títulos
    int16_t column; // inicio de los valores
};

// Triángulo de 5x9 apuntando a derecha o izquierda
FLASHMEM
void drawPlayModeArrowHead(int16_t x, int16_t y, bool right, uint16_t color)
{
    for(int8_t row = 0; row < 9; row++)
    {
        const int16_t indent = abs(row - 4);
        tft.drawFastHLine(right ? x : x + indent, y + row, 5 - indent, color);
    }
}

// Modo de reproducción como icono de 9 de alto (el dado, 12): flecha adelante, atrás o doble, dado para aleatorio,
// y signo de repetición musical detrás para los modos REP. Máximo 22 de ancho.
FLASHMEM
void drawPlayModeIcon(uint8_t mode, int16_t x, int16_t y, uint16_t color)
{
    int16_t w = 0;
    bool repeat = false;
    switch(mode)
    {
        case PLAY_FORWARD_REPEAT:
            repeat = true;
            // fallthrough
        case PLAY_FORWARD:
            tft.fillRect(x, y + 3, 7, 3, color);
            drawPlayModeArrowHead(x + 7, y, true, color);
            w = 12;
            break;
        case PLAY_BACKWARD_REPEAT:
            repeat = true;
            // fallthrough
        case PLAY_BACKWARD:
            drawPlayModeArrowHead(x, y, false, color);
            tft.fillRect(x + 5, y + 3, 7, 3, color);
            w = 12;
            break;
        case PLAY_PENDULUM_REPEAT:
            repeat = true;
            // fallthrough
        case PLAY_PENDULUM:
            drawPlayModeArrowHead(x, y, false, color);
            tft.fillRect(x + 5, y + 3, 5, 3, color);
            drawPlayModeArrowHead(x + 10, y, true, color);
            w = 15;
            break;
        case PLAY_RANDOM_REPEAT:
            repeat = true;
            // fallthrough
        case PLAY_RANDOM:
            // dado de 12x12: sobresale 1 por arriba y 2 por abajo, cabe en la fila de 14
            tft.drawRect(x, y - 1, 12, 12, color);
            tft.fillRect(x + 2, y + 1, 2, 2, color);
            tft.fillRect(x + 5, y + 4, 2, 2, color);
            tft.fillRect(x + 8, y + 7, 2, 2, color);
            w = 12;
            break;
        default:
            return;
    }
    if(repeat)
    {
        const int16_t rx = x + w + 2;
        tft.fillRect(rx, y + 2, 2, 2, color);
        tft.fillRect(rx, y + 5, 2, 2, color);
        tft.fillRect(rx + 3, y, 2, 9, color);
    }
}

// Líneas cuyo valor o contenido se edita directamente desde los botones del grid (ver el switch de
// selMenuController en UI.h). Las que abren otra pantalla ya llevan su propio icono.
FLASHMEM
bool menuLineEditsOnGrid(uint16_t menuId)
{
    switch(menuId)
    {
        case SIZE:
        case CLOCK_DIV:
        case SCENE_NUMBER:
        case PATTERN_SELECT_MENU:
        case PART_SELECT_MENU_NO_EDIT:
        case STEP_ON:
        case SLIDE_ON:
        case ROLL_ON:
        case SHUFFLED_TRACKS:
            return true;
        default:
            return false;
    }
}

const int16_t MENU_GRID_ICON_W = 8;

// Mini grid de 3x3 botones de 2x2
FLASHMEM
void drawMenuGridIcon(int16_t x, int16_t y, uint16_t color)
{
    for(int8_t row = 0; row < 3; row++)
    {
        for(int8_t col = 0; col < 3; col++)
        {
            tft.fillRect(x + col * 3, y + 1 + row * 3, 2, 2, color);
        }
    }
}

// Estilo de lista: bloque título + valor centrado, línea de puntos entre columnas, más aire bajo el
// título y sin barra de scroll si todo cabe. Los menús sin estilo devuelven nullptr.
struct MenuListStyle
{
    const char* widestValue; // el valor más ancho posible, para que el bloque no se mueva al cambiar un valor
    int16_t gap;             // separación entre el título más ancho y la columna de valores
    int16_t top;             // y de la primera línea
    int16_t rightEdge;       // si no es 0, valores alineados a la derecha, terminando aquí; si es 0, en columna
    int16_t left;            // si no es 0, margen izquierdo fijo en lugar de centrar el bloque
};

FLASHMEM
const MenuListStyle* menuListStyle(uint16_t menuId)
{
    static const MenuListStyle projectConfig = {"Min.Harmonic", 6, 47, 0};
    static const MenuListStyle track = {"OFF", 35, 44, 0}; // PLAY MODE va con icono, más estrecho que "OFF"
    // Step tiene 6 filas: desde y=47 no cabría la última
    static const MenuListStyle step = {"64 S 5 uS", 24, 43, 0};
    static const MenuListStyle mixerConfig = {"ON+Rev S.", 5, 43, 157};
    // con "Graphite" el bloque ocupa todo el ancho y empieza en el margen izquierdo
    static const MenuListStyle globalConfig = {"Graphite", 5, 43, 0};
    static const MenuListStyle scene = {"OFF", 5, 47, 157};
    static const MenuListStyle tempoConfig = {"Pattern RST", 8, 47, 157};
    static const MenuListStyle sampleLibrary = {"1024", 13, 44, 157}; // separación para un margen izquierdo de 5
    static const MenuListStyle trackConfig = {"16 USB Dev.", 5, 44, 150, 5}; // a la derecha deja sitio a las flechas de scroll
    static const MenuListStyle repeats = {"64 S 5 uS", 5, 43, 0};
    static const MenuListStyle patternsParts = {"Loop Last", 0, 43, 157}; // con separación 0, margen izquierdo de 5
    // P.LOCK LANE: el nombre del parámetro es largo; margen izquierdo fijo y valores e iconos a la derecha
    static const MenuListStyle plockLane = {"", 5, 43, 157, 5};
    // solo GAIN tiene valor: se lleva a la derecha, con los triángulos; termina en x=149 y deja 10 px de margen
    static const MenuListStyle deviceConfig = {"+12dB", 79, 44, 150};
    switch(menuId)
    {
        case PROJECT_CONFIG:
            return &projectConfig;
        case TRACK_MENU:
            return &track;
        case STEP_MENU:
            return &step;
        case MIXER_CONFIG:
            return &mixerConfig;
        case DEVICE_SETTINGS:
            return &deviceConfig;
        case REPEATS_MENU:
            return &repeats;
        case TRACK_CONFIG_MENU:
            return &trackConfig;
        case SEQUENCER_MENU:
            return &patternsParts;
        case SET_MOD_LANE_VAL:
            return &plockLane;
        case OPTIONS:
            return &globalConfig;
        case SCENE_MENU:
            return &scene;
        case TEMPO_CONFIG_MENU:
            return &tempoConfig;
        case SAMPLE_LIBRARY:
            return &sampleLibrary;
        default:
            return nullptr;
    }
}

const int16_t MOD_FIELD_W = 77; // campos superiores de MOD

// Columna de valores: justo después del título más ancho que tiene valor; las líneas sin valor no cuentan.
// Se calcula una vez al entrar al menú para que no baile.
FLASHMEM
MenuListLayout menuListLayout(MenuItem* list)
{
    static MenuItem* cachedList = nullptr;
    static MenuListLayout cached = {MENU_LIST_LEFT, MENU_LIST_LEFT};
    if(list == cachedList) return cached;

    char value[25];
    int16_t widest = 0;
    for(MenuItem* item = list->firstChild; item != nullptr; item = item->nextSibling)
    {
        printMasterToBuffer(value, item->id);
        if(value[0] == '\0' || strcmp(value, " ") == 0) continue;
        const MenuLineKind kind = menuLineKind(item);
        int16_t w = tft.strPixelLen(item->title);
        if(kind != MENU_LINE_PLAIN) w += 3 + menuLineIconWidth(kind);
        if(menuLineEditsOnGrid(item->id)) w += 3 + MENU_GRID_ICON_W;
        if(w > widest) widest = w;
    }

    const MenuListStyle* style = menuListStyle(list->id);
    if(style != nullptr)
    {
        const int16_t block = widest + style->gap + tft.strPixelLen(style->widestValue);
        cached.left = style->left != 0 ? style->left : max(MENU_LIST_LEFT, (int16_t)((160 - block) / 2));
        cached.column = cached.left + widest + style->gap;
    }
    else
    {
        cached.left = MENU_LIST_LEFT;
        cached.column = MENU_LIST_LEFT + widest + MENU_LIST_VALUE_GAP;
    }
    cachedList = list;
    return cached;
}

// Copia src en mayúsculas, sin pasarse de size (incluido el final de cadena)
FLASHMEM
void copyUpperCase(char* dest, const char* src, size_t size)
{
    size_t i = 0;
    for(; src[i] != '\0' && i < size - 1; i++)
    {
        dest[i] = toupper(src[i]);
    }
    dest[i] = '\0';
}

// Las cabeceras de menú van siempre en mayúsculas; los títulos se guardan como líneas de lista
FLASHMEM
void printMenuHeader(const char* title)
{
    char upper[MAX_TITLE_LENGTH];
    copyUpperCase(upper, title, sizeof(upper));
    tft.print(upper);
}

// Display de matriz de puntos para el tempo: 3 dígitos, punto y 2 dígitos, en una rejilla de 31x7 LEDs.
// Apagados en gris y encendidos en el color de acento del tema.
FLASHMEM
void drawTempoDotMatrix(float bpm)
{
    // Dígitos de 5x7: cada byte es una fila, con el bit 4 a la izquierda
    static const uint8_t DIGITS[10][7] PROGMEM = {
        {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, // 0
        {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
        {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, // 2
        {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, // 3
        {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // 4
        {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // 5
        {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // 6
        {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
        {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // 8
        {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // 9
    };
    const int16_t COLS = 31;
    const int16_t ROWS = 7;
    const int16_t LED = 4;
    const int16_t PITCH = 5;
    const int16_t ORIGIN_X = (160 - (COLS * PITCH - 1)) / 2;
    const int16_t ORIGIN_Y = DISPLAY_OFFSET + 1 + (50 - (ROWS * PITCH - 1)) / 2;
    const int8_t DIGIT_COL[5] = {0, 6, 12, 20, 26};
    const int8_t DOT_COL = 18;
    // LEDs apagados: el gris más oscuro del tema, a un 70 % de brillo
    const uint16_t unlit = ((DarkerGrey >> 1) & 0x7BEF) + ((DarkerGrey >> 3) & 0x18E3) + ((DarkerGrey >> 4) & 0x0861);

    // centésimas redondeadas; lo que no quepa en 3 dígitos enteros se limita
    const int32_t hundredths = constrain((int32_t)(bpm * 100.0f + 0.5f), 0L, 99999L);
    int32_t divisor = 10000;
    int8_t digit[5];
    for(int8_t d = 0; d < 5; d++)
    {
        digit[d] = (hundredths / divisor) % 10;
        divisor /= 10;
    }

    for(int16_t row = 0; row < ROWS; row++)
    {
        // la fila como 31 bits (la columna c es el bit 30 - c): cada dígito pone sus 5 columnas en su sitio,
        // una vez por fila en lugar de buscarlo en cada LED
        uint32_t lit = row == ROWS - 1 ? (uint32_t)1 << (30 - DOT_COL) : 0;
        for(int8_t d = 0; d < 5; d++)
        {
            if(d == 0 && digit[0] == 0) continue; // sin cero a la izquierda
            lit |= (uint32_t)pgm_read_byte(&DIGITS[digit[d]][row]) << (26 - DIGIT_COL[d]);
        }
        for(int16_t col = 0; col < COLS; col++)
        {
            // LED de 4x4 sin las 4 esquinas: los mismos píxeles que fillRoundRect(x, y, 4, 4, 1), con 3 llamadas
            const int16_t x = ORIGIN_X + col * PITCH, y = ORIGIN_Y + row * PITCH;
            const uint16_t color = (lit & ((uint32_t)1 << (30 - col))) ? UiMacroAccent : unlit;
            tft.drawFastHLine(x + 1, y, LED - 2, color);
            tft.fillRect(x, y + 1, LED, LED - 2, color);
            tft.drawFastHLine(x + 1, y + LED - 1, LED - 2, color);
        }
    }
}

// Multímetro para UTILITIES, 36x36, 1 bit por píxel
PROGMEM const uint8_t UTILITIES_METER_ICON[180] = {
    0x00,0x00,0x00,0x00,0x00,0x00,0x7F,0xFF,0xE0,0x00,
    0x00,0xC0,0x00,0x30,0x00,0x00,0x80,0x00,0x10,0x00,
    0x00,0x9F,0xFF,0x90,0x00,0x00,0x90,0x00,0x90,0x00,
    0x00,0x93,0x6C,0x90,0x00,0x00,0x93,0x6C,0x90,0x00,
    0x00,0x93,0x6C,0x90,0x00,0x00,0x93,0x6C,0x90,0x00,
    0x00,0x90,0x00,0x90,0x00,0x00,0x9F,0xFF,0x90,0x00,
    0x00,0x80,0x00,0x10,0x00,0x00,0x80,0x00,0x10,0x00,
    0x00,0x80,0x00,0x10,0x00,0x00,0x80,0xF8,0x10,0x00,
    0x00,0x83,0x06,0x10,0x00,0x00,0x86,0x03,0x10,0x00,
    0x00,0x84,0x05,0x10,0x00,0x00,0x88,0x08,0x90,0x00,
    0x00,0x88,0x10,0x90,0x00,0x00,0x88,0x20,0x90,0x00,
    0x00,0x88,0x00,0x90,0x00,0x00,0x88,0x00,0x90,0x00,
    0x00,0x84,0x01,0x10,0x00,0x00,0x86,0x03,0x10,0x00,
    0x00,0x83,0x06,0x10,0x00,0x00,0x80,0xF8,0x10,0x00,
    0x00,0x80,0x00,0x10,0x00,0x00,0x80,0x00,0x10,0x00,
    0x00,0x88,0x00,0x90,0x00,0x00,0x9C,0x01,0xD0,0x00,
    0x00,0x88,0x00,0x90,0x00,0x00,0xC0,0x00,0x30,0x00,
    0x00,0x7F,0xFF,0xE0,0x00,0x00,0x00,0x00,0x00,0x00
};

// Dibujo de fondo de un menú, en el hueco de la derecha; el texto se pinta encima
// Listas en bloque: mismos márgenes que TRACK, con puntos hasta el borde derecho
const int16_t MENU_BLOCK_LEFT = 5;
const int16_t MENU_BLOCK_RIGHT = 155;

FLASHMEM
bool menuIsBlockList(uint16_t menuId)
{
    return menuId == PROJECT_MENU || menuId == CONFIG_MENU;
}

// Carpeta de 13x11 para el título de PROJECT
FLASHMEM
void drawMenuTitleFolder(int16_t x, int16_t y, uint16_t color)
{
    tft.drawFastHLine(x + 1, y, 5, color);
    tft.drawPixel(x + 6, y + 1, color);
    tft.drawFastHLine(x + 7, y + 2, 5, color);
    tft.drawFastVLine(x, y + 1, 9, color);
    tft.drawFastVLine(x + 12, y + 3, 7, color);
    tft.drawFastHLine(x + 1, y + 4, 11, color);
    tft.drawFastHLine(x + 1, y + 10, 11, color);
}

// Engranaje de 15x15 para el título de CONFIG; cada fila usa los 15 bits altos
FLASHMEM
void drawMenuTitleGear(int16_t x, int16_t y, uint16_t color)
{
    static const uint16_t ROWS[15] PROGMEM = {
        0x0380, 0x0380, 0x3398, 0x3FF8, 0x1FF0, 0x1FF0, 0xFC7E, 0xFC7E,
        0xFC7E, 0x1FF0, 0x1FF0, 0x3FF8, 0x3398, 0x0380, 0x0380
    };
    for(int8_t row = 0; row < 15; row++)
    {
        const uint16_t bits = pgm_read_word(&ROWS[row]);
        for(int8_t col = 0; col < 15; col++)
        {
            if(bits & (0x8000 >> col)) tft.drawPixel(x + col, y + row, color);
        }
    }
}

FLASHMEM
void drawMenuBackgroundIcon(const uint8_t* bitmap, int16_t size, int16_t x, int16_t y, uint16_t color)
{
    const int16_t bytesPerRow = (size + 7) / 8;
    for(int16_t row = 0; row < size; row++)
    {
        if(y + row < 42) continue; // al desplazarse, no pisa el título
        for(int16_t col = 0; col < size; col++)
        {
            const uint8_t bits = pgm_read_byte(&bitmap[row * bytesPerRow + col / 8]);
            if(bits & (0x80 >> (col % 8))) tft.drawPixel(x + col, y + row, color);
        }
    }
}

// ALL TRACKS (segundo toque de TRACK): matriz de LEDs con los 16 tracks (filas) y los 16 steps del banco (columnas).
// LED verde donde empieza una nota (sin la duración) y apagado si no. Un track más corto que el banco se
// repite, como suena en bucle. El cabezal de cada track, en rojo. El track elegido, sobre un gris más claro.
FLASHMEM
void drawAllTracks()
{
    const int16_t x0 = 6, y0 = 38, pitchX = 8, pitchY = 5;
    const uint16_t off = (DarkerGrey >> 1) & 0x7BEF; // DarkerGrey a la mitad de brillo
    // verde y rojo de LED en todos los temas; el de daltónicos usa sus propios colores
    const bool cBlind = strcmp(uiThemes[uiTheme].name, "C. Blind") == 0;
    const uint16_t ledOn = cBlind ? Green : 0x07E0, ledPlay = cBlind ? Red : 0xF800;
    tft.fillRect(0, 20, 160, 16, Black);
    tft.setFont(Arial_11_Bold);
    tft.setTextColor(White);
    tft.setCursor(80, 27, true); // centrado entre la cabecera y la primera franja
    tft.print("ALL TRACKS");

    const int16_t gridW = 15 * pitchX + 3 * 2 + 4;

    uint8_t maxSize = 0;
    for(uint8_t t = 0; t < MAX_TRACKS; t++)
    {
        const uint8_t p = seq.actPatt[t];
        const tukraTrack& trk = pat[p].trk[t];
        // sonando, la longitud con la que suena (SIZE con su modulación, la que usa el secuenciador);
        // parado, el SIZE guardado: tempSize no se calcula hasta el primer play y al encender vale 0
        const int16_t steps = seq.playIng ? min((int16_t)(seq.tempSize[t] + 1), (int16_t)MAX_STEPS) : trk.size + 1;
        if(trk.size > maxSize) maxSize = trk.size;

        const int16_t y = y0 + t * pitchY + (t >> 2) * 2; // 2 px más cada 4 tracks, para contarlos
        // el track elegido, sobre una barra DarkerGrey con las esquinas redondeadas; sus LEDs apagados, en negro
        const bool selRow = t == selTrack && masterSelect == false;
        if(selRow)
        {
            tft.fillRect(x0 - 1, y - 1, gridW + 2, pitchY + 1, DarkerGrey);
            tft.fillRect(x0 - 2, y, gridW + 4, pitchY - 1, DarkerGrey);
        }
        const uint16_t ledOff = selRow ? Black : off;
        for(int16_t k = 0; k < 16; k++)
        {
            const int16_t idx = (selBank * 16 + k) % steps;
            const bool led = stepShow(p, t, idx) != 0;
            const bool play = seq.playIng && seq.pos[t] == idx;
            const int16_t x = x0 + k * pitchX + (k >> 2) * 2;
            // LED redondo de 4x4
            // steps seleccionados o sostenidos del track elegido, en naranja como en la pantalla de steps;
            // sin ninguno seleccionado, el que editan los encoders de step (selStep, el último pulsado)
            const bool sel = selRow && (selectedSteps != 0 ? ((selectedSteps >> idx) & 1ULL) : idx == selStep);
            const uint16_t c = play ? ledPlay : (sel ? Orange : (led ? ledOn : ledOff));
            tft.fillRect(x + 1, y, 2, 4, c);
            tft.fillRect(x, y + 1, 4, 2, c);
        }
    }

    // letras de banco, como en la pantalla de steps
    tft.setFont(Arial_11_Bold);
    for(int i = 0; i < 4; i++)
    {
        if(i == selBank) tft.setTextColor(Orange);
        else if(maxSize >= (i * 16)) tft.setTextColor(LightGrey);
        else tft.setTextColor(UiTrack);
        tft.setCursor(145, (i * 22) + y0 + 3);
        tft.print((char)('A' + i));
    }

    // pop-up con el parámetro que se acaba de editar: centrado sobre la matriz, en la mitad que no tiene
    // el track elegido (abajo si es del 1 al 8, arriba si es del 9 al 16)
    if(messageOn == ALL_TRACKS_MESSAGE)
    {
        const char* name = "";
        switch(allTracksPopParam)
        {
            case EUCLIDEAN:     name = "EUCLIDEAN"; break;
            case ROTATION:      name = "ROTATION"; break;
            case PLAY_MODE:     name = "PLAY MODE"; break;
            case SIZE:          name = "SIZE"; break;
            case CLOCK_DIV:     name = "CLOCK DIV"; break;
            case STEP_ON:       name = "STEP"; break;
            case STEP_CHANCE:   name = "CHANCE"; break;
            case NOTE:          name = "NOTE"; break;
            case NOTE_PROB:     name = "N.RANDOM"; break;
            case NOTE_RANGE:    name = "N.RANGE"; break;
            case LENGTH:        name = "LENGTH"; break;
            case LENGTH_PROB:   name = "L.RANDOM"; break;
            case LENGTH_RANGE:  name = "L.RANGE"; break;
            case VELOCITY:      name = "VELOCITY"; break;
            case VEL_PROB:      name = "V.RANDOM"; break;
            case VEL_RANGE:     name = "V.RANGE"; break;
            case SLIDE_ON:      name = "SLIDE"; break;
            case SLIDE_CHANCE:  name = "SLIDE CHANCE"; break;
            case ROLL_ON:       name = "ROLL"; break;
            case ROLL_CHANCE:   name = "ROLL CHANCE"; break;
            default: break;
        }
        char val[32] = "";
        printMasterToBuffer(val, allTracksPopParam);
        char txt[48];
        snprintf(txt, sizeof(txt), "%s  %s", name, val);
        tft.setFont(Arial_8);
        const int16_t w = min((int16_t)(tft.strPixelLen(txt) + 10), (int16_t)(gridW + 4));
        const int16_t h = 13;
        const int16_t cx = x0 + gridW / 2;
        const bool top = masterSelect == false && selTrack >= 8;
        const int16_t y = top ? y0 + 7 : y0 + 8 * pitchY + 2 * 2 + 9; // filas 2-4 o 10-12, lejos de la elegida
        tft.fillRoundRect(cx - w / 2, y, w, h, 3, Black);
        tft.drawRoundRect(cx - w / 2, y, w, h, 3, DarkGrey);
        tft.setTextColor(White);
        tft.setCursor(cx, y + h / 2, true);
        tft.print(txt);
    }
}

FLASHMEM
void displayMenu(MenuSystem& menu_)
{
    MenuItem* currentMenu = menu_.getCurrentMenu();
    // DEVICE CONFIG: las líneas dependen del device y el FX del track, que pueden cambiar con el menú abierto
    if(currentMenu->id == DEVICE_SETTINGS && !masterSelect) refreshDeviceConfigItems(currentMenu, true);
    uint8_t selectedIndex = menu_.getSelectedIndex();
    
    // Mostrar título del menú actual
    tft.setTextColor(White);
    selPatt = seq.actPatt[selTrack];
    uint8_t items = 5; // número de items mostrados -1
    bool slimVersion = false; // para gráficos + 4 params
    int16_t clusterRow1Offset = 0; // baja la fila superior del cluster (hueco para título o excepciones tipo S&H)
    int16_t clusterRow2Offset = 0; // mueve la fila inferior del cluster
    char buffer[25];
    // caso especial para LFO
    if(currentMenu->id == LFO_MENU)
    {
        MASTER_TRACK_CHECK
        tempLfo.copyFromLfo(lfoSys.getLfo(selTrack));
        slimVersion = true;
        items = 3;
    }
    else if (currentMenu->id == FX_SEND_MENU)
    {
        tft.setFont(Arial_8);
        switch(clusterPage)
        {
            case 0: // Delay
                processVuHolder(0, masterMixer.getBusPeakL(2));
                processVuHolder(1, masterMixer.getBusPeakR(2));
                processVuHolder(2, masterMixer.getChannelPeak(18));
                processVuHolder(3, masterMixer.getChannelPeak(19));
                printHorizontalVu("IN", "OUT", vuHolder[0], vuHolder[1], vuHolder[2], vuHolder[3]);
                break;
            case 1: // Reverb
                processVuHolder(0, masterMixer.getBusPeakL(1));
                processVuHolder(1, masterMixer.getBusPeakR(1));
                processVuHolder(2, masterMixer.getChannelPeak(16));
                processVuHolder(3, masterMixer.getChannelPeak(17));
                printHorizontalVu("IN", "OUT", vuHolder[0], vuHolder[1], vuHolder[2], vuHolder[3]);
                break;
        }
        slimVersion = true;
        tft.setFont(Arial_10);
    }
    else if(currentMenu->id == MOD_MENU)
    {
        MASTER_TRACK_CHECK
        // Mod sube 2 px sobre el resto de pantallas, salvo cabecera y círculos de página
        tft.setOrigin(0, 0);

        tft.fillRoundRect(0, DISPLAY_OFFSET + 26, MOD_FIELD_W, 14, 3, darkBarTrack());
        tft.fillRoundRect(160 - MOD_FIELD_W, DISPLAY_OFFSET + 26, MOD_FIELD_W, 14, 3, darkBarTrack());
        // con selector S&H/CONT debajo, TARGET lleva rectas sus esquinas inferiores (antes del texto, para no pisarlo)
        if(contModAllowed(selTrack, selParam)) tft.fillRect(0, DISPLAY_OFFSET + 37, MOD_FIELD_W, 3, darkBarTrack());
        // el bloque inferior sube para dejar margen a los puntos de página y aprovechar el selector más bajo
        clusterRow2Offset = -4;
        tft.fillRoundRect(0, DISPLAY_OFFSET + 77, 160, 14, 3, darkBarTrack());
        int val = 0;
        const uint8_t source = chan[selTrack].mod.p[selParam].source;
        switch(source)
        {
            case CV_INPUT_1 ...CV_INPUT_6:
                val = cvVal[source - CV_INPUT_1]; // de -63 a +127
                break;
            case MIDI_CC_0  ...MIDI_CC_127:
                val = storeMidiCC[source - MIDI_CC_0]; // de 0 a 127
                break;
            case TRACK_NOTE_1 ...TRACK_NOTE_16:
                val = seq.note[source - TRACK_NOTE_1] - 60;
                break;
            case TRACK_VELOCITY_1 ...TRACK_VELOCITY_16:
                val = seq.velocity[source - TRACK_VELOCITY_1];
                break;
            case TRACK_OUT_1 ...TRACK_OUT_16:
                val = trackOutCv[source - TRACK_OUT_1];
                break;
            case LFO_1 ...LFO_16:
                val = lfo[source - LFO_1];
                break;
            case CONTROLLER_ENC_1 ...CONTROLLER_ENC_4:
                val = macro[source - CONTROLLER_ENC_1];
                break;
            default:
                val = 0;
                break;
        }
        val += 127;
        drawParamBar(0, DISPLAY_OFFSET + 93, 160, 7, val, 254, Green, 1, 3, darkBarTrack()); // fina, a la misma distancia de la barra de encima

    }
    else if(currentMenu->id == MONITOR_MENU)
    {
        MASTER_TRACK_CHECK   // como LFO y MOD: el master no tiene monitor
        clusterRow1Offset = 16; // aquí no hay excepción tipo S&H, bajamos MODE/MONITOR a su hueco

        tft.setFont(Arial_11_Bold);
        tft.setCursor(80, 30, true);
        printMenuHeader(currentMenu->title);
        tft.setFont(Arial_10);
        // Monitor: el título se queda; barras y sus textos suben 2 px
        tft.setOrigin(0, 0);

        if(masterSelect == false)
        {
            tft.fillRoundRect(0, DISPLAY_OFFSET + 42, 75, 14, 3, darkBarTrack());
            tft.fillRoundRect(85, DISPLAY_OFFSET + 42, 75, 14, 3, darkBarTrack());
            tft.fillRoundRect(0, DISPLAY_OFFSET + 81, 160, 14, 3, darkBarTrack());

            const uint8_t source = chan[selTrack].trackInput;
            const bool traspose_ = (chan[selTrack].monitor >> 1) == 2;

            if(traspose_) // bipolar: delta a sumar a la nota del patrón, igual que sequencer.h::transposeDelta()
            {
                int16_t val = 0;
                switch(source)
                {
                    case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                        val = seq.note[source - SOURCE_TRACK_1] - 60;
                        break;
                    case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                        val = seq.lastMidiNote[source - SOURCE_MIDI_1] - 60;
                        break;
                    case SOURCE_LFO_1 ...SOURCE_LFO_16:
                        val = lfo[source - SOURCE_LFO_1];
                        break;
                    case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                        val = seq.note[source - SOURCE_NOTE_1] - 60;
                        break;
                    case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                        val = seq.velocity[source - SOURCE_VELOCITY_1];
                        break;
                    case SOURCE_CV_1 ...SOURCE_CV_6:
                        val = cvVoct[source - SOURCE_CV_1];
                        break;
                    case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                        val = trackOutCv[source - SOURCE_TRACKOUT_1];
                        break;
                    case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                        val = macro[source - SOURCE_CONTROLLER_ENC_1];
                        break;
                    case SOURCE_MIDI_CC_0 ...SOURCE_MIDI_CC_127:
                        val = storeMidiCC[source - SOURCE_MIDI_CC_0];
                        break;
                }
                val += 127;
                drawParamBar(0, DISPLAY_OFFSET + 99, 160, 7, val, 254, Green, 1, 3, darkBarTrack());
            }
            else // unipolar: nota resultante tal y como la usa el monitor, igual que en sequencer.h::microGrid()
            {
                int val = 0;
                switch(source)
                {
                    case SOURCE_TRACK_1 ...SOURCE_TRACK_16:
                        val = seq.note[source - SOURCE_TRACK_1];
                        break;
                    case SOURCE_MIDI_1 ...SOURCE_MIDI_16:
                        val = seq.lastMidiNote[source - SOURCE_MIDI_1];
                        break;
                    case SOURCE_LFO_1 ...SOURCE_LFO_16:
                        val = constrain(lfo[source - SOURCE_LFO_1] + 63, 0, 127);
                        break;
                    case SOURCE_NOTE_1 ...SOURCE_NOTE_16:
                        val = seq.note[source - SOURCE_NOTE_1];
                        break;
                    case SOURCE_VELOCITY_1 ...SOURCE_VELOCITY_16:
                        val = seq.velocity[source - SOURCE_VELOCITY_1];
                        break;
                    case SOURCE_CV_1 ...SOURCE_CV_6:
                        val = constrain(cvVoct[source - SOURCE_CV_1] + 60, 0, 127);
                        break;
                    case SOURCE_TRACKOUT_1 ...SOURCE_TRACKOUT_16:
                        val = constrain(trackOutCv[source - SOURCE_TRACKOUT_1] + 63, 0, 127);
                        break;
                    case SOURCE_CONTROLLER_ENC_1 ...SOURCE_CONTROLLER_ENC_4:
                        val = macro[source - SOURCE_CONTROLLER_ENC_1];
                        break;
                    case SOURCE_MIDI_CC_0 ...SOURCE_MIDI_CC_127:
                        val = storeMidiCC[source - SOURCE_MIDI_CC_0];
                        break;
                }
                drawParamBar(0, DISPLAY_OFFSET + 99, 160, 7, val, 127, Green, 0, 3, darkBarTrack());
            }
        }
    }
    
    else if(currentMenu->id == TEMPO_MENU)
    {
        drawTempoDotMatrix(tempo);
        slimVersion = true;
        tft.setFont(Arial_10);
    }
    else
    {
        tft.setFont(Arial_11_Bold);
        tft.setCursor(80, 30, true);
        if(menuIsBlockList(currentMenu->id))
        {
            // icono y título centrados como un conjunto; el texto centrado en y=30 ocupa de 24 a 34
            const bool project = currentMenu->id == PROJECT_MENU;
            const int16_t iconWidth = project ? 13 : 15;
            const int16_t iconGap = project ? 5 : 7; // el engranaje separado para que no se lea como una letra
            const int16_t titleWidth = tft.strPixelLen(currentMenu->title);
            const int16_t iconX = (160 - (iconWidth + iconGap + titleWidth)) / 2;
            if(project) drawMenuTitleFolder(iconX, 24, LightGrey);
            else drawMenuTitleGear(iconX, 22, LightGrey);
            tft.setCursor(iconX + iconWidth + iconGap + titleWidth / 2, 30, true);
        }

        printMenuHeader(currentMenu->title);
        {
            const MenuListStyle* listStyle = menuListStyle(currentMenu->id);
            tft.setCursor(0, listStyle != nullptr ? listStyle->top : 43, false);
        }
        tft.setFont(Arial_10);
    }

    if(clusterMode == false)
    {
        // menu normal de select y set, tipo lista
        if(currentMenu->id == TRACK_CONFIG_MENU || currentMenu->id == DEVICE_SETTINGS)
        {
            MASTER_TRACK_CHECK
        }

        {
            // Mostrar items: título desde el margen izquierdo, valores en una columna alineada a la izquierda
            const MenuListLayout layout = menuListLayout(currentMenu);
            const bool configList = currentMenu->id == CONFIG_MENU;
            const bool utilitiesList = currentMenu->id == GLOBAL_MENU;
            const bool blockList = menuIsBlockList(currentMenu->id) || utilitiesList;
            const int firstItemToDisplay = constrain(selectedIndex - 2, 0, 255);
            // en PROJECT y CONFIG los iconos van en columna, justo detrás del título más largo
            const bool blockIconColumn = currentMenu->id == PROJECT_MENU || configList;
            int16_t blockIconX = 0;
            if(blockIconColumn || utilitiesList)
            {
                for(MenuItem* item = currentMenu->firstChild; item != nullptr; item = item->nextSibling)
                {
                    char title[32];
                    snprintf(title, sizeof(title), "%s", item->title);
                    const size_t len = strlen(title);
                    if(configList && len > 7 && strcmp(title + len - 7, " CONFIG") == 0) title[len - 7] = '\0';
                    blockIconX = max(blockIconX, (int16_t)(MENU_BLOCK_LEFT + tft.strPixelLen(title) + 3));
                }
            }
            // UTILITIES: triángulos a la derecha con 10 px de margen (el triángulo termina en x=149)
            const int16_t UTILITIES_ICON_RIGHT = 150;
            // multímetro centrado en vertical en los puntos de las tres primeras líneas, las que miden (y = 52, 66 y 80),
            // y en horizontal entre el título más largo y los triángulos.
            // El dibujo visible va de la fila 1 a la 34 del bitmap y ocupa 20 px a partir de la columna 8.
            const int16_t meterY = 49;
            const int16_t meterVisibleW = 20;
            const int16_t meterVisibleX = (blockIconX - 3 + UTILITIES_ICON_RIGHT - menuLineIconWidth(MENU_LINE_OPENS) - meterVisibleW) / 2;
            // filas: una de cada dos en DarkerGrey a un cuarto de luz y la del cursor a media luz;
            // las franjas van con el item, así que al hacer scroll se mueven con él
            const uint16_t rowBandC = (DarkerGrey >> 2) & 0x39E7;
            const uint16_t rowSelC = (DarkerGrey >> 1) & 0x7BEF;
            MenuItem* itemToPrint = currentMenu->childAt(firstItemToDisplay);
            for (int i = firstItemToDisplay; i < currentMenu->childCount && itemToPrint != nullptr; i++, itemToPrint = itemToPrint->nextSibling) {

                uint16_t MenuId = itemToPrint->id;
                if(i == selectedIndex) tft.fillRect(0, tft.getCursorY() - 2, 160, 14, rowSelC);
                else if(i & 1) tft.fillRect(0, tft.getCursorY() - 2, 160, 14, rowBandC);
                // sin efecto ahora (menuItemOff): en gris (la línea seleccionada mantiene su color, para ver el cursor)
                const bool offForMaster = menuItemOff(MenuId);
                uint16_t itemColor = UiMenuText;
                if (i == selectedIndex) {
                    itemColor = UiMenuSelected;
                } else if (offForMaster) {
                    itemColor = DarkGrey;
                } else if (checkPlocks(MenuId)) {
                    itemColor = Cyan;
                }
                tft.setTextColor(itemColor);
                tft.setCursor(blockList ? MENU_BLOCK_LEFT : layout.left, tft.getCursorY());
                // en CONFIG sobra la palabra: el título completo sigue siendo la cabecera de cada submenú
                size_t titleChars = strlen(itemToPrint->title);
                if(configList && titleChars > 7 && strcmp(itemToPrint->title + titleChars - 7, " CONFIG") == 0)
                {
                    titleChars -= 7;
                }
                tft.write((const uint8_t*)itemToPrint->title, titleChars);
                const int16_t titleTextEnd = tft.getCursorX();
                const MenuLineKind lineKind = menuLineKind(itemToPrint);
                // posición fija del icono de la línea; si no la hay, va justo detrás del título
                int16_t lineIconX = -1;
                if(lineKind != MENU_LINE_PLAIN)
                {
                    // TRACK y STEP (valores en columna): sin valor, el icono va donde empiezan los valores
                    if(currentMenu->id == TRACK_MENU || currentMenu->id == STEP_MENU)
                    {
                        lineIconX = layout.column;
                    }
                    // TRACK CONFIG: a la derecha, con el margen que deja sitio a las flechas de scroll
                    // (los triángulos, 3 px más a la izquierda que los botones)
                    else if(currentMenu->id == TRACK_CONFIG_MENU)
                    {
                        lineIconX = menuListStyle(TRACK_CONFIG_MENU)->rightEdge + 1 - menuLineIconWidth(lineKind);
                        if(lineKind == MENU_LINE_OPENS) lineIconX -= 3;
                    }
                    // DEVICE CONFIG: a la derecha, donde termina el valor de GAIN
                    else if(currentMenu->id == DEVICE_SETTINGS) lineIconX = menuListStyle(DEVICE_SETTINGS)->rightEdge - menuLineIconWidth(lineKind);
                    // PATTERNS / PARTS, SAMPLES & FILES y P.LOCK LANE: a la derecha, donde terminan los valores
                    else if(currentMenu->id == SEQUENCER_MENU || currentMenu->id == SAMPLE_LIBRARY || currentMenu->id == SET_MOD_LANE_VAL)
                        lineIconX = menuListStyle(currentMenu->id)->rightEdge + 1 - menuLineIconWidth(lineKind);
                    // TEST & CALIBRATION: igual, en el mismo margen derecho (no tiene estilo de lista propio)
                    else if(currentMenu->id == TEST_AND_CALIBRATION) lineIconX = MENU_LIST_RIGHT + 1 - menuLineIconWidth(lineKind);
                    else if(utilitiesList) lineIconX = UTILITIES_ICON_RIGHT - menuLineIconWidth(lineKind);
                    // PROJECT CONFIG: sin valor (Routing), el triángulo en la misma columna que los que van delante
                    // de un valor (Scale I y II), justo antes de la columna de valores
                    else if(currentMenu->id == PROJECT_CONFIG) lineIconX = layout.column - 3 - menuLineIconWidth(lineKind);
                    else if(blockIconColumn) lineIconX = blockIconX;
                    // el botón (círculo), 2 px más a la izquierda en PROJECT y TRACK CONFIG
                    const bool button = lineKind == MENU_LINE_RUN || lineKind == MENU_LINE_ASK;
                    if(button && (currentMenu->id == PROJECT_MENU || currentMenu->id == TRACK_CONFIG_MENU)) lineIconX -= 2;
                    if(lineIconX >= 0) lineIconX = max(lineIconX, (int16_t)(titleTextEnd + 3));
                }
                // el valor se prepara antes: con valor, el icono va siempre justo delante de él
                // (también en los menús con el icono en columna fija), nunca detrás del título ni del valor
                printMasterToBuffer(buffer, MenuId);
                const bool lineHasValue = buffer[0] != '\0' && strcmp(buffer, " ") != 0;
                if(lineHasValue && !blockList) lineIconX = -1;
                const bool actionOnGridColumn = lineIconX >= 0 && !blockList; // en las listas con valores el icono se pinta tras los puntos
                const bool iconBeforeValue = lineIconX < 0 && lineKind != MENU_LINE_PLAIN && lineHasValue
                    && menuListStyle(currentMenu->id) != nullptr;
                if(lineIconX < 0 && !iconBeforeValue)
                {
                    // PROJECT CONFIG: el triángulo, 2 px más separado del título
                    if(currentMenu->id == PROJECT_CONFIG && lineKind == MENU_LINE_OPENS) tft.setCursor(tft.getCursorX() + 2, tft.getCursorY());
                    drawMenuLineIcon(lineKind, itemColor);
                }
                else if(blockList && !utilitiesList)
                {
                    tft.setCursor(lineIconX - 3, tft.getCursorY()); // drawMenuLineIcon deja 3 de aire antes del icono
                    drawMenuLineIcon(lineKind, itemColor);
                }
                // UTILITIES: el triángulo va al final de la línea
                if(blockList && utilitiesList && lineIconX >= 0)
                {
                    tft.setCursor(lineIconX - 3, tft.getCursorY()); // drawMenuLineIcon deja 3 de aire antes del icono
                    drawMenuLineIcon(lineKind, itemColor);
                }

                tft.setTextColor(offForMaster ? DarkGrey : Green);
                // en UI Theme, la opcion con negrita se escribe en negrita
                const bool boldValue = MenuId == UI_THEME && uiBold;
                if(boldValue) tft.setFont(Arial_10_Bold);
                // el valor nunca pisa el título, aunque esta línea no contara al calcular la columna
                const int16_t titleEnd = tft.getCursorX();
                const MenuListStyle* itemStyle = menuListStyle(currentMenu->id);
                int16_t valueX = max(layout.column, (int16_t)(titleEnd + MENU_LIST_VALUE_GAP));
                // sin espacios finales: algunos valores los traen y no terminarían alineados
                for(int8_t last = strlen(buffer) - 1; last > 0 && buffer[last] == ' '; last--) buffer[last] = '\0';
                if(itemStyle != nullptr && itemStyle->rightEdge != 0)
                {
                    valueX = max((int16_t)(titleEnd + MENU_LIST_VALUE_GAP), (int16_t)(itemStyle->rightEdge - tft.strPixelLen(buffer)));
                }
                // un texto que no cabe se desplaza a la izquierda lo justo, sin llegar a pisar el título
                if(MenuId != PLAY_MODE || masterSelect == true)
                {
                    const int16_t overflow = valueX + tft.strPixelLen(buffer) - MENU_LIST_RIGHT;
                    if(overflow > 0) valueX = max((int16_t)(titleEnd + MENU_LIST_VALUE_GAP), (int16_t)(valueX - overflow));
                }
                // con el icono en su sitio fijo (Name en TRACK CONFIG), el valor termina justo antes del icono
                const bool valueBeforeIcon = actionOnGridColumn && buffer[0] != '\0' && strcmp(buffer, " ") != 0;
                if(valueBeforeIcon)
                {
                    const int16_t valueRight = lineIconX - 4;
                    const int16_t room = valueRight - (titleEnd + MENU_LIST_VALUE_GAP);
                    // si no cabe, se corta con ".." en lugar de pisar el icono
                    if(tft.strPixelLen(buffer) > room)
                    {
                        const int16_t dotsW = tft.strPixelLen("..");
                        size_t len = strlen(buffer);
                        while(len > 0 && tft.strPixelLen(buffer) + dotsW > room) buffer[--len] = '\0';
                        strcat(buffer, "..");
                    }
                    valueX = valueRight - tft.strPixelLen(buffer);
                }
                // icono delante del valor: que quepa entre el título y el valor (3 de aire a cada lado)
                if(iconBeforeValue) valueX = max(valueX, (int16_t)(titleEnd + 3 + menuLineIconWidth(lineKind) + 3 + 3));
                // el icono de grid va justo antes del valor, y los puntos terminan en él
                const bool onGrid = menuLineEditsOnGrid(MenuId);
                // con valor, el icono va siempre al final de los puntos, justo antes del valor;
                // sin valor no hay a qué pegarse y va detrás del título
                const bool gridAfterTitle = onGrid && buffer[0] == '\0';
                const bool noValue = buffer[0] == '\0' || strcmp(buffer, " ") == 0;
                // TEMPO CONFIG: el icono de grid a la derecha, donde terminan los valores
                const bool gridAtRight = onGrid && currentMenu->id == TEMPO_CONFIG_MENU;
                int16_t gridIconX = gridAfterTitle ? titleEnd + 3 : valueX - 3 - MENU_GRID_ICON_W;
                if(gridAtRight) gridIconX = noValue ? itemStyle->rightEdge + 1 - MENU_GRID_ICON_W : valueX - 3 - MENU_GRID_ICON_W;
                const int16_t actionX = lineIconX;
                // icono delante del valor (y delante del de grid, si lo hay)
                const int16_t iconBeforeValueX = !iconBeforeValue ? -1
                    : ((onGrid && !gridAfterTitle) ? gridIconX : valueX) - 3 - menuLineIconWidth(lineKind);
                if(onGrid) drawMenuGridIcon(gridIconX, tft.getCursorY(), i == selectedIndex ? itemColor : DarkGrey);
                if(iconBeforeValue)
                {
                    tft.setCursor(iconBeforeValueX - 3, tft.getCursorY()); // drawMenuLineIcon deja 3 de aire antes del icono
                    drawMenuLineIcon(lineKind, itemColor);
                }
                if(actionOnGridColumn)
                {
                    tft.setCursor(actionX - 3, tft.getCursorY()); // drawMenuLineIcon deja 3 de aire antes del icono
                    drawMenuLineIcon(lineKind, itemColor);
                }
                if(MenuId == PLAY_MODE && masterSelect == false)
                {
                    drawPlayModeIcon(pat[selPatt].trk[selTrack].playMode, valueX, tft.getCursorY(), checkPlocks(MenuId) ? Cyan : Green);
                }
                else
                {
                    tft.setCursor(valueX, tft.getCursorY());
                    tft.print(buffer);
                    if(boldValue) tft.setFont(Arial_10);
                }

                tft.println();
                if (i == firstItemToDisplay + items) break;
            }
            // el multímetro de UTILITIES, sobre las franjas
            if(utilitiesList) drawMenuBackgroundIcon(UTILITIES_METER_ICON, 36, meterVisibleX - 8, meterY, DarkerGrey);

            drawScrollArrows(firstItemToDisplay > 0, firstItemToDisplay + items + 1 < currentMenu->childCount);
            
            if (currentMenu->id == SCENE_MENU) printCirclePage(1, 1);
        }
    }
    else
    {
        int16_t x;
        int16_t y;
        const int16_t w = 75; // 80;
        // FX, LFO y TEMPO: barras finas y filas más juntas, como en los devices
        const bool thinBars = currentMenu->id == FX_SEND_MENU || currentMenu->id == LFO_MENU || currentMenu->id == TEMPO_MENU;
        const int16_t h = (slimVersion == true) ? (thinBars ? 26 : 29) : 55;
        int start = 0;
        tft.setFont(PARAM_FONT);
        uint8_t clusterPageToPrint = 5;
        // menu con 1 parámetro por encoder:
        for(int i = 0; i < 4; i++)
        {
            if(selCluster.menuId[clusterPage][i] == DUMB_MENU) break;
            
            for(int m = start; m < currentMenu->childCount; m++)
            {
                MenuItem* clusterItem = currentMenu->childAt(m);
                if(clusterItem->id == selCluster.menuId[clusterPage][i])
                {
                    // los items del cluster deben estar en orden de mainMenuId porque 
                    if(i % 2 == 0) // barras izquierdas (0, 2)
                        x = 0;
                    else // barras derechas (1, 3)  
                        x = 160 - w;

                    y = DISPLAY_OFFSET + 17 + (36 * slimVersion) + (i < 2 ? clusterRow1Offset : clusterRow2Offset) + (i / 2 * h);
                    
                    if(selMenu != selCluster.menuId[clusterPage][i])
                    {
                        if(!checkPlocks(selCluster.menuId[clusterPage][i]))
                        tft.setTextColor(White);
                    }
                    else
                    {
                        clusterPageToPrint = i;
         
                        tft.setTextColor(Orange);

                    }
                    // los campos superiores de MOD son más anchos: su texto se centra en ellos
                    const int16_t textX = (currentMenu->id == MOD_MENU && i < 2) ? (i == 0 ? MOD_FIELD_W / 2 : 160 - MOD_FIELD_W + MOD_FIELD_W / 2) : x + 37;
                    tft.setCursor(textX, y + (7 * slimVersion), true);
                    if(clusterItem->id == REVERB_PREDELAY && reverbType == REVERB_PLATE) tft.print("HIGH CUT");
                    else if(clusterItem->id == REVERB_PREDELAY && reverbType == REVERB_FDN) tft.print("ROOM");
                    else tft.print(clusterItem->title);

                    if(slimVersion == true)
                    drawBarFromMenu(selCluster.menuId[clusterPage][i], x, y + 14, thinBars);
                    else // slim off -> mod matrix
                    {
                        tft.setCursor(textX, y + 16, true);

                        if(i == 0 && editContOpt == true)
                        tft.setTextColor(White);
                        else
                        tft.setTextColor(Green);

                        printMasterToBuffer(buffer, selCluster.menuId[clusterPage][i]);
                        tft.print(buffer);
                    }
                    break;
                }
            }
        }

        if(currentMenu->id == LFO_MENU)
        {
            if(clusterPage == 0)
            {
                printMasterToBuffer(buffer, LFO_PHASE);
                printMasterToBuffer(buffer, LFO_RANGE);
            }
            else if(clusterPage == 1)
            {
                printMasterToBuffer(buffer, LFO_RANGE); // debe ir antes de FREQUENCY
                printMasterToBuffer(buffer, LFO_FREQUENCY);
                printMasterToBuffer(buffer, LFO_WAVEFORM);
                printMasterToBuffer(buffer, LFO_AMPLITUDE);
                printMasterToBuffer(buffer, LFO_OFFSET);
            }
            else // page == 2...ARP
            {
                printMasterToBuffer(buffer, LFO_PHASE);
                printMasterToBuffer(buffer, LFO_RANGE); // debe ir antes de FREQUENCY
                printMasterToBuffer(buffer, LFO_FREQUENCY);
                printMasterToBuffer(buffer, LFO_WAVEFORM);
                printMasterToBuffer(buffer, LFO_AMPLITUDE);
                printMasterToBuffer(buffer, LFO_OFFSET);
            }
            printLfo();

            printCirclePage(clusterPage, selCluster.pages);

        }
        else if(currentMenu->id == MOD_MENU)
        {
            if(contModAllowed(selTrack, selParam))
            {
                // más pequeño que TARGET, del que depende
                tft.setFont(MOD_SMALL_FONT);
                tft.setCursor(38, DISPLAY_OFFSET + 48, true);
                tft.fillRoundRect(0, DISPLAY_OFFSET + 42, MOD_FIELD_W, 12, 3, darkBarTrack());
                tft.fillRect(0, DISPLAY_OFFSET + 42, MOD_FIELD_W, 3, darkBarTrack()); // esquinas superiores rectas, junto a TARGET

                if(selMenu == MOD_PARAM && editContOpt == true)
                tft.setTextColor(Green);
                else
                tft.setTextColor(White);

                if(bitRead(chan[selTrack].mod.contModControl, selParam - DEV_1_PARAM) == true)
                {
                    tft.print("CONT");
                }
                else
                {
                    tft.print("S&H");
                }
                tft.setFont(PARAM_FONT);
            }
            // }
            tft.setOrigin(0, 2);
            printCirclePage(0, 1);
            tft.setOrigin(0, 0);

        }
        else if (currentMenu->id == FX_SEND_MENU)
        {
            uint8_t scp = selCluster.pages + 1; // páginas totales (delay + reverb = 2)
            uint8_t cp = clusterPage + 1;       // página actual (1-indexed)
            // Ajustar si solo hay un send activo
            if(!fxInternal(BUS_AUX1) || !fxInternal(BUS_AUX2)) scp--;
            if(!fxInternal(BUS_AUX2)) cp--;
            if(cp > scp) cp = scp;
            printCirclePage(cp, scp);
        }

        if(popUpTimer < devicePopUp && clusterPageToPrint < 5)
        {
            tft.setTextColor(Green, Black);
            tft.setFont(Arial_9);
            tft.setCursor(80, DISPLAY_OFFSET + 10, true);
            printMasterToBuffer(buffer, selCluster.menuId[clusterPage][clusterPageToPrint]);
            tft.print(buffer);
            
            tft.setFont(PARAM_FONT);
        }
    }

    tft.setOrigin(0, 2); // algunas páginas suben 2 px: se deja como en el resto
}

// iconos de la ficha de SELECT DEVICE: una fila por uint16_t, el bit más alto es el píxel de la izquierda
PROGMEM static const uint16_t ICON_POLY[7]   = {0x000, 0x7F0, 0x000, 0x7F0, 0x000, 0x7F0, 0x000};          // 7 x 7: tres rayas
PROGMEM static const uint16_t ICON_STEREO[7] = {0x1DC, 0x222, 0x451, 0x451, 0x451, 0x222, 0x1DC};          // 11 x 7: dos aros

FLASHMEM
static void drawSmallIcon(int16_t x, int16_t y, const uint16_t* rows, uint8_t w, uint16_t color)
{
    for(uint8_t j = 0; j < 7; j++)
        for(uint8_t i = 0; i < w; i++)
            if(rows[j] & (1 << (10 - i))) tft.drawPixel(x + i, y + j, color);
}

// SELECT DEVICE y SELECT FX: la ficha del device (o FX) seleccionado a la izquierda (categoría, si es polifónico o estéreo,
// y su RAM y CPU estimados) y la lista a la derecha. Un corchete amarillo abarca la ficha y una marca apunta
// al seleccionado, que va sobre la franja gris de los menús y en la fila del centro salvo al principio y al final.
RELATED_TO(DEVICE_ADD)
FLASHMEM
void printSelectDevice(bool fx)
{
    // en flash: un array de punteros const sin PROGMEM se copia a RAM1. "" = sin segunda línea
    PROGMEM static const char catLines[11][2][9] = {
        {"CV", ""}, {"DRUM", "VOICES"}, {"SYNTH", "VOICES"}, {"PHYSICAL", "MODELING"},
        {"SAMPLE", "PLAYERS"}, {"OSCILLA-", "TORS"}, {"MIDI", ""}, {"USER", ""},
        {"COLOR", ""}, {"DYNAMICS", ""}, {"SPACE", ""}};
    // lo único que cambia entre las dos: la lista, sus nombres, su ficha y el que tiene el track
    auto itemId = [fx](int16_t i) -> uint8_t { return fx ? devFxList[i] : deviceList[i]; };
    auto meta = [fx](uint8_t id) { return fx ? fxMeta(id) : deviceMeta(id); };
    const uint8_t current = fx ? chan[selTrack].devFx : chan[selTrack].device;

    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    if(fx) tft.setCursor((160 - tft.strPixelLen("SELECT FX")) / 2, 21);
    else tft.setCursor(22, 21);
    tft.print(fx ? "SELECT FX" : "SELECT DEVICE");

    const int16_t count = fx ? MAX_DEV_FX : MAX_DEVICES; // filas de la lista (No Device / No FX incluido)
    const int16_t rowH = 14;                // line_space de Arial_10
    const int16_t top = 39;
    const int16_t catGap = 4;               // espacio extra entre categorías: la raya va en medio
    uiSelect = constrain(uiSelect, 0, count - 1);
    // altura de la fila 'sel' si la lista empieza en 'first' (cada cambio de categoría suma catGap)
    auto rowY = [&](int16_t first, int16_t sel) {
        int16_t y = top;
        for(int16_t i = first + 1; i <= sel; i++)
            y += rowH + (meta(itemId(i)).cat != meta(itemId(i - 1)).cat ? catGap : 0);
        return y;
    };
    int16_t off = constrain(uiSelect - 3, 0, count - 6);
    while(off < uiSelect && rowY(off, uiSelect) > 112) off++; // el seleccionado siempre entero en pantalla
    const int16_t selY = rowY(off, uiSelect);

    const int16_t bx = 76;      // corchete
    const int16_t lx = bx + 7;  // lista
    tft.setFont(Arial_10);
    int16_t y = top;
    int16_t lastWhole = off;    // última fila que se ve entera, para la flecha de abajo
    for(int16_t i = off; i < count && y < 128; i++) // la última fila puede quedar cortada por abajo, como antes
    {
        if(i > off)
        {
            y += rowH;
            // raya entre categorías, centrada en el hueco (sin llegar a las flechas de scroll)
            if(meta(itemId(i)).cat != meta(itemId(i - 1)).cat)
            {
                y += catGap;
                tft.drawFastHLine(lx, y - 4, 66, DarkerGrey);
            }
        }
        if(y + 11 <= 126) lastWhole = i;

        // el seleccionado, sobre la franja de la fila del cursor de los menús
        if(i == uiSelect) tft.fillRect(bx + 4, y - 2, 160 - (bx + 4), 14, (DarkerGrey >> 1) & 0x7BEF);
        if(i == uiSelect)                               tft.setTextColor(Orange);
        else if(current == itemId(i))                   tft.setTextColor(Green);
        else                                            tft.setTextColor(White);
        tft.setCursor(lx, y);
        tft.print(fx ? devFxNameLowercase[itemId(i)] : deviceNameLowercase[itemId(i)]);
    }
    drawScrollArrows(off > 0, lastWhole < count - 1);

    // corchete abierto hacia la ficha, con 1 px libre abajo, y la marca que apunta a la fila seleccionada
    tft.drawFastVLine(bx, 38, 87, UiHighlight);
    tft.drawFastHLine(bx - 3, 38, 3, UiHighlight);
    tft.drawFastHLine(bx - 3, 124, 3, UiHighlight);
    tft.drawFastHLine(bx + 1, selY + 4, 2, UiHighlight);

    // ficha
    const int16_t px = 5;
    const DeviceMeta m = meta(itemId(uiSelect));
    if(m.cat == CAT_NONE) return; // No Device / No FX: la ficha queda vacía

    // la categoría, arriba del todo: 2 px por debajo del borde del corchete
    tft.setFont(Arial_9_Bold);
    tft.setTextColor(UiHighlight);
    for(uint8_t j = 0; j < 2 && catLines[m.cat][j][0]; j++)
    {
        tft.setCursor(px, 41 + j * 13);
        tft.print(catLines[m.cat][j]);
    }

    // POLY y STEREO: fichas con marco apiladas desde abajo, con su icono a la derecha
    tft.setFont(Arial_8);
    const bool poly = m.caps & IS_CHORDS;
    const bool st = m.caps & IS_STEREO;
    // MONO TO STEREO (FX que abre un device mono) en dos líneas: 10 px más alta, crece hacia arriba
    const bool widen = st && (m.caps & MONO_TO_STEREO);
    int16_t cy = 91 - 13 * ((poly && st) ? 1 : 0) - (widen ? 10 : 0);
    for(uint8_t c = 0; c < 2; c++)
    {
        if(c == 0 ? !poly : !st) continue;
        const bool two = c == 1 && widen;
        const char* chip = c == 0 ? "POLY" : (two ? "MONO TO" : "STEREO");
        const int16_t w = max(tft.strPixelLen(chip), two ? tft.strPixelLen("STEREO") : (int16_t)0) + 6;
        const int16_t h = two ? 22 : 12;
        tft.drawFastHLine(px + 1, cy, w - 2, LightGrey);
        tft.drawFastHLine(px + 1, cy + h - 1, w - 2, LightGrey);
        tft.drawFastVLine(px, cy + 1, h - 2, LightGrey);
        tft.drawFastVLine(px + w - 1, cy + 1, h - 2, LightGrey);
        tft.setTextColor(White);
        tft.setCursor(px + 3, cy + 2);
        tft.print(chip);
        if(two)
        {
            tft.setCursor(px + 3, cy + 12);
            tft.print("STEREO");
        }
        // el icono, centrado en la altura de la ficha
        if(c == 0) drawSmallIcon(px + w + 4, cy + 2, ICON_POLY, 7, LightGrey);
        else drawSmallIcon(px + w + 4, cy + (h - 7) / 2, ICON_STEREO, 11, LightGrey);
        cy += h + 1;
    }

    // RAM y CPU: la etiqueta encima de una barra de 3 segmentos; nivel 0-3 = segmentos claros desde la izquierda
    // (medido, ver deviceMeta). Sin dato (META VOICE / META FX), ni etiqueta ni barra
    const char* const labels[2] = {"RAM", "CPU"};
    const uint8_t levels[2] = {m.ram, m.cpu};
    for(uint8_t r = 0; r < 2; r++)
    {
        if(levels[r] == META_NO_DATA) continue;
        const int16_t x = px + r * 36;
        tft.setTextColor(LightGrey);
        tft.setCursor(x, 105);
        tft.print(labels[r]);
        for(uint8_t i = 0; i < 3; i++)
            tft.fillRect(x + i * 7, 116, 6, 4, i < levels[r] ? UiLight : DarkerGrey);
    }
}

// Forma de un tramo: mezcla la salida exponencial y la lineal, como hace LIN / EXP en el device.
// u va de 0 a 1; expAmount, de 0 (recta) a 1 (exponencial)
FLASHMEM
float envelopeShape(float u, float expAmount)
{
    const float K = 3.0f; // equivale a TF = 0.95 de AudioEffectExpEnvelope
    const float curve = (1.0f - expf(-K * u)) / (1.0f - expf(-K));
    return expAmount * curve + (1.0f - expAmount) * u;
}

// altura de la curva en cada columna: solo se recalcula cuando cambia la envolvente
static int8_t envelopeCurveY[160];

FLASHMEM
void calcEnvelopeSegment(int16_t x0, int16_t x1, int16_t y0, int16_t y1, float expAmount)
{
    envelopeCurveY[x0] = y0;
    for(int16_t x = x0 + 1; x <= x1; x++)
    {
        const float u = (float)(x - x0) / (float)(x1 - x0);
        envelopeCurveY[x] = y0 + lroundf((y1 - y0) * envelopeShape(u, expAmount));
    }
}

FLASHMEM
void drawEnvelopeSegment(int16_t x0, int16_t x1, uint16_t color)
{
    for(int16_t x = x0 + 1; x <= x1; x++)
    {
        tft.drawLine(x - 1, envelopeCurveY[x - 1], x, envelopeCurveY[x], color);
    }
}

// Guía vertical de puntos desde un nodo hasta la base
FLASHMEM
void drawEnvelopeGuide(int16_t x, int16_t y, int16_t base)
{
    for(int16_t v = y + 3; v < base; v += 3) tft.drawPixel(x, v, DarkGrey);
}

FLASHMEM
void drawEnvelopeNode(int16_t x, int16_t y, uint16_t color)
{
    tft.fillRect(x - 1, y - 1, 3, 3, color);
}

// Línea fina con nodos y guías; el tramo en edición va en Orange, como el nombre del parámetro. Los anchos siguen la raíz del tiempo,
// con un mínimo por tramo, para que siempre se vea la forma completa y se pueda editar cada parte.
FLASHMEM
void printEnvelope(uint8_t attack, uint8_t decay, uint8_t sustain, uint8_t release, uint8_t envDelay, uint8_t expoLinear)
{
    const int16_t TOP = 21;
    const int16_t BASE = 64;
    const int16_t LEFT = 3;
    const int16_t RIGHT = 156;
    const int16_t SUSTAIN_W = 28;
    const int16_t MIN_W = 6;

    const int16_t section = selParam - DEV_1_PARAM;
    const bool editAttack = section == Envelope::param_::attack;
    const bool editDecay = section == Envelope::param_::decay;
    const bool editSustain = section == Envelope::param_::sustain;
    const bool editRelease = section == Envelope::param_::release;
    const bool editDelay = section == Envelope::param_::envDelay;

    const bool hasDelay = envDelay > 0;

    // la forma solo cambia con los parámetros: no se recalcula en cada fotograma
    static int16_t delayX, attackX, decayX, sustainX, sustainY;
    static bool cached = false;
    static uint8_t cachedParams[6];
    const uint8_t params[6] = {attack, decay, sustain, release, envDelay, expoLinear};
    if(!cached || memcmp(params, cachedParams, sizeof(params)) != 0)
    {
        const float delayPart = hasDelay ? sqrtf(decayTable[envDelay]) : 0.0f;
        const float attackPart = sqrtf(decayTable[attack]);
        const float decayPart = sqrtf(decayTable[decay]);
        const float releasePart = sqrtf(decayTable[release]);
        const float free = RIGHT - LEFT - SUSTAIN_W - MIN_W * (hasDelay ? 4 : 3);
        const float scale = free / (delayPart + attackPart + decayPart + releasePart);

        delayX = LEFT + (hasDelay ? MIN_W + lroundf(delayPart * scale) : 0);
        attackX = delayX + MIN_W + lroundf(attackPart * scale);
        decayX = attackX + MIN_W + lroundf(decayPart * scale);
        sustainX = decayX + SUSTAIN_W;
        sustainY = BASE - lroundf((float)(BASE - TOP) * sustain / 127.0f);

        const float expAmount = expoLinear / 127.0f;
        calcEnvelopeSegment(delayX, attackX, BASE, TOP, expAmount);
        calcEnvelopeSegment(attackX, decayX, TOP, sustainY, expAmount);
        calcEnvelopeSegment(sustainX, RIGHT, sustainY, BASE, expAmount);

        memcpy(cachedParams, params, sizeof(params));
        cached = true;
    }

    tft.drawFastHLine(LEFT - 1, BASE, RIGHT - LEFT + 2, DarkGrey);
    drawEnvelopeGuide(attackX, TOP, BASE);
    drawEnvelopeGuide(decayX, sustainY, BASE);
    drawEnvelopeGuide(sustainX, sustainY, BASE);

    if(hasDelay) tft.drawFastHLine(LEFT, BASE, delayX - LEFT + 1, editDelay ? Orange : Cyan);
    drawEnvelopeSegment(delayX, attackX, editAttack ? Orange : Cyan);
    drawEnvelopeSegment(attackX, decayX, editDecay ? Orange : Cyan);
    tft.drawFastHLine(decayX, sustainY, SUSTAIN_W + 1, editSustain ? Orange : Cyan);
    drawEnvelopeSegment(sustainX, RIGHT, editRelease ? Orange : Cyan);

    drawEnvelopeNode(LEFT, BASE, (editDelay || (editAttack && !hasDelay)) ? Orange : Cyan);
    if(hasDelay) drawEnvelopeNode(delayX, BASE, (editDelay || editAttack) ? Orange : Cyan);
    drawEnvelopeNode(attackX, TOP, (editAttack || editDecay) ? Orange : Cyan);
    drawEnvelopeNode(decayX, sustainY, (editDecay || editSustain) ? Orange : Cyan);
    drawEnvelopeNode(sustainX, sustainY, (editSustain || editRelease) ? Orange : Cyan);
    drawEnvelopeNode(RIGHT, BASE, editRelease ? Orange : Cyan);
}

FLASHMEM
void printSlicer()
{
    // marco del osciloscopio y línea central
    tft.drawRect(0, DISPLAY_OFFSET + 1, 160, 50, DarkGrey);
    const uint8_t lines = chan[selTrack].scn[selScene].deviceParams[loopPlayer::param_::setMaxSlices] + 1;
    for(int i = 1; i < lines; i++)
    {
        tft.drawFastVLine((160 * i) / lines, DISPLAY_OFFSET + 1, 49, DarkGrey);
    }

    loopPlayer* sampler = static_cast<loopPlayer*>(waves[selTrack]);

    const uint8_t poolSlot = liveValue(selTrack, 0);
    const int8_t* p = sampler->myPool.getPreview(poolSlot);
    if (p) {
        const int base = DISPLAY_OFFSET + 25;
        if (sampler->myPool.isPreviewLong(poolSlot)) {
            for (int i = 0; i < PREVIEW_W; i++) {
                int mn = p[i*2], mx = p[i*2+1];
                tft.drawFastVLine(i, base + mn, (mx - mn) + 1, Orange);
            }
        } else {
            int y = p[0];
            for (int i = 1; i < PREVIEW_W; i++) {
                int y2 = p[i*2];
                tft.drawLine(i, base + y, i + 1, base + y2, Orange);
                y = y2;
            }
        }
    }

    // playback head
    int x3 = sampler->getPosition() + 1;
    tft.drawLine(x3, DISPLAY_OFFSET + 2, x3, DISPLAY_OFFSET + 49, Green);

}

FLASHMEM
void printSample()
{
    // marco del osciloscopio y línea central
    tft.drawRect(0, DISPLAY_OFFSET + 1, 160, 50, DarkGrey);

    
    // loop pos:
    int x = liveValue(selTrack, samplePlayerMelodic::param_::setLoopStart);
    // crossfade:
    int c = liveValue(selTrack, samplePlayerMelodic::param_::setCrossfade);
    // loop size:
    int x2 = liveValue(selTrack, samplePlayerMelodic::param_::setLoopEnd);
    x2 = constrain(x2 + x, x + 1, 127);

    if(x2 < x) {x2 = x;}
    c = constrain(c, 0, x2 - x);
    x = x * 158 / 127 + 1;
    x2 = x2 * 158 / 127 + 1;
    c = c * 158 / 254;
    
    tft.fillRect(x , DISPLAY_OFFSET + 1, c + 1, 48, DarkGrey);
    tft.fillRect(x2 - c, DISPLAY_OFFSET + 1, c, 48, DarkGrey);
    tft.drawFastVLine(x, DISPLAY_OFFSET + 1, 48, LightGrey);
    tft.drawFastVLine(x2, DISPLAY_OFFSET + 1, 48, LightGrey);
    
    samplePlayerMelodic* sampler = static_cast<samplePlayerMelodic*>(waves[selTrack]);
    if(sampler)
    {
        const uint8_t poolSlot = liveValue(selTrack, 0); // el sample que suena, con modulación
        const int8_t* p = sampler->myPool.getPreview(poolSlot);
        if (p) {
            const int base = DISPLAY_OFFSET + 25;
            if (sampler->myPool.isPreviewLong(poolSlot)) {
                for (int i = 0; i < PREVIEW_W; i++) {
                    int mn = p[i*2], mx = p[i*2+1];
                    tft.drawFastVLine(i, base + mn, (mx - mn) + 1, Orange);
                }
            } else {
                int y = p[0];
                for (int i = 1; i < PREVIEW_W; i++) {
                    int y2 = p[i*2];
                    tft.drawLine(i, base + y, i + 1, base + y2, Orange);
                    y = y2;
                }
            }
        }
        // playback head info 
        int x3 = sampler->getPosition() + 1;
        if(x3 < 159)
        tft.drawLine(x3, DISPLAY_OFFSET + 1, x3, DISPLAY_OFFSET + 49, Green);
    }
    

}


// verde puro atenuado, sin bajar del todo a negro
FLASHMEM static inline uint16_t greenFade(uint8_t a)
{
    uint16_t g = 5 + ((uint16_t)a * 58 >> 8);   // 20..63 de los 6 bits
    return g << 5;
}

FLASHMEM void printGranular()
{
    // marco del osciloscopio y línea central
    tft.drawRect(0, DISPLAY_OFFSET + 1, 160, 50, DarkGrey);

    const uint8_t poolSlot = liveValue(selTrack, chan[selTrack].device == POLY_GRAINS ? PolyGrains::param_::setSample : 0) & 15; // 16..31 = SYNC
    samplePlayerGranular* sampler = static_cast<samplePlayerGranular*>(waves[selTrack]);

    const int8_t* p = sampler->myPool.getPreview(poolSlot);
    if (p) {
        const int base = DISPLAY_OFFSET + 25;
        if (sampler->myPool.isPreviewLong(poolSlot)) {
            for (int i = 0; i < PREVIEW_W; i++) {
                int mn = p[i*2], mx = p[i*2+1];
                tft.drawFastVLine(i, base + mn, (mx - mn) + 1, Orange);
            }
        } else {
            int y = p[0];
            for (int i = 1; i < PREVIEW_W; i++) {
                int y2 = p[i*2];
                tft.drawLine(i, base + y, i + 1, base + y2, Orange);
                y = y2;
            }
        }
    }

    AudioSynthGranular::GrainView gv[GRANULAR_MAX_GRAINS];
    int n = sampler->wave.getGrainView(gv, GRANULAR_MAX_GRAINS);

    // acumular por columna quedándose con el grano más brillante
    uint8_t col[159] = {0};
    for (int i = 0; i < n; i++) {
        int x = gv[i].pos + 1;
        if (x > 158) continue;
        if (gv[i].amp > col[x]) col[x] = gv[i].amp;
    }

    for (int x = 0; x < 159; x++) {
        if (col[x] < 16) continue;   // por debajo de esto no se ve nada
        tft.drawFastVLine(x, DISPLAY_OFFSET + 1, 49, greenFade(col[x]));
    }
}

// SIDECHAIN del compresor: en vez de la barra, lo elegido (caben 10 caracteres). OFF en gris claro,
// SUB en verde; una pista en verde si da audio, en gris si no (sin device, o solo CV o MIDI)
FLASHMEM
void printCompSidechain(uint8_t x, uint8_t y)
{
    const uint8_t sc = compSc();
    char name[11];
    uint16_t color = LightGrey;
    if(sc == 0) strcpy(name, "OFF");
    else if(sc == COMP_SC_SUB) { strcpy(name, "SUB"); color = Green; }
    else
    {
        const uint8_t t = sc - 1;
        const bool hasDevice = deviceInfo[t] & IS_DEVICE;
        color = (hasDevice && !(deviceInfo[t] & (IS_CV | IS_MIDI_ONLY))) ? Green : DarkGrey;
        if(hasDevice && chan[t].devPresetName[0] != '\0') snprintf(name, sizeof(name), "%s", chan[t].devPresetName);
        else snprintf(name, sizeof(name), "TRACK %d", sc);
    }
    tft.setTextColor(color);
    tft.setCursor(x + 37, y + 20, true);
    tft.print(name);
}

FLASHMEM
void printCompressor() // interfaz del compresor para master track en DEVICE_MENU
{
    // Dibuja la sección de dinámicas (VU meters y curva de compresión)
    printDynamics();

    // parámetros de la página actual (tabla compParamNames / compMenuIds en UI.h)
    if(selPage >= COMP_PAGES) selPage = 0;
    const uint8_t page = selPage;

    const uint8_t w = 75;
    const uint8_t h = 26;
    uint8_t x, y;
    char buffer[20];

    tft.setFont(PARAM_FONT);
    tft.setTextColor(White);

    for(int i = 0; i < 4; i++)
    {
        // Calcular posiciones: barras pegadas a los laterales
        if(i % 2 == 0) // barras izquierdas (0, 2)
            x = 0;
        else // barras derechas (1, 3)
            x = 160 - w;

        y = DISPLAY_OFFSET + 53 + (i / 2 * h);

        if(compParamNames[page][i] == nullptr) continue; // hueco vacío

        // Color del texto según si está seleccionado
        if(selParam == DEV_1_PARAM + i + page * 4)
            tft.setTextColor(Orange);
        else
            tft.setTextColor(White);

        // Nombre del parámetro
        tft.setCursor(x + 37, y + 7, true);
        tft.print(compParamNames[page][i]);

        // SIDECHAIN: en vez de la barra, la pista elegida
        if(compMenuIds[page][i] == COMP_SC)
        {
            printCompSidechain(x, y);
            continue;
        }

        // Barra de valor
        drawBarFromMenu(compMenuIds[page][i], x, y + 14, true);
    }

    // Mostrar valor del parámetro seleccionado (solo si es de esta página)
    const int sel = selParam - DEV_1_PARAM - page * 4;
    if(popUpTimer < devicePopUp && sel >= 0 && sel < 4 && compParamNames[page][sel] != nullptr)
    {
        tft.setTextColor(Green, Black);
        tft.setFont(Arial_9);
        tft.setCursor(80, DISPLAY_OFFSET + 10, true);
        printMasterToBuffer(buffer, compMenuIds[page][sel]);
        tft.print(buffer);
    }

    printCirclePage(page, COMP_PAGES - 1);
}

// teclado estrecho de 4 octavas (28 teclas blancas) en el sitio del osciloscopio, a todo el
// ancho, para ver un acorde con su tesitura real: empieza en el C de la octava de la nota más
// grave y las notas activas van en naranja. Las notas que caigan por encima no se pintan
// (solo pasa con acordes de novena muy abiertos)
FLASHMEM
void drawChordKeyboard(const uint8_t* notes, uint8_t count)
{
    static const uint8_t whitePc[7] = {0, 2, 4, 5, 7, 9, 11};      // nota de cada blanca
    static const uint8_t blackAbove[7] = {1, 1, 0, 1, 1, 1, 0};   // C, D, F, G, A tienen negra
    const uint8_t KEYS = 28;                  // 4 octavas
    const float KW = 160.0f / KEYS;           // ancho de tecla blanca (unos 5,7 px)
    const uint8_t BW = 3;                     // ancho de tecla negra
    const uint8_t Y = DISPLAY_OFFSET + 10;    // margen arriba y abajo (los parámetros empiezan en +53)
    const uint8_t WH = 32;                    // alto de las blancas
    const uint8_t BH = 20;                    // alto de las negras
    auto keyX = [&](int w) -> int { return (int)(w * KW + 0.5f); };

    uint8_t low = 255;
    for(int k = 0; k < count; k++) if(notes[k] < low) low = notes[k];
    if(low == 255) low = 48; // sin acorde: C3
    const int startNote = low - (low % 12); // C de su octava

    auto active = [&](int note) -> bool {
        for(int k = 0; k < count; k++) if(notes[k] == note) return true;
        return false;
    };

    // blancas, con 1 px de separación
    for(int w = 0; w < KEYS; w++)
    {
        const int note = startNote + (w / 7) * 12 + whitePc[w % 7];
        const int x = keyX(w);
        fillKeyShape(x, Y, keyX(w + 1) - x - 1, WH, 2, active(note) ? Orange : White);
    }
    // negras, centradas en la separación. Activas (naranja): recuadro negro. Apagadas: solo una
    // línea a cada lado, blanca, o naranja si la blanca de ese lado está activa; sin línea abajo,
    // así la separación negra entre blancas llega hasta la base de la negra
    for(int w = 0; w < KEYS - 1; w++)
    {
        if(!blackAbove[w % 7]) continue;
        const int note = startNote + (w / 7) * 12 + whitePc[w % 7] + 1;
        const int x = keyX(w + 1) - 1 - BW / 2;
        if(active(note))
        {
            tft.fillRect(x - 1, Y, BW + 2, BH + 1, Black);
            tft.fillRect(x, Y, BW, BH, Orange);
        }
        else
        {
            const int left = startNote + (w / 7) * 12 + whitePc[w % 7];
            const int right = startNote + ((w + 1) / 7) * 12 + whitePc[(w + 1) % 7];
            tft.fillRect(x, Y, BW, BH, Black);
            tft.drawFastVLine(x - 1, Y, BH, active(left) ? Orange : White);
            tft.drawFastVLine(x + BW, Y, BH, active(right) ? Orange : White);
        }
    }
}

// MIDI CHORD: teclado con las notas del acorde. Sin selección, el último
// acorde que ha sonado (seq.sentChord); con un step seleccionado, el que sonaría en ese step
// (su nota y los p-locks de sus parámetros)
FLASHMEM
void printChordMidi()
{
    uint8_t notes[4];
    uint8_t count;
    if(selectedSteps != 0)
    {
        uint8_t v[4];
        for(int p = 0; p < 4; p++)
        {
            v[p] = trkScn[selTrack][p];
            const uint8_t newVal = plockValue(DEV_1_PARAM + p);
            if(newVal != USE_STORED_VALUE) v[p] = newVal;
        }
        const int oct = constrain(v[ChordMidi::param_::octave], 0, 10) - 5;
        const uint8_t note = constrain(pat[selPatt].trk[selTrack].step[selStep].note + oct * 12, 0, 127);
        count = makeChord(note, v[ChordMidi::param_::chordType], v[ChordMidi::param_::inversion],
            v[ChordMidi::param_::voicing], notes);
    }
    else
    {
        const chord4& chord = seq.sentChord[selTrack];
        count = chord.notesOnChord_;
        for(int k = 0; k < 4; k++) notes[k] = chord.notes_[k];
    }

    if(count > 4) count = 4;
    drawChordKeyboard(notes, count);
}

// MIDI CC: una columna por cc con su valor real (liveParam: con modulación y p-locks).
// Un cc en OFF no manda nada: columna vacía, con el marco apagado
FLASHMEM
void printMidiCC()
{
    const uint8_t W = 30;                     // ancho de cada columna
    const uint8_t GAP = 8;                    // separación entre columnas
    const uint8_t X = (160 - (4 * W + 3 * GAP)) / 2;
    const uint8_t Y = DISPLAY_OFFSET + 5;
    const uint8_t H = 42;
    for(int i = 0; i < 4; i++)
    {
        const uint8_t valParam = MidiCC::param_::cc1Value + i;  // CC VAL1..4 (primera página)
        const uint8_t numParam = MidiCC::param_::cc1Number + i; // CC NUM1..4 (segunda página)
        const bool on = liveValue(selTrack, numParam) != 0;
        const int x = X + i * (W + GAP);
        tft.drawRect(x, Y, W, H, on ? LightGrey : DarkGrey);
        if(!on) continue;
        const int h = liveValue(selTrack, valParam) * (H - 2) / 127;
        if(h > 0) tft.fillRect(x + 1, Y + H - 1 - h, W - 2, h, Orange);
    }
}

// WAVETABLE view: la tabla en perspectiva, 16 ondas de delante hacia el
// fondo en la gama azul..rojo, y encima, en blanco y 2 px, la onda de la tabla más cercana a la que
// suena. El fondo se genera una vez por tabla en RAM2 (malloc), 1 byte por píxel (0 negro, 1..16 la onda), y
// cada frame se copia al framebuffer con su paleta (writeRect8BPP). Se libera al salir del device menu
namespace wtView
{
    const uint8_t K = 16;                       // waves drawn
    const uint8_t WD = 106;                     // width of each wave
    const uint8_t BW = 158, BH = 48;            // background: the inside of the frame
    const int16_t BX = 1, BY = DISPLAY_OFFSET + 2;
    const float DX = 2.9f, DY = 1.6f;           // shift of each wave towards the back
    const int16_t FX = 2;                       // left end of the front wave (background columns)
    const int16_t FB = 37;                      // centre line of the front wave (background rows)
    const int16_t AMP = 10;                     // height of a full-scale wave

    uint8_t* bg = nullptr;                      // background, BW * BH bytes in RAM2 (heap), only while the view is open
    const int16_t* bgData = nullptr;            // data of the table it was made from

    // el audio entra en el anillo (oscArray) guardando una muestra de cada `dec`; head = siguiente punto,
    // filled = puntos válidos. Lo usa la vista del FM (la de la wavetable ya no pinta el audio)
    const uint16_t RING = 158;                  // points of audio kept (oscArray)
    FLASHMEM void feedRing(uint8_t dec, uint16_t& headOut, uint16_t& filledOut)
    {
        static uint8_t ringDec = 0;
        static uint8_t count = 0;     // samples since the last one kept
        static uint16_t head = 0;     // next point to write
        static uint16_t filled = 0;   // points in the ring
        if(dec != ringDec) { ringDec = dec; filled = 0; count = 0; }
        while(oscilloscope.available())
        {
            const int16_t* b = oscilloscope.readBuffer();
            for(uint8_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
            {
                if(count) { if(++count >= dec) count = 0; continue; }
                if(dec > 1) count = 1;
                oscArray[head] = b[i];
                if(++head >= RING) head = 0;
                if(filled < RING) filled++;
            }
            oscilloscope.freeBuffer();
        }
        headOut = head;
        filledOut = filled;
    }

    constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3); }

    // a to b, f 0..255
    FLASHMEM uint16_t mix(uint16_t a, uint16_t b, uint8_t f)
    {
        const int ra = a >> 11, ga = (a >> 5) & 63, ba = a & 31;
        const int rb = b >> 11, gb = (b >> 5) & 63, bb = b & 31;
        return ((ra + (rb - ra) * f / 255) << 11) | ((ga + (gb - ga) * f / 255) << 5) | (ba + (bb - ba) * f / 255);
    }

    // the waves' colours (written here, not from the theme: pending). pal[0] negro, pal[1..K] de delante al fondo: azul, verde,
    // amarillo, naranja, rojo
    FLASHMEM void palette(uint16_t* pal)
    {
        static const uint16_t stops[5] PROGMEM = { rgb(0x30, 0x60, 0xff), rgb(0x20, 0xe0, 0x40), rgb(0xff, 0xf0, 0x20),
                                           rgb(0xff, 0x90, 0x10), rgb(0xff, 0x20, 0x20) };
        pal[0] = Black;
        for(uint8_t k = 0; k < K; k++)
        {
            const uint16_t q = (uint16_t)k * 1020 / (K - 1);
            const uint8_t seg = (q >= 1020) ? 3 : q / 255;
            pal[k + 1] = mix(stops[seg], stops[seg + 1], q - seg * 255);
        }
    }

    // row of a sample: base - v * AMP / 32768, rounded
    inline int16_t sampleY(int16_t v, int16_t base) { return base - ((v * AMP + 16384) >> 15); }

    // sample of the wave under column i
    inline uint8_t column(uint8_t i) { return (uint16_t)i * wt::WAVE_SIZE / WD; }

    // a column of the background from y0 to y1 (either order), clipped
    FLASHMEM void bgColumn(int16_t x, int16_t y0, int16_t y1, uint8_t v)
    {
        if(x < 0 || x >= BW) return;
        if(y0 > y1) { const int16_t t = y0; y0 = y1; y1 = t; }
        if(y0 < 0) y0 = 0;
        if(y1 > BH - 1) y1 = BH - 1;
        for(uint8_t* p = bg + y0 * BW + x; y0 <= y1; y0++, p += BW) *p = v;
    }

    // the background of a table: from the back to the front, black under each wave so that it
    // hides the ones behind it
    FLASHMEM bool build(const wt::Table* t)
    {
        if(!bg) bg = (uint8_t*)malloc(BW * BH);
        if(!bg) return false;
        memset(bg, 0, BW * BH);
        const uint8_t n = t->waves;
        for(int k = K - 1; k >= 0; k--)
        {
            const int16_t* w = t->data + ((n > 1) ? (k * (n - 1) + (K - 1) / 2) / (K - 1) : 0) * wt::WAVE_SIZE;
            const int16_t x0 = FX + (int16_t)(k * DX + 0.5f);
            const int16_t base = FB - (int16_t)(k * DY + 0.5f);
            const int16_t bottom = base + AMP + 1;
            int16_t py = 0;
            for(uint8_t i = 0; i < WD; i++)
            {
                const int16_t y = sampleY(w[column(i)], base);
                bgColumn(x0 + i, y, bottom, 0);
                bgColumn(x0 + i, i ? py : y, y, k + 1);
                py = y;
            }
        }
        bgData = t->data;
        return true;
    }
}

// leaving the device menu: the background goes back to the heap
FLASHMEM void wtViewFree()
{
    if(wtView::bg) free(wtView::bg);
    wtView::bg = nullptr;
    wtView::bgData = nullptr;
}

FLASHMEM
void printWavetableView()
{
    using namespace wtView;
    tft.drawRect(0, DISPLAY_OFFSET + 1, 160, 50, UiScopeBorder);
    oscilloscope.clear();   // the view does not use the scope

    WavetableSynth* synth = static_cast<WavetableSynth*>(waves[selTrack]);
    const wt::Table* t = synth->getTable();
    if(!t || !t->data || !t->waves || (t->data != bgData && !build(t)))
    {
        tft.fillRect(BX, BY, BW, BH, Black);
        return;
    }
    uint16_t pal[K + 1];
    palette(pal);
    tft.writeRect8BPP(BX, BY, BW, BH, bg, pal);

    // the wave that sounds, white, 2 px: mix of the two waves around the position (as it sounds),
    // at its exact depth (the centre line moves in 1/256 px steps)
    const uint8_t n = t->waves;
    const int32_t pos = synth->soundingPosition();                  // 16.16, 0..n-1
    const uint8_t wa = pos >> 16;
    const uint8_t wb = (wa + 1 < n) ? wa + 1 : wa;
    const int32_t xf = (pos & 0xFFFF) >> 1;                         // 15 bits towards wb
    const float d = (n > 1) ? (pos / 65536.0f) * (K - 1) / (n - 1) : 0;
    const int16_t x0 = BX + FX + (int16_t)(d * DX + 0.5f);
    const int32_t base8 = ((BY + FB) << 8) - (int32_t)(d * DY * 256.0f + 0.5f);   // 24.8
    const int16_t* da = t->data + wa * wt::WAVE_SIZE;
    const int16_t* db = t->data + wb * wt::WAVE_SIZE;
    int16_t py = 0;
    for(uint8_t i = 0; i < WD; i++)
    {
        const uint8_t c = column(i);
        const int32_t v = (da[c] * (32768 - xf) + db[c] * xf) >> 15;
        const int16_t y = (base8 - v * AMP / 128 + 128) >> 8;      // v * AMP / 32768, in 1/256 px
        int16_t y0 = i ? py : y, y1 = y;
        if(y0 > y1) { const int16_t tmp = y0; y0 = y1; y1 = tmp; }
        y1++;                                   // second pixel
        if(y0 < BY) y0 = BY;
        if(y1 > BY + BH - 1) y1 = BY + BH - 1;
        const int16_t x = x0 + i;
        if(x >= BX && x < BX + BW && y1 >= y0) tft.drawFastVLine(x, y0, y1 - y0 + 1, White);
        py = y;
    }
}

// pantalla del FM: a la izquierda, 2 ciclos de la nota que suena, a ras de las barras; a la derecha,
// el esquema del algoritmo, la onda y LPG, centrado sobre MODE
FLASHMEM void printFmScope()
{
    using namespace wtView;
    const int16_t mid = DISPLAY_OFFSET + 26;
    tft.drawRect(3, DISPLAY_OFFSET + 1, 70, 50, UiScopeBorder);

    const float freq = static_cast<FmSynth*>(waves[selTrack])->soundingFreq();
    if(freq <= 0.0f)
    {
        oscilloscope.clear();
        tft.drawFastHLine(4, mid, 68, UiScope);
        return;
    }
    // 4 ciclos en el anillo: uno para buscar el arranque y 2 para pintar
    const float period = AUDIO_SAMPLE_RATE_EXACT / freq;
    const uint8_t dec = constrain((int)(period / 38.0f) + 1, 1, 255);
    uint16_t head, filled;
    feedRing(dec, head, filled);
    const float np = max(period / dec, 2.0f);           // puntos por ciclo
    const uint16_t cycle = (uint16_t)np + 1;
    const uint16_t pts = min((uint16_t)(4.0f * np) + 2, (int)RING);
    if(filled < pts) return;
    const uint16_t first = (head + RING - pts) % RING;  // los puntos más nuevos

    // arranque: el primer cruce hacia arriba después del mínimo del primer ciclo
    uint16_t lo = 0;
    for(uint16_t i = 1; i < cycle; i++)
        if(oscArray[(first + i) % RING] < oscArray[(first + lo) % RING]) lo = i;
    uint16_t start = lo;
    while(start < lo + cycle && !(oscArray[(first + start) % RING] < 0 && oscArray[(first + start + 1) % RING] >= 0)) start++;

    // alto: el pico del tramo llena el marco; por debajo de -20 dB ya no se amplía más
    int16_t peak = 3200;
    for(uint16_t i = 0; i < pts; i++) peak = max(peak, (int16_t)abs(oscArray[(first + i) % RING]));
    const int32_t gain = (22 << 16) / peak;

    const uint32_t step = np * (2.0f * 65536.0f / 68.0f); // 16.16 puntos por píxel
    uint32_t at = (uint32_t)start << 16;
    int16_t prev = 0;
    for(uint8_t x = 0; x < 68; x++, at += step)
    {
        const uint16_t i = min((uint16_t)(at >> 16), (uint16_t)(pts - 1));
        const int16_t y = mid - ((oscArray[(first + i) % RING] * gain) >> 16);
        if(x == 0) prev = y;
        tft.drawFastVLine(4 + x, min(prev, y), abs(y - prev) + 1, UiScope);
        prev = y;
    }
}

FLASHMEM void printFmMode()
{
    // sitio de los operadores 1..4 en cada algoritmo: columna en medias cajas y fila desde abajo (col << 4 | fila)
    static const uint8_t place[AudioSynthFM4::ALGORITHMS][4] PROGMEM = {
        {0x00, 0x01, 0x02, 0x03}, {0x10, 0x11, 0x02, 0x22}, {0x10, 0x21, 0x22, 0x01}, {0x10, 0x21, 0x01, 0x02},
        {0x00, 0x01, 0x20, 0x21}, {0x00, 0x20, 0x40, 0x21}, {0x00, 0x20, 0x40, 0x41}, {0x00, 0x20, 0x40, 0x60},
    };
    static const uint8_t digit[4][7] PROGMEM = { // cifras 1..4 de 5 x 7
        {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
        {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},
        {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
        {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
    };
    static const uint8_t path[6][2] PROGMEM = {{3, 2}, {3, 1}, {3, 0}, {2, 1}, {2, 0}, {1, 0}};
    static const int8_t icon[AudioSynthFM4::WAVES][19] PROGMEM = {
        {0, -2, -3, -4, -5, -5, -4, -3, -2, 0, 2, 3, 4, 5, 5, 4, 3, 2, 0},
        {0, -2, -3, -4, -5, -5, -4, -3, -2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, -4, -4, -4, -4, -4, -4, -4, -4, 0, 4, 4, 4, 4, 4, 4, 4, 4, 0},
        {0, -3, -5, -4, -2, 2, 4, 5, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    };

    uint8_t val = liveValue(selTrack, FmSynth::param_::mode);
    bool locked = false;
    if(selectedSteps != 0 || apply2All == true)
    {
        const uint8_t v = plockValue(DEV_1_PARAM + FmSynth::param_::mode);
        if(v != USE_STORED_VALUE) { val = v; locked = true; }
    }
    const uint8_t alg = FmSynth::modeAlgorithm(val);
    const uint8_t wave = FmSynth::modeWave(val);
    uint8_t paths, carriers;
    AudioSynthFM4::wiring(alg, paths, carriers);

    uint8_t cols = 0, rows = 0;
    for(uint8_t k = 0; k < 4; k++)
    {
        cols = max(cols, (uint8_t)(place[alg][k] >> 4));
        rows = max(rows, (uint8_t)(place[alg][k] & 15));
    }
    // cajas de 11 px cada 13 a lo ancho; en vertical cada 15, o 12 con 4 alturas. A la derecha del
    // esquema, 28 px de onda y LPG. Todo centrado en x = 122 sin salirse de la pantalla
    const uint8_t pitch = rows > 2 ? 12 : 15;
    const int16_t width = cols * 13 / 2 + 11 + ((place[alg][3] >> 4) == cols ? 2 : 0);
    const int16_t total = width + 3 + 28;
    const int16_t x0 = min(122 - total / 2, 160 - total);
    const int16_t y0 = DISPLAY_OFFSET + 1 + ((50 + rows * pitch + 11) >> 1) - 11;
    int16_t bx[4], by[4];
    for(uint8_t k = 0; k < 4; k++)
    {
        bx[k] = x0 + (place[alg][k] >> 4) * 13 / 2;
        by[k] = y0 - (place[alg][k] & 15) * pitch;
    }

    for(uint8_t p = 0; p < 6; p++)
    {
        if(!(paths & (1 << p))) continue;
        const uint8_t a = path[p][0], b = path[p][1];
        const int16_t join = by[a] + 11 + (pitch - 11) / 2;
        tft.drawFastVLine(bx[a] + 5, by[a] + 11, join - by[a] - 10, UiGrey);
        tft.drawFastHLine(min(bx[a], bx[b]) + 5, join, abs(bx[a] - bx[b]) + 1, UiGrey);
        tft.drawFastVLine(bx[b] + 5, join, by[b] - join, UiGrey);
    }
    for(uint8_t k = 0; k < 4; k++) // llena = suena, hueca = modula
    {
        const bool carrier = carriers & (1 << k);
        if(carrier) tft.fillRect(bx[k], by[k], 11, 11, Green);
        else tft.drawRect(bx[k], by[k], 11, 11, White);
        const uint16_t ink = carrier ? Black : White;
        for(uint8_t j = 0; j < 7; j++)
            for(uint8_t i = 0; i < 5; i++)
                if(digit[k][j] & (0x10 >> i)) tft.drawPixel(bx[k] + 3 + i, by[k] + 2 + j, ink);
    }
    // feedback del operador 4
    tft.drawFastHLine(bx[3] + 11, by[3] + 3, 2, Orange);
    tft.drawFastVLine(bx[3] + 12, by[3] + 3, 5, Orange);
    tft.drawFastHLine(bx[3] + 11, by[3] + 7, 2, Orange);

    const int16_t cx = x0 + width + 3;
    int16_t prev = DISPLAY_OFFSET + 10;
    for(uint8_t i = 0; i < 19; i++)
    {
        const int16_t y = DISPLAY_OFFSET + 10 + icon[wave][i];
        tft.drawFastVLine(cx + 4 + i, min(prev, y), abs(y - prev) + 1, White);
        prev = y;
    }
    static const char names[AudioSynthFM4::WAVES][5] PROGMEM = {"SIN", "HALF", "SQR", "ALT"};
    tft.setFont(Arial_8);
    tft.setTextColor(locked ? Cyan : UiGrey);
    tft.setCursor(cx + 14, DISPLAY_OFFSET + 24, true);
    tft.print(names[wave]);
    if(FmSynth::modeLpg(val))
    {
        tft.fillRoundRect(cx + 1, DISPLAY_OFFSET + 33, 26, 12, 1, Orange);
        tft.setTextColor(Black);
        tft.setCursor(cx + 14, DISPLAY_OFFSET + 39, true);
        tft.print("LPG");
    }
    tft.setFont(Arial_10);
}

RELATED_TO(DEVICE_MENU)
FLASHMEM
void printDevice() // patalla dividida en 4
{
    // Si es master track, mostrar interfaz del compresor
    if(masterSelect == true)
    {
        printCompressor();
        return;
    }

    if(!(deviceInfo[selTrack] & IS_DEVICE))
    {
        printAddDeviceNotice();
        return;
    }
    uint8_t x;
    uint8_t y;
    uint8_t pages = 2;
    uint8_t deviceId = chan[selTrack].device;
    
    uint8_t devParam; // esto será útil para después...
    if(!(fxInfo[selTrack] & IS_DEVICE)) 
    {
        selPage = constrain(selPage, 0, 1);
        pages = 1;
    }

    const bool isFx = (selPage == 2);

    if(deviceInfo[selTrack] & IS_DEVICE)
    {

        if(chan[selTrack].device == ENVELOPE)
        {
            printEnvelope(
                // la envolvente que suena, con modulación:
                liveValue(selTrack, Envelope::param_::attack),
                liveValue(selTrack, Envelope::param_::decay),
                liveValue(selTrack, Envelope::param_::sustain),
                liveValue(selTrack, Envelope::param_::release),
                liveValue(selTrack, Envelope::param_::envDelay),
                liveValue(selTrack, Envelope::param_::expoLinear)
            );
        }
        else if (chan[selTrack].device  == SAMPLE_PLAYER_MELODIC)
        {
            printSample();
        }
        else if (chan[selTrack].device  == SLICER)
        {
            printSlicer();
        }
        else if (chan[selTrack].device  == GRANULAR_SYNTH || chan[selTrack].device  == POLY_GRAINS)
        {
            printGranular();
        }
        else if (chan[selTrack].device  == CHORD_MIDI)
        {
            printChordMidi();
        }
        else if (chan[selTrack].device  == MIDI_CC)
        {
            printMidiCC();
        }
        else if (chan[selTrack].device  == WAVETABLE)
        {
            #ifdef TEST_SYSEX
            tsx::partBegin();
            #endif
            printWavetableView();
            #ifdef TEST_SYSEX
            tsx::partEnd();
            #endif
        }
        else if (chan[selTrack].device  == FM_SYNTH)
        {
            printFmScope();
            printFmMode();
        }
        else if(!(deviceInfo[selTrack] & IS_CV))
        {
            printOsc(false);
        }
        else printSlowOsc();
        
    }

    if(isFx == true) deviceId = chan[selTrack].devFx; 
    const uint8_t w = 75; // 80;
    const uint8_t h = 26;
    tft.setTextColor(White);
    char buffer[20];
    uint8_t val, maxVal_, param;
    bool hasMod = false;
    uint8_t modVal = 0;
    for(int i = 0; i < 4; i++)
    {
        // Calcular posiciones: barras pegadas a los laterales
        if(i % 2 == 0) // barras izquierdas (0, 2)
            x = 0;
        else // barras derechas (1, 3)  
            x = 160 - w;
        y = DISPLAY_OFFSET + 53 + (i / 2 * h);
        
        devParam = i + (selPage * 4 * !isFx);
        uint16_t color = Green;
        bool stepVal = false;
        uint8_t mode = 0;
        if(!isFx)
        {
            if(devParamName(selTrack, devParam)[0] == ' ') continue;
            val = trkScn[selTrack][devParam];
            maxVal_ = devMaxVar(selTrack, devParam);
            param = devParam + DEV_1_PARAM;
            if((maxVal_ == 126 && !(deviceId == SAMPLE_PLAYER && devParam == 3)) 
                || (maxVal_ == 10 && !(deviceId == HARMONIC_OSCILLATOR && devParam == 7))
                || (deviceId == HARMONIC_OSCILLATOR && devParam == 2) // harmonic osc
                || (deviceId == RAW_COMPLEX && devParam == 2)
                || (deviceId == ENVELOPE && devParam == 4)
            )  mode = 1;
            else if((deviceId == SAMPLE_PLAYER && devParam == 2) 
                || (deviceId == SAMPLE_PLAYER_MELODIC && devParam == 1)
                || (deviceId == SLICER && devParam == 6))
            {
                mode = 1;
                maxVal_ = 120;
                if(val > 120) val = 120;
            }

            if(deviceId == LADDER_SYNTH && devParam == 2)
            {
                if(trkScn[selTrack][LadderSynth::param_::waveform] < 4) mode = 0;
            }
            if(deviceId == FM_SYNTH && devParam == FmSynth::param_::ratio)
            {
                mode = 1;       // el centro es 1:1 (32): línea central y barra hacia cada lado
                maxVal_ = 64;   // así el 32 queda justo en medio
            }
        }
        else
        {
            if(fxParamName(selTrack, devParam)[0] == ' ') continue;
            val = trkScn[selTrack][devParam + TRKSCN_DEV_FX_1];
            maxVal_ = fxMaxVar(selTrack, devParam);
            param = devParam + DEV_FX_1_PARAM;
            if(maxVal_ == 126) mode = 1;
        }

        if(selParam - (DEV_1_PARAM * !isFx) - (DEV_FX_1_PARAM * isFx) != devParam)
        {
            if(!checkPlocksParam(param))
            tft.setTextColor(White);
        }
        else 
        {
            // FM: el valor va sobre su osciloscopio, que ocupa media pantalla
            const bool fm = !isFx && chan[selTrack].device == FM_SYNTH;
            if(popUpTimer < devicePopUp)
            {
                tft.setCursor(fm ? 38 : 80, DISPLAY_OFFSET + 10, true);
                tft.setTextColor(Orange, Black);
                tft.setFont(Arial_9);
                if(!isFx)
                printDeviceParamToBuffer(buffer, selTrack, devParam);
                else
                printDevFxParamToBuffer(buffer, selTrack, devParam);

                // un solo print: el centrado solo vale para el primero
                if(fm && devParam == FmSynth::param_::mode)
                {
                    memmove(buffer + 5, buffer, strlen(buffer) + 1);
                    memcpy(buffer, "MODE ", 5);
                }
                // sobre el osciloscopio: un recuadro negro con margen, a 2 px de su borde (que está en DISPLAY_OFFSET + 1).
                // En MODE, una nota musical si ese algoritmo hace que RATIO sea un intervalo
                if(fm)
                {
                    bool note = false;
                    if(devParam == FmSynth::param_::mode)
                    {
                        uint8_t mv = trkScn[selTrack][FmSynth::param_::mode];
                        if(selectedSteps != 0 || apply2All == true)
                        {
                            const uint8_t locked = plockValue(DEV_1_PARAM + FmSynth::param_::mode);
                            if(locked != USE_STORED_VALUE) mv = locked;
                        }
                        note = FmSynth::modeMusical(mv);
                    }
                    static const uint8_t noteIcon[10] PROGMEM = {0x1C, 0x1E, 0x1B, 0x19, 0x18, 0x18, 0x78, 0xF8, 0xF8, 0x70}; // corchea 8 x 10
                    const int16_t tw = tft.strPixelLen(buffer);
                    const int16_t w = tw + 8 + (note ? 11 : 0);
                    const int16_t left = max(4, 38 - w / 2);
                    tft.fillRect(left, DISPLAY_OFFSET + 3, min(w, (int16_t)68), 16, Black);
                    tft.setCursor(left + 4 + tw / 2, DISPLAY_OFFSET + 10, true);
                    tft.print(buffer);
                    if(note)
                        for(uint8_t j = 0; j < 10; j++)
                            for(uint8_t i = 0; i < 8; i++)
                                if(noteIcon[j] & (0x80 >> i)) tft.drawPixel(left + 4 + tw + 3 + i, DISPLAY_OFFSET + 6 + j, Green);
                }
                else tft.print(buffer);
                
            }
            tft.setTextColor(Orange);
        }

        if(selectedSteps != 0 || apply2All == true)
        {
            const uint8_t newVal = plockValue(param);
            if(newVal != USE_STORED_VALUE)
            {
                val = newVal;
                color = Cyan;
                stepVal = true;
            }
        }
        else if(bitRead(trkScnLaned[selTrack], parTrkScn[param]) == true) color = Cyan;

        // comprobar si hay modulacion
        if(chan[selTrack].mod.p[param].source != NO_MODSOURCE &&
            chan[selTrack].mod.p[param].amount != 0)
        {
            hasMod = true;
            // valor del step seleccionado: se calcula; si no, el que tiene el device
            modVal = stepVal ? seq.calcMod(selTrack, param, val) : liveValue(selTrack, param - DEV_1_PARAM);
        }
        else hasMod = false;

        drawParamLine(i % 2 == 0 ? x + 3 : x + 2, y + 18, 70, val, maxVal_, color, mode, hasMod, modVal); // márgenes iguales a los dos lados
        
        tft.setCursor(x + 37, y + 7, true);
        tft.setFont(PARAM_FONT);
        if(!isFx)
        tft.print(devParamName(selTrack, devParam));
        else
        tft.print(fxParamName(selTrack, devParam));
        
    }    

    if(!(deviceInfo[selTrack] & IS_ONE_PAGE))
    printCirclePage(selPage, pages);


}

FLASHMEM
void printPart()
{
    const uint8_t pw = 20; // -> 160 / 8
    const uint8_t ph = 13; // 8 filas caben enteras bajo la cabecera
    const uint8_t pc = seq.pattCount;
    uint8_t x, y; 
    uint16_t color;
    tft.setFont(Arial_8);
    for (int i = 0; i < 64; i++)
    {
        x = (i % 8) * pw;
        y = DISPLAY_OFFSET + ((i / 8) * ph);
        color = (DarkGrey * (pc != i)) + (Orange * (pc == i)); 
        tft.drawRect(x, y, pw, ph, color);
        if(part[selPart][PART_SIZE] > i)
        {
            if(uiSelect == i)
            {
                tft.setTextColor(Green);
            }
            else
            {
                tft.setTextColor(color);
            }
            x += pw / 2;
            y += ph / 2;
            tft.setCursor(x, y, true);
            tft.print(part[selPart][i] + 1);
        }
        else if(uiSelect == i && part[selPart][PART_SIZE] <= i)
        {
            tft.setTextColor(Orange);
            x += pw / 2;
            y += ph / 2;
            tft.setCursor(x, y, true);
            tft.print("X");
        }
    }
    tft.setFont(Arial_10);
}

RELATED_TO(CV_OUT_CALIBRATION)
FLASHMEM
void prepareCalOut()
{
    specialUi = true;
    routingFromMixerMode(MASTER_MIXER_OFF); // todos los buses apagados
    connectMasterMixer();

    for(int i = 0; i < 8; i++)
    {
        chan[i].device = VOCT;
        chan[i].deviceOut = i + 1;
        deviceConstructor(i, true);
   
    }
}

const uint8_t DIALOG_MAX_LINES = 4;
const uint8_t DIALOG_LINE_CHARS = 48;

// Parte el texto por palabras con la fuente actual (una palabra demasiado larga se corta).
// Un salto de línea en el texto fuerza el corte.
// Devuelve el número de líneas, o 0 si no cabe en maxLines.
FLASHMEM
uint8_t wrapDialogText(const char* text, char lines[][DIALOG_LINE_CHARS], int16_t maxWidth, uint8_t maxLines)
{
    uint8_t count = 0;
    while(*text != '\0')
    {
        if(count == maxLines) return 0;
        char* line = lines[count];
        uint8_t len = 0;
        uint8_t lastBreak = 0;
        while(text[len] != '\0' && text[len] != '\n' && text[len] != '|' && len < DIALOG_LINE_CHARS - 1)
        {
            line[len] = text[len];
            line[len + 1] = '\0';
            if(tft.strPixelLen(line) > maxWidth) break;
            len++;
            if(text[len] == ' ' || text[len] == '\n' || text[len] == '|' || text[len] == '\0') lastBreak = len;
        }
        uint8_t cut = lastBreak;
        if(text[len] == '\0' || text[len] == '\n' || text[len] == '|') cut = len;
        if(cut == 0) cut = max(len, (uint8_t)1);
        line[cut] = '\0';
        text += cut;
        while(*text == ' ' || *text == '\n' || *text == '|') text++;
        count++;
    }
    return count;
}

void displayUI(uint8_t m);

// Fondo común de los diálogos: limpia todo lo que hay bajo la cabecera y dibuja un recuadro fino
// con las esquinas un poco redondeadas.
FLASHMEM
void clearDialogArea()
{
    messageHoldMs = MESSAGE_HOLD_DEFAULT;
    if(dialogShown != DLG_NONE) dialogShown = DLG_OTHER; // ya no es el nudge ni el aviso de antes
    tft.fillRect(0, DISPLAY_OFFSET, 160, 128 - DISPLAY_OFFSET, Black);
}

// Un cuadro nuevo sustituye al anterior: si aún hay uno en pantalla, repinta la pantalla de debajo
// para que no asomen restos del viejo por los lados (los cuadros solo tapan su propio recuadro).
FLASHMEM
void dismissPreviousDialog()
{
    if(dialogShown == DLG_NONE) return;
    messageOn = NO_MESSAGE; // para que displayUI no pinte el pop-up del mensaje anterior
    printHeader();
    displayUI(selMenu);
}

FLASHMEM
void drawDialogBubble(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    tft.drawRoundRect(x, y, w, h, 3, color);
}

// Diálogo superpuesto: tapa solo su recuadro y deja ver la pantalla de debajo.
// El margen negro de 1 px lo separa de lo que haya detrás.
FLASHMEM
void drawDialogFrame(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    dialogShown = DLG_OTHER; // printMicroNudgeMsg y printMsg lo afinan tras dibujar su marco
    tft.fillRoundRect(x - 1, y - 1, w + 2, h + 2, 4, Black);
    tft.drawRoundRect(x, y, w, h, 3, color);
}

// Marco común de los diálogos superpuestos: casi todo el ancho y casi hasta abajo
// (en el borde mismo de la pantalla la línea de abajo se cortaba)
const int16_t DIALOG_FRAME_X = 3;
const int16_t DIALOG_FRAME_W = 154;
const int16_t DIALOG_FRAME_BOTTOM = 124; // primera fila fuera del marco

// Pictogramas de línea fina, 22 de alto
FLASHMEM
void drawFloppyIcon(int16_t x, int16_t y, uint16_t color)
{
    tft.drawRect(x, y, 22, 22, color);
    tft.drawRect(x + 5, y, 12, 8, color);
    tft.fillRect(x + 13, y + 2, 2, 4, color);
    tft.drawRect(x + 4, y + 12, 14, 10, color);
    tft.drawFastHLine(x + 7, y + 15, 8, color);
    tft.drawFastHLine(x + 7, y + 18, 8, color);
}

FLASHMEM
void drawPagesIcon(int16_t x, int16_t y, uint16_t color)
{
    tft.drawRect(x, y, 14, 18, color);
    tft.fillRect(x + 6, y + 4, 14, 18, Black);
    tft.drawRect(x + 6, y + 4, 14, 18, color);
    tft.drawFastHLine(x + 9, y + 9, 8, color);
    tft.drawFastHLine(x + 9, y + 13, 8, color);
    tft.drawFastHLine(x + 9, y + 17, 5, color);
}

FLASHMEM
void drawCheckIcon(int16_t x, int16_t y, uint16_t color)
{
    tft.drawCircle(x + 11, y + 11, 10, color);
    tft.drawLine(x + 6, y + 11, x + 10, y + 15, color);
    tft.drawLine(x + 10, y + 15, x + 16, y + 7, color);
}

FLASHMEM
void drawWarningIcon(int16_t x, int16_t y, uint16_t color)
{
    tft.drawLine(x + 12, y, x, y + 21, color);
    tft.drawLine(x + 12, y, x + 24, y + 21, color);
    tft.drawFastHLine(x, y + 21, 25, color);
    tft.drawFastVLine(x + 12, y + 7, 8, color);
    tft.drawFastVLine(x + 12, y + 17, 2, color);
}

FLASHMEM
void drawDuplicateIcon(int16_t x, int16_t y, uint16_t color)
{
    tft.drawRect(x, y, 14, 14, color);
    tft.fillRect(x + 6, y + 6, 15, 15, Black);
    tft.drawRect(x + 6, y + 6, 15, 15, color);
    tft.drawFastHLine(x + 10, y + 13, 7, color);
    tft.drawFastVLine(x + 13, y + 10, 7, color);
}

FLASHMEM
void drawClearIcon(int16_t x, int16_t y, uint16_t color)
{
    tft.drawRect(x + 8, y, 6, 3, color);
    tft.drawFastHLine(x + 2, y + 3, 18, color);
    tft.drawRect(x + 4, y + 5, 14, 17, color);
    tft.drawFastVLine(x + 8, y + 8, 11, color);
    tft.drawFastVLine(x + 13, y + 8, 11, color);
}

FLASHMEM
void drawComputerIcon(int16_t x, int16_t y)
{
    tft.fillRect(x + 1, y + 1, 24, 14, Blue);
    tft.drawRect(x, y, 26, 16, Cyan);
    tft.drawLine(x + 5, y + 4, x + 8, y + 7, Green);
    tft.drawLine(x + 8, y + 7, x + 5, y + 10, Green);
    tft.drawFastHLine(x + 11, y + 10, 6, Yellow);
    tft.fillRect(x + 11, y + 16, 4, 3, LightGrey);
    tft.drawFastHLine(x + 6, y + 19, 14, Orange);
}

// Color de las confirmaciones que no son peligrosas: el Orange del tema (antes un verde suavizado)
FLASHMEM
uint16_t dialogSoftColor()
{
    return Orange;
}

const int16_t DIALOG_TOP = DISPLAY_OFFSET + 3; // margen con la cabecera

// y del bocadillo: centrado con su cola entre la cabecera y bottom, sin pegarse a la cabecera
FLASHMEM
int16_t dialogBubbleTop(int16_t h, int16_t bottom = 128)
{
    return DIALOG_TOP + max((int16_t)0, (int16_t)((bottom - DIALOG_TOP - (h + 9)) / 2));
}

const int16_t DIALOG_BUTTON_W = 66;
const int16_t DIALOG_BUTTON_H = 24;
const int16_t DIALOG_BUTTON_Y = DIALOG_FRAME_BOTTOM - 2 - DIALOG_BUTTON_H; // abajo, dentro del marco
const int16_t DIALOG_BUTTON_LEFT_X = 6;
const int16_t DIALOG_BUTTON_RIGHT_X = 160 - 6 - DIALOG_BUTTON_W;

// Respuesta de un diálogo: solo una palabra en la mitad de su lado, separada por líneas finas
FLASHMEM
void drawDialogButton(int16_t x, const char* label, uint16_t color)
{
    tft.setTextColor(color);
    tft.setCursor(x + DIALOG_BUTTON_W / 2, DIALOG_BUTTON_Y + DIALOG_BUTTON_H / 2, true);
    tft.print(label);
}

// Confirma en verde el botón pulsado
FLASHMEM
void flashDialogButton(bool yes)
{
    tft.waitUpdateAsyncComplete();
    tft.drawRoundRect(yes ? DIALOG_BUTTON_RIGHT_X : DIALOG_BUTTON_LEFT_X, DIALOG_BUTTON_Y, DIALOG_BUTTON_W, DIALOG_BUTTON_H, 3, Green);
    tft.updateScreenAsync();
}

struct DialogFont { const ILI9341_t3_font_t* font; int16_t spacing; };
const DialogFont DIALOG_FONTS[] = {{&Arial_11, 16}, {&Arial_10, 15}, {&Arial_9, 14}, {&Arial_8, 12}};
const uint8_t DIALOG_FONT_COUNT = sizeof(DIALOG_FONTS) / sizeof(DIALOG_FONTS[0]);

// Elige entre las fuentes regulares la mayor con la que el texto cabe entero.
// firstFont permite empezar por una más pequeña; fontIndex devuelve la elegida.
FLASHMEM
uint8_t fitDialogText(const char* text, char lines[][DIALOG_LINE_CHARS], int16_t maxWidth, uint8_t maxLines, int16_t* lineSpacing,
                      uint8_t firstFont = 0, uint8_t* fontIndex = nullptr)
{
    for(uint8_t f = firstFont; f < DIALOG_FONT_COUNT; f++)
    {
        tft.setFont(*DIALOG_FONTS[f].font);
        *lineSpacing = DIALOG_FONTS[f].spacing;
        const uint8_t count = wrapDialogText(text, lines, maxWidth, maxLines);
        if(fontIndex != nullptr) *fontIndex = f;
        if(count > 0) return count;
    }
    return 0;
}

enum DialogIcon : uint8_t { DIALOG_ICON_NO_EFFECT, DIALOG_ICON_NONE, DIALOG_ICON_SAVE, DIALOG_ICON_COPY, DIALOG_ICON_DONE, DIALOG_ICON_ERROR, DIALOG_ICON_CLEAR, DIALOG_ICON_DUPLICATE };

// Pictograma según lo que dice el mensaje, si hay uno claro
FLASHMEM
DialogIcon dialogIconFor(const char* text)
{
    // la acción no ha tenido efecto: no es un error, pero conviene saberlo
    const char* const noEffect[] = {"NOTHING TO", "CAN NOT BE DUPLICATED", "CAN'T DUPLICATE", "NO ROOM TO DUPLICATE", "CAN'T PASTE", "CAN'T CLEAR", "CAN'T COPY"};
    for(const char* notice : noEffect) if(strstr(text, notice) != nullptr) return DIALOG_ICON_NO_EFFECT;
    const char* const errors[] = {"ERROR", "OUT OF MEMORY", "NOT ENOUGH MEMORY", "NO MEMORY", "NO FREE LANES", "CAN'T LOAD", "CAN'T DUPLICATE", "USB STORAGE NOT FOUND", "USB FLASH DRIVE NOT AVAILABLE"};
    for(const char* error : errors) if(strstr(text, error) != nullptr) return DIALOG_ICON_ERROR;
    if(strstr(text, "CLEARED") != nullptr) return DIALOG_ICON_CLEAR;
    if(strstr(text, "DUPLICATED") != nullptr) return DIALOG_ICON_DUPLICATE;
    if(strstr(text, "SAVED") != nullptr) return DIALOG_ICON_SAVE;
    if(strstr(text, "COP") != nullptr) return DIALOG_ICON_COPY;
    if(strstr(text, "FILLED") != nullptr || strstr(text, "UNDONE") != nullptr || strstr(text, "DONE") != nullptr || strstr(text, "COMPLETED") != nullptr) return DIALOG_ICON_DONE;
    return DIALOG_ICON_NONE;
}

// Aviso superpuesto: un recuadro con el pictograma arriba, si lo hay, y el mensaje debajo
FLASHMEM
void drawDialogNotice(const char* text)
{
    const int16_t BOX_X = 5;
    const int16_t BOX_W = 150;
    const int16_t ICON_H = 22;
    const int16_t ICON_PAD = 7; // aire entre el borde de arriba y el pictograma
    char lines[DIALOG_MAX_LINES][DIALOG_LINE_CHARS];
    int16_t lineSpacing = 15;

    const uint8_t numLines = fitDialogText(text, lines, BOX_W - 12, DIALOG_MAX_LINES, &lineSpacing);
    if(numLines == 0) return;

    const DialogIcon icon = dialogIconFor(text);
    uint16_t color = Green;
    if(icon == DIALOG_ICON_COPY || icon == DIALOG_ICON_DUPLICATE) color = Cyan;
    else if(icon == DIALOG_ICON_NONE || icon == DIALOG_ICON_CLEAR || icon == DIALOG_ICON_NO_EFFECT) color = Orange;
    else if(icon == DIALOG_ICON_ERROR) color = Red;

    const bool hasIcon = (icon != DIALOG_ICON_NONE);
    const int16_t textH = numLines * lineSpacing + 6;
    const int16_t boxH = textH + (hasIcon ? ICON_PAD + ICON_H : 0) + (hasIcon ? 0 : 4);
    const int16_t boxY = DISPLAY_OFFSET + max((int16_t)1, (int16_t)((128 - DISPLAY_OFFSET - boxH) / 2));
    drawDialogFrame(BOX_X, boxY, BOX_W, boxH, color);

    if(hasIcon)
    {
        const int16_t iconY = boxY + ICON_PAD;
        if(icon == DIALOG_ICON_SAVE) drawFloppyIcon(69, iconY, White);
        else if(icon == DIALOG_ICON_COPY) drawPagesIcon(70, iconY, White);
        else if(icon == DIALOG_ICON_DUPLICATE) drawDuplicateIcon(70, iconY, White);
        else if(icon == DIALOG_ICON_CLEAR) drawClearIcon(69, iconY, White);
        else if(icon == DIALOG_ICON_ERROR) drawWarningIcon(68, iconY, Red);
        else if(icon == DIALOG_ICON_NO_EFFECT)
        {
            tft.fillRect(78, iconY + 1, 4, 14, Orange); // exclamación
            tft.fillRect(78, iconY + 18, 4, 4, Orange);
        }
        else drawCheckIcon(69, iconY, color);
    }
    // un error tiene que dar tiempo a leerlo
    if(icon == DIALOG_ICON_ERROR) messageHoldMs = MESSAGE_HOLD_LONG;

    tft.setTextColor(White);
    // sin pictograma, el texto se centra en todo el recuadro; con él, en el hueco bajo el pictograma
    const int16_t textTop = hasIcon ? boxY + ICON_PAD + ICON_H : boxY;
    const int16_t textArea = boxY + boxH - textTop;
    const int16_t firstLineY = textTop + (textArea - (numLines - 1) * lineSpacing) / 2;
    for(uint8_t i = 0; i < numLines; i++)
    {
        tft.setCursor(BOX_X + BOX_W / 2, firstLineY + i * lineSpacing, true);
        tft.print(lines[i]);
    }
}

// Confirmación: recuadro arriba según su tono, el mensaje en el centro y las respuestas abajo
FLASHMEM
void drawDialogQuestion(const char* text, DialogLevel level)
{
    char lines[DIALOG_MAX_LINES][DIALOG_LINE_CHARS];
    int16_t lineSpacing = 15;
    // "PREGUNTA\nDETALLE": el detalle va debajo en una sola línea, con letra más pequeña si no cabe
    const char* detail = strchr(text, '\n');
    char question[DIALOG_MAX_LINES * DIALOG_LINE_CHARS];
    snprintf(question, sizeof(question), "%.*s", detail != nullptr ? (int)(detail - text) : (int)strlen(text), text);
    if(detail != nullptr) detail++;

    uint8_t questionFont = 0;
    const uint8_t numLines = fitDialogText(question, lines, 146, detail != nullptr ? 2 : 3, &lineSpacing, 0, &questionFont);
    // el detalle, con la fuente de la pregunta o la mayor más pequeña con la que cabe en una línea
    char detailLine[1][DIALOG_LINE_CHARS];
    int16_t detailSpacing = lineSpacing;
    uint8_t detailFont = questionFont;
    const bool hasDetail = detail != nullptr && fitDialogText(detail, detailLine, 146, 1, &detailSpacing, questionFont, &detailFont) > 0;
    const int16_t detailGap = hasDetail ? (lineSpacing + detailSpacing) / 2 : 0;

    const bool confirm = (level == DIALOG_CRITICAL || level == DIALOG_CALM);
    const bool critical = (level == DIALOG_CRITICAL);
    const uint16_t color = critical ? Red : (level == DIALOG_LINK ? Cyan : dialogSoftColor());
    const int16_t separatorY = DIALOG_BUTTON_Y - 3;

    // marco superpuesto: tan alto como pide el mensaje, con las respuestas abajo sobre sus encoders.
    // El test de hardware sigue a pantalla completa y sin marco: escribe arriba el botón pulsado.
    int16_t headerH = 0;
    if(critical) headerH = 22;
    else if(confirm) headerH = 12;
    else if(level == DIALOG_LINK) headerH = 20;
    const int16_t textH = numLines * lineSpacing + (hasDetail ? detailSpacing : 0);
    int16_t frameTop = DIALOG_TOP;
    if(level != DIALOG_TEST) frameTop = max(DIALOG_TOP, (int16_t)(separatorY - textH - headerH - 18));
    if(level != DIALOG_TEST) drawDialogFrame(DIALOG_FRAME_X, frameTop, DIALOG_FRAME_W, DIALOG_FRAME_BOTTOM - frameTop, color);

    // cabecera dentro del marco: aviso rojo con su triángulo, CONFIRM tranquilo o el ordenador
    const int16_t headerTop = frameTop + 6;
    if(confirm)
    {
        tft.setFont(Arial_9);
        tft.setTextColor(color);
        const int16_t labelW = tft.strPixelLen("CONFIRM");
        if(critical)
        {
            const int16_t groupX = 80 - (25 + 6 + labelW) / 2;
            drawWarningIcon(groupX, headerTop, Red);
            tft.setCursor(groupX + 25 + 6 + labelW / 2, headerTop + 13, true);
        }
        else tft.setCursor(80, headerTop + 6, true);
        tft.print("CONFIRM");
    }
    else if(level == DIALOG_LINK) drawComputerIcon(67, headerTop);

    tft.setFont(*DIALOG_FONTS[questionFont].font);
    tft.setTextColor(White);
    int16_t areaTop = headerTop + headerH + 2;
    if(level == DIALOG_TEST) areaTop = DIALOG_TOP + 10; // el test escribe el botón pulsado arriba
    const int16_t areaBottom = separatorY - 2;
    const int16_t firstLineY = (areaTop + areaBottom - (numLines - 1) * lineSpacing - detailGap) / 2;
    for(uint8_t i = 0; i < numLines; i++)
    {
        tft.setCursor(80, firstLineY + i * lineSpacing, true);
        tft.print(lines[i]);
    }
    if(hasDetail)
    {
        tft.setFont(*DIALOG_FONTS[detailFont].font);
        tft.setCursor(80, firstLineY + (numLines - 1) * lineSpacing + detailGap, true);
        tft.print(detailLine[0]);
    }
    tft.drawFastHLine(DIALOG_FRAME_X + 5, separatorY, DIALOG_FRAME_W - 10, DarkerGrey);
    tft.drawFastVLine(80, separatorY, DIALOG_FRAME_BOTTOM - 1 - separatorY, DarkerGrey);
}

// Proceso largo: posiciones fijas para que nada se mueva aunque el texto cambie de líneas
const int16_t DIALOG_PROGRESS_BOX_Y = 49;
const int16_t DIALOG_PROGRESS_BOX_H = 38;
const int16_t DIALOG_PROGRESS_ITEM_Y = DIALOG_PROGRESS_BOX_Y + DIALOG_PROGRESS_BOX_H + 8;
const int16_t DIALOG_PROGRESS_TOTAL_Y = DIALOG_PROGRESS_ITEM_Y + 13;

// Marco superpuesto con el pictograma de copia y el mensaje dentro
FLASHMEM
void drawDialogProgressText(const char* text)
{
    char lines[DIALOG_MAX_LINES][DIALOG_LINE_CHARS];
    int16_t lineSpacing = 15;
    const uint8_t numLines = fitDialogText(text, lines, 140, 2, &lineSpacing);
    drawDialogFrame(DIALOG_FRAME_X, DIALOG_TOP, DIALOG_FRAME_W, DIALOG_FRAME_BOTTOM - DIALOG_TOP, Cyan);
    drawPagesIcon(70, DIALOG_TOP + 6, White);
    tft.setTextColor(White);
    const int16_t firstLineY = DIALOG_PROGRESS_BOX_Y + 19 - (numLines - 1) * lineSpacing / 2;
    for(uint8_t i = 0; i < numLines; i++)
    {
        tft.setCursor(80, firstLineY + i * lineSpacing, true);
        tft.print(lines[i]);
    }
}

// Dibuja el mensaje en mayúsculas, en el formato que le corresponde
FLASHMEM
void drawDialogText(const char* msg, bool hasButtons, DialogLevel level = DIALOG_CALM)
{
    char text[DIALOG_MAX_LINES * DIALOG_LINE_CHARS];
    copyUpperCase(text, msg, sizeof(text));
    // se superpone a la pantalla en la que estés; el test de hardware la limpia entera
    if(hasButtons && level == DIALOG_TEST) clearDialogArea();
    else messageHoldMs = MESSAGE_HOLD_DEFAULT;
    if(hasButtons) drawDialogQuestion(text, level);
    else drawDialogNotice(text);
}

// Aviso que forma parte de una pantalla (no es un mensaje temporal): se redibuja con ella
FLASHMEM
void printDialogNotice(const char* msg)
{
    clearDialogArea(); // aquí la pantalla es el aviso: no queda nada de la anterior debajo
    drawDialogText(msg, false);
}

// Mano pulsando con destellos, 25 x 30 px: pulsar un encoder abre la lista de devices
PROGMEM const uint8_t CLICK_ICON_LINES[][4] =
{
    // destellos
    {9, 0, 9, 4}, {0, 1, 3, 4}, {17, 1, 14, 4}, {0, 8, 3, 8}, {14, 8, 17, 8},
    // índice
    {6, 8, 7, 7}, {7, 7, 10, 7}, {10, 7, 11, 8}, {6, 8, 6, 21}, {11, 8, 11, 17},
    // nudillos
    {11, 14, 13, 13}, {13, 13, 14, 13}, {14, 13, 16, 14}, {16, 14, 16, 18},
    {16, 15, 17, 14}, {17, 14, 18, 14}, {18, 14, 20, 15}, {20, 15, 20, 20},
    {20, 17, 21, 15}, {21, 15, 23, 15}, {23, 15, 24, 17}, {24, 17, 24, 24},
    // palma y pulgar
    {24, 24, 21, 28}, {21, 28, 20, 29}, {20, 29, 9, 29}, {9, 29, 6, 27}, {6, 27, 0, 21},
    {0, 21, 0, 20}, {0, 20, 2, 18}, {2, 18, 3, 18}, {3, 18, 6, 21}
};

FLASHMEM
void printAddDeviceNotice()
{
    clearDialogArea();
    for(const auto& line : CLICK_ICON_LINES)
    {
        tft.drawLine(68 + line[0], 31 + line[1], 68 + line[2], 31 + line[3], White);
    }
    drawDialogBubble(5, 83, 150, 26, Orange);
    tft.setFont(Arial_11);
    tft.setTextColor(White);
    tft.setCursor(80, 96, true);
    tft.print("ADD DEVICE");
}

// Fila de un diálogo de progreso: etiqueta, barra y porcentaje
FLASHMEM
void drawDialogProgressRow(const char* label, int16_t y, uint8_t percent, uint16_t color)
{
    const int16_t BAR_X = 44;
    const int16_t BAR_W = 78;
    const int16_t BAR_H = 5;
    const int16_t TEXT_RIGHT = 150;
    tft.fillRect(DIALOG_FRAME_X + 1, y - 2, DIALOG_FRAME_W - 2, 12, Black); // dentro del marco
    tft.setFont(Arial_8);
    tft.setTextColor(LightGrey);
    tft.setCursor(9, y - 1);
    tft.print(label);
    tft.fillRect(BAR_X, y, BAR_W, BAR_H, DarkerGrey);                // parte por completar
    tft.fillRect(BAR_X, y, (int32_t)percent * BAR_W / 100, BAR_H, color); // parte completada
    char text[6];
    snprintf(text, sizeof(text), "%d%%", percent);
    tft.setFont(Arial_9);
    tft.setCursor(TEXT_RIGHT - tft.strPixelLen(text), y - 2);
    tft.print(text);
}

// Separación mínima entre pantallas: redibujar a cada bloque copiado frenaría los archivos pequeños
const uint8_t PROGRESS_FRAME_MS = 40;
elapsedMillis progressFrameTimer;
uint8_t progressItemShown = 0;
uint8_t progressTotalShown = 0;

FLASHMEM
void drawDialogProgressRows(uint8_t itemPercent, uint8_t totalPercent)
{
    drawDialogProgressRow("ITEM", DIALOG_PROGRESS_ITEM_Y, itemPercent, LightGrey);
    drawDialogProgressRow("TOTAL", DIALOG_PROGRESS_TOTAL_Y, totalPercent, Cyan);
    progressItemShown = itemPercent;
    progressTotalShown = totalPercent;
    progressFrameTimer = 0;
}

// Actualiza las dos barras del diálogo que ya está en pantalla
FLASHMEM
void drawDialogProgressBars(uint8_t itemPercent, uint8_t totalPercent)
{
    if(itemPercent == progressItemShown && totalPercent == progressTotalShown) return;
    if(progressFrameTimer < PROGRESS_FRAME_MS) return;
    tft.waitUpdateAsyncComplete();
    drawDialogProgressRows(itemPercent, totalPercent);
    tft.updateScreenAsync();
}

// Recorta una línea con ".." para que quepa en maxWidth con la fuente actual
FLASHMEM
void trimDialogLine(char* line, int16_t maxWidth)
{
    if(tft.strPixelLen(line) <= maxWidth) return;
    const int16_t dotsWidth = tft.strPixelLen("..");
    size_t len = strlen(line);
    while(len > 0 && tft.strPixelLen(line) + dotsWidth > maxWidth) line[--len] = '\0';
    strcat(line, "..");
}

// Diálogo de un proceso largo: título, elemento en curso y las dos barras.
// force = false permite saltarse la pantalla si la anterior es muy reciente, para archivos seguidos.
FLASHMEM
void printProgressDialog(const char* title, const char* item, uint8_t itemPercent, uint8_t totalPercent, bool force)
{
    if(!force && progressFrameTimer < PROGRESS_FRAME_MS) return;
    popUpTimer = 0;
    tft.waitUpdateAsyncComplete();
    messageOn = NORMAL_MESSAGE;

    char titleLine[DIALOG_LINE_CHARS];
    char itemLine[DIALOG_LINE_CHARS];
    copyUpperCase(titleLine, title, sizeof(titleLine));
    copyUpperCase(itemLine, item, sizeof(itemLine));

    tft.setFont(Arial_8); // con la fuente menor, cada línea cabe siempre en el recuadro
    trimDialogLine(titleLine, 140);
    trimDialogLine(itemLine, 140);

    char text[DIALOG_LINE_CHARS * 2];
    if(itemLine[0] != '\0') snprintf(text, sizeof(text), "%s\n%s", titleLine, itemLine);
    else snprintf(text, sizeof(text), "%s", titleLine);

    messageHoldMs = MESSAGE_HOLD_DEFAULT;
    drawDialogProgressText(text);
    drawDialogProgressRows(itemPercent, totalPercent);
    tft.updateScreenAsync();
    tftTimer = 0;
    displayNeedsUpdate = false;
}

// updateBefore: repinta la pantalla antes del mensaje, para que detrás se vea el valor
// ya cambiado (default false en la declaración de eepromManager.h)
FLASHMEM
void printMsg(const char *msg, bool yesNo = false, bool updateBefore, DialogLevel level)
{
    popUpTimer = 0;
    tft.waitUpdateAsyncComplete();
    if(updateBefore == true)
    {
        printHeader();
        displayUI(selMenu);
    }
    const bool exitButton = (yesNo == false && selMenu == COMPUTER_LINK);
    const uint16_t hash = textHash(msg);
    const bool sameNotice = dialogShown == DLG_NOTICE && !yesNo && !exitButton && hash == noticeHash;
    if(updateBefore == false && level != DIALOG_TEST && !sameNotice) dismissPreviousDialog();
    const bool hasButtons = yesNo || exitButton;

    messageOn = yesNo ? YES_NO_MESSAGE : NORMAL_MESSAGE;

    drawDialogText(msg, hasButtons, exitButton ? DIALOG_LINK : level);
    if(!hasButtons && !updateBefore)
    {
        dialogShown = DLG_NOTICE;
        noticeHash = hash;
    }

    // Respuestas abajo del todo, sobre sus encoders
    tft.setFont(Arial_11);
    if(yesNo) {
        drawDialogButton(DIALOG_BUTTON_LEFT_X, "NO", LightGrey);
        drawDialogButton(DIALOG_BUTTON_RIGHT_X, "YES", level == DIALOG_CRITICAL ? Red : dialogSoftColor());
    }
    else if(exitButton)
    {
        drawDialogButton(DIALOG_BUTTON_RIGHT_X, "EXIT", White);
    }

    tft.updateScreenAsync();
    tftTimer = 0;
    displayNeedsUpdate = false;
}

FLASHMEM
void printMicroNudgeMsg()
{
    tft.waitUpdateAsyncComplete();
    // ticks seguidos del encoder: el cuadro anterior es este mismo, y se tapa a sí mismo
    if(dialogShown != DLG_NUDGE) dismissPreviousDialog();
    tft.setFont(Arial_10);

    const int16_t bubbleY = dialogBubbleTop(58);
    messageHoldMs = MESSAGE_HOLD_DEFAULT;
    drawDialogFrame(5, bubbleY, 150, 58, Cyan); // superpuesto al step que se está editando
    dialogShown = DLG_NUDGE;
    tft.setTextColor(White);

    tft.setCursor(80, bubbleY + 15, true);
    tft.print("MICRO STEP NUDGE");

    // pintar los 6 microSteps en una fila horizontal
    const int16_t mW = 20;      // ancho de cada micro step
    const int16_t mH = 14;      // alto de cada micro step
    const int16_t spacing = 3;  // espacio entre ellos
    const int16_t totalW = (mW * 6) + (spacing * 5);
    const int16_t startX = 80 - (totalW / 2);  // centrado
    const int16_t startY = bubbleY + 31;

    for(int ms = 0; ms < 6; ms++)
    {
        int16_t x = startX + (ms * (mW + spacing));

        if(bitRead(pat[selPatt].trk[selTrack].step[selStep].dot, ms))
            tft.fillRoundRect(x, startY, mW, mH, 2, UiHighlight);  // amarillo activo
        else
            tft.fillRoundRect(x, startY, mW, mH, 2, UiTrack);  // gris oscuro inactivo
    }

    tft.updateScreenAsync();
    tftTimer = 0;
    popUpTimer = 0;
    displayNeedsUpdate = false;
    messageOn = NORMAL_MESSAGE;

}


RELATED_TO(CV_IN_CALIBRATION)
FLASHMEM
void printCal()
{
    // Una barra por entrada, con el cero marcado: rango de -5V a +10V aprox. (cvVoct en semitonos)
    const int16_t ROW_H = 17;
    const int16_t TOP = DISPLAY_OFFSET + 9;
    const int16_t BAR_X = 15;
    const int16_t BAR_W = 96;
    const int16_t BAR_H = 9;
    const int16_t MIN_CV = -60;
    const int16_t MAX_CV = 127;
    const int16_t ZERO_X = BAR_X + (-MIN_CV) * BAR_W / (MAX_CV - MIN_CV);
    char label[10];

    for(int i = 0; i < 6; i++)
    {
        const int16_t y = TOP + i * ROW_H;
        const int16_t cv = constrain((int16_t)cvVoct[i], MIN_CV, MAX_CV);
        const int16_t valueX = BAR_X + (cv - MIN_CV) * BAR_W / (MAX_CV - MIN_CV);

        tft.setFont(Arial_9_Bold);
        tft.setTextColor(LightGrey);
        label[0] = 'A' + i;
        label[1] = '\0';
        tft.setCursor(7, y + BAR_H / 2, true);
        tft.print(label);

        tft.fillRoundRect(BAR_X, y, BAR_W, BAR_H, 2, UiMacroTrack);
        if(valueX >= ZERO_X) tft.fillRect(ZERO_X, y, valueX - ZERO_X + 1, BAR_H, UiMacroAccent);
        else tft.fillRect(valueX, y, ZERO_X - valueX + 1, BAR_H, UiMacroAccent);
        tft.drawFastVLine(ZERO_X, y - 1, BAR_H + 2, White);

        tft.setFont(Arial_9);
        tft.setTextColor(White);
        snprintf(label, sizeof(label), "%+.1fV", 10.0f - (cvMemory[i] - cvInOffset[i]) / 17000.0f);
        tft.setCursor(157 - tft.strPixelLen(label), y);
        tft.print(label);
    }

    #ifdef ARK_DEBUG
    // int tempVal = 0;
    // for(int i = 0; i < 6; i++)
    // {
    //     Serial.print(cvMemory[i] - cvInOffset[i]);
    //     Serial.print(", ");
    //     tempVal = tempVal + cvMemory[i] - cvInOffset[i];
    // }
    // Serial.print(" ---> ");
    // Serial.println(tempVal / 6);
    #endif
}

// Botones CLEAR y SAVE del editor de nombres: van con los dos encoders de arriba
const int16_t NAME_BUTTON_W = 66;
const int16_t NAME_BUTTON_H = 22;
const int16_t NAME_BUTTON_Y = 128 - 3 - NAME_BUTTON_H;
const int16_t NAME_BUTTON_LEFT_X = 6;
const int16_t NAME_BUTTON_RIGHT_X = 160 - 6 - NAME_BUTTON_W;
// Dado de 12x12 relleno con cinco puntos huecos, centrado en (cx, cy)
FLASHMEM
void drawDice(int16_t cx, int16_t cy, uint16_t color, uint16_t bg)
{
    const int16_t x = cx - 6;
    const int16_t y = cy - 6;
    tft.fillRoundRect(x, y, 12, 12, 2, color);
    const uint8_t pips[5][2] = {{2, 2}, {8, 2}, {5, 5}, {2, 8}, {8, 8}};
    for (uint8_t i = 0; i < 5; i++) tft.fillRect(x + pips[i][0], y + pips[i][1], 2, 2, bg);
}

RELATED_TO(PROJECT_NAME)
FLASHMEM
void printProjectName(char* charArray = prj.name, const char* title = "PROJECT NAME", int16_t maxChars = MAX_PROJECT_NAME_LENGTH) {

    if (uiSelect > maxChars - 1) uiSelect = maxChars - 1;
    tft.setCursor(80, DISPLAY_OFFSET + 8, true);
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.print(title);
    tft.setFont(Arial_10);

    // Nombre en casillas fijas, con un punto en las libres
    const int16_t SLOT_W = 10;
    const int16_t SLOT_H = 13;
    const int16_t SLOT_X = (160 - maxChars * SLOT_W) / 2;
    const int16_t SLOT_Y = DISPLAY_OFFSET + 19;
    bool nameEnded = false;
    for (int i = 0; i < maxChars; i++) {
        if(charArray[i] == '\0') nameEnded = true;
        const char c = nameEnded ? ' ' : charArray[i];
        const int16_t x = SLOT_X + i * SLOT_W;
        const bool selected = (i == uiSelect);
        if(selected) tft.fillRoundRect(x, SLOT_Y, SLOT_W, SLOT_H, 1, Orange);
        if(c == ' ')
        {
            if(!selected) tft.drawPixel(x + SLOT_W / 2, SLOT_Y + SLOT_H - 3, DarkGrey);
        }
        else
        {
            char label[2] = {c, '\0'};
            tft.setTextColor(selected ? Black : White);
            tft.setCursor(x + SLOT_W / 2, SLOT_Y + SLOT_H / 2, true);
            tft.print(label);
        }
    }

    // Tecla seleccionada: el dado, o el carácter de la casilla actual
    const int currentCharIndex = (nameNavIndex >= 0) ? nameNavIndex : findCharIndex(charArray[uiSelect]);

    // Teclado: dado (dos huecos), 0-9, espacio / A-M / N-Z, 13 columnas
    const int16_t NAME_KEY_PITCH = 12; // 13 x 12 = 156 px: 2 px a cada lado
    const int16_t NAME_KEY_H = 14;
    const int16_t NAME_ROW_PITCH = 15;
    const int16_t NAME_KEYS_X = (160 - 13 * NAME_KEY_PITCH) / 2;
    const int16_t NAME_KEYS_Y = SLOT_Y + SLOT_H + 5;
    for (int i = 0; i < numValidChars; i++) {
        int16_t col, row;
        int16_t span = 1;
        if (i <= SPACE_NAME_INDEX) { row = 0; col = (i == DICE_NAME_INDEX) ? 0 : i + 1; if (i == DICE_NAME_INDEX) span = 2; }
        else { row = (i - SPACE_NAME_INDEX - 1) / 13 + 1; col = (i - SPACE_NAME_INDEX - 1) % 13; }
        const int16_t x = NAME_KEYS_X + col * NAME_KEY_PITCH;
        const int16_t y = NAME_KEYS_Y + row * NAME_ROW_PITCH;
        const int16_t w = span * NAME_KEY_PITCH;
        const bool selected = (i == currentCharIndex);
        if (selected) tft.fillRoundRect(x, y, w, NAME_KEY_H, 2, Orange);
        const uint16_t color = selected ? Black : LightGrey;

        if (i == DICE_NAME_INDEX) {
            drawDice(x + w / 2, y + NAME_KEY_H / 2, color, selected ? Orange : Black);
        } else if (validChars[i] == ' ') {
            // el espacio, dibujado como tecla
            tft.drawFastHLine(x + 2, y + 10, w - 4, color);
            tft.drawFastVLine(x + 2, y + 8, 2, color);
            tft.drawFastVLine(x + w - 3, y + 8, 2, color);
        } else {
            char label[2] = {validChars[i], '\0'};
            tft.setTextColor(color);
            tft.setCursor(x + w / 2, y + NAME_KEY_H / 2, true);
            tft.print(label);
        }
    }

    // Botones CLEAR (encoder de arriba a la izquierda) y SAVE (arriba a la derecha)
    // CLEAR en verde un momento al pulsarlo (nameClear)
    tft.drawRoundRect(NAME_BUTTON_LEFT_X, NAME_BUTTON_Y, NAME_BUTTON_W, NAME_BUTTON_H, 3, messageOn == EDIT_NAME_MESSAGE ? Green : DarkGrey);
    tft.drawRoundRect(NAME_BUTTON_RIGHT_X, NAME_BUTTON_Y, NAME_BUTTON_W, NAME_BUTTON_H, 3, DarkGrey);
    tft.setFont(Arial_11);
    tft.setTextColor(Red);
    tft.setCursor(NAME_BUTTON_LEFT_X + NAME_BUTTON_W / 2, NAME_BUTTON_Y + NAME_BUTTON_H / 2, true);
    tft.print("CLEAR");
    tft.setTextColor(Green);
    tft.setCursor(NAME_BUTTON_RIGHT_X + NAME_BUTTON_W / 2, NAME_BUTTON_Y + NAME_BUTTON_H / 2, true);
    tft.print("SAVE");
}

FLASHMEM void displayTriplets()
{
    // título, centrado en el hueco entre la cabecera y la rejilla
    tft.setCursor(80, 27, true);
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.print("TRIPLETS");

    const int16_t offsetY = 36;
    const int16_t totalW = 148;   // ancho total disponible (37 * 4)
    const int16_t h = 23;
    const int16_t h2 = h - 2;
    const int16_t h3 = h - 8;
    const uint8_t max_ = 127;

    tft.setFont(Arial_10);
    char buffer[5];

    for(int row = 0; row < 4; row++)
    {
        bool isTriplet = bitRead(pat[seq.actPatt[0]].master.triplets, row + (selBank * 4));
        uint8_t cols = isTriplet ? 3 : 4;
        int16_t w = totalW / cols;
        int16_t w2 = w - 2;
        int16_t cx = (w2 / 2) + 1;
        int16_t cy = (h2 / 2) - 2;
        int16_t y = (row * h) + offsetY;

        for(uint8_t col = 0; col < cols; col++)
        {
            uint8_t stepIdx = (row * 4) + col + (selBank * 16);
            int16_t x = col * w;

            uint16_t color, color2, color3;
            const uint8_t show = stepShow(selPatt, selTrack, stepIdx);
            if(show != 0)
            {
                color = White;
                color2 = Green;
                color3 = UiInactive;
                // solo euclidiano: contorno en lugar de relleno
                if(show == 1) tft.fillRoundRect(x, y, w2, h2, 1, UiTrack);
                else tft.drawRoundRect(x, y, w2, h2, 1, UiTrack);
            }
            else
            {
                color = UiInactive;
                color2 = UiInactive;
                color3 = UiTrack;
            }

            if(seq.pos[selTrack] == stepIdx)
                color = Green;
            else if(selStep == stepIdx || bitRead(selectedSteps, stepIdx)  || apply2All == true)
                color = Orange;

            tft.setTextColor(color);
            tft.setCursor(x + cx, y + cy, true);

            // nota
            uint8_t val = pat[selPatt].trk[selTrack].step[stepIdx].note;
            printNoteToBuffer(buffer, val);
            tft.print(buffer);

            // barra de valor
            tft.fillRoundRect(x, y + h3, w2, 6, 1, color3);
            int16_t bar = (w2 * val) / max_;
            if(bar > 2)
                tft.fillRoundRect(x, y + h3, bar, 6, 1, color2);
            else if(bar > 1)
            {
                tft.drawFastVLine(x, y + h3 + 1, 4, color2);
                tft.drawFastVLine(x + 1, y + h3, 6, color2);
            }
            else if(bar > 0)
                tft.drawFastVLine(x, y + h3 + 1, 4, color2);
        }
    }

    // letras de banco
    tft.setFont(Arial_11_Bold);
    for(int i = 0; i < 4; i++)
    {
        if(i == selBank) tft.setTextColor(Orange);
        else if(pat[selPatt].trk[selTrack].size >= ((i + 1) * 16 - 1)) 
        tft.setTextColor(LightGrey);
        else
        tft.setTextColor(UiTrack);
        tft.setCursor(149, (i * h) + offsetY + 3);
        tft.print((char)('A' + i));
    }
}

PROGMEM static const char jonPageName[12][17] = {
    "NOTE",        "NOTE RANDOM",     "NOTE RND RANGE",
    "VELOCITY",    "VELOCITY RANDOM", "VEL RND RANGE",
    "LENGTH",      "LENGTH RANDOM",   "LENGTH RND RANGE",
    "STEP CHANCE", "SLIDE CHANCE",    "ROLL CHANCE" };

// Los encoders de la izquierda recorren las 12 páginas en línea, sin dar la vuelta:
// nombre completo, flechas que se apagan en los extremos y una marca por página, de 3 en 3
FLASHMEM void drawJonTabs()
{
    const uint8_t tabMenu[12] = {NOTE,  NOTE_PROB,    NOTE_RANGE,
                                VELOCITY, VEL_PROB,     VEL_RANGE,
                                LENGTH,   LENGTH_PROB,  LENGTH_RANGE,
                                STEP_CHANCE, SLIDE_CHANCE, ROLL_CHANCE };

    uint8_t idx = 0;
    for(uint8_t i = 0; i < 12; i++) if(tabMenu[i] == selMenu) { idx = i; break; }

    tft.setFont(Arial_10_Bold);
    tft.setTextColor(White);
    tft.setCursor(80, 26, true);
    tft.print(jonPageName[idx]);

    const int16_t arrowY = 26;
    const uint16_t arrowPrev = (idx > 0) ? White : UiTrack;
    const uint16_t arrowNext = (idx < 11) ? White : UiTrack;
    for(int16_t i = 0; i < 4; i++)
    {
        tft.drawFastVLine(3 + i, arrowY - i, (i * 2) + 1, arrowPrev);
        tft.drawFastVLine(156 - i, arrowY - i, (i * 2) + 1, arrowNext);
    }

    const uint8_t group = idx / 3;
    for(uint8_t i = 0; i < 12; i++)
    {
        const uint8_t markGroup = i / 3;
        const int16_t x = 16 + (i * 10) + (markGroup * 3);
        const uint16_t color = (i == idx) ? Orange : ((markGroup == group) ? UiInactive : UiTrack);
        tft.fillRect(x, 34, 9, 3, color);
    }
}

// aqui tenemos la base para el print de parámetros,
FLASHMEM void displayJonMode()
{
    MASTER_TRACK_CHECK

    uint8_t max_ = 127;
    bool drawVal = true;
    drawJonTabs();

    switch(selMenu)
    {
        case NOTE:
            max_ = 127;
            break;
        case VELOCITY:
            max_ = 127;
            break;
        case LENGTH:
            max_ = 127;
            break;
        case STEP_CHANCE:
            drawVal = false;
            break;
        case ROLL_CHANCE:
            drawVal = false;
            break;
        case SLIDE_CHANCE:
            drawVal = false;
            break;
        case NOTE_PROB:
            max_ = 7;
            break;
        case VEL_PROB:
            max_ = 7;
            break;
        case LENGTH_PROB:
            max_ = 7;
            break;
        case LENGTH_RANGE:
            max_ = 31;
            break;
        case VEL_RANGE:
            max_ = 31;
            break;
        case NOTE_RANGE:
            max_ = 31;
            break;
        default:
            break;
    }

    int16_t x, y, bar;
    uint16_t color, color2, color3;
    const int16_t offsetY = 40;
    const int16_t w = 37;       // ancho (posicion)
    const int16_t h = 22;       // alto (pos)
    const int16_t w2 = w - 2;
    const int16_t h2 = h - 2;   // alto (tamaño)
    const int16_t barH = 5;     // alto de la barra
    const int16_t h3 = h2 - barH;   // posición de la barra
    const int16_t cx = (w2 / 2) + 1;  // centro (horizontal)
    const int16_t cy = (h2 / 2) - 2;
    uint8_t val;
    char buffer[5];
    tft.setFont(Arial_10);
    // steps:
    for(int i = 0; i < 16; i++)
    {
        x = (i % 4) * w;
        y = ((i / 4) * h) + offsetY;
        tft.setCursor(x + cx, y + cy, true);

        const uint8_t show = stepShow(selPatt, selTrack, i + (selBank * 16));
        if(show != 0)
        {   // step ON (solo euclidiano: contorno en lugar de relleno)
            color = White;
            color2 = Green;
            color3 = UiInactive;
            if(show == 1) tft.fillRoundRect(x, y, w2, h2, 1, UiTrack);
            else tft.drawRoundRect(x, y, w2, h2, 1, UiTrack);
        }
        else
        {   //step OFF
            color = UiInactive;
            color2 = UiInactive;
            color3 = UiTrack;
        }
        
        if(seq.pos[selTrack] == i + (selBank * 16)) 
            color = Green;
        else if(selStep == (i + (selBank * 16)) || bitRead(selectedSteps, i + (selBank * 16)) == true || apply2All == true) 
            color = Orange;

        tft.setTextColor(color);

        // definir texto según el parámetro:
        switch(selMenu)
        {
            case NOTE:
                val = pat[selPatt].trk[selTrack].step[i + (selBank * 16)].note;
                printNoteToBuffer(buffer, val);
                break;
            case VELOCITY:
                val = pat[selPatt].trk[selTrack].step[i + (selBank * 16)].vel;
                sprintf(buffer, "%d", val);
                break;
            case LENGTH:
                val = pat[selPatt].trk[selTrack].step[i + (selBank * 16)].leng;
                sprintf(buffer, "%d.%d", val / 6, val % 6);
                break;
            case STEP_CHANCE:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].nChance, 0, 7);
                printChanceToBufferShort(buffer, val);
                if(show != 0)
                {
                    color2 = Orange;
                }
                break;
            case ROLL_CHANCE:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].rChance, 0, 7);
                printChanceToBufferShort(buffer, val);
                if(bitRead(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].rChance, STEP_ON_BIT))
                color2 = Orange;
                break;
            case SLIDE_CHANCE:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].sChance, 0, 7);
                printChanceToBufferShort(buffer, val);
                if(bitRead(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].sChance, STEP_ON_BIT))
                color2 = Orange;
                break;
            case NOTE_PROB:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].noteProb, 0, 3);
                sprintf(buffer, "%d", (val * 100) / 7);
                break;
            case VEL_PROB:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].velProb, 0, 3);
                sprintf(buffer, "%d", (val * 100) / 7);
                break;
            case LENGTH_PROB:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].lengProb, 0, 3);
                sprintf(buffer, "%d", (val * 100) / 7);
                break;
            case LENGTH_RANGE:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].lengProb, 3, 5);
                sprintf(buffer, "%d", val);
                break;
            case VEL_RANGE:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].velProb, 3, 5);
                sprintf(buffer, "%d", val);
                break;
            case NOTE_RANGE:
                val = READFROM(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].noteProb, 3, 5);
                sprintf(buffer, "%d", val);
                break;
            default:
                val = 0;
                break;
        }

        tft.print(buffer);

        // dibujar barra de valor / estado:
        if(drawVal == true)
        {
            if(selMenu != LENGTH) // LENGTH se dibuja en segunda pasada
            {
                tft.fillRoundRect(x, y + h3, w2, barH, 1, color3);
                bar = (w2 * val) / max_;
                if(bar > 2)
                tft.fillRoundRect(x, y + h3, bar, barH, 1, color2);
                else if(bar > 1)
                {
                    tft.drawFastVLine(x, y + h3 + 1, barH - 2, color2);
                    tft.drawFastVLine(x + 1, y + h3, barH, color2);
                }
                else if(bar > 0)
                tft.drawFastVLine(x, y + h3 + 1, barH - 2, color2);
            }
        }
        else if(color2 == Orange)
        tft.fillRoundRect(x, y + h3, w2, barH, 1, color2);
    }

    // --- segunda pasada: barras de LENGTH extendidas ---
    if(selMenu == LENGTH)
    {
        for(int i = 0; i < 16; i++)
        {
            uint8_t leng = pat[selPatt].trk[selTrack].step[i + (selBank * 16)].leng;
            if(leng == 0) continue;

            if (stepShow(selPatt, selTrack, i + (selBank * 16)) != 0)
            {
                int16_t stepsSpanned = (leng - 1) / 6;
                int16_t gaps = 0;
                for(int16_t s = 1; s <= stepsSpanned; s++)
                {
                    if((i + s) % 4 != 0)  // no es salto de fila
                        gaps++;
                }
                int16_t totalPx = ((int16_t)w2 * leng) / 6 + gaps * 2;

                int16_t drawn = 0;
                int step = i;
                bool continuesNext;
                int16_t segW, drawW;

                while(drawn < totalPx && step < 16)
                {
                    int16_t sx = (step % 4) * w;
                    int16_t sy = ((step / 4) * h) + offsetY;

                    continuesNext = (drawn + w2 < totalPx) && (step + 1 < 16) && (step % 4 != 3);
                    segW = continuesNext ? (w + 2) : w2; // edit
                    drawW = min((int16_t)(totalPx - drawn), segW);

                    tft.fillRoundRect(sx, sy + h3, drawW, barH, 1, Green);

                    drawn += segW - (2 * continuesNext); // edit
                    step++;
                }
            }
        }
    }

    // letras de banco:
    tft.setFont(Arial_11_Bold);
    for(int i = 0; i < 4; i++)
    {
        if(i == selBank) tft.setTextColor(Orange);
        else if(pat[selPatt].trk[selTrack].size >= (i * 16)) 
        tft.setTextColor(LightGrey);
        else
        tft.setTextColor(UiTrack);

        tft.setCursor(149, (i * h) + offsetY + 3);
        char bank_ = (char)('A' + i);
        tft.print(bank_);
    }
}

// aqui tenemos la base para el print de parámetros,
FLASHMEM void displayMicroGrid()
{
    MASTER_TRACK_CHECK
    // título, centrado en el hueco entre la cabecera y la rejilla:
    tft.setCursor(80, 26, true);
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.print("MICRO STEPS");

    int16_t x, y, x2, y2;
    uint16_t color2; //, color3;
    const int16_t offsetY = 36;
    const int16_t w = 37;       // ancho (posicion)
    const int16_t h = 23;       // alto (pos)
    const int16_t w2 = w - 3;
    const int16_t h2 = h - 3;   // alto (tamaño)

    const int16_t mW = 10;
    const int16_t mH = 9;
    // steps:
    for(int i = 0; i < 16; i++)
    {
        x = 1 + ((i % 4) * w);
        y = ((i / 4) * h) + offsetY;

        const uint8_t show = stepShow(selPatt, selTrack, i + (selBank * 16));
        if(show != 0)
        {   // step ON (solo euclidiano: contorno en lugar de relleno)
            color2 = UiInactive; // gris claro
            if(show == 1) tft.fillRoundRect(x, y, w2, h2, 1, UiTrack);
            else tft.drawRoundRect(x, y, w2, h2, 1, UiTrack);
        }
        else
        {   //step OFF
            color2 = UiTrack;
        }
        
        if(seq.pos[selTrack] == i + (selBank * 16)) 
        {
            tft.drawFastHLine(x, y - 1, w2, Green);
            tft.drawFastHLine(x, y + h2, w2, Green);
            tft.drawFastVLine(x - 1, y, h2, Green);
            tft.drawFastVLine(x + w2, y, h2, Green);
        }
        else if(selStep == (i + (selBank * 16)) || bitRead(selectedSteps, i + (selBank * 16)) == true || apply2All == true) 
        {
            tft.drawFastHLine(x, y - 1, w2, Orange);
            tft.drawFastHLine(x, y + h2, w2, Orange);
            tft.drawFastVLine(x - 1, y, h2, Orange);
            tft.drawFastVLine(x + w2, y, h2, Orange);
        }

        for(int ms = 0; ms < 6; ms++)
        {
            y2 = y + (11 * (ms / 3));
            x2 = x + (12 * (ms % 3));

            if(color2 == UiInactive && bitRead(pat[selPatt].trk[selTrack].step[i + (selBank * 16)].dot, ms) == true)
            tft.fillRoundRect(x2, y2, mW, mH, 1, UiHighlight); // green;
            else
            tft.fillRoundRect(x2, y2, mW, mH, 1, color2);
        }
    }

    // letras de banco:
    tft.setFont(Arial_11_Bold);
    for(int i = 0; i < 4; i++)
    {
        if(i == selBank) tft.setTextColor(Orange);
        else if(pat[selPatt].trk[selTrack].size >= (i * 16) - 1) 
        tft.setTextColor(LightGrey);
        else
        tft.setTextColor(UiTrack);

        tft.setCursor(149, (i * h) + offsetY + 3);
        char bank_ = (char)('A' + i);
        tft.print(bank_);
    }
}

 
// -----------------------------------------------------------------------------
//  Screen
// -----------------------------------------------------------------------------
RELATED_TO(MIDI_THING_CONFIGURATOR)
FLASHMEM void displayMidiThing()
{
    // ---- title ---------------------------------------------------------------
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.setCursor(8, 22);
    tft.print(mtUi.pageTitle());
 
    if (mtUi.page() == MidiThing::PAGE_PORT_EDIT)
    {
        tft.print(' ');
        tft.print(mtUi.selPort() + 1);
    }
 
    // ---- header bar ----------------------------------------------------------
    tft.fillRect(0, 38, 158, 14, UiHeader);
    tft.setTextColor(UiHeaderText);
    tft.setFont(Arial_8_Bold);
    tft.setCursor(8, 41);
    switch(mtUi.page())
    {
        case MidiThing::PAGE_PORT_SELECT:
            tft.print("PORT");
            if(uiSelect > 12) uiSelect = 12;
            break;
        case MidiThing::PAGE_GLOBAL:
            tft.print("FUNCTION");
            if(uiSelect > 5) uiSelect = 6;
            break;
        case MidiThing::PAGE_PORT_EDIT:
            tft.print("PARAM");
            if(uiSelect > 5) uiSelect = 3;
            break;
    }
    tft.setCursor(100, 41);
    tft.print("VALUE");
 
    tft.drawLine(94, 52, 94, 127, UiTableLine);
    tft.drawLine(94, 51, 94, 38, UiTableHeadLine);
 
    // ---- rows ----------------------------------------------------------------
    tft.setFont(Arial_8);
 
    const uint8_t count = mtUi.itemCount();
    int16_t first = uiSelect - 3;                       // same scroll rule as displayModList
    if (first < 0) first = 0;
    if (first > count - 6) first = (count > 6) ? count - 6 : 0;
 
    char label[16];
    char buf[MidiThing::VALUE_BUF];
 
    for (uint8_t r = 0; r < 6 && (first + r) < count; r++)
    {
        const uint8_t i = first + r;
        const int16_t y = 56 + r * 12;
 
        tft.setTextColor(i == uiSelect ? Orange : White);
        // Left column
        tft.setCursor(4, y);

        if (mtUi.isBackRow(i))
        {
            tft.setCursor(4, y);
            tft.print("< BACK");
        }
        else if (mtUi.page() == MidiThing::PAGE_PORT_SELECT)
        {
            snprintf(label, sizeof(label), "PORT %02u", i + 1);
            tft.print(label);
            tft.setCursor(98, y);
            tft.print(mtUi.value(i, buf, sizeof(buf)));
        }
        else
        {
            tft.print(mtUi.label(i));
            tft.setCursor(98, y);
            tft.print(mtUi.value(i, buf, sizeof(buf)));
        }

      
    }

    #ifdef ARK_DEBUG
    Serial.println("refresco tft midithing config");
    #endif
}

// ─── Tiras de p-locks de la lista (CONFIG + MOD) ───────────────────────────
// Los p-locks están en pat (PSRAM): leerlos en cada fotograma son cientos de fallos de caché.
// Se guarda la altura de la barra de cada step, de 0 (sin p-lock) a 9, en 4 bits: dos steps por byte,
// 32 bytes por lane. Se relee todo al entrar en el menú o al cambiar de pista, patrón o tamaño, y un lane
// cuando cambia su parámetro; además se refresca un lane asignado por fotograma, en rueda, para que las
// ediciones aparezcan sin tener que avisar desde cada sitio que escribe p-locks. Los lanes sin parámetro no se leen.
static uint8_t plockStripHeights[MAX_MOD_LANES][MAX_STEPS / 2];
static uint8_t plockStripParam[MAX_MOD_LANES];

FLASHMEM
uint8_t plockStripHeight(uint8_t lane, uint8_t step)
{
    const uint8_t b = plockStripHeights[lane][step >> 1];
    return (step & 1) ? (b >> 4) : (b & 0x0F);
}

FLASHMEM
void readPlockStrip(uint8_t lane, uint8_t param, int16_t steps)
{
    plockStripParam[lane] = param;
    // relativa al máximo real del parámetro, como las barras del device: con máximo 3, un 3 llena la barra
    const int16_t range = max((int)(masterSelect ? maxVal[param] : paramMaxFor(selTrack, param)), 1);
    for(int16_t step = 0; step < steps; step++)
    {
        const uint8_t value = masterSelect ? pat[selPatt].master.step[step].lanes[lane]
                                           : pat[selPatt].trk[selTrack].step[step].lanes[lane];
        const uint8_t h = (value == USE_STORED_VALUE) ? 0 : constrain(1 + (int16_t)value * 8 / range, 1, 9);
        uint8_t& b = plockStripHeights[lane][step >> 1];
        b = (step & 1) ? ((b & 0x0F) | (h << 4)) : ((b & 0xF0) | h);
    }
}

FLASHMEM
uint8_t plockStripLaneParam(uint8_t lane)
{
    return masterSelect ? masterLaneFlags[lane].param : laneFlags[selTrack][lane].param;
}

// Se llama una vez por fotograma desde printPlocks, antes de pintar
FLASHMEM
void refreshPlockStrips(int16_t steps)
{
    static elapsedMillis sinceLastFrame = 1000;
    static uint8_t cachedTrack = 0xFF;
    static uint8_t cachedPatt = 0xFF;
    static int16_t cachedSteps = -1;
    static uint8_t nextLane = 0;

    const uint8_t track = masterSelect ? MAX_TRACKS : selTrack;
    // más de un momento sin pintar la lista: venimos de otra pantalla, los p-locks pueden haber cambiado
    const bool full = sinceLastFrame > 200 || track != cachedTrack || selPatt != cachedPatt || steps != cachedSteps;
    sinceLastFrame = 0;
    if(full)
    {
        cachedTrack = track;
        cachedPatt = selPatt;
        cachedSteps = steps;
        for(uint8_t lane = 0; lane < MAX_MOD_LANES; lane++)
        {
            const uint8_t param = plockStripLaneParam(lane);
            if(param != NO_PARAM) readPlockStrip(lane, param, steps);
            else plockStripParam[lane] = NO_PARAM;
        }
        return;
    }

    // lane con el parámetro cambiado: al momento
    for(uint8_t lane = 0; lane < MAX_MOD_LANES; lane++)
    {
        const uint8_t param = plockStripLaneParam(lane);
        if(param != plockStripParam[lane])
        {
            if(param != NO_PARAM) readPlockStrip(lane, param, steps);
            else plockStripParam[lane] = NO_PARAM;
        }
    }

    // en rueda: el siguiente lane asignado
    for(uint8_t n = 0; n < MAX_MOD_LANES; n++)
    {
        const uint8_t lane = nextLane;
        nextLane = (nextLane + 1) % MAX_MOD_LANES;
        if(plockStripParam[lane] != NO_PARAM)
        {
            readPlockStrip(lane, plockStripParam[lane], steps);
            break;
        }
    }
}

// Mini curva de un lane: una barra por step con p-lock, línea base en el resto y el step actual marcado
FLASHMEM
void drawPlockLaneStrip(uint8_t lane, int16_t steps, int16_t x, int16_t y, int16_t w, bool selected)
{
    const int16_t playStep = seq.playIng ? (masterSelect ? seq.pos[MASTER_TRACK] : seq.pos[selTrack]) : -1;
    const bool thinSteps = steps > w / 2; // a menos de 2 columnas por step, cada p-lock se ensancha a 2
    const uint16_t barColor = selected ? Orange : Green;
    uint8_t previousH = 0;

    // línea base de una vez; las barras y el cursor la tapan donde toca
    tft.drawFastHLine(x, y + 9, w, DarkGrey);
    for(int16_t col = 0; col < w; col++)
    {
        // una columna puede cubrir varios steps: vale el primero con p-lock, para no perder ninguno
        const int16_t firstStep = col * steps / w;
        const int16_t lastStep = max(firstStep, (int16_t)((col + 1) * steps / w - 1));
        uint8_t h = 0;
        for(int16_t step = firstStep; step <= lastStep && h == 0; step++) h = plockStripHeight(lane, step);
        const uint8_t barH = (h == 0 && thinSteps) ? previousH : h;
        previousH = h;

        if(playStep >= firstStep && playStep <= lastStep) tft.drawFastVLine(x + col, y, 10, White);
        else if(barH) tft.drawFastVLine(x + col, y + 10 - barH, barH, barColor);
    }
}

RELATED_TO(MOD_LANE_LIST)
FLASHMEM void printPlocks()
{
    tft.setTextColor(White);
    tft.setFont(Arial_11_Bold);
    tft.setCursor(80, 30, true);
    tft.println("PARAMETER LOCKS");
    char buffer[40];
    uiSelect = constrain(uiSelect, 0, MAX_MOD_LANES - 1);

    const uint8_t VISIBLE = 6;
    const int16_t ROW_H = 14;
    const int16_t TOP = 43;
    const int16_t NAME_X = 21;
    // 32 columnas: 16, 32 y 64 steps caben exactos y el cursor avanza a ritmo regular
    const int16_t STRIP_X = 121;
    const int16_t STRIP_W = 32;
    const uint8_t init = constrain(uiSelect - 5, 0, MAX_MOD_LANES - VISIBLE);
    const int16_t steps = 1 + (masterSelect ? pat[selPatt].master.size : pat[selPatt].trk[selTrack].size);
    refreshPlockStrips(steps);

    for(uint8_t i = init; i < init + VISIBLE; i++)
    {
        const int16_t y = TOP + (i - init) * ROW_H;
        const bool selected = (i == uiSelect);
        const bool assigned = (masterSelect ? pat[selPatt].master.paramId[i] : pat[selPatt].trk[selTrack].paramId[i]) != NO_PARAM;

        // fila seleccionada: fondo redondeado, como los bocadillos
        if(selected) tft.fillRoundRect(0, y - 2, 156, ROW_H, 3, UiCell);

        tft.setFont(Arial_8_Bold);
        tft.setTextColor(selected ? Orange : (assigned ? White : DarkGrey));
        sprintf(buffer, "%02d", i + 1);
        tft.setCursor(10, y + 4, true);
        tft.print(buffer);

        tft.setFont(Arial_10);
        tft.setCursor(NAME_X, y);
        if(assigned == false)
        {
            tft.setTextColor(selected ? Orange : DarkGrey);
            tft.print("unassigned");
            continue;
        }
        selLane = i;
        printMasterToBuffer(buffer, MOD_LANE_PARAM);
        tft.setTextColor(selected ? Orange : White);
        tft.print(buffer);

        // un nombre largo se corta limpio antes de la curva
        tft.fillRect(STRIP_X - 2, y - 2, STRIP_W + 2, ROW_H, selected ? UiCell : Black);
        if(plockStripParam[i] != NO_PARAM) drawPlockLaneStrip(i, steps, STRIP_X, y, STRIP_W, selected);
    }

    drawScrollArrows(init > 0, init + VISIBLE < MAX_MOD_LANES, 38); // por debajo del título
}

FLASHMEM
void displayUI(uint8_t m)
{
    // this function selects the interface to draw on the display
    
    if(specialUi == true)
    {
        switch(m)
        {
            case CV_IN_CALIBRATION:
                printCal();
                // Serial.print("PRINT CAL!");
                break;
            case SCALE_EDITOR:
            case SCALE_EDITOR_2:
                printScale();
                break;
            case PROJECT_NAME:
                printProjectName();
                break;
            case MACRO_MENU:
                printMacros();
                break;
            case MIXER_MENU:
                printMixer();
                if(fxInternal(BUS_AUX1) || fxInternal(BUS_AUX2))
                {
                    // 3 páginas: mixer, delay, reverb. Menos 1 si solo hay un efecto interno
                    uint8_t pages = 1 + (fxInternal(BUS_AUX1) && fxInternal(BUS_AUX2));
                    printCirclePage(0, pages);
                }
                break;
            case DEVICE_MENU:
                printDevice();
                break;
            case PART_SELECT_MENU:
                printPart();
                break;
            case LOAD_DEVICE_2:
                listChannelPresets(uiSelect);
                break;
            case WAVETABLE_LOAD:
                printWavetableList();
                break;
            case SAMPLE_LOADER:
                printSamplePool();
                break;
            case MOVE_TRACK:
                printMoveTrack();
                break;
            case LOAD_PROJECT:
            case SAVE_PROJECT:
            case LOAD_TEMPLATE:
            case ERASE_PROJECT:
                printProjectList();
                break;
            case SAMPLES_ON_MICROSD:
            case SAMPLES_ON_MICROSD_2:
                printSampleSelect();
                break;
            case SAVE_DEVICE:
            case DEVICE_NAME:
            {
                char trackTitle[16];
                sprintf(trackTitle, "Track %d", selTrack + 1);
                printProjectName(chan[selTrack].devPresetName, trackTitle, MAX_PROJECT_NAME_LENGTH - 1); // cabe un carácter menos
            }
                break;
            case CHORDS_TRACK:
            {
                printChordTrack();
            }
                break;
            case ALL_TRACKS_VIEW:
                drawAllTracks();
                break;

            case MIDI_MONITOR:
                drawMidiMonitor();
                break;
            
            case TUNER_MENU:
                drawTuner();
                break;
            
            case SCOPE_MENU:
                drawScope();
                break;
            case MOD_LIST:
                displayModList();
                break;
           
            case DEVICE_ADD:
                printSelectDevice(false);
                break;
            case DEVICE_FX_ADD:
                printSelectDevice(true);
                break;
            case MICRO_GRID:
                displayMicroGrid();
                break;
            case TRIPLETS:
                displayTriplets();
                break;
            case AUDIO_USAGE:
                printCpu();
                break;
            case ROUTING_MATRIX:
                displayRouting();
                break;
            case MIDI_THING_CONFIGURATOR:
                displayMidiThing();
                break;
            case MOD_LANE_LIST:
                printPlocks();
                break;
            default:
                displayList();
                break;
        }
    }
    else
    {
        if(menu.getCurrentMenu()->id == STEP_MENU_JON)
            displayJonMode();
        else displayMenu(menu);

    }
}

// Aviso breve de "relleno hecho", común a Fill Track y Fill Pattern
FLASHMEM
void printFilledMsg(const char* what)
{
    char text[24];
    snprintf(text, sizeof(text), "%s FILLED", what);
    tft.waitUpdateAsyncComplete();
    dismissPreviousDialog();
    drawDialogText(text, false);
    tft.updateScreenAsync();
    tftTimer = 0;
    popUpTimer = 0;
    messageOn = FAST_MESSAGE;
    displayNeedsUpdate = false;
}

FLASHMEM
void shiftMsg(uint8_t key_, const char* item)
{
    // Para mensajes de dos líneas, centrar cada línea por separado
    const char* line1 = nullptr;
    const char* line2 = nullptr;

    tft.waitUpdateAsyncComplete();
    bool updateBeforeMsg = true;
    switch(key_)
    {
        case BUTT_BANK_A:
            line1 = "Copy";
            updateBeforeMsg = false;
            break;
        case BUTT_BANK_C:
            line1 = item;
            line2 = "cleared";
            updateBeforeMsg = true;
            break;
        case BUTT_GRID_1:
            line1 = "Random";
            line2 = "layer";
            break;
        case BUTT_GRID_2:
            line1 = "Random";
            line2 = "range layer";
            break;
     
        case BUTT_GRID_4:
            line1 = "Clock";
            line2 = "division";
            break;
        
        case BUTT_GRID_6:
            line1 = "Slide";
            break;
        case BUTT_GRID_7:
            line1 = "Roll";
            break;
        
        case BUTT_GRID_9:
            if(seq.forceTriplet == true)
            {
                line1 = "Force";
                line2 = "triplets";
            }
            else
            {
                line1 = "Force";
                line2 = "triplets OFF";
            }
            updateBeforeMsg = false;
            break;
       
        case BUTT_GRID_11:
            line1 = item; // ya trae el mensaje completo: qué se ha duplicado y adónde
            updateBeforeMsg = false;
            break;
        case BUTT_GRID_13:
            if(selMenu == PART_SELECT_MENU)
            line1 = "Parts";
            else return;
            break;
        case BUTT_GRID_14:
            if(selMenu == PART_SELECT_MENU_NO_EDIT)
            {
                line1 = "Edit";
                line2 = "part";
            }
            else return;
            break;
        case BUTT_GRID_15:
            line1 = "Legato";
            updateBeforeMsg = false;
            break;
        case BUTT_GRID_16:
            line1 = "Master &";
            line2 = "chords";
            break;
        default:
            return;
            break;
    }

    if(updateBeforeMsg == true)
    {
        printHeader();
        displayUI(selMenu);
    }
    else dismissPreviousDialog();

    char joined[48];
    snprintf(joined, sizeof(joined), "%s%s%s", line1 ? line1 : "", line2 ? " " : "", line2 ? line2 : "");
    drawDialogText(joined, false);
    // el de duplicar dice qué steps y adónde: medio segundo más para leerlo
    if(key_ == BUTT_GRID_11) messageHoldMs = MESSAGE_HOLD_DEFAULT + 500;

    tft.updateScreenAsync();
    tftTimer = 0;
    popUpTimer = 0;
    messageOn = FAST_MESSAGE;
    displayNeedsUpdate = false;
}



#endif