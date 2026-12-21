#ifndef hardware_h
#define hardware_h

#include <SD.h>
#include <Audio.h>
#include <SPI.h>

// USB HOST
#include "USBHost_t36.h"
USBHost myusb;
USBDrive myDrive(myusb);
USBFilesystem myfs(myusb);
USBSerial userial(myusb);
MIDIDevice usbHostMidi(myusb);

#include <usb_names.h>

#define PRODUCT_NAME {'A','R','K'}
#define PRODUCT_NAME_LEN 3

struct usb_string_descriptor_struct usb_string_product_name = {
    2 + PRODUCT_NAME_LEN * 2,
    3,
    PRODUCT_NAME
};
#define MANUFACTURER_NAME {'B','E','F','A','C','O'}
#define MANUFACTURER_NAME_LEN 6

struct usb_string_descriptor_struct usb_string_manufacturer_name = {
    2 + MANUFACTURER_NAME_LEN * 2,
    3,
    MANUFACTURER_NAME
};

// MIDI:
MIDI_CREATE_INSTANCE(HardwareSerial, Serial3, MIDI);
const uint8_t CLOCK = 248;
const uint8_t START = 250;
const uint8_t CONTINUE = 251;
const uint8_t STOP = 252;

uint8_t storeMidiCC[128];
// midi buffer++
static uint8_t midi_rx_buffer[256]; // este no se si hace falta...
static uint8_t midi_tx_buffer[256];

// EEPROM
#include <EEPROM.h>

MIDI_CREATE_INSTANCE(HardwareSerial, Serial7, MIDI2);
static uint8_t midi_tx_buffer_2[256];
static uint8_t midi_rx_buffer_2[256];
FLASHMEM static void mtSend(const uint8_t* data, uint16_t len)
{
    MIDI2.sendSysEx(len, data, true);
}

const uint8_t buttSH = 13;
const uint8_t encQH = 10;

const uint8_t ledMOSI = 16;
const uint8_t ledSCK = 8;
const uint8_t ledSS = 36;
const uint8_t buttCLK = 4;
const uint8_t resetInput = 5;
const uint8_t triggMOSI = 17;
const uint8_t triggSS = 18;
const uint8_t triggSCK = 22;
const uint8_t buttQH = 19;
const uint8_t encCLK = 31;
const uint8_t encSH = 30;
const uint8_t clockInput = 33;
const uint8_t cardCS = 10; 
const uint8_t cvIn1 = 24; 
const uint8_t cvIn2 = 25;
const uint8_t cvIn6 = 39;
const uint8_t cvIn5 = 38;
const uint8_t cvIn4 = 41;
const uint8_t cvIn3 = 40;
const uint8_t clockOutput = 3;
const uint8_t resetOutput = 2;
PROGMEM
const uint8_t cvInput[6] = {cvIn1, cvIn2, cvIn3, cvIn4, cvIn5, cvIn6};
// ENCODERS
// Variables para almacenar el estado previo de los encoders
volatile uint8_t encoderPrevState[4] = {0, 0, 0, 0};
// Contadores para cada encoder
volatile int encoderCount[4] = {0, 0, 0, 0};
int lastEncoderCount[4] = {0, 0, 0, 0};
PROGMEM
const int8_t ENCODER_STATES[] = {0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0};

//============== TFT =================

// Definición de pines para el ST7735
#define TFT_CS     0    // CS, pin 0 para SPI1
#define TFT_DC     1 // 37   // DC/RS según datasheet
#define TFT_RST    -1   // Reset, puede cambiarse
#define TFT_MOSI   26   // SPI1 MOSI
#define TFT_SCLK   27   // SPI1 SCK

// Código sencillo para PWM en Teensy 4.1 (pin 37)
const int pwmPin = 37;  // Pin 37 para salida PWM
const int pwmFreq = 20000;  // Frecuencia PWM en Hz (20kHz es buena para audio)
const int pwmResolution = 10;  // Resolución de 10 bits (0-1023)

#include <ST7789_t3.h>

#include "st7735_t3_font_Arial.h"
#include <st7735_t3_font_ArialBold.h>

uint16_t my_frame_buffer[160*128];

bool displayNeedsUpdate;
// Inicialización del objeto TFT usando SPI1
ST7735_t3 tft = ST7735_t3(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCLK, TFT_RST);

