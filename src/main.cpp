//=========================//
//                         //
//          A R K          //
//                         //
//     Mangu Díaz 2025     //
//                         //
//=========================//

#include <Arduino.h>
#define PSRAM_RELAX delay(2) 
#define DEVICE_DESTRUCTOR // NVIC_DISABLE_IRQ(IRQ_SOFTWARE)
#define RELATED_TO(x)

#ifndef AUDIOSTREAM_DESCTRUCTOR
#define AUDIOSTREAM_DESCTRUCTOR destructorDisableNVIC()
#endif


#define _ARK_DEBUG 
#define CAPTURE_BITMAP 
// test de la UI desde el ordenador por SysEx (testSysex.h, scripts/ark_test.py)
// desactivar para releases públicas: sin él no se compila nada del sistema de test
#define _TEST_SYSEX
// contadores de la SD en System Info "SD slow" (lecturas atascadas) y "cut" (bloques
// con hueco en los SD SAMPLER, PlaySdResmp.h). Para pruebas de rendimiento; quitar el _ para verlos
#define _SD_PERF_STATS
#define BANK_HOLD_SELECT

extern "C" uint32_t set_arm_clock(uint32_t frequency);
#ifdef ARK_DEBUG
static bool print_single_loop_timer = false;
#include "memory.h"
uint32_t crashAddress = 0;
uint32_t crashCFSR = 0;
bool hasCrashInfo = false;

#ifdef MEMORY_DEBUG
#include <malloc.h>
#endif
FLASHMEM
void printMemoryStatus(const char* label) {
  #ifdef MEMORY_DEBUG
    // mallinfo da el estado real del heap
    struct mallinfo mi = mallinfo();
    
    extern unsigned long _heap_end;
    uint32_t heapTotal = (uint32_t)&_heap_end - mi.arena + mi.arena;
    
    Serial.printf("[MEM] %-20s | Heap usado: %u | Heap libre: %u | Fragmentos libres: %u \n", 
        label, 
        mi.uordblks,    // bytes realmente en uso
        mi.fordblks,    // bytes realmente libres (incluyendo huecos)
        mi.ordblks     // número de fragmentos libres
        );
  #else
        Serial.print(label);
  #endif
}
#endif

uint8_t firmwareVersion = 110; 

elapsedMicros seqTimer = 0;

#define devicePopUp 2000
#include <utility/imxrt_hw.h>
#include "fileManagerMode.h"
#include "eepromManager.h"
#include "tukraEnums.h"
#include <MIDI.h>
#include "lfoSystem.h"
LfoSystem lfoSys;
int8_t lfo[16];
#include "lfoPreview.h"
LfoPreview tempLfo;
#include "seqData.h"
#include "backUpSystem.h"
BackupSystem backupSystem;
#include "seqDataProcess.h"
#include "MidiThingUI.h"
#include "hardware.h"
#include "midiMonitor.h"
#include "tunerUI.h"
#include "scopeUI.h"
#include "cvAdcDma.h" // entradas CV por ADC + DMA 
#include "samplePoolManager.h"
#include "scales.h"
#include "midiOut.h"
#include "wavetables.h"
#include "voice.h"
#include "backUpToUsb.h"
#include "audioElements.h" 
#include "sequencer.h"
sequencer seq;
uint8_t getActPatt(uint8_t track)
{
  return seq.actPatt[track];
}
#include "modLanes.h"
#include "sdCardTester.h"
using namespace newdigate::sdtest;

FLASHMEM
void drawSdTestTFT(const newdigate::sdtest::TestResult& r)
{
    tft.fillScreen(ST7735_BLACK);
    tft.setTextColor(ST7735_WHITE);
    tft.setCursor(0, 0);   tft.print(F("microSD test"));
    if (!r.valid) 
    { 
      tft.println(); 
      tft.print(F("FAILED")); return; }

    tft.println(); 
    tft.printf("wr  : %.0f KB/s", r.writeKBps);
    tft.println();
    tft.printf("rd  : %.1f/%.1f ms", r.rndAvgUs / 1000.0f, r.rndMaxUs / 1000.0f);
    tft.println(); 
    tft.printf("safe: %.1fx", r.sustainSafe);
    tft.println(); 
    tft.printf("avg : %.1fx", r.sustainAvg);

    bool ok = r.valid && (r.sustainSafe >= 1.0f);
    tft.setTextColor(ok ? ST7735_GREEN : ST7735_RED);
    tft.println(); 
    tft.print(ok ? F("OK @1.0x") : F("TOO SLOW"));
}

