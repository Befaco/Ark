// ROUTING MATRIX: sustituye a Gate Out, Device Out (TRACK CONFIG) y Mixer Mode (MIXER CONFIG).
// Se abre desde PROJECT CONFIG > Routing, y sola al añadir un device que necesita salida (CV, RAW).
// Filas de CV/AUDIO: T01-T16, AUX1 (envío de reverb), AUX2 (envío de delay), SUB y MIX;
// columnas: salidas 1-8, S (SUB) y M (MIX). Filas de GATE: G01-G16, CLK y RST; columnas: salidas de gate 1-8,
// R y C (los jacks de reset y clock). Las rutas de los tracks se guardan en chan[].deviceOut, chan[].trigOut y
// prj.trackOuts; las de los buses en ext.mixOuts y las del clock y el reset en ext.CROuts (EXTRA.DAT, ver
// connectMasterMixer en audioElements.h y setTtriggOut en hardware.h).
#pragma once

namespace rt
{
    const uint8_t AN = MAX_TRACKS + 4;          // filas de CV/AUDIO
    const uint8_t GN = MAX_TRACKS + 2;          // filas de GATE: los tracks, CLK y RST
    const uint8_t GHEAD = AN, GFIRST = AN + 2;  // la fila de números de GATE ocupa dos huecos
    const uint8_t TOTAL = AN + 2 + GN;
    const uint8_t ROW_AUX1 = MAX_TRACKS, ROW_AUX2 = MAX_TRACKS + 1, ROW_SUB = MAX_TRACKS + 2, ROW_MIX = MAX_TRACKS + 3;
    const uint8_t COL_S = 8, COL_M = 9;
    const int16_t X0 = 31, ROWH = 12, CELL = 9, BODY = 31, HEADH = 21, BOTTOM = 126, PITCH = 13;
    const uint8_t MAX_VISIBLE = 10;

    enum Ask : uint8_t { ASK_NONE, ASK_STEREO, ASK_PAIR78, ASK_OVERWRITE, ASK_GATE, ASK_SUB, ASK_MIX, ASK_NODEV };

    bool gates = false;   // false: CV/AUDIO; true: GATE
    uint8_t row = 0, col = 0, top = 0;
    uint8_t ask = ASK_NONE, askRow = 0, askOut = 0;
    bool askRight = false;
    int8_t destRow = -1;  // destino S o M que se termina de poner tras encender SUB o MIX
    uint8_t destCol = 0;
    bool asked = false;   // la respuesta ha dejado otra pregunta en pantalla
    bool drawFirst = false; // la pregunta pinta antes la matriz (al volver de la lista de devices)
    int8_t devRow = -1;   // celda de un track sin device: al elegir su device se vuelve a ella (routingDeviceChosen)
    uint8_t devCol = 0;
    bool moreBelow = false; // la matriz sigue por debajo (lo calcula displayRouting, la cabecera se pinta después)
    uint16_t usedColor = 0; // celda apagada de una salida usada por otro (cell), se calcula una vez por repintado

    // filas AUX1, AUX2, SUB, MIX y buses MIX, AUX1, AUX2, SUB: el mismo orden girado una posición (sin tablas en RAM)
    static_assert(BUS_MIX == 0 && BUS_AUX1 == 1 && BUS_AUX2 == 2 && BUS_SUB == 3, "orden de routeBus");
    inline uint8_t busOfRow(uint8_t r) { return (r - MAX_TRACKS + 1) & 3; }
    inline uint8_t rowOfBus(uint8_t b) { return MAX_TRACKS + ((b + 3) & 3); }
    const uint8_t NCOLS = 10;
    // columnas de GATE: 0-7 las gates 1-8, 8 el jack R y 9 el jack C (salidas 16 y 17 de triggMap)
    inline uint8_t gateOutOfCol(uint8_t c) { return c < 8 ? c : c == 8 ? GATE_JACK_R : GATE_JACK_C; }
    // fuente de una fila de GATE en triggMap: el track, GATE_SRC_CLK o GATE_SRC_RST
    inline uint8_t gateSrc(uint8_t r) { return r < MAX_TRACKS ? r : r + 1; }
    inline uint8_t slotOf() { return gates ? GFIRST + row : row; }
    inline int16_t colX(uint8_t c) { return X0 + c * PITCH; }
    inline bool isCv(uint8_t r) { return r < MAX_TRACKS && (deviceInfo[r] & IS_CV); }
    // estéreo o mono: los devices estéreo y los buses pueden ir a una salida (solo L) o a una pareja
    inline bool flex(uint8_t r) { return r >= MAX_TRACKS || stereo[r]; }
    // los tracks sin device de audio o CV (vacíos o solo MIDI) no tienen celdas de CV/AUDIO
    inline bool hasOut(uint8_t r) { return r >= MAX_TRACKS || ((deviceInfo[r] & IS_DEVICE) && !(deviceInfo[r] & IS_MIDI_ONLY)); }

    FLASHMEM void rowLabel(char* buf, bool gateRow, uint8_t r)
    {
        PROGMEM static const char busName[4][5] = {"AUX1", "AUX2", "SUB", "MIX"};
        if(gateRow) { if(r < MAX_TRACKS) sprintf(buf, "G%02d", r + 1); else strcpy(buf, r == MAX_TRACKS ? "CLK" : "RST"); }
        else if(r < MAX_TRACKS) sprintf(buf, "T%02d", r + 1);
        else strcpy(buf, busName[r - MAX_TRACKS]);
    }