PROGMEM
const uint8_t noteToColor[12] =
{
    0b110000,  // C:  Rojo máximo 
    0b110001,  // C#: Rojo máximo + azul suave (magenta rojizo)
    0b100001,  // D:  Rojo fuerte + azul suave (magenta)
    0b100100,  // D#: Rojo fuerte + verde suave (naranja)
    0b101000,  // E:  Rojo fuerte + verde fuerte (naranja-amarillo)
    0b011000,  // F:  Rojo suave + verde fuerte (amarillo verdoso)
    0b001100,  // F#: Verde máximo
    0b001101,  // G:  Verde máximo + azul suave (cyan verdoso)
    0b001001,  // G#: Verde fuerte + azul suave (cyan)
    0b010001,  // A:  Verde suave + azul suave (cyan pálido)
    0b010100,  // A#: Rojo suave + verde suave (amarillo/ocre suave)
    0b110100   // B:  Rojo máximo + verde suave (naranja rojizo)
};

// Temas de la interfaz (CONFIG > GLOBAL CONFIG > UI Theme). Para añadir uno: una fila más en uiThemes.
// La primera fila es el tema por defecto. Su posición es lo que se guarda en EEPROM.
// Los nombres de color se mantienen para no tocar cada llamada, pero sus valores son los del tema:
// Black es el fondo y White el texto. Se leen al dibujar: no copiarlos en variables globales.
// C. Blind (para daltónicos) usa azul y naranja en lugar de verde y rojo.
struct UiTheme
{
    const char* name;
    uint16_t UiHeader;
    uint16_t UiHeaderText;
    uint16_t UiHeaderPending;
    uint16_t UiWarningBg;
    uint16_t UiCell;
    uint16_t UiTrack;
    uint16_t UiInactive;
    uint16_t UiLight;
    uint16_t UiHighlight;
    uint16_t UiGrey;
    uint16_t UiCellBorder;
    uint16_t Black;
    uint16_t DarkerGrey;
    uint16_t DarkGrey;
    uint16_t LightGrey;
    uint16_t DarkGreen;
    uint16_t Blue;
    uint16_t Green;
    uint16_t Cyan;
    uint16_t Red;
    uint16_t Yellow;
    uint16_t White;
    uint16_t Orange;
    uint16_t UiTableLine;
    uint16_t UiTableHeadLine;
    uint16_t UiPageDot;
    uint16_t UiScope;
    uint16_t UiVuGreen;
    uint16_t UiVuYellow;
    uint16_t UiVuRed;
    uint16_t UiLfoStart;
    uint16_t UiScopeBorder;
    uint16_t UiMenuText;
    uint16_t UiMenuSelected;
    uint16_t UiMacroAccent; // barra y recorrido de la página de macros
    uint16_t UiMacroTrack;  // fondo de la barra, y línea base del recorrido
    uint16_t UiModMark;     // valor modulado sobre las barras: contrasta con su relleno y su fondo en cada tema
};