FLASHMEM
void drawSdMaxVoicesTFT(uint16_t maxVoices)
{
    tft.fillScreen(ST7735_BLACK);
    tft.setTextColor(ST7735_WHITE);
    tft.setCursor(0, 0);   tft.print(F("SD max voices"));

    tft.setTextSize(3);
    tft.setTextColor(maxVoices > 0 ? ST7735_GREEN : ST7735_RED);
    tft.setCursor(2, 24);  tft.printf("%u", maxVoices);

    tft.setTextSize(1);
    tft.setTextColor(ST7735_WHITE);
    tft.setCursor(2, 60);  tft.print(F("@ rate 1.0x"));
}

// llamada desde el item del menú 'utilities'
FLASHMEM
bool utilSdCardTest()
{
    seq.stop();
    printMsg("Testing SD...", false);

    // 1 voz (mejor caso)
    auto r = runSingle(SD); drawSdTestTFT(r);

    tft.updateScreenAsync();
    displayNeedsUpdate = false;
    messageOn = NO_MESSAGE;

    return r.valid && r.sustainSafe >= 1.0f;
}
// llamada desde el item del menú 'utilities'
FLASHMEM
void utilSdVoiceTest()
{
    seq.stop();
    printMsg("Testing SD...", false);

    // cuántas voces aguanta la tarjeta
    uint16_t v = findMaxVoices(SD, 16); drawSdMaxVoicesTFT(v);

    tft.updateScreenAsync();
    displayNeedsUpdate = false;
    messageOn = NO_MESSAGE;
}

#include "MenuSystem.h"
#include "adaptiveMacro.h" // antes de sdFunctions.h (setProject / saveProject usan macros[])
#include "sdFunctions.h"
#include "channelPresets.h"
#include "wavetableMenu.h"

#ifdef CAPTURE_BITMAP
#include "captureTftBitmap.h"
#endif

#ifdef TEST_SYSEX
#include "testSysex.h"
#endif
#include "UI.h"
#include "tft.h"
#include "routingMatrix.h"

#if defined(TEST_SYSEX)
// usbMIDI solo admite un handler de SysEx: se lo pasamos a cada sistema y cada uno
// se queda con los suyos por la cabecera (F0 7D 'A' 'R' 'K' <tipo>)
void arkSysexHandler(const uint8_t* data, uint16_t length, bool complete)
{
  #ifdef TEST_SYSEX
  tsx::sxHandler(data, length, complete);
  #endif
}
#endif
#include "autoTest.h"
#include "universalTester.h"


void globalMidiSynchUsb(byte type)
{
  seq.MidiSynch(type, CLOCK_MIDI_USB_DEV);
}
void globalMidiSynchUsbHost(byte type)
{
  seq.MidiSynch(type, CLOCK_MIDI_USB_HOST);
}
void clockTrs()
{
  seq.MidiSynch(CLOCK, CLOCK_MIDI_TRS);
}
void startTrs()
{
  seq.MidiSynch(START, CLOCK_MIDI_TRS);
}
void stopTrs()
{
  seq.MidiSynch(STOP, CLOCK_MIDI_TRS);
}
// notas del MIDI file del proyecto (midiFilePlayer.h)
void handleNoteOn(midi::Channel channel, byte note, byte velocity)
{
  seq.handleNote(channel, note, velocity, true, PORT_MIDI_FILE);
}
void handleNoteOff(midi::Channel channel, byte note, byte velocity)
{
  seq.handleNote(channel, note, velocity, false, PORT_MIDI_FILE);
}
// entradas MIDI: como handleNoteOn/Off, indicando el puerto (enum MidiPort)
template <uint8_t port>
void handlePortNoteOn(midi::Channel channel, byte note, byte velocity)
{
  seq.handleNote(channel, note, velocity, true, port);
}
template <uint8_t port>
void handlePortNoteOff(midi::Channel channel, byte note, byte velocity)
{
  seq.handleNote(channel, note, velocity, false, port);
}

