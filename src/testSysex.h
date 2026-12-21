#ifndef test_sysex_h
#define test_sysex_h 1

// Sistema de test por SysEx sobre USB MIDI. Solo se compila con #define TEST_SYSEX (main.cpp):
// sin él este fichero no se incluye y los enganches de UI.h / main.cpp desaparecen.
//
// Simula la interfaz por el mismo camino que un dedo:
//  - botones del core (BUTT_TEMPO..BUTT_PREV, clicks de encoder incluidos): máscara sobre
//    coreButtons justo después de la lectura física (readCoreButt), así el debounce, los
//    flancos, buttonTimer y el long press funcionan igual. Mientras el test lo tiene
//    pulsado, el pin real no lo puede contradecir; al soltarlo vuelve el botón real.
//  - botones y encoders del controller (BUTT_SHIFT..ENC_CHANCE): eventos en la cola de
//    readController(), igual que los mensajes del controller (que solo manda cambios).
//  - encoders del core (ENC_CORE_4..ENC_SELECT): pasos sumados al contador de cuadratura.
//
// Mensajes: F0 7D 'A' 'R' 'K' 'T' <cmd> <data...> F7  ('T' = test)
//   01 PING
//   02 BUTTON <id> <action> [<ms lo7> <ms hi7>]
//        id = enum controls (tukraEnums.h); action 0 = soltar, 1 = pulsar,
//        2 = pulsar y soltar tras ms (por defecto 100 ms; long press = ms > LONG_PRESS)
//   03 ENC    <id> <dir> <steps> [<ms lo7> <ms hi7>]
//        id = ENC_NOTE..ENC_CHANCE o ENC_CORE_4..ENC_SELECT; dir 0 = -, 1 = +;
//        un paso cada ms (por defecto 150 ms, sin aceleración; < 70 ms acelera)
//   04 STATE  -> texto "clave=valor ..." con el estado de la UI
//   05 RESET  suelta todo lo virtual y vacía las colas
//   06 CLOCK  <n lo7> <n hi7> <interval ms lo7> <hi7> [<width ms>]
//        n pulsos en la entrada de clock (eurorack), uno cada interval ms, alto durante
//        width ms (por defecto 5); n = 0 para. La lectura real vuelve al terminar.
//   07 RESETIN <action> [<ms lo7> <ms hi7>]
//        entrada de reset: 0 = suelta (vuelve el pin real), 1 = alto, 2 = pulso de ms
//        (por defecto 10 ms)
// Lecturas:
//   08 TRACK  <t>  -> mute, solo, mem, upd, sync, fill, pos, patt, size, laned, on (steps 1-16 encendidos), leng1
//   09 LANES  <t>  -> "lane:param:modo:valor" del patrón activo; valor = trkScn (-1 si no está ahí)
//   0A SYS    [<reset>] -> cpu, cpumax (décimas de %), mem, memmax (bloques de audio), memtotal,
//        temp (décimas de grado), proj (lastProject: 0 si la última carga falló o no hay),
//        heap (bytes libres de RAM2). reset = 1: tras leer, pone a cero los máximos
//   0B CRASH  [<clear>] -> crash=0, o crash=1 addr cfsr hfsr bfar mmfar del último fallo (el CrashReport
//        del Teensy: sobrevive a un reinicio, no a un apagado). addr: con addr2line y firmware.elf da la
//        función y la línea. clear = 1: lo borra tras leerlo
//   0C DEVICES -> "t:device:fx:out ..." de las 16 pistas (enums devices / devEffects, salida de chan[])
//   0D PROJECT -> proj, nombre (espacios como _), tempo (centésimas), fv, mezclador, reverb, patrón, part
//   0E MLANES  -> "lane:param:modo" de los lanes del master track del patrón que suena
//   0F ROUTING [<clear>] -> matriz de ruteo, con el formato de antes de EXTRA.DAT (se traduce de ext): outs
//        (prj.trackOuts con los buses como códigos 33-40), route (0x40 | bits de las rutas internas), on (buses
//        encendidos, bit = routeBus), dev y trig (chan[].deviceOut / trigOut de las 16 pistas), clk y rst
//        (destino del clock y el reset), map (triggMap, salidas 0-17: 16 jack R, 17 jack C), seen (salidas de gate activadas desde
//        el último clear), legacy (Mixer Mode antiguo convertido al cargar, -1 si no), cur (gates,fila,col),
//        ask (pregunta abierta). clear = 1: tras leer, pone seen a 0 y legacy a -1
// Respuesta: F0 7D 'A' 'R' 'K' 'T' <cmd | 0x40> <status> <texto ASCII> F7
//   10 WIRING -> conexiones de audio reales: w (fuente de cada salida física), g (ganancias de cada track
//        hacia MIX y SUB), fx (reverb y delay internos conectados), ret (retornos), st, cv, dv (máscaras),
//        s2m (el mixer suma SUB al master tras el compresor)
//   11 NOTES  -> "t:len:gate:midi:note:act" de las 16 pistas: lengControl (micro steps que le quedan a la nota),
//        gate (bit de triggOut), midi (lastGateMidiIn: nota MIDI abierta), note, act (trackActivity). Para buscar
//        notas colgadas
//   12 TIMES  [<reset>] -> tiempos en µs (reloj de ciclos, con las interrupciones de audio dentro, que es
//        lo que espera el resto del loop): loops, loopavg, loopmax, over (vueltas de más de 1400 µs),
//        paints, paintavg, paintmax (printHeader + displayUI + arranque del envío a la TFT, en main.cpp).
//        No cuentan las vueltas que atienden un SysEx. reset = 1: tras leer, pone todo a cero
//   status 0 = OK, 1 = ERROR