PROGMEM
const UiTheme uiThemes[] = {
    {"Classic", 0xFFFF, 0x0000, 0xFD20, 0xF800, 0x2104, 0x4208, 0x73AE, 0xBDF7, 0xFF47, 0x8410, 0xFC00, 0x0000, 0x39E7, 0x7BEF, 0xC618, 0x03E0, 0x001F, 0x07E0, 0x07FF, 0xF800, 0xFFE0, 0xFFFF, 0xFD20, 0xBDF7, 0x0000, 0xFFFF, 0xFD20, 0x07E0, 0xFFE0, 0xF800, 0x07E0, 0x7BEF, 0xFFFF, 0xFD20, 0x07E0, 0x39E7, 0xF800},
    {"Dark", 0x2945, 0xFFFF, 0x0410, 0xC000, 0x2945, 0x4A49, 0xBDD7, 0xE71C, 0xFFE0, 0xBDD7, 0xFFE0, 0x0000, 0x528A, 0xA514, 0xE71C, 0x0500, 0x441F, 0x07E0, 0x07FF, 0xFA08, 0xFFE0, 0xFFFF, 0xFFE0, 0x528A, 0x528A, 0x8410, 0xFFE0, 0x07E0, 0xFFE0, 0xFA08, 0x07E0, 0x2945, 0xFFFF, 0xFFE0, 0xFFE0, 0x528A, 0xFA08},
    {"Graphite", 0x2146, 0xEF7E, 0x7A82, 0x8946, 0x2146, 0x2987, 0x7C52, 0xADB8, 0xFE8C, 0x7C32, 0xFD84, 0x0000, 0x3A09, 0x7C32, 0xADB8, 0x1C6C, 0x001F, 0x3EF2, 0x4E5E, 0xFACB, 0xFE8C, 0xEF7E, 0xFD84, 0x3A09, 0x3A09, 0x7C32, 0xFD84, 0x3EF2, 0xFE8C, 0xFACB, 0x3EF2, 0x2146, 0xEF7E, 0xFD84, 0xFD84, 0x3A09, 0x781F},
    {"C. Blind", 0x2945, 0xFFFF, 0x0396, 0xC200, 0x2104, 0x4208, 0x94B2, 0xC618, 0xFF92, 0x94B2, 0xFDA0, 0x0000, 0x39C7, 0x94B2, 0xC618, 0x02D2, 0x837F, 0x55BD, 0xAF3F, 0xE220, 0xFF92, 0xFFFF, 0xFDA0, 0x528A, 0x528A, 0x8410, 0xFDA0, 0x55BD, 0xFF92, 0xE220, 0x55BD, 0x2945, 0xFFFF, 0xFDA0, 0xFDA0, 0x6B4D, 0xC200},
    {"Pinky", 0xC88F, 0xFFFF, 0x68FA, 0x6004, 0x3844, 0x4886, 0xB453, 0xF65B, 0xFF89, 0xB453, 0xFF89, 0x0000, 0x5948, 0xB453, 0xF65B, 0xA08B, 0x8AFE, 0xFAF5, 0xAFFE, 0xFA8A, 0xFF89, 0xFFFF, 0xFF89, 0x894B, 0x7849, 0xFAF5, 0xFF89, 0xFAF5, 0xFF89, 0xFA8A, 0xFAF5, 0xB453, 0xA63F, 0xFFFF, 0xFAF5, 0x5948, 0x781F},
    {"Brighty", 0x2104, 0xFFFF, 0x797F, 0xE006, 0x2104, 0x3186, 0xA514, 0xE71C, 0xFF20, 0xA514, 0xFF20, 0x0000, 0x4A49, 0xA514, 0xE71C, 0xD2C0, 0xA27F, 0xFBC0, 0xC47F, 0xF945, 0xFF20, 0xFFFF, 0xFF20, 0x2104, 0x0000, 0xFF20, 0x07E8, 0x07E0, 0xFFE0, 0xF800, 0xFA40, 0x2104, 0xFFFF, 0xFF20, 0xFF20, 0x4A49, 0xFFFF},
};
const uint8_t UI_THEME_COUNT = sizeof(uiThemes) / sizeof(uiThemes[0]);

uint16_t UiHeader;
uint16_t UiHeaderText;
uint16_t UiHeaderPending;
uint16_t UiWarningBg;
uint16_t UiCell;
uint16_t UiTrack;
uint16_t UiInactive;
uint16_t UiLight;
uint16_t UiHighlight;
uint16_t UiGrey;
uint16_t UiCellBorder;
uint16_t Black;
uint16_t DarkerGrey;
uint16_t DarkGrey;
uint16_t LightGrey;
uint16_t DarkGreen;
uint16_t Blue;
uint16_t Green;
uint16_t Cyan;
uint16_t Red;
uint16_t Yellow;
uint16_t White;
uint16_t Orange;
uint16_t UiTableLine;
uint16_t UiTableHeadLine;
uint16_t UiPageDot;
uint16_t UiScope;
uint16_t UiVuGreen;
uint16_t UiVuYellow;
uint16_t UiVuRed;
uint16_t UiLfoStart;
uint16_t UiScopeBorder;
uint16_t UiMenuText;
uint16_t UiMacroAccent;
uint16_t UiMacroTrack;
uint16_t UiModMark;
uint16_t UiMenuSelected;

FLASHMEM
void applyUiTheme()
{
    if(uiTheme >= UI_THEME_COUNT) { uiTheme = 0; uiBold = true; } // EEPROM sin este ajuste: Classic en negrita
    const UiTheme& theme = uiThemes[uiTheme];
    UiHeader = theme.UiHeader;
    UiHeaderText = theme.UiHeaderText;
    UiHeaderPending = theme.UiHeaderPending;
    UiWarningBg = theme.UiWarningBg;
    UiCell = theme.UiCell;
    UiTrack = theme.UiTrack;
    UiInactive = theme.UiInactive;
    UiLight = theme.UiLight;
    UiHighlight = theme.UiHighlight;
    UiGrey = theme.UiGrey;
    UiCellBorder = theme.UiCellBorder;
    Black = theme.Black;
    DarkerGrey = theme.DarkerGrey;
    DarkGrey = theme.DarkGrey;
    LightGrey = theme.LightGrey;
    DarkGreen = theme.DarkGreen;
    Blue = theme.Blue;
    Green = theme.Green;
    Cyan = theme.Cyan;
    Red = theme.Red;
    Yellow = theme.Yellow;
    White = theme.White;
    Orange = theme.Orange;
    UiTableLine = theme.UiTableLine;
    UiTableHeadLine = theme.UiTableHeadLine;
    UiPageDot = theme.UiPageDot;
    UiScope = theme.UiScope;
    UiVuGreen = theme.UiVuGreen;
    UiVuYellow = theme.UiVuYellow;
    UiVuRed = theme.UiVuRed;
    UiLfoStart = theme.UiLfoStart;
    UiScopeBorder = theme.UiScopeBorder;
    UiMenuText = theme.UiMenuText;
    UiMenuSelected = theme.UiMenuSelected;
    UiMacroAccent = theme.UiMacroAccent;
    UiMacroTrack = theme.UiMacroTrack;
    UiModMark = theme.UiModMark;
}
const uint16_t VeryDarkGrey = 0x2104;    /*  32,  32,  32 */