// La SD no ha entregado datos en 50 ms y el driver le ha pedido continuar (parche de SdioTeensy.cpp,
// la tarjeta va lenta o se está estropeando. Aviso en la cabecera como CPU OVERLOAD y
// contador para System Info. Se llama desde la lectura, no en cada vuelta del loop.
FLASHMEM void sdioReadStall()
{
  static const char sdText[] PROGMEM = "SD TOO SLOW";
#ifdef SD_PERF_STATS
  if(sdStallCount < UINT16_MAX) sdStallCount++;
#endif
  headerWarningTimer = 0;
  if(messageOn == NO_MESSAGE && strcmp(headerWarning, sdText) != 0)
  {
    strcpy(headerWarning, sdText);
    displayNeedsUpdate = true;
  }
}

FLASHMEM void swapChan(uint8_t t1, uint8_t t2) 
{
  seq.swapChannels(t1, t2);
}

FLASHMEM
void setup() 
{
  #ifdef ARK_DEBUG
  // Capturar crash info al principio
  if (CrashReport) {
    // Acceder directamente a la estructura en memoria
    struct arm_fault_info_struct *info = (struct arm_fault_info_struct *)0x2027FF80;
    
    crashAddress = info->ret;      // Dirección donde estaba el código
    crashCFSR = info->cfsr;        // Tipo de fallo (opcional)
    hasCrashInfo = true;
  }
  #endif

  pinMode(pwmPin, OUTPUT);
  digitalWrite(pwmPin, HIGH);

  Serial.begin(115200); // fuera del debug x la conexion al ordenador

  #ifdef ARK_DEBUG
  Serial.println("ARK");
  
  Serial.println("\n" __FILE__ " " __DATE__ " " __TIME__);
  if ( CrashReport ) Serial.print ( CrashReport );
  #endif
  
  bool autoTest_ = false;
  // comprobar secNum antes de cargar
  if(checkEeprom())
  {
    initEeprom();
  }
  else 
  {
    autoTest_ = true;
    initEeprom();
  }
  applyUiTheme();
  
  #ifdef ARK_DEBUG
  if(hasCrashInfo == false)
  #endif
  switch(cpuMode)
  {
    case 2:
    set_arm_clock(816000000);
    break;
    case 1:
    set_arm_clock(720000000);
    break;
    case 0:
    default:
    set_arm_clock(600000000);
    break;
  }
  // sin else xq compilamos a 600MHz

  hardwareInit();
  cvAdcBegin(); // entradas CV leídas por hardware a partir de aquí: analogRead() ya no sirve para ellas

  loadSampleBankNames();

  {
    // BUTT_GLOBAL es un botón del core (no del controller): se lee del
    // shift register de botones, no del protocolo serie del controller.
    readCoreButt();
    const bool globalHeld = bitRead(coreButtons, BUTT_GLOBAL - BUTT_TEMPO);
    if(globalHeld == true) showDangerZone = true;
  }

  initMenu();

  loadScales();
  notesOnScale[CHORD_ROOT_SCALE] = 1;

  initializeSampleSystemUSB();
  
  if(
    loadProject(lastProject) == false)
  {
    prj.tempo = 120.0f;
    initSeqData();
    lastProject = 0;
    sprintf(prj.name, "PROJECT %d", findNextEmptyProject());
  }

  createChannelDirectoryStructure();
  
  initAudio();

  lfoSys.begin();

  MIDI.setHandleClock(clockTrs);
  MIDI.setHandleStart(startTrs);
  MIDI.setHandleStop(stopTrs);
  usbMIDI.setHandleRealTimeSystem(globalMidiSynchUsb);
  usbHostMidi.setHandleRealTimeSystem(globalMidiSynchUsbHost);

  MIDI.setHandleNoteOn(handlePortNoteOn<PORT_TRS>);
  MIDI.setHandleNoteOff(handlePortNoteOff<PORT_TRS>);
  usbMIDI.setHandleNoteOn(handlePortNoteOn<PORT_USB_DEV>);
  usbMIDI.setHandleNoteOff(handlePortNoteOff<PORT_USB_DEV>);

  #if defined(TEST_SYSEX)
  usbMIDI.setHandleSystemExclusive(arkSysexHandler);   // SysEx del Ark
  #endif

  usbHostMidi.setHandleNoteOn(handlePortNoteOn<PORT_USB_HOST>);
  usbHostMidi.setHandleNoteOff(handlePortNoteOff<PORT_USB_HOST>);

  seq.clearTrigg();

  helloWorld();

  selMenuController = selMenuControllerOld = STEP_ON;
  
  for(int i = 0; i < ENC_NOTE; i++)
  {
    writeControllerLed(i, controllerLeds[i]);
  }
  
  if(autoTest_ == false)
  {
    setMenu(DEVICE_MENU, true); // arranca en DEVICE (el último proyecto ya está cargado)
  }
  else setMenu(AUTOTEST_MENU, true);
  displayNeedsUpdate = true;


  #ifdef ARK_DEBUG
  // Mostrar crash info
  if (hasCrashInfo) {
    tft.fillScreen(ST77XX_RED);
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(10);
    tft.setCursor(10, 10);
    tft.println("CRASH!");
    tft.setCursor(10, 40);
    tft.print("0x");
    tft.println(crashAddress, HEX);
    tft.updateScreenAsync();
    displayNeedsUpdate = false;
    
    delay(5000); // Tiempo para leer
    
    CrashReport.clear(); // Limpiar para el próximo crash
  }
  #endif

// PARA CALIBRAR EL TFT: al final del setup, sustituyendo tu while(1):
// tft.fillScreen(DarkGrey);
// tft.updateScreen();
// uint8_t inv = 0x07;   // valor del init (columna)
// uint8_t vcom = 0x0E;  // valor del init BLACKTAB
// while(1) {
//   if(Serial.available()) {
//     char c = Serial.read();
//     if(c == 'i') { inv = (inv == 0x07) ? 0x00 : 0x07;  // 0x00 = inversión de punto
//                    tft.sendCommand(0xB4, &inv, 1); }    // INVCTR
//     if(c == '+') { vcom++; tft.sendCommand(0xC5, &vcom, 1); }  // VMCTR1
//     if(c == '-') { vcom--; tft.sendCommand(0xC5, &vcom, 1); }
//     Serial.printf("INVCTR=0x%02X  VCOM=0x%02X\n", inv, vcom);
//   }
// }

}