    // fila dueña de una salida de audio, o -1: un bus (ext.mixOuts) o un track (prj.trackOuts)
    FLASHMEM int8_t owner(uint8_t o)
    {
        const uint8_t bus = busAtOut(o);
        if(bus < NUM_ROUTE_BUSES) return rowOfBus(bus);
        const uint8_t code = prj.trackOuts[o];
        if(code == 0) return -1;
        return (code - 1) % MAX_TRACKS;
    }

    // celdas que no existen: un track sin device, ninguna; un CV solo va a salidas; S, los canales y los AUX;
    // M, todos menos MIX
    FLASHMEM bool avail(uint8_t r, uint8_t c)
    {
        if(!hasOut(r)) return false;
        if(c < 8) return true;
        if(isCv(r)) return false;
        if(c == COL_S) return r < ROW_SUB;
        return r != ROW_MIX;
    }

    // destino apagado: SUB o MIX sin ruta que llegue a una salida
    FLASHMEM bool offCol(uint8_t c)
    {
        return (c == COL_S && !busOn(BUS_SUB)) || (c == COL_M && !busOn(BUS_MIX));
    }

    // 0 apagada, 1 mono, 2 L de una pareja, 3 R
    FLASHMEM uint8_t cellOn(uint8_t r, uint8_t c)
    {
        if(c < 8)
        {
            if(r >= MAX_TRACKS)
            {
                const uint8_t bus = busOfRow(r);
                const int8_t l = busOut(bus, false), rr = busOut(bus, true);
                if(l == c) return rr == c + 1 ? 2 : 1;
                return rr == c ? 3 : 0;
            }
            const uint8_t code = prj.trackOuts[c];
            const uint8_t next = c < 7 ? prj.trackOuts[c + 1] : 0;
            if(code == r + 1) return next == r + 1 + MAX_TRACKS ? 2 : 1;
            return code == r + 1 + MAX_TRACKS ? 3 : 0;
        }
        if(r < MAX_TRACKS)
        {
            if(c == COL_S) return chan[r].deviceOut == 9;
            return chan[r].deviceOut == 0 && !isCv(r);
        }
        return c == COL_S ? busToSub(busOfRow(r)) : busToMix(busOfRow(r));
    }

    // ---------- scroll ----------
    FLASHMEM uint8_t layout(uint8_t from, uint8_t* slots, int16_t* ys)
    {
        uint8_t n = 0;
        int16_t y = BODY;
        for(uint8_t s = from; s < TOTAL && n < MAX_VISIBLE;)
        {
            const bool head = s == GHEAD;
            if(y + (head ? 17 : CELL) > BOTTOM) break;
            slots[n] = s; ys[n] = y; n++;
            y += head ? HEADH : ROWH;
            s += head ? 2 : 1;
        }
        return n;
    }

    inline uint8_t skipHead(uint8_t v) { return (v == GHEAD || v == GHEAD + 1) ? GFIRST : v; }

    // deja una fila de contexto encima y debajo de la elegida; de CV/AUDIO a GATE baja igual que el resto,
    // con la fila de números de los gates en medio (la de arriba cambia a la de los gates cuando sube del todo)
    FLASHMEM void scroll()
    {
        const uint8_t s = slotOf();
        if(s < top + 1) top = s > 0 ? s - 1 : 0;
        if(top == GHEAD || top == GHEAD + 1) top = GHEAD - 1; // encima de G01: MIX y la fila de números
        uint8_t slots[MAX_VISIBLE];
        int16_t ys[MAX_VISIBLE];
        for(;;)
        {
            const uint8_t n = layout(top, slots, ys);
            const uint8_t last = slots[n - 1];
            if(s < last || (last >= TOTAL - 1 && s <= last)) break;
            top = skipHead(top + 1);
        }
    }

    // ---------- preguntas ----------
    FLASHMEM void question(uint8_t kind, const char* text)
    {
        ask = kind;
        asked = true;
        printMsg(text, true, drawFirst);
    }

    FLASHMEM void setDest(uint8_t r, uint8_t c);

    // tras encender SUB o MIX, termina de poner el destino que se había elegido
    FLASHMEM void continueDest()
    {
        if(destRow < 0) return;
        const uint8_t r = destRow;
        destRow = -1;
        setDest(r, destCol);
    }

    FLASHMEM void applyOuts(uint8_t r, uint8_t o, bool right)
    {
        if(r < MAX_TRACKS) routeTrackToOuts(r, o, right);
        else routeBusToOuts(busOfRow(r), o, right);
        continueDest();
    }

    // si alguna salida es de otra fuente, pregunta antes de quitársela
    FLASHMEM void assignOuts(uint8_t r, uint8_t o, bool right)
    {
        int8_t users[2] = {-1, -1};
        uint8_t busy = 0, firstBusy = 0;
        for(uint8_t k = 0; k <= right; k++)
        {
            const int8_t w = owner(o + k);
            if(w < 0 || w == r) continue;
            if(busy == 0) firstBusy = o + k;
            busy++;
            if(users[0] < 0) users[0] = w;
            else if(users[0] != w) users[1] = w;
        }
        if(busy == 0) { applyOuts(r, o, right); return; }
        askRow = r; askOut = o; askRight = right;
        char who[2][6];
        rowLabel(who[0], false, users[0]);
        if(users[1] >= 0) rowLabel(who[1], false, users[1]);
        char text[64];
        if(busy == 2) snprintf(text, sizeof(text), "OVERWRITE OUTPUTS %d-%d?\nUSED BY %s%s%s", o + 1, o + 2, who[0], users[1] >= 0 ? " & " : "", users[1] >= 0 ? who[1] : "");
        else snprintf(text, sizeof(text), "OVERWRITE OUTPUT %d?\nUSED BY %s", firstBusy + 1, who[0]);
        question(ASK_OVERWRITE, text);
    }