const uint16_t Navy = 0x000F;      /*   0,   0, 128 */
const uint16_t DarkCyan = 0x03EF;      /*   0, 128, 128 */
const uint16_t Maroon = 0x7800;      /* 128,   0,   0 */
const uint16_t Purple = 0x780F;      /* 128,   0, 128 */
const uint16_t Olive = 0x7BE0;      /* 128, 128,   0 */
const uint16_t Magenta = 0xF81F;      /* 255,   0, 255 */
const uint16_t GreenYellow = 0xAFE5;      /* 173, 255,  47 */
const uint16_t Pink = 0xF81F;
const uint16_t DarkOrange      = 0xFC60;      /* 255, 140,   0 */

// uint16_t rgb565_from_triplet(uint8_t red, uint8_t green, uint8_t blue)
// {
//   red   >>= 3;
//   green >>= 2;
//   blue  >>= 3;
//   return (red << 11) | (green << 5) | blue;
// }

// SERIAL DATA:
enum controlConnect
{
    CONTROL_DISCONNECTED,
    CONTROL_SERIAL_OK,
    CONTROL_USB_OK,
    CONTROL_SERIAL_UNIVERSAL_TESTER_USB
};

uint8_t controlConnect = 0;

// por definir aún como será la comunicación con los leds
struct serialMsg
{
    int8_t type; // del enum controls,
    int8_t val;
    int8_t check;
};

enum val
{
    BUTT_RELEASE = -1,
    BUTT_PRESS = 1,
    ENC_MINUS = -10,
    ENC_PLUS = 10
};

// borrar

void storeCC(byte channel, byte CCnumber, byte CCvalue)
{
#ifdef ARK_DEBUG
    // Serial.print("\n CC:");
    // Serial.print(CCnumber);
    // Serial.print(" valor:");
    // Serial.print(CCvalue);
#endif  
  if(midiLearn == true)
  {
    for(int t = 0; t < MAX_TRACKS; t++)
    {
        for(int p = 0; p < MAX_MOD_PARAMS; p++)
        {
            if(chan[t].mod.p[p].source == MIDI_LEARN)
            {
                chan[t].mod.p[p].source = CCnumber + MIDI_CC_0;
                displayNeedsUpdate = true;
            }
        }
    }
    midiLearn = false;
  }
  storeMidiCC[CCnumber] = CCvalue;
}

// static bool encCoreRef[8];
uint8_t encCoreRef;
enum encCoreList
{
    ENC_4A = 0, // -> 6
    ENC_4B = 1, // -> 7
    ENC_2A = 2, // -> 2
    ENC_2B = 3, // -> 3
    ENC_3A = 4, // -> 4
    ENC_1B = 5, // -> 1
    ENC_3B = 6, // -> 5
    ENC_1A = 7, // -> 0
};

PROGMEM const uint8_t encBitList[8] = {0, 5, 1, 4, 2, 3, 7, 6};

void readCoreEnc()
{
    // esta funcion no hace nada de momento, solo lee los valores del shift register sin procesarlos
    digitalWriteFast(encSH, HIGH);
    for(int i = 0; i < 8; i++)
    {
        digitalWrite(encCLK, LOW); 
        bitWrite(encCoreRef, encBitList[i], digitalReadFast(encQH));
        digitalWrite(encCLK, HIGH); 
    }
    digitalWriteFast(encSH, LOW);
}

// =============================================================================
//  Drop this into ARK's screens file. Nothing here lives in the library.
// =============================================================================
 
DMAMEM MidiThing::Client mtClient;   // ~96 B, parked in RAM2
MidiThing::Ui            mtUi;       // ~28 B