extern uint8_t selPage;   // definida en UI.h, que se incluye después

extern uint16_t keyStepRef;   // UI.h, se incluye después

void tsxRoutingText(char* s, size_t len);   // routingMatrix.h, se incluye después
void tsxWiringText(char* s, size_t len);    // routingMatrix.h

// NOTES: fuera del namespace para poder ser friend de sequencer
FLASHMEM void tsxNotesText(char* s, size_t len)
{
    int k = 0;
    s[0] = 0;
    for (uint8_t t = 0; t < MAX_TRACKS && k < (int)len - 24; t++)
        k += snprintf(s + k, len - k, "%d:%d:%d:%d:%d:%d:%d:%d ", t, seq.lengControl[t], (int)bitRead(triggOut, t),
            (int)seq.lastGateMidiIn[t], seq.note[t], seq.trackActivity[t], (int)seq.nextSlide[t], seq.pos[t]);
}

namespace tsx
{

const uint8_t HEADER[] = { 0x7D, 'A', 'R', 'K', 'T' };   // sin el F0
const uint8_t HEADER_LEN = sizeof(HEADER);

enum : uint8_t { CMD_PING = 1, CMD_BUTTON = 2, CMD_ENC = 3, CMD_STATE = 4, CMD_RESET = 5,
                 CMD_CLOCK = 6, CMD_RESETIN = 7, CMD_TRACK = 8, CMD_LANES = 9, CMD_SYS = 10, CMD_CRASH = 11,
                 CMD_DEVICES = 12, CMD_PROJECT = 13, CMD_MLANES = 14, CMD_ROUTING = 15, CMD_WIRING = 16, CMD_NOTES = 17,
                 CMD_TIMES = 18 };
enum : uint8_t { ST_OK = 0, ST_ERROR = 1 };

const uint8_t CORE_FIRST = BUTT_TEMPO;
const uint8_t NUM_IDS = MAX_BUTTONS + 1;

// --- botones del core ---
uint16_t coreMask = 0;    // bits que manda el test
uint16_t coreState = 0;   // su estado virtual (1 = pulsado)

// --- eventos del controller ---
const uint8_t QUEUE_LEN = 32;
serialMsg queue[QUEUE_LEN];
uint8_t qHead = 0, qTail = 0;

// --- tareas diferidas ---
uint32_t releaseAt[NUM_IDS];    // millis() de soltar (0 = nada pendiente)
struct EncJob { int16_t steps; uint16_t interval; uint32_t next; };
EncJob encJob[8];               // 0..3 controller (ENC_NOTE..), 4..7 core (ENC_CORE_4..)

// --- entradas de clock y reset (niveles en hardware.h: tsxClock*, tsxReset*) ---
struct ClockJob { uint16_t pulses; uint16_t interval; uint8_t width; uint32_t rise; bool high; };
ClockJob clk;
uint32_t resetLowAt = 0;        // millis() de bajar el pulso de reset (0 = nada pendiente)

// --- tiempos del loop y del pintado (TIMES), en ciclos de ARM_DWT_CYCCNT ---
struct Times { uint32_t loopStart, loops, loopMax, over, paintStart, paints, paintMax, part, partMax; uint64_t loopSum, paintSum, partSum; };
Times tm;

inline uint32_t cyclesToUs(uint64_t c) { return (uint32_t)(c / (F_CPU_ACTUAL / 1000000)); }

// al principio de loop(): cierra la vuelta anterior
inline void loopTick()
{
    const uint32_t now = ARM_DWT_CYCCNT;
    if (tm.loopStart)
    {
        const uint32_t d = now - tm.loopStart;
        tm.loops++;
        tm.loopSum += d;
        if (d > tm.loopMax) tm.loopMax = d;
        if (d > (F_CPU_ACTUAL / 1000000) * 1400) tm.over++;
    }
    tm.loopStart = now | 1;   // nunca 0 (0 = no contar esta vuelta)
}

inline void paintBegin() { tm.paintStart = ARM_DWT_CYCCNT; }

// una parte del pintado (partBegin / partEnd alrededor de lo que se quiera medir), dentro del frame
uint32_t partStart = 0;
inline void partBegin() { partStart = ARM_DWT_CYCCNT; }
inline void partEnd()
{
    const uint32_t d = ARM_DWT_CYCCNT - partStart;
    tm.part++;
    tm.partSum += d;
    if (d > tm.partMax) tm.partMax = d;
}

inline void paintEnd()
{
    const uint32_t d = ARM_DWT_CYCCNT - tm.paintStart;
    tm.paints++;
    tm.paintSum += d;
    if (d > tm.paintMax) tm.paintMax = d;
}


// llamada al final de readCoreButt(): mezcla la lectura física con la virtual
inline void applyCoreMask()
{
    coreButtons = (coreButtons & ~coreMask) | (coreState & coreMask);
}

inline bool isCoreButton(uint8_t id)       { return id >= CORE_FIRST && id <= MAX_BUTTONS; }
inline bool isControllerButton(uint8_t id) { return id < ENC_NOTE; }
inline bool isControllerEnc(uint8_t id)    { return id >= ENC_NOTE && id <= ENC_CHANCE; }
inline bool isCoreEnc(uint8_t id)          { return id >= ENC_CORE_4 && id <= ENC_SELECT; }

inline void pushCtrl(int8_t type, int8_t val)
{
    const uint8_t next = (qHead + 1) % QUEUE_LEN;
    if (next == qTail) return;   // llena: se pierde (el host debe esperar a busy=0)
    queue[qHead].type = type;
    queue[qHead].val = val;
    queue[qHead].check = type + val;
    qHead = next;
}

// llamada desde readController() si no ha llegado nada del controller real
inline bool popCtrl(serialMsg& m)
{
    if (qTail == qHead) return false;
    m = queue[qTail];
    qTail = (qTail + 1) % QUEUE_LEN;
    return true;
}

inline void setButton(uint8_t id, bool pressed)
{
    if (isCoreButton(id))
    {
        const uint8_t bit = id - CORE_FIRST;
        // pulsado: el test manda en ese bit; soltado: vuelve el botón real
        // (que, sin nadie tocando, también está levantado)
        bitWrite(coreMask, bit, pressed);
        bitWrite(coreState, bit, pressed);
    }
    else if (isControllerButton(id)) pushCtrl(id, pressed ? BUTT_PRESS : BUTT_RELEASE);
}

// un paso de encoder (dir +1 / -1 = sentido del amount que recibe processUI)
inline void encStep(uint8_t id, int8_t dir)
{
    if (isControllerEnc(id)) pushCtrl(id, dir > 0 ? ENC_PLUS : ENC_MINUS);
    else if (isCoreEnc(id))
    {
        const uint8_t i = ENC_SELECT - id;   // readEncoder: processUI(ENC_SELECT - i)
        // 4 cuentas = un detent; signo según readEncoder()
        encoderCount[i] -= 4 * dir;
    }
}

inline bool busy()
{
    if (qHead != qTail) return true;
    for (uint8_t i = 0; i < NUM_IDS; i++) if (releaseAt[i]) return true;
    for (uint8_t e = 0; e < 8; e++) if (encJob[e].steps) return true;
    if (clk.pulses || resetLowAt) return true;
    return false;
}

inline void reset()
{
    coreMask = 0;
    coreState = 0;
    qHead = qTail = 0;
    memset(releaseAt, 0, sizeof(releaseAt));
    memset(encJob, 0, sizeof(encJob));
    memset(&clk, 0, sizeof(clk));
    resetLowAt = 0;
    tsxClockOverride = tsxClockLevel = false;
    tsxResetOverride = tsxResetLevel = false;
}

// pulsos de clock: el flanco de subida va a tiempo fijo (rise + interval) para no
// acumular el retraso del loop; mainCheck() los ve en la siguiente vuelta
inline void serviceClock(uint32_t now)
{
    if (clk.pulses == 0 || (int32_t)(now - clk.rise) < 0) return;
    if (!clk.high)
    {
        tsxClockOverride = true;
        tsxClockLevel = true;
        clk.high = true;
    }
    else if ((int32_t)(now - (clk.rise + clk.width)) >= 0)
    {
        tsxClockLevel = false;
        clk.high = false;
        clk.rise += clk.interval;
        if (--clk.pulses == 0) clk.rise = now + 20;   // deja ver el último bajo
    }
}

// llamada desde loop(): sueltas programadas y pasos de encoder
void processPending();

inline void service()
{
    processPending();
    const uint32_t now = millis();
    for (uint8_t id = 0; id < NUM_IDS; id++)
    {
        if (releaseAt[id] && (int32_t)(now - releaseAt[id]) >= 0)
        {
            releaseAt[id] = 0;
            setButton(id, false);
        }
    }
    for (uint8_t e = 0; e < 8; e++)
    {
        EncJob& j = encJob[e];
        if (j.steps == 0 || (int32_t)(now - j.next) < 0) continue;
        const uint8_t id = (e < 4) ? ENC_NOTE + e : ENC_CORE_4 + (e - 4);
        const int8_t dir = (j.steps > 0) ? 1 : -1;
        encStep(id, dir);
        j.steps -= dir;
        j.next = now + j.interval;
    }

    serviceClock(now);
    // tras el último pulso, devolver la entrada al pin real
    if (clk.pulses == 0 && tsxClockOverride && !tsxClockLevel && (int32_t)(now - clk.rise) >= 0)
        tsxClockOverride = false;

    if (resetLowAt && (int32_t)(now - resetLowAt) >= 0)
    {
        resetLowAt = 0;
        // fin del pulso: vuelve el pin real (sin cable, también bajo), como los botones
        tsxResetLevel = false;
        tsxResetOverride = false;
    }
}

inline void reply(uint8_t cmd, uint8_t status, const char* text)
{
    uint8_t out[300];
    uint16_t n = 0;
    out[n++] = 0xF0;
    memcpy(out + n, HEADER, HEADER_LEN);
    n += HEADER_LEN;
    out[n++] = cmd | 0x40;
    out[n++] = status;
    for (const char* t = text; *t && n < sizeof(out) - 1; t++) out[n++] = *t & 0x7F;
    out[n++] = 0xF7;
    usbMIDI.sendSysEx(n, out, true);
}

inline uint16_t read14(const uint8_t* p) { return p[0] | (p[1] << 7); }

FLASHMEM void sendTrack(uint8_t cmd, uint8_t t)
{
    const uint8_t p = seq.actPatt[t];
    // on: steps encendidos (STEP_ON_BIT) del 1 al 16, bit 0 = step 1
    uint16_t on = 0;
    for (uint8_t k = 0; k < 16; k++) if (bitRead(pat[p].trk[t].step[k].nChance, STEP_ON_BIT)) on |= 1 << k;
    char s[170];
    snprintf(s, sizeof(s), "mute=%x solo=%x mem=%x upd=%x sync=%d fill=%d pos=%d patt=%d size=%d laned=%lx on=%x leng1=%d mch=%d dinfo=%x",
        seq.mute, seq.solo, prj.muteMem, updateMutes, synchMutes, seq.fill[t], seq.pos[t], p,
        pat[p].trk[t].size, (unsigned long)trkScnLaned[t], on, pat[p].trk[t].step[0].leng,
        chan[t].midiChannel, (unsigned)deviceInfo[t]);
    reply(cmd, ST_OK, s);
}

FLASHMEM void sendLanes(uint8_t cmd, uint8_t t)
{
    const uint8_t p = seq.actPatt[t];
    char s[220];
    int n = 0;
    s[0] = 0;
    for (uint8_t lane = 0; lane < MAX_MOD_LANES && n < (int)sizeof(s) - 20; lane++)
    {
        const uint8_t param = pat[p].trk[t].paramId[lane];
        if (pat[p].trk[t].laneMode[lane] == OFF_LANE || param == NO_PARAM) continue;
        const uint8_t idx = parTrkScn[param];
        const int val = (idx == 31) ? -1 : trkScn[t][idx];
        // flag: el parámetro que el secuenciador tiene cargado para ese lane (laneFlags)
        n += snprintf(s + n, sizeof(s) - n, "%d:%d:%d:%d:%d ", lane, param, pat[p].trk[t].laneMode[lane], val,
            laneFlags[t][lane].param);
    }
    reply(cmd, ST_OK, s);
}

// salud del sistema, para los tests de estrés
FLASHMEM void sendSys(bool resetMax)
{
    // como en audioElements.h: el heap (RAM2) crece hacia arriba hasta 0x20280000
    const long heapFree = (char*)0x20280000 - (char*)sbrk(0);
    char s[160];
    snprintf(s, sizeof(s), "cpu=%d cpumax=%d mem=%d memmax=%d memtotal=%d temp=%d proj=%d heap=%ld",
        (int)(AudioProcessorUsage() * 10.0f + 0.5f), (int)(AudioProcessorUsageMax() * 10.0f + 0.5f),
        AudioMemoryUsage(), AudioMemoryUsageMax(), TUKRA_AUDIO_MEMORY,
        (int)(tempmonGetTemp() * 10.0f), lastProject, heapFree);
    if (resetMax)
    {
        AudioProcessorUsageMaxReset();
        AudioMemoryUsageMaxReset();
    }
    reply(CMD_SYS, ST_OK, s);
}

// tiempos del loop y del pintado de la TFT
FLASHMEM void sendTimes(bool resetAll)
{
    char s[180];
    snprintf(s, sizeof(s), "loops=%lu loopavg=%lu loopmax=%lu over=%lu paints=%lu paintavg=%lu paintmax=%lu parts=%lu partavg=%lu partmax=%lu",
        (unsigned long)tm.loops, (unsigned long)(tm.loops ? cyclesToUs(tm.loopSum / tm.loops) : 0),
        (unsigned long)cyclesToUs(tm.loopMax), (unsigned long)tm.over,
        (unsigned long)tm.paints, (unsigned long)(tm.paints ? cyclesToUs(tm.paintSum / tm.paints) : 0),
        (unsigned long)cyclesToUs(tm.paintMax),
        (unsigned long)tm.part, (unsigned long)(tm.part ? cyclesToUs(tm.partSum / tm.part) : 0),
        (unsigned long)cyclesToUs(tm.partMax));
    if (resetAll) memset(&tm, 0, sizeof(tm));
    reply(CMD_TIMES, ST_OK, s);
}

// último fallo grave (CrashReport del core del Teensy), para los tests de estrés
FLASHMEM void sendCrash(bool clear)
{
    char s[120];
    if (!CrashReport) strcpy(s, "crash=0");
    else
    {
        // misma estructura que lee setup() en main.cpp (ARK_DEBUG)
        const struct arm_fault_info_struct* info = (const struct arm_fault_info_struct*)0x2027FF80;
        snprintf(s, sizeof(s), "crash=1 addr=%08lx cfsr=%08lx hfsr=%08lx bfar=%08lx mmfar=%08lx",
            (unsigned long)info->ret, (unsigned long)info->cfsr, (unsigned long)info->hfsr,
            (unsigned long)info->bfar, (unsigned long)info->mmfar);
        if (clear) CrashReport.clear();
    }
    reply(CMD_CRASH, ST_OK, s);
}

// qué hay en el proyecto cargado (para saber qué provoca un fallo)
FLASHMEM void sendDevices()
{
    char s[230];
    int n = 0;
    s[0] = 0;
    for (uint8_t t = 0; t < MAX_TRACKS && n < (int)sizeof(s) - 16; t++)
        n += snprintf(s + n, sizeof(s) - n, "%d:%d:%d:%d ", t, chan[t].device, chan[t].devFx, chan[t].deviceOut);
    reply(CMD_DEVICES, ST_OK, s);
}

FLASHMEM void sendProject()
{
    char name[sizeof(prj.name) + 1];
    strncpy(name, prj.name, sizeof(prj.name));
    name[sizeof(prj.name)] = 0;
    for (char* c = name; *c; c++) if (*c == ' ') *c = '_';
    char s[200];
    snprintf(s, sizeof(s), "proj=%d name=%s tempo=%d fv=%d mix=%d rev=%d patt=%d part=%d",
        lastProject, name[0] ? name : "-", (int)(prj.tempo * 100.0f + 0.5f), prj.fv,
        prj.masterMixerActive, reverbType, seq.actPatt[MASTER_TRACK], prj.actPart);
    reply(CMD_PROJECT, ST_OK, s);
}

FLASHMEM void sendMasterLanes()
{
    const uint8_t p = seq.actPatt[MASTER_TRACK];
    char s[200];
    int n = 0;
    s[0] = 0;
    for (uint8_t lane = 0; lane < MAX_MOD_LANES && n < (int)sizeof(s) - 16; lane++)
    {
        const uint8_t param = pat[p].master.paramId[lane];
        if (pat[p].master.laneMode[lane] == OFF_LANE || param == NO_PARAM) continue;
        n += snprintf(s + n, sizeof(s) - n, "%d:%d:%d ", lane, param, pat[p].master.laneMode[lane]);
    }
    reply(CMD_MLANES, ST_OK, s);
}

FLASHMEM void sendState()
{
    // bits de buttonRef: qué cree la UI que está pulsado (48 ids -> 12 dígitos hex)
    uint64_t held = 0;
    for (uint8_t i = 0; i < NUM_IDS; i++) if (buttonRef[i]) held |= (uint64_t)1 << i;

    // special + cur: con ellos el script sabe qué función de displayUI() pinta la pantalla
    // steps: selectedSteps, ksr: keyStepRef (steps pulsados), a2a: apply2All (los tres en hex salvo a2a)
    char s[285];
    snprintf(s, sizeof(s),
        "fw=%d menu=%d ctl=%d cur=%d special=%d track=%d patt=%d part=%d page=%d sel=%d msg=%d "
        "play=%d src=%d tempo=%d clkin=%d rstin=%d dev=%d fx=%d held=%012llx busy=%d "
        "steps=%llx ksr=%x a2a=%d bank=%d",
        firmwareVersion, selMenu, selMenuController, menu.getCurrentMenu()->id, specialUi,
        selTrack, selPatt, selPart, selPage, uiSelect, messageOn,
        seq.playIng, seq.clockSource, (int)(prj.tempo * 100.0f + 0.5f), clockInRef, resetInRef,
        chan[selTrack].device, chan[selTrack].devFx, (unsigned long long)held, busy(),
        (unsigned long long)selectedSteps, keyStepRef, apply2All, selBank);
    reply(CMD_STATE, ST_OK, s);
}

FLASHMEM void message(const uint8_t* d, uint16_t len)
{
    if (len && d[0] == 0xF0) { d++; len--; }
    if (len && d[len - 1] == 0xF7) len--;
    if (len < HEADER_LEN + 1 || memcmp(d, HEADER, HEADER_LEN) != 0) return;   // no es para nosotros
    const uint8_t cmd = d[HEADER_LEN];
    const uint8_t* p = d + HEADER_LEN + 1;
    const uint16_t n = len - HEADER_LEN - 1;

    switch (cmd)
    {
        case CMD_PING:
            reply(cmd, ST_OK, "ARK test");
            break;

        case CMD_BUTTON:
        {
            if (n < 2) { reply(cmd, ST_ERROR, "BUTTON id action [ms]"); break; }
            const uint8_t id = p[0], action = p[1];
            if (!isCoreButton(id) && !isControllerButton(id)) { reply(cmd, ST_ERROR, "not a button"); break; }
            if (action > 2) { reply(cmd, ST_ERROR, "action 0..2"); break; }
            releaseAt[id] = 0;
            setButton(id, action != 0);
            if (action == 2)
            {
                const uint16_t ms = (n >= 4) ? read14(p + 2) : 100;
                releaseAt[id] = (millis() + ms) | 1;   // nunca 0
            }
            reply(cmd, ST_OK, "");
            break;
        }

        case CMD_ENC:
        {
            if (n < 3) { reply(cmd, ST_ERROR, "ENC id dir steps [ms]"); break; }
            const uint8_t id = p[0];
            int8_t e = -1;
            if (isControllerEnc(id)) e = id - ENC_NOTE;
            else if (isCoreEnc(id)) e = 4 + (id - ENC_CORE_4);
            if (e < 0) { reply(cmd, ST_ERROR, "not an encoder"); break; }
            EncJob& j = encJob[e];
            j.steps = p[2] * (p[1] ? 1 : -1);
            j.interval = (n >= 5) ? read14(p + 3) : 150;
            j.next = millis();
            reply(cmd, ST_OK, "");
            break;
        }

        case CMD_STATE:
            sendState();
            break;

        case CMD_RESET:
            reset();
            reply(cmd, ST_OK, "");
            break;

        case CMD_TRACK:
            if (n < 1 || p[0] >= MAX_TRACKS) { reply(cmd, ST_ERROR, "TRACK t"); break; }
            sendTrack(cmd, p[0]);
            break;

        case CMD_LANES:
            if (n < 1 || p[0] >= MAX_TRACKS) { reply(cmd, ST_ERROR, "LANES t"); break; }
            sendLanes(cmd, p[0]);
            break;

        case CMD_SYS:
            sendSys(n >= 1 && p[0] == 1);
            break;

        case CMD_CRASH:
            sendCrash(n >= 1 && p[0] == 1);
            break;

        case CMD_TIMES:
            sendTimes(n >= 1 && p[0] == 1);
            break;

        case CMD_DEVICES:
            sendDevices();
            break;

        case CMD_PROJECT:
            sendProject();
            break;

        case CMD_MLANES:
            sendMasterLanes();
            break;

        case CMD_ROUTING:
        {
            char s[290];
            tsxRoutingText(s, sizeof(s));
            if (n >= 1 && p[0] == 1) { tsxGateSeen = 0; tsxLegacyMix = -1; }
            reply(cmd, ST_OK, s);
            break;
        }

        case CMD_NOTES:
        {
            char s[290];
            tsxNotesText(s, sizeof(s));
            reply(cmd, ST_OK, s);
            break;
        }

        case CMD_WIRING:
        {
            char s[200];
            tsxWiringText(s, sizeof(s));
            reply(cmd, ST_OK, s);
            break;
        }

        case CMD_CLOCK:
        {
            if (n < 4) { reply(cmd, ST_ERROR, "CLOCK n interval [width]"); break; }
            const uint16_t pulses = read14(p);
            const uint16_t interval = read14(p + 2);
            const uint8_t width = (n >= 5 && p[4]) ? p[4] : 5;
            if (pulses && interval <= width) { reply(cmd, ST_ERROR, "interval must be > width"); break; }
            clk.pulses = pulses;
            clk.interval = interval;
            clk.width = width;
            clk.high = false;
            clk.rise = millis();
            if (pulses == 0) tsxClockLevel = false;   // parar: service() suelta el override
            reply(cmd, ST_OK, "");
            break;
        }

        case CMD_RESETIN:
        {
            if (n < 1 || p[0] > 2) { reply(cmd, ST_ERROR, "RESETIN action(0..2) [ms]"); break; }
            resetLowAt = 0;
            if (p[0] == 0)
            {
                tsxResetOverride = false;
                tsxResetLevel = false;
            }
            else
            {
                tsxResetOverride = true;
                tsxResetLevel = true;
                if (p[0] == 2) resetLowAt = (millis() + ((n >= 3) ? read14(p + 1) : 10)) | 1;
            }
            reply(cmd, ST_OK, "");
            break;
        }

        default:
            reply(cmd, ST_ERROR, "unknown command");
            break;
    }
}

// mensaje completo reconstruido de los trozos del core USB (como meta::sxHandler)
uint8_t sxMsg[64];
uint16_t sxLen = 0;
uint8_t pendingMsg[64];
uint16_t pendingLen = 0;
bool sxOverflow = false;

inline void sxHandler(const uint8_t* data, uint16_t length, bool complete)
{
    if (sxLen + length > sizeof(sxMsg)) sxOverflow = true;
    else { memcpy(sxMsg + sxLen, data, length); sxLen += length; }
    if (!complete) return;
    // se atiende desde loop(), no dentro del usbMIDI.read() del secuenciador;
    // el host espera cada respuesta antes de mandar otro, basta con un mensaje en espera
    if (!sxOverflow && pendingLen == 0)
    {
        memcpy(pendingMsg, sxMsg, sxLen);
        pendingLen = sxLen;
    }
    sxLen = 0;
    sxOverflow = false;
}

inline void processPending()
{
    if (pendingLen == 0) return;
    message(pendingMsg, pendingLen);
    pendingLen = 0;
    tm.loopStart = 0;   // la vuelta que contesta un SysEx no cuenta en TIMES
}

} // namespace tsx

#endif