    // S o M: si el destino está apagado, pregunta si encenderlo; con NO no cambia nada
    FLASHMEM void setDest(uint8_t r, uint8_t c)
    {
        if(c == COL_S && !busOn(BUS_SUB))
        {
            destRow = r; destCol = c;
            if(busToMix(BUS_SUB)) question(ASK_MIX, "MIXER IS OFF|TURN ON AND ROUTE TO 7-8?"); // SUB va a un MIX apagado
            else question(ASK_SUB, "SUBMIX IS NOT ROUTED|ROUTE TO MAIN MIX?");
            return;
        }
        if(c == COL_M && !busOn(BUS_MIX))
        {
            destRow = r; destCol = c;
            question(ASK_MIX, "MIXER IS OFF|TURN ON AND ROUTE TO 7-8?");
            return;
        }
        if(r < MAX_TRACKS) routeTrackToBus(r, c == COL_S ? 9 : 0);
        else routeBusInternal(busOfRow(r), c == COL_S ? MIXOUT_GROUP : MIXOUT_MASTER);
    }

    // pone (o < GATE_OUTS) o quita (o == GATE_OUTS) la salida de gate o de una fuente
    FLASHMEM void setGateOut(uint8_t src, uint8_t o)
    {
        if(src < MAX_TRACKS) { chan[src].trigOut = o < GATE_OUTS ? o + 1 : 0; return; }
        // clock y reset: 0 su jack; si no, la salida + 1 (como trigOut); GATE_DEST_NONE ninguna
        const uint8_t ownJack = src == GATE_SRC_CLK ? GATE_JACK_C : GATE_JACK_R;
        const uint8_t d = o >= GATE_OUTS ? GATE_DEST_NONE : o == ownJack ? 0 : o + 1;
        if(src == GATE_SRC_CLK) setClockDest(d);
        else setResetDest(d);
    }

    FLASHMEM void gatesChanged()
    {
        setTtriggOut(false);
        writeTrigg();
    }

    FLASHMEM void applyGate(uint8_t r, uint8_t c)
    {
        const uint8_t o = gateOutOfCol(c), src = gateSrc(r), other = triggMap[o];
        if(other != GATE_SRC_NONE && other != src) setGateOut(other, GATE_OUTS);
        setGateOut(src, o);
        gatesChanged();
    }

    FLASHMEM void clickAudio()
    {
        const uint8_t r = row, c = col;
        if(!hasOut(r))
        {
            // track sin device: ofrece elegirlo y, al hacerlo, volver a esta celda
            askRow = r; askOut = c;
            question(ASK_NODEV, "No device.|Select device?");
            return;
        }
        if(!avail(r, c)) return;
        const uint8_t on = cellOn(r, c);
        if(c >= 8)
        {
            if(on && !offCol(c))
            {
                // un track siempre tiene destino: se cambia eligiendo otro. Un bus se queda sin ruta
                if(r >= MAX_TRACKS) routeBusInternal(busOfRow(r), 0);
                return;
            }
            setDest(r, c);
            return;
        }
        if(on)
        {
            // una pareja pierde solo esa salida y queda en mono por la otra; un mono se queda sin salida
            // (un track vuelve al mixer; un CV, sin salida)
            if(on == 2) applyOuts(r, c + 1, false);
            else if(on == 3) applyOuts(r, c - 1, false);
            else if(r < MAX_TRACKS) routeTrackToBus(r, 0);
            else routeBusInternal(busOfRow(r), 0);
            return;
        }
        if(!flex(r)) { assignOuts(r, c, false); return; }
        // la salida elegida es L y pregunta por R en la siguiente; en la 8, por la pareja 7-8
        askRow = r; askOut = c;
        char text[40];
        if(c < 7)
        {
            snprintf(text, sizeof(text), "ASSIGN R CHANNEL TO OUTPUT %d?", c + 2);
            question(ASK_STEREO, text);
        }
        else question(ASK_PAIR78, "USE 7 AND 8 AS STEREO PAIR?");
    }

    FLASHMEM void clickGate()
    {
        const uint8_t r = row, c = col, src = gateSrc(r);
        const uint8_t other = triggMap[gateOutOfCol(c)];
        if(other == src)
        {
            setGateOut(src, GATE_OUTS);
            gatesChanged();
            return;
        }
        if(other != GATE_SRC_NONE)
        {
            askRow = r; askOut = c;
            char who[6], text[44];
            rowLabel(who, true, other < MAX_TRACKS ? other : other - 1);
            if(c < 8) snprintf(text, sizeof(text), "OVERWRITE GATE OUT %d?\nUSED BY %s", c + 1, who);
            else snprintf(text, sizeof(text), "OVERWRITE %s OUT?\nUSED BY %s", gateOutOfCol(c) == GATE_JACK_C ? "CLOCK" : "RESET", who);
            question(ASK_GATE, text);
            return;
        }
        applyGate(r, c);
    }