FLASHMEM
void hardwareInit()
{
    // Configurar velocidad SPI antes de inicializar el display
    SPI1.begin();
  
    // Inicializar el display
    tft.initR(INITR_BLACKTAB);
    tft.setFrameBuffer(my_frame_buffer);
    tft.useFrameBuffer(true);  
    tft.setRotation(1);
    tft.setTextWrap(false);

    uint8_t vcom = 0x3F;  // o 0x3E, prueba cuál de los dos ves mejor
    tft.sendCommand(0xC5, &vcom, 1);

    myusb.begin();
    myusb.Task();

    // ANIMACION INTRO:
    {
        tft.fillScreen(ST77XX_BLACK);
        tft.updateScreenAsync();
        tft.setFont(Arial_48);
        
        int16_t x1, y1;
        uint16_t w, h;
        tft.getTextBounds("ARK", 0, 0, &x1, &y1, &w, &h);
        int finalX = (160 - w) / 2;
        int yPos = (128 - h) / 2;
        
        digitalWrite(pwmPin, LOW);

        // Fase 1: Deslizar desde la derecha (como opción 4)
        for(int x = 160; x >= finalX; x -= 4) {
            tft.fillScreen(ST77XX_BLACK);
            tft.setCursor(x, yPos);
            tft.setTextColor(ST77XX_ORANGE);
            tft.print("ARK");
            tft.updateScreenAsync();
            delay(10);
        }
        
        // Fase 2: Efecto de escaneo bajando (como opción 2)
        for(int y = 0; y < 128; y += 2) {
            tft.drawFastHLine(0, y, 160, ST77XX_BLUE);
            tft.updateScreenAsync();
            delay(5);
            tft.drawFastHLine(0, y, 160, ST77XX_BLACK);
        }
        
        // Fase 3: Efecto de escaneo subiendo 
        for(int y = 127; y > 0; y -= 2) {
            tft.drawFastHLine(0, y, 160, ST77XX_BLUE);
            tft.updateScreenAsync();
            delay(5);
            tft.drawFastHLine(0, y, 160, ST77XX_BLACK);
        }

        tft.fillScreen(ST77XX_BLACK);
        tft.updateScreenAsync();
    }

    tft.setTextColor(White);
    tft.setFont(Arial_10);
    tft.fillScreen(Black);
    tft.setCursor(0,0);
    tft.print("Firmware version ");
    tft.println(firmwareVersion / 100.0);

    tft.updateScreenAsync();

    // controller:
    Serial8.begin(115200); 

    serialMsg serData;
    serData.type = HELLO_WORLD;
    serData.val = 0;
    serData.check = HELLO_WORLD;
    Serial8.write((byte*)&serData, sizeof(serData));

    delay(10);
    
    if ((unsigned int)Serial8.available() >= sizeof(serialMsg)) 
    {
        serialMsg serData_;
        Serial8.readBytes((byte*)&serData_, sizeof(serData_));
        // Verificar checksum
        int8_t chk = serData_.type + serData_.val;
        if(serData_.check == chk)
        {
            tft.print("Control ");
            tft.println(serData_.val / 10.0);
            serData.type = LED_BRIGHTNESS;
            serData.val = ledBright;
            serData.check = LED_BRIGHTNESS + ledBright;
            Serial8.write((byte*)&serData, sizeof(serData));
            
            controlConnect = CONTROL_SERIAL_OK;

            // con el control en Serial8 miramos si hay un universal tester en el USB:
            // esperamos a que aparezca el dispositivo, mandamos HELLO_WORLD y tiene que responder I_AM_UNIVERSAL_TESTER
            elapsedMillis usbTimer = 0;
            while(!userial && usbTimer < 500) myusb.Task();

            #ifdef ARK_DEBUG
            Serial.print("userial: ");
            Serial.print((bool)userial);
            Serial.print(" ms: ");
            Serial.println((uint32_t)usbTimer);
            #endif

            if(userial)
            {
                serData.type = HELLO_WORLD;
                serData.val = 0;
                serData.check = HELLO_WORLD;
                userial.write((byte*)&serData, sizeof(serData));

                // leemos mensajes hasta encontrar la respuesta (el tester también manda ENTER_AUTO_CALIBRATION cada 2s)
                usbTimer = 0;
                while(usbTimer < 300 && controlConnect != CONTROL_SERIAL_UNIVERSAL_TESTER_USB)
                {
                    myusb.Task();
                    if ((unsigned int)userial.available() >= sizeof(serialMsg))
                    {
                        serialMsg serData_;
                        userial.readBytes((byte*)&serData_, sizeof(serData_));
                        int8_t chk = serData_.type + serData_.val;
                        if(serData_.check == chk && serData_.type == I_AM_UNIVERSAL_TESTER)
                        {
                            tft.println("Universal Tester USB");
                            controlConnect = CONTROL_SERIAL_UNIVERSAL_TESTER_USB;
                        }
                    }
                }
            }
        }
        else tft.println("Control error!");
    }
    else 
    {
        userial.write((byte*)&serData, sizeof(serData));
        delay(500);
        myusb.Task();

        if ((unsigned int)userial.available() >= sizeof(serialMsg)) 
        {
            serialMsg serData_;
            userial.readBytes((byte*)&serData_, sizeof(serData_));
            // Verificar checksum
            int8_t chk = serData_.type + serData_.val;
            if(serData_.check == chk)
            {
                tft.print("Control ");
                tft.println(serData_.val / 10.0);
                serData.type = LED_BRIGHTNESS;
                serData.val = ledBright;
                serData.check = LED_BRIGHTNESS + ledBright;
                userial.write((byte*)&serData, sizeof(serData));

                controlConnect = CONTROL_USB_OK;
            }
            else tft.println("Control error!");
        }
        else tft.println("Control not found");
    }
    
    if(SD.begin(BUILTIN_SDCARD))
    {
        tft.println("SD OK");
        if(!SD.exists("/WAVETABLES")) SD.mkdir("/WAVETABLES");   // for the WAVETABLE device (wavetables.h)
    }
    else
    {
        tft.println("No microSD detected");
    }

    tft.updateScreenAsync();

    //  MIDI CC:
    usbHostMidi.setHandleControlChange(storeCC);
    MIDI.setHandleControlChange(storeCC);
    usbMIDI.setHandleControlChange(storeCC); // x si mandamos cc desde el ordenador?

    // IMPORTANTE: configurar buffers ANTES de MIDI.begin()
    Serial3.addMemoryForRead(midi_rx_buffer, sizeof(midi_rx_buffer));
    Serial3.addMemoryForWrite(midi_tx_buffer, sizeof(midi_tx_buffer));
    MIDI.begin(MIDI_CHANNEL_OMNI);

    if(midiThru == false)
    {
        MIDI.turnThruOff();
    }
    else MIDI.turnThruOn();

    // midi extra para versiones v8 o superior
    Serial7.addMemoryForWrite(midi_tx_buffer_2, sizeof(midi_tx_buffer_2));
    Serial7.addMemoryForRead(midi_rx_buffer_2, sizeof(midi_rx_buffer_2));
    MIDI2.begin(MIDI_CHANNEL_OMNI);
    MIDI2.turnThruOff();
    MIDI2.setHandleSystemExclusive([](byte* d, unsigned size) {
    mtClient.handleSysEx(d, (uint16_t)size);
    });

    mtClient.begin(mtSend, MidiThing::MOD_MIDITHINGY_RP, 0);  // <- esto
    mtClient.onRx([](MidiThing::RxEvent ev, uint8_t n, uint8_t p) {
        mtUi.applyRx(ev, n, p);
    });
    mtUi.begin(&mtClient);

    // clock & reset
    pinMode(clockInput, INPUT);
    pinMode(resetInput, INPUT);

    pinMode(clockOutput, OUTPUT);
    pinMode(resetOutput, OUTPUT);
    // salidas de trigger
    pinMode(triggMOSI, OUTPUT);
    pinMode(triggSS, OUTPUT);
    pinMode(triggSCK, OUTPUT);
    // leds del core:
    pinMode(ledMOSI, OUTPUT);
    pinMode(ledSS, OUTPUT);
    pinMode(ledSCK, OUTPUT);
    // botones del core:
    pinMode(buttSH, OUTPUT);
    pinMode(buttCLK, OUTPUT);
    pinMode(buttQH, INPUT);
    // encoders del core:
    pinMode(encSH, OUTPUT);
    pinMode(encCLK, OUTPUT);
    pinMode(encQH, INPUT);
    // ENTRADAS DE CV (las lee el ADC por DMA: cvAdcBegin() en setup, después de hardwareInit())

    pinMode(cvIn1, INPUT);
    pinMode(cvIn2, INPUT);
    pinMode(cvIn3, INPUT);
    pinMode(cvIn4, INPUT);
    pinMode(cvIn5, INPUT);
    pinMode(cvIn6, INPUT);
   

    // Leer estado inicial de los encoders
    readCoreEnc();
    encoderPrevState[0] = (bitRead(encCoreRef, 0)  << 1) | (bitRead(encCoreRef, 1));
    encoderPrevState[1] = (bitRead(encCoreRef, 2)  << 1) | (bitRead(encCoreRef, 3));
    encoderPrevState[2] = (bitRead(encCoreRef, 4)  << 1) | (bitRead(encCoreRef, 5));
    encoderPrevState[3] = (bitRead(encCoreRef, 6)  << 1) | (bitRead(encCoreRef, 7));

    for(int i = 0; i < 128; i++)
    {
        storeMidiCC[i] = 0;
    }
}
// en triggOut vamos escribiendo los gates/triggers, lo pongo de 32 por si hay salidas no asignadas
uint32_t triggOut;
bool clockInRef = false;
bool resetInRef = false;
int16_t cvVal[6];
int8_t cvVoct[6];