void loop()
{
  #ifdef ARK_DEBUG
  singleLoop = singleLoopTimer;
  singleLoopTimer = 0;
  if(print_single_loop_timer == true)
  {
    Serial.print("single loop: ");
    Serial.println(singleLoop);
    print_single_loop_timer = false;
    if(AudioStream::getCallBackStatus() != AUDIO_NO_CALLBACK)
    Serial.println("...audio callback...");
  }

  mainLoop = mainLoopTimer;
  mainLoopTimer = 0;

  if(mainLoop > 1400) 
  {
    Serial.print("============CUIDADOOOOOORL!!============"); 
    Serial.println(mainLoop);
    if(AudioStream::getCallBackStatus() != AUDIO_NO_CALLBACK)
    Serial.println("...audio callback...");
  }

  #endif

  #ifdef TEST_SYSEX
  tsx::loopTick();       // tiempos del loop (TIMES)
  #endif

  myusb.Task();
  
  seq.mainCheck();

  readUserInputs();

  #ifdef TEST_SYSEX
  tsx::service();        // sueltas y pasos de encoder programados por el test (solo en desarrollo)
  #endif


  const uint8_t audioStatus = AudioStream::getCallBackStatus();

  // el audio ha tenido que descartar bloques para no bloquear el Ark
  if(audioStatus == AUDIO_OVERLOAD)
  {
    static const char overloadText[] = "CPU OVERLOAD";
    headerWarningTimer = 0;
    if(messageOn == NO_MESSAGE && strcmp(headerWarning, overloadText) != 0)
    {
      strcpy(headerWarning, overloadText);
      displayNeedsUpdate = true;
    }
  }

  if(audioStatus == AUDIO_CALLBACK_DONE)
  {
    // entradas CV: media de las tomas del ADC desde el bloque anterior
    cvAdcUpdate();
    macro[0] = macros[0].update();
    macro[1] = macros[1].update();
    macro[2] = macros[2].update();
    macro[3] = macros[3].update();
    for(int t = 0; t < MAX_TRACKS; t++)
    {
      switch(chan[t].device)
      {
        case ENVELOPE ...LFO_DEVICE:
        case CV_RECORDER:
          trackOutCv[t] = -(waves[t]->getVal());
          break;

        default:
          trackOutCv[t] = 0;
          break;
      }
    }

    continuousMod();
  
  }
  else if(displayNeedsUpdate == true && messageOn != ALERT_MESSAGE && tftTimer > TFT_REFRESH && !tft.asyncUpdateActive())
  {
    tftTimer = 0;
    #ifdef TEST_SYSEX
    tsx::paintBegin();   // tiempo del pintado (TIMES)
    #endif
    printHeader();
    displayUI(selMenu);
   
    tft.updateScreenAsync();
    #ifdef TEST_SYSEX
    tsx::paintEnd();
    #endif
    if(selMenu != DEVICE_MENU && (selMenu < MIXER_MENU || selMenu > DELAY_LP) && selMenu != CV_IN_CALIBRATION
      && !(selMenu == MACRO_MENU && macrosMoving()))
    {
      displayNeedsUpdate = false;
    }
  }
  else if(messageOn != NO_MESSAGE) 
  {
    if(messageOn != YES_NO_MESSAGE && messageOn != BACKUP_MESSAGE && messageOn != ALERT_MESSAGE && popUpTimer > messageHoldMs)
    {
      messageOn = NO_MESSAGE;
      displayNeedsUpdate = true;
    }
    else oscilloscope.clear();
  }
  // LEDs del core y del controller, como mucho cada BUTT_LED_REFRESH: el controller solo si hay algo que
  // repintar (girando un encoder llegan muchos eventos seguidos y basta con un repintado)
  if(buttLedTimer > BUTT_LED_REFRESH)
  {
    buttLedTimer = 0;

    drawCoreLeds();
    writeCoreLeds();

    if(controlNeedsUpdate == true)
    {
      if(controlConnect != CONTROL_DISCONNECTED)
      {
        drawControlGrid();
        drawControlLeds();
      }
      controlNeedsUpdate = false;
    }
  }
  else if(cpuCheck > 20000)
  {
    cpuCheck = 0;
    char buffer[20] = "";
    float cpu = AudioProcessorUsage();
    if(cpu > 85.0f)
    {
      sprintf(buffer, "current CPU %.0f%%", cpu);
    }
    else
    {
      cpu = tempmonGetTemp();
      if (cpu > 90.0f)
      {
        sprintf(buffer, "CPU temp %.0f%%", cpu);
        if(F_CPU_ACTUAL > 720000000)
        set_arm_clock(720000000);
        else
        set_arm_clock(600000000);
      }
      else if(cpu < 80.0f && 
        ((F_CPU_ACTUAL == 600000000 && cpuMode > 0) ||
        (F_CPU_ACTUAL == 720000000 && cpuMode == 2)))
      {
        mainEdit(0, 0, 0, CPU_OVERCLOCK);
      }
      else
      {
        cpu = AudioMemoryUsage();
        if(cpu > TUKRA_AUDIO_MEMORY - 10)
        sprintf(buffer, "Current memory %.0f%%", cpu);
      }

    }

    // con un mensaje o un aviso en pantalla se deja para la siguiente comprobación
    if(buffer[0] != '\0' && messageOn == NO_MESSAGE && headerWarning[0] == '\0')
    {
      strcpy(headerWarning, buffer);
      headerWarningTimer = 0;
      displayNeedsUpdate = true;
    }
  }

  if(headerWarning[0] != '\0' && headerWarningTimer > HEADER_WARNING_MS)
  {
    headerWarning[0] = '\0';
    if(messageOn == NO_MESSAGE) displayNeedsUpdate = true;
  }


  // BLINK ON STOP, y una web que pide Computer Link (manda HELLO por el serie del USB)
  if (blinkTimer > BLINK_TIME_MAX)
  {
    blinkTimer = 0;
    if(Serial.available()) computerLinkRequest();
    if(seq.playIng == false)
    {
      blink = !blink;
      controlNeedsUpdate = true;
    }
  }
  
  #ifdef BANK_HOLD_SELECT
  bankHoldService();
  #endif

  // dos lecturas de la SD por vuelta (cada runPolled() atiende a un reproductor). Medido el 2026-12-01 con 16 SD SAMPLER
  // a 300 BPM (con un contador de cortes temporal en el test por SysEx): 15 % menos cortes y lecturas pendientes en el 41 % de las vueltas en vez del 60 %
  if(AudioEventResponder::runPolled() > 0)
  AudioEventResponder::runPolled();

}