    // ---------- dibujo ----------
    FLASHMEM uint16_t blend565(uint16_t a, uint16_t b) // (a + 3b) / 4 por canal
    {
        const uint16_t r = (((a >> 11) & 31) + 3 * ((b >> 11) & 31)) >> 2;
        const uint16_t g = (((a >> 5) & 63) + 3 * ((b >> 5) & 63)) >> 2;
        const uint16_t bl = ((a & 31) + 3 * (b & 31)) >> 2;
        return (r << 11) | (g << 5) | bl;
    }

    FLASHMEM void roundBox(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c)
    {
        tft.fillRect(x + 1, y, w - 2, h, c);
        tft.fillRect(x, y + 1, w, h - 2, c);
    }

    FLASHMEM void frameBox(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c)
    {
        tft.drawFastHLine(x + 1, y, w - 2, c);
        tft.drawFastHLine(x + 1, y + h - 1, w - 2, c);
        tft.drawFastVLine(x, y + 1, h - 2, c);
        tft.drawFastVLine(x + w - 1, y + 1, h - 2, c);
    }

    // on: 0 apagada, 1 mono, 2 L (con puente hasta R), 3 R. sel: 0, 1 cursor, 2 cursor en salida ocupada
    // onColor: Green, o Cyan en las filas de devices de CV
    FLASHMEM void cell(int16_t x, int16_t y, uint8_t on, uint8_t sel, bool used, bool dim, uint16_t onColor)
    {
        // destino apagado: cuadro hueco; verde si la fuente ya va ahí (guardada, sin sonar)
        if(dim) frameBox(x, y, CELL, CELL, on ? onColor : DarkGrey);
        else roundBox(x, y, CELL, CELL, on ? onColor : used ? usedColor : DarkGrey); // usada: 3/4 de DarkerGrey
        // pareja estéreo: puente hasta el cuadro de R, con una hendidura de 2 px arriba y abajo
        if(on == 2) tft.fillRect(x + CELL, y + 2, PITCH - CELL, CELL - 4, onColor);
        if(sel) frameBox(x - 1, y - 1, CELL + 2, CELL + 2, sel == 2 ? Red : Orange);
    }

    FLASHMEM void sectionHead(bool gateSec, int16_t y, bool band)
    {
        tft.setFont(Arial_8_Bold);
        tft.setTextColor(White);
        tft.setCursor(1, y);
        tft.print("SRC");
        PROGMEM static const char audioCols[NCOLS + 1] = "12345678SM"; // una letra por columna
        PROGMEM static const char gateCols[3] = "RC";
        for(uint8_t c = 0; c < NCOLS; c++)
        {
            const int16_t x = colX(c);
            const bool here = band && c == col;
            if(here) tft.fillRect(x - 2, y - 1, CELL + 4, 11, DarkerGrey);
            // en los temas donde Yellow y Orange son el mismo color (Dark, Pinky, Brighty), los números van en Blue
            // (morado en Brighty y Pinky) para que se vea la columna elegida
            tft.setTextColor(here ? Orange : (!gateSec && offCol(c)) ? DarkGrey : Yellow != Orange ? Yellow : Blue);
            const char name[2] = {gateSec && c >= 8 ? gateCols[c - 8] : audioCols[c], 0};
            tft.setCursor(x + (CELL >> 1) - tft.strPixelLen(name) / 2, y);
            tft.print(name);
        }
    }
}