#ifdef TEST_SYSEX
// nivel simulado desde el test (testSysex.h); sin override manda el pin real
bool tsxClockOverride = false, tsxClockLevel = false;
bool tsxResetOverride = false, tsxResetLevel = false;
// matriz de ruteo: salidas de gate (0-15, 16 = jack R, 17 = jack C) que se han activado desde la última lectura,
// y el Mixer Mode antiguo (0-4) de la última conversión al cargar (-1 si no ha habido)
uint32_t tsxGateSeen = 0;
int8_t tsxLegacyMix = -1;
#endif

// nivel de las entradas de clock y reset (true = alto), todas las lecturas pasan por aquí
inline bool readClockIn()
{
    #ifdef TEST_SYSEX
    if(tsxClockOverride) return tsxClockLevel;
    #endif
    return !digitalReadFast(clockInput);
}

inline bool readResetIn()
{
    #ifdef TEST_SYSEX
    if(tsxResetOverride) return tsxResetLevel;
    #endif
    return !digitalReadFast(resetInput);
}

bool checkClockIn()
{
    // esta función retorna true solo si ha cambiado el estado de low a high
    bool result = false;
    bool temp = readClockIn();

    if(temp != clockInRef)
    {
        clockInRef = temp;
        result = temp;
    }
    return result;
}

// Salidas de gate: 0-15 las de los shift registers (hoy solo existen 0-7), 16 el jack R (reset) y 17 el jack C
// (clock); en chan[].trigOut, +1: 1-16, 17 y 18. Así una ampliación a 16 gates no cambia la numeración.
// Cada salida tiene una sola fuente:
// un track (0-15), el clock (GATE_SRC_CLK), el reset (GATE_SRC_RST) o ninguna (GATE_SRC_NONE).
// El estado de cada fuente va en triggOut (1 = activa); el bit de GATE_SRC_NONE siempre está a 0.
const uint8_t GATE_SRC_NONE = MAX_TRACKS;
const uint8_t GATE_SRC_CLK = MAX_TRACKS + 1;
const uint8_t GATE_SRC_RST = MAX_TRACKS + 2;
const uint8_t GATE_SHIFT_OUTS = 8;  // salidas de gate que hay en el hardware (los shift registers)
const uint8_t GATE_JACK_R = 16, GATE_JACK_C = 17, GATE_OUTS = 18;
uint8_t triggMap[GATE_OUTS];
bool clockRouted = true, resetRouted = true; // el clock / el reset salen por algún sitio

// Dónde van el clock y el reset (matriz de ruteo), en ext.CROuts (EXTRA.DAT): 0 = su jack (lo de siempre),
// y si no, como chan[].trigOut: 1-16 salida de gate, 17 jack R, 18 jack C; GATE_DEST_NONE = ninguna.
// Sin EXTRA.DAT (proyectos antiguos) valen 0: salen por su jack.
const uint8_t GATE_DEST_NONE = 255;
inline uint8_t clockDest() { return ext.CROuts[0]; }
inline uint8_t resetDest() { return ext.CROuts[1]; }
inline void setClockDest(uint8_t d) { ext.CROuts[0] = d; }
inline void setResetDest(uint8_t d) { ext.CROuts[1] = d; }
// salida (0-17) de un destino guardado, o GATE_OUTS si no sale; ownJack es GATE_JACK_C para el clock y R para el reset
inline uint8_t gateDestOut(uint8_t d, uint8_t ownJack)
{
    if(d == 0) return ownJack;
    if(d <= GATE_OUTS) return d - 1;
    return GATE_OUTS;
}

FLASHMEM
void setTtriggOut(bool fix)
{
    // esta función asigna las salidas de trigger y borra los solapamientos si es necesario

    // Primero resetear todas las salidas del mapa
    for(int i = 0; i < GATE_OUTS; i++)
    {
        triggMap[i] = GATE_SRC_NONE;
    }

    // clock y reset, donde diga la matriz (por defecto, sus jacks)
    const uint8_t clkOut = gateDestOut(clockDest(), GATE_JACK_C), rstOut = gateDestOut(resetDest(), GATE_JACK_R);
    clockRouted = clkOut < GATE_OUTS;
    resetRouted = rstOut < GATE_OUTS;
    if(clockRouted) triggMap[clkOut] = GATE_SRC_CLK;
    if(resetRouted) triggMap[rstOut] = GATE_SRC_RST;

    // Luego procesar todos los tracks (trigOut 1-16 salidas de gate, 17 jack R, 18 jack C)
    for(int i = 0; i < MAX_TRACKS; i++)
    {
        // fix de duplicados
        if(fix == true && i != selTrack && chan[i].trigOut == chan[selTrack].trigOut)
            chan[i].trigOut = 0;
        // asignación: una salida que ya tienen el clock o el reset no se le quita (el track se queda sin gate)
        if(chan[i].trigOut == 0) continue;
        if(chan[i].trigOut <= GATE_OUTS && triggMap[chan[i].trigOut - 1] == GATE_SRC_NONE)
            triggMap[chan[i].trigOut - 1] = i;
        else if(chan[i].trigOut > GATE_OUTS || triggMap[chan[i].trigOut - 1] > GATE_SRC_NONE)
            chan[i].trigOut = 0;
    }
}