// cabecera: a la izquierda la fila elegida (T05, AUX1, MIX, CLK...), como T07 en las de DEVICE; después el
// nombre del track, un triángulo y el destino en naranja. Si no cabe, se recorta el nombre, nunca el destino.
// Las flechas de scroll, a la derecha
FLASHMEM
void drawRoutingHeader()
{
    using namespace rt;
    const bool up = top > 0, down = moreBelow;
    const uint8_t r = row;
    const bool bold = uiBold || UiHeaderText == Black;
    const ILI9341_t3_font_t& small = bold ? Arial_9_Bold : Arial_10; // la letra que cabe con NO DEVICE

    // caja de la izquierda
    char box[6], name[MAX_PROJECT_NAME_LENGTH + 1], dest[8];
    PROGMEM static const char busName[4][9] = {"REVERB", "DELAY", "SUBMIX", "MAIN MIX"};
    if(r < MAX_TRACKS) sprintf(box, "T%02d", r + 1);
    else rowLabel(box, gates, r);

    // nombre: el del track (devPresetName, como en las otras cabeceras), 10 letras como máximo
    if(r < MAX_TRACKS)
    {
        strncpy(name, chan[r].devPresetName, 10);
        name[10] = 0;
        for(int8_t i = strlen(name) - 1; i >= 0 && name[i] == ' '; i--) name[i] = 0;
    }
    else strcpy(name, gates ? (r == MAX_TRACKS ? "CLOCK" : "RESET") : busName[r - MAX_TRACKS]);

    // destino: en audio, la salida (5 o 5-6), SUB, MIX u OFF; en gates, GATE 1-8, JACK R o C, u OFF
    strcpy(dest, "OFF");
    if(gates)
    {
        const uint8_t src = gateSrc(r);
        for(uint8_t o = 0; o < GATE_OUTS; o++)
        {
            if(triggMap[o] != src) continue;
            if(o < 8) sprintf(dest, "GATE %d", o + 1);
            else strcpy(dest, o == GATE_JACK_R ? "JACK R" : "JACK C");
            break;
        }
    }
    else
    {
        // su salida (la L, o mono): la de un track está en chan[].deviceOut, la de un bus en ext.mixOuts
        bool out = false;
        const int8_t o = r < MAX_TRACKS
            ? ((chan[r].deviceOut >= 1 && chan[r].deviceOut <= 8) ? chan[r].deviceOut - 1 : -1)
            : busOut(busOfRow(r), false);
        const uint8_t on = o >= 0 ? cellOn(r, o) : 0;
        if(on != 0)
        {
            if(on == 2) sprintf(dest, "%d-%d", o + 1, o + 2);
            else sprintf(dest, "%d", o + 1);
            out = true;
        }
        if(!out)
        {
            if(r < MAX_TRACKS)
            {
                if(chan[r].deviceOut == 9) strcpy(dest, "SUB");
                else if(!isCv(r) && hasOut(r)) strcpy(dest, "MIX");
            }
            else if(busToMix(busOfRow(r))) strcpy(dest, "MIX");
            else if(busToSub(busOfRow(r))) strcpy(dest, "SUB");
        }
    }

    // caja: AUX1, AUX2 y SUB con la letra pequeña para que quepan
    tft.drawFastVLine(39, 0, HEADER_H, Black);
    tft.setTextColor(UiHeaderText);
    tft.setFont((box[0] == 'A' || box[0] == 'S') ? small : HEADER_FONT);
    tft.setCursor(20, HEADER_TEXT_Y, true);
    tft.print(box);

    // nombre ▸ destino, centrado entre la caja y las flechas. Un track sin device, solo NO DEVICE (con OFF no cabe)
    const int16_t X0 = 42, X1 = 148, GAP = 3, TRI = 4;
    tft.setFont(small);
    if(!gates && r < MAX_TRACKS && !rt::hasOut(r))
    {
        tft.setCursor((X0 + X1) / 2, HEADER_TEXT_Y, true);
        tft.print("NO DEVICE");
    }
    else
    {
        const int16_t dw = tft.strPixelLen(dest);
        int16_t nw = tft.strPixelLen(name);
        for(int8_t len = strlen(name); len > 1 && nw + 2 * GAP + TRI + dw > X1 - X0;)
        {
            name[--len] = 0;
            while(len > 1 && name[len - 1] == ' ') name[--len] = 0;
            nw = tft.strPixelLen(name);
        }
        const int16_t total = nw + 2 * GAP + TRI + dw;
        int16_t x = max(X0, (int16_t)((X0 + X1) / 2 - total / 2));
        tft.setCursor(x + nw / 2, HEADER_TEXT_Y, true);
        tft.print(name);
        x += nw + GAP;
        for(int16_t k = 0; k < TRI; k++) tft.drawFastVLine(x + k, HEADER_TEXT_Y - 3 + k, 7 - 2 * k, UiHeaderText);
        x += TRI + GAP;
        tft.setCursor(x + dw / 2, HEADER_TEXT_Y, true);
        tft.print(dest);   // con el color de texto de la cabecera, como el nombre
    }

    for(int16_t k = 0; k < 4; k++)
    {
        if(up) tft.drawFastHLine(154 - k, 3 + k, 2 * k + 1, UiHeaderText);
        if(down) tft.drawFastHLine(154 - k, 13 - k, 2 * k + 1, UiHeaderText);
    }
}

FLASHMEM
void displayRouting()
{
    using namespace rt;
    uint8_t slots[MAX_VISIBLE];
    int16_t ys[MAX_VISIBLE];
    const uint8_t n = layout(top, slots, ys);
    moreBelow = slots[n - 1] < TOTAL - 1;
    const bool stickyGates = top >= GFIRST;
    sectionHead(stickyGates, 20, gates == stickyGates);

    // colores que no cambian en todo el repintado
    usedColor = blend565(Black, DarkerGrey);
    const uint16_t faintColor = blend565(DarkerGrey, Black);
    // fuentes de GATE (tracks, CLK, RST) que salen por algún sitio: una pasada por triggMap, no una por fila
    uint32_t gateRouted = 0;
    for(uint8_t o = 0; o < GATE_OUTS; o++) gateRouted |= 1UL << triggMap[o];

    char label[6];
    tft.setFont(Arial_8);
    for(uint8_t i = 0; i < n; i++)
    {
        const uint8_t slot = slots[i];
        const int16_t y = ys[i];
        if(slot == GHEAD) { sectionHead(true, y + 10, gates); tft.setFont(Arial_8); continue; }
        const bool gateRow = slot >= GFIRST;
        const uint8_t r = gateRow ? slot - GFIRST : slot;
        const bool isSel = gates == gateRow && row == r;
        // bandas de fila y columna; en la fila elegida la de columna solo añade la línea de debajo de la banda
        if(isSel)
        {
            roundBox(0, y - 1, 160, CELL + 2, DarkerGrey);
            tft.drawFastHLine(colX(col) - 2, y + CELL + 1, CELL + 4, DarkerGrey);
        }
        else if(gates == gateRow) tft.fillRect(colX(col) - 2, y - 1, CELL + 4, ROWH, DarkerGrey);

        rowLabel(label, gateRow, r);
        // en gris: un bus apagado, un track sin device en su fila de CV/AUDIO, o una fila de GATE sin salida
        const bool busOff = gateRow ? !(gateRouted & (1UL << gateSrc(r)))
                                    : (r >= MAX_TRACKS ? !busOn(busOfRow(r)) : !hasOut(r));
        // los devices de CV, en su fila de CV/AUDIO y en la de GATE, van en Cyan
        const bool cv = isCv(r);
        const uint16_t onColor = cv ? Cyan : Green;
        tft.setTextColor(isSel ? UiMenuSelected : busOff ? DarkGrey : cv ? Cyan : UiMenuText);
        tft.setCursor(1, y + 1);
        tft.print(label);

        for(uint8_t c = 0; c < NCOLS; c++)
        {
            const int16_t x = colX(c);
            const bool here = isSel && c == col;
            if(gateRow)
            {
                const uint8_t user = triggMap[gateOutOfCol(c)], src = gateSrc(r);
                const bool busy = here && user != GATE_SRC_NONE && user != src;
                if(busOff)
                {
                    // fila de GATE sin salida: cuadros muy tenues, como un track sin device (el cursor sigue
                    // en rojo sobre una salida usada por otra fuente)
                    roundBox(x, y, CELL, CELL, faintColor);
                    if(here) frameBox(x - 1, y - 1, CELL + 2, CELL + 2, busy ? Red : Orange);
                    continue;
                }
                cell(x, y, user == src, busy ? 2 : here, user != GATE_SRC_NONE, false, onColor);
                continue;
            }
            if(!hasOut(r))
            {
                // track sin device: cuadros muy tenues (1/4 de DarkerGrey sobre el fondo)
                roundBox(x, y, CELL, CELL, faintColor);
                if(here) frameBox(x - 1, y - 1, CELL + 2, CELL + 2, Orange);
                continue;
            }
            if(!avail(r, c))
            {
                if(here) frameBox(x - 1, y - 1, CELL + 2, CELL + 2, Orange);
                continue;
            }
            const int8_t w = c < 8 ? owner(c) : -1;
            const bool busy = here && w >= 0 && w != r;
            cell(x, y, cellOn(r, c), busy ? 2 : here, w >= 0, c >= 8 && offCol(c), onColor);
        }
    }
}

// al entrar desde fuera: en la T del track elegido, con el cursor en su destino; desde el master, en MIX,
// con el cursor en su primera salida
FLASHMEM
void routingEnter()
{
    using namespace rt;
    gates = false;
    ask = ASK_NONE;
    destRow = -1;
    row = masterSelect ? ROW_MIX : selTrack;
    col = COL_M;
    if(row == ROW_MIX)
    {
        col = 6;
        for(uint8_t o = 0; o < 8; o++) if(cellOn(ROW_MIX, o)) { col = o; break; }
    }
    else
    {
        const uint8_t d = chan[row].deviceOut;
        if(d >= 1 && d <= 8) col = d - 1;
        else if(d == 9) col = COL_S;
        else if(isCv(row)) col = 0;
    }
    top = 0;
    scroll();
}

// como antes Device Out: al añadir un device de CV o RAW, en su fila y en su salida o la primera libre de la 1 a la 7
FLASHMEM
void openDeviceOutMenu()
{
    setMenu(ROUTING_MATRIX, true);
    routingEnter();
    specialUi = true;
    rt::col = 0;
    if(chan[selTrack].deviceOut >= 1 && chan[selTrack].deviceOut <= 8) rt::col = chan[selTrack].deviceOut - 1;
    else for(uint8_t o = 0; o < 7; o++)
    {
        if(rt::owner(o) < 0) { rt::col = o; break; }
    }
    rt::scroll();
    displayNeedsUpdate = true;
}

namespace rt
{
    // orden de las filas: T01-T16, AUX1, AUX2, SUB, MIX, G01-G16, CLK, RST
    inline uint8_t linear() { return gates ? AN + row : row; }
    inline void setLinear(uint8_t v) { gates = v >= AN; row = gates ? v - AN : v; }

    // el track seleccionado sigue a la fila: T y G, su track; AUX, SUB, MIX, CLK y RST, el master
    FLASHMEM void followRow()
    {
        if(row < MAX_TRACKS) { if(masterSelect || selTrack != row) selectTrack(row); }
        else if(!masterSelect) selectTrack(MAX_TRACKS);
    }
}

// al elegir track fuera de la matriz (TRACK + pad, PREV/NEXT del panel...): la fila va a su T, o a su G si
// estamos en las de GATE; el master, a MIX si no está ya en AUX, SUB, MIX, CLK o RST. La columna se queda.
// Con una pregunta en pantalla no se mueve: la respuesta es para la fila que la hizo
FLASHMEM
void routingFollowTrack()
{
    using namespace rt;
    if(ask != ASK_NONE) return;
    if(masterSelect) { if(row < MAX_TRACKS) { gates = false; row = ROW_MIX; } }
    else row = selTrack;
    scroll();
    displayNeedsUpdate = true;
}

// encoders de la izquierda (0): filas, de T01 a RST sin dar la vuelta; de la derecha (1): columnas
FLASHMEM
void routingTurn(uint8_t enc, int8_t amount)
{
    using namespace rt;
    if(enc == 0)
    {
        setLinear(constrain((int16_t)linear() + amount, 0, AN + GN - 1));
        followRow();
    }
    else col = constrain((int16_t)col + amount, 0, NCOLS - 1);
    scroll();
}