void writeTrigg() // funcion para actualizar las salidas de gate / trigger
{

    // test de alineacón con audio
    // while(reverb->getCallBackDone() == false) { 
    //     // wait...
    // }

    digitalWriteFast(triggSS, LOW);
    for(int i = GATE_SHIFT_OUTS - 1; i >= 0; i--)
    {
        digitalWrite(triggSCK, LOW); 
        digitalWrite(triggMOSI, bitRead(triggOut, triggMap[i])); 
        digitalWrite(triggSCK, HIGH); 
    }
    digitalWriteFast(triggSS, HIGH);
    // jacks R y C: activos en bajo
    digitalWriteFast(resetOutput, !bitRead(triggOut, triggMap[GATE_JACK_R]));
    digitalWriteFast(clockOutput, !bitRead(triggOut, triggMap[GATE_JACK_C]));
    #ifdef TEST_SYSEX
    for(uint8_t i = 0; i < GATE_OUTS; i++) if(bitRead(triggOut, triggMap[i])) tsxGateSeen |= 1UL << i;
    #endif
}

// El secuenciador escribe el clock y el reset con el nivel del pin de siempre (bajo = activo). Por su jack
// salen directos, como antes; si la matriz los manda a otra salida, se actualizan todas.
void clockOutWrite(bool pinLevel)
{
    bitWrite(triggOut, GATE_SRC_CLK, !pinLevel);
    #ifdef TEST_SYSEX
    if(!pinLevel && triggMap[GATE_JACK_C] == GATE_SRC_CLK) tsxGateSeen |= 1UL << GATE_JACK_C;
    #endif
    if(triggMap[GATE_JACK_C] == GATE_SRC_CLK) digitalWriteFast(clockOutput, pinLevel);
    else if(clockRouted) writeTrigg();
}

void resetOutWrite(bool pinLevel)
{
    bitWrite(triggOut, GATE_SRC_RST, !pinLevel);
    #ifdef TEST_SYSEX
    if(!pinLevel && triggMap[GATE_JACK_R] == GATE_SRC_RST) tsxGateSeen |= 1UL << GATE_JACK_R;
    #endif
    if(triggMap[GATE_JACK_R] == GATE_SRC_RST) digitalWriteFast(resetOutput, pinLevel);
    else if(resetRouted) writeTrigg();
}

static bool coreLedControl;
const int MAX_CORE_LEDS = 24; // BUTT_DEVICE_R + 1;
void writeCoreLeds()
{
    digitalWriteFast(ledSS, LOW);
    for(int i = 0; i < MAX_CORE_LEDS; i++)
    {
        digitalWrite(ledSCK, LOW); 
        digitalWrite(ledMOSI, bitRead(coreLeds, i));
        digitalWrite(ledSCK, HIGH); 
    }
    digitalWriteFast(ledSS, HIGH);

    coreLedControl = !coreLedControl;
}
// float covertToVolts(int analogVal_)
// {
//     // para una resolucion de 10 bits:
//     return map(analogVal_, 0, 1023, 10.0f, -5.0f);
// }

PROGMEM const uint8_t HelloWorldLedPatt[] =
{
    BUTT_PLAY_G,
    BUTT_TEMPO_G,
    BUTT_PROJECT_G,
    BUTT_GLOBAL_G,
    BUTT_SCENE_G,
    BUTT_TRACK_G,
    BUTT_MOD_G,
    BUTT_LFO_G,
    BUTT_PREV_G,
    BUTT_NEXT_G,
    BUTT_DEVICE_G,
    BUTT_MIXER_G,
};
FLASHMEM void helloWorld()
{
    for(int i = 0; i < MAX_CORE_LEDS / 2; i++)
    {
        coreLeds = 0;
        bitSet(coreLeds, HelloWorldLedPatt[i]);
        writeCoreLeds();
        delay(60);
    }
}

#endif