FLASHMEM
void routingClick()
{
    rt::destRow = -1;
    if(rt::gates) rt::clickGate();
    else rt::clickAudio();
}

// PREV y NEXT del core: fila anterior o siguiente en el mismo orden que el encoder, dando la vuelta de RST a T01
FLASHMEM
void routingPrevNext(int8_t dir)
{
    using namespace rt;
    const uint8_t n = AN + GN;
    setLinear((linear() + n + dir) % n);
    followRow();
    scroll();
}

// respuesta a una pregunta de la matriz: YES con los encoders de la derecha, NO con los de la izquierda
FLASHMEM
void routingAnswer(bool yes)
{
    using namespace rt;
    const uint8_t k = ask;
    ask = ASK_NONE;
    switch(k)
    {
        case ASK_STEREO:
            assignOuts(askRow, askOut, yes);
            break;
        case ASK_PAIR78:
            if(yes) assignOuts(askRow, 6, true);
            else assignOuts(askRow, 7, false);
            break;
        case ASK_OVERWRITE:
            if(yes) applyOuts(askRow, askOut, askRight);
            else destRow = -1;
            break;
        case ASK_GATE:
            if(yes) applyGate(askRow, askOut);
            break;
        case ASK_SUB:
            if(yes) { routeBusInternal(BUS_SUB, MIXOUT_MASTER); continueDest(); }
            else destRow = -1;
            break;
        case ASK_MIX:
            if(yes) assignOuts(ROW_MIX, 6, true);
            else destRow = -1;
            break;
        case ASK_NODEV:
            if(yes)
            {
                setMenu(DEVICE_ADD, true); // la lista de devices del track (el de la fila)
                devRow = askRow;
                devCol = askOut;
            }
            break;
    }
}

// salir de la lista de devices sin elegir: ya no se vuelve a la matriz (setMenu)
FLASHMEM
void routingForgetDevice()
{
    rt::devRow = -1;
}

// device elegido tras "SELECT DEVICE?" de la matriz: vuelve a la celda que se pinchó y hace el clic, con las
// preguntas de siempre (R, OVERWRITE, SUB...). Un CV pinchado en S o M va a la primera salida libre, sin
// asignarla. true si había que volver (el que llama no abre su menú de después)
FLASHMEM
bool routingDeviceChosen()
{
    using namespace rt;
    if(devRow < 0 || masterSelect || devRow != selTrack) { devRow = -1; return false; }
    const uint8_t r = devRow, c = devCol;
    devRow = -1;
    setMenu(ROUTING_MATRIX, true); // routingEnter
    specialUi = true;
    gates = false;
    row = r;
    col = c;
    destRow = -1;
    if(isCv(r) && c >= 8)
    {
        col = 0;
        for(uint8_t o = 0; o < 7; o++) if(owner(o) < 0) { col = o; break; }
    }
    scroll();
    // se pinta la matriz; si el clic pregunta algo (R, OVERWRITE...), la pregunta la pinta antes y el diálogo
    // queda encima (printMsg quita displayNeedsUpdate para que no lo tape)
    displayNeedsUpdate = true;
    if(!(isCv(r) && c >= 8) && hasOut(r))
    {
        drawFirst = true;
        clickAudio();
        drawFirst = false;
    }
    return true;
}

// la respuesta ha dejado otra pregunta: no hay que cerrar el diálogo
FLASHMEM
bool routingAskedAgain()
{
    const bool a = rt::asked && rt::ask != rt::ASK_NONE;
    rt::asked = false;
    return a;
}

#ifdef TEST_SYSEX
// lectura de la matriz para el test por SysEx (testSysex.h, comando ROUTING)
FLASHMEM
void tsxRoutingText(char* s, size_t len)
{
    // Los scripts (test_routing*.py) leen el formato de antes de EXTRA.DAT, así que se traduce:
    // route = 0x40 | bits (1 SUB al MIX, 2 AUX1 al MIX, 4 AUX1 al SUB, 8 AUX2 al MIX, 0x10 AUX2 al SUB);
    // outs = prj.trackOuts con los buses como códigos 33 + bus * 2 (+1 su R), bus 0 MIX, 1 SUB, 2 AUX1, 3 AUX2;
    // clk y rst = 0 su jack, 1-8 gate, 9 el otro jack, 15 ninguna
    const uint8_t route = 0x40 | busToMix(BUS_SUB) | busToMix(BUS_AUX1) << 1 | busToSub(BUS_AUX1) << 2
        | busToMix(BUS_AUX2) << 3 | busToSub(BUS_AUX2) << 4;
    auto oldDest = [](uint8_t d) -> int { return d == GATE_DEST_NONE ? 15 : d > GATE_JACK_R ? 9 : d; };
    int n = snprintf(s, len, "route=%d on=%d clk=%d rst=%d seen=%lx legacy=%d cur=%d,%d,%d ask=%d mst=%d trk=%d dnu=%d outs=",
        route, busOn(BUS_MIX) | busOn(BUS_SUB) << 1 | busOn(BUS_AUX1) << 2 | busOn(BUS_AUX2) << 3,
        oldDest(clockDest()), oldDest(resetDest()), (unsigned long)tsxGateSeen, tsxLegacyMix, rt::gates, rt::row, rt::col, rt::ask, masterSelect, selTrack, displayNeedsUpdate);
    static const uint8_t scriptBus[NUM_ROUTE_BUSES] = {0, 2, 3, 1}; // MIX, AUX1, AUX2, SUB en el orden de los scripts
    for(uint8_t o = 0; o < 8; o++)
    {
        bool right;
        const uint8_t bus = busAtOut(o, &right);
        const int code = bus < NUM_ROUTE_BUSES ? 33 + scriptBus[bus] * 2 + right : prj.trackOuts[o];
        n += snprintf(s + n, len - n, o ? ",%d" : "%d", code);
    }
    n += snprintf(s + n, len - n, " dev=");
    for(uint8_t t = 0; t < MAX_TRACKS; t++) n += snprintf(s + n, len - n, t ? ",%d" : "%d", chan[t].deviceOut);
    n += snprintf(s + n, len - n, " trig=");
    for(uint8_t t = 0; t < MAX_TRACKS; t++) n += snprintf(s + n, len - n, t ? ",%d" : "%d", chan[t].trigOut);
    n += snprintf(s + n, len - n, " map=");
    for(uint8_t o = 0; o < GATE_OUTS; o++) n += snprintf(s + n, len - n, o ? ",%d" : "%d", triggMap[o]);
}

// conexiones de audio reales, para comprobar que siguen a los datos (comando WIRING)
struct TsxCord : public AudioConnection
{
    const AudioStream* source() const { return isConnected ? src : nullptr; }
    uint8_t sourceOut() const { return src_index; }
};

FLASHMEM
static int8_t tsxTrackOf(const AudioStream* s, bool& right)
{
    for(uint8_t t = 0; t < MAX_TRACKS; t++)
    {
        if(waves[t] != NULL)
        {
            if(s == &waves[t]->getOutputStream()) { right = false; return t; }
            if(s == &waves[t]->getOutputStream2()) { right = true; return t; }
        }
        if(wavesFx[t] != NULL)
        {
            if(s == &wavesFx[t]->getOutputStream()) { right = false; return t; }
            if(s == &wavesFx[t]->getOutputStream2()) { right = true; return t; }
        }
    }
    return -1;
}

// w: por salida, - libre, B<n> salida n del masterMixer, T<t>L / T<t>R track por su vca, C<t> track directo
// (CV), V vca sin fuente, ? otra cosa. g: por track (hex), bit 0 L al MIX, 1 L al SUB, 2 R al MIX, 3 R al SUB.
// fx: reverb y delay internos conectados. ret: retornos con ganancia, bit 0 rev al MIX, 1 rev al SUB,
// 2 del al MIX, 3 del al SUB. st, cv, dv: máscaras de stereo[], IS_CV e IS_DEVICE
FLASHMEM
void tsxWiringText(char* s, size_t len)
{
    int n = snprintf(s, len, "w=");
    for(uint8_t o = 0; o < 8; o++)
    {
        if(o) n += snprintf(s + n, len - n, ",");
        const TsxCord& c = static_cast<const TsxCord&>(outCord[o]);
        const AudioStream* a = c.source();
        bool right = false;
        if(a == nullptr) n += snprintf(s + n, len - n, "-");
        else if(a == &masterMixer) n += snprintf(s + n, len - n, "B%d", c.sourceOut());
        else if(a == &vca[o])
        {
            const AudioStream* in = static_cast<const TsxCord&>(vcaInCord[o]).source();
            const int8_t t = in ? tsxTrackOf(in, right) : -1;
            if(t >= 0) n += snprintf(s + n, len - n, "T%d%c", t + 1, right ? 'R' : 'L');
            else n += snprintf(s + n, len - n, in ? "V?" : "V");
        }
        else
        {
            const int8_t t = tsxTrackOf(a, right);
            if(t >= 0) n += snprintf(s + n, len - n, "C%d", t + 1);
            else n += snprintf(s + n, len - n, "?");
        }
    }
    n += snprintf(s + n, len - n, " g=");
    for(uint8_t t = 0; t < MAX_TRACKS; t++)
    {
        const uint8_t g = (masterMixer.tsxGain(t, 0) > 0) | (masterMixer.tsxGain(t, 3) > 0) << 1
            | (masterMixer.tsxGain(t + 20, 0) > 0) << 2 | (masterMixer.tsxGain(t + 20, 3) > 0) << 3;
        n += snprintf(s + n, len - n, "%x", g);
    }
    const bool rev = static_cast<const TsxCord&>(fxCord1).source() != nullptr;
    const bool del = static_cast<const TsxCord&>(delCord2).source() != nullptr;
    const uint8_t ret = (masterMixer.tsxGain(16, 0) > 0) | (masterMixer.tsxGain(16, 3) > 0) << 1
        | (masterMixer.tsxGain(18, 0) > 0) << 2 | (masterMixer.tsxGain(18, 3) > 0) << 3;
    uint16_t st = 0, cv = 0, dv = 0;
    for(uint8_t t = 0; t < MAX_TRACKS; t++)
    {
        st |= stereo[t] << t;
        cv |= ((deviceInfo[t] & IS_CV) != 0) << t;
        dv |= ((deviceInfo[t] & IS_DEVICE) && !(deviceInfo[t] & IS_MIDI_ONLY)) << t;
    }
    snprintf(s + n, len - n, " fx=%d,%d ret=%x st=%x cv=%x dv=%x s2m=%d", rev, del, ret, st, cv, dv,
        masterMixer.getSubToMaster());
}
#endif
