/*
CIV_template - z_userprog - adapted for the requirements of Glenn, VK3PE by DK8RW, May 16, 22
    vk3pe is using a "TTGO" ESP32 module.
    Band select BCD outputs set to be active Hi.NOTE: a BCD to Decimal chip will be used also
     to provide 10 band outputs.
    PTT output is active LOW

This is the part, where the user can put his own procedures in

The calls to this user programs shall be inserted wherever it suits - search for //!//
in all files

*/

#include <TFT_eSPI.h>       //using this LIB now.  https://github.com/Bodmer/TFT_eSPI    
// IMPORTANT!  
//      In the "User_Setup_Select.h" file, enable "#include <User_Setups/Setup25_TTGO_T_Display.h>"

// #define WIFI

#ifdef WIFI
// activate Wifi
#include <WiFi.h>
#include <PubSubClient.h>

// Replace the next variables with your SSID/Password combination
const char* ssid = "ABCNET";
const char* password = "passw0rd";
#define CONNECTION_TIMEOUT 10
#endif


//=========================================================================================
// user part of the defines

// if defined, the bit pattern of the output pins is inverted in order to compensate
// the effect of inverting HW drivers (active, i.e.uncommented by default)
#define invDriver         //if active, inverts band BCD out
//#define Inv_PTT           //if active, PTT out is Low going.




#define VERSION_USER "usrprg VK3PE V0_3 May 31st, 2022 with mods by DL1BZ, 2023"

#define NUM_BANDS 13   /* Number of Bands (depending on the radio) */

// Hooks & shared state from zz_webui.ino
extern bool          G_overlayActive;
extern int16_t       G_corrFact[11];
extern const int16_t PA_BASE_VOLTAGE[11];
extern int           G_lastBaseVoltage;
extern int           G_lastCorrFact;
extern int           G_lastBandvoltage;
extern int           G_lastDAC;
extern unsigned long G_lastFreqKHz;
void webuiSetup();
void webuiLoop();
void drawWifiDot();
void applyBandVoltage(uint8_t bandcode);
void redrawMainScreen();
void drawMainHeader();
void btLinkSetup();
void btLinkLoop();
bool btLinkConnected();
bool btLinkPairing();
bool btLinkPairCodeValid();
uint32_t btLinkPairCode();
String btLinkMacText();
bool btLinkTakeUiDirty();
uint32_t btLinkPairRemainMs();
void btLinkArmPairing();
void btLinkStartPairing();
void setRXTX(uint8_t newState);

//-----------------------------------------------------------------------------------------
//for TFT
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite spr = TFT_eSprite(&tft);   // Single reusable 1-bit off-screen buffer (240x55 = 1650 bytes!)
bool sprReady = false;
static uint16_t G_lastWifiDotColor = 0x1234; // sentinel so first draw always runs
static bool G_freqBgDrawn = false;

#define screen_width  240       //placement of text etc must fit withing these boundaries.
#define screen_heigth 135

// all my known colors for ST7789 TFT (but not all used in program)
#define B_DD6USB 0x0004    //   0,   0,   4  my preferred background color !!!   now vk3pe ?
#define BLACK 0x0000       //   0,   0,   0
#define NAVY 0x000F        //   0,   0, 123
#define DARKGREEN 0x03E0   //   0, 125,   0
#define DARKCYAN 0x03EF    //   0, 125, 123
#define MAROON 0x7800      // 123,   0,   0
#define PURPLE 0x780F      // 123,   0, 123
#define OLIVE 0x7BE0       // 123, 125,   0
#define LIGHTGREY 0xC618   // 198, 195, 198
#define DARKGREY 0x7BEF    // 123, 125, 123
#define BLUE 0x001F        //   0,   0, 255
#define GREEN 0x07E0       //   0, 255,   0
#define CYAN 0x07FF        //   0, 255, 255
#define RED 0xF800         // 255,   0,   0
#define MAGENTA 0xF81F     // 255,   0, 255
#define YELLOW 0xFFE0      // 255, 255,   0
#define WHITE 0xFFFF       // 255, 255, 255
#define ORANGE 0xFD20      // 255, 165,   0
#define GREENYELLOW 0xAFE5 // 173, 255,  41
#define PINK 0xFC18        // 255, 130, 198
//*************************************************************

//=================================================
// Mapping of port-pins to functions on ESP32 TTGO
//=================================================

// the Pins for SPI
#define TFT_CS    5
#define TFT_DC   16
#define TFT_MOSI 19
#define TFT_SCLK 18
#define TFT_RST  23
#define TFT_BL    4

#define PTTpin    17      //PTT out pin
#define PTTpinHF  26      //PTT out HF
#define PTTpinVHF 33      //PTT out VHF
#define PTTpinUHF 32      //PTT out UHF

boolean HF_ptt_Enable;
boolean VHF_ptt_Enable;
boolean UHF_ptt_Enable;

int bandvoltage;
#define LED 27       //Band voltage
#define C_RELAIS  25 //Coax relais HF / VHF-UHF

// For analogue PWM output
int brightness = 0;
const int freq = 5000;     //PWM Freq
const int ledChannel = 0;  //
const int resolution = 10; // possible resolution 8, 10, 12, 15 bit

//=========================================================================================
// user part of the database
// e.g. :
uint8_t         G_currentBand = NUM_BANDS;  // Band in use (default: not defined)

//=====================================================
// this is called, when the RX/TX state changes ...
//=====================================================
void  userPTT(uint8_t newState) {

#ifdef debug
    Serial.println(newState);                     //prints '1' for Tx, '0' for Rx
#endif
    if (!G_overlayActive) {
      if (newState) {                                    // '1' = Tx mode
         Draw_TX();
      }   //Tx mode
      else {
         Draw_RX();
      } //Rx mode
    }

#ifdef Inv_PTT 
    digitalWrite(PTTpin, !newState);    //--inverted-- output version:  Clr =Tx, Hi =Rx  
    if (HF_ptt_Enable) {
        digitalWrite(PTTpinHF, !newState);
    }
    if (VHF_ptt_Enable) {
        digitalWrite(PTTpinVHF, !newState);
    }
    if (UHF_ptt_Enable) {
        digitalWrite(PTTpinUHF, !newState);
    }
#else
    digitalWrite(PTTpin, newState);    // Clr =Rx, Hi =Tx 
    if (HF_ptt_Enable) {
        digitalWrite(PTTpinHF, newState);
    }
    if (VHF_ptt_Enable) {
        digitalWrite(PTTpinVHF, newState);
    }
    if (UHF_ptt_Enable) {
        digitalWrite(PTTpinUHF, newState);
    }
#endif 
}

static const unsigned long PTT_FAILSAFE_MS = 5000;
static bool G_pttFailsafeArmed = false;
static bool G_pttFailsafeTripped = false;
static unsigned long G_pttFailsafeStartMs = 0;

static bool pttCatLinkOk() {
#ifdef useBT
    if (!btLinkConnected()) return false;
#endif
    return (G_radioOn == RADIO_ON);
}

static void forcePttRxPins() {
#ifdef Inv_PTT
    digitalWrite(PTTpin, HIGH);
    digitalWrite(PTTpinHF, HIGH);
    digitalWrite(PTTpinVHF, HIGH);
    digitalWrite(PTTpinUHF, HIGH);
#else
    digitalWrite(PTTpin, LOW);
    digitalWrite(PTTpinHF, LOW);
    digitalWrite(PTTpinVHF, LOW);
    digitalWrite(PTTpinUHF, LOW);
#endif
}

static void pttFailsafeLoop() {
    if (pttCatLinkOk()) {
        G_pttFailsafeArmed = false;
        G_pttFailsafeTripped = false;
        return;
    }

    if (!G_pttFailsafeArmed) {
        G_pttFailsafeArmed = true;
        G_pttFailsafeStartMs = millis();
        return;
    }

    if (G_pttFailsafeTripped) return;
    if ((millis() - G_pttFailsafeStartMs) < PTT_FAILSAFE_MS) return;

    G_pttFailsafeTripped = true;
    forcePttRxPins();
    if (G_RXTX) {
        setRXTX(0);
    }
#ifdef debug
    Serial.println("[PTT] Failsafe: Verbindung weg, PTT aus");
#endif
}

//=========================================================================================
// creating bandinfo based on the frequency info

//-----------------------------------------------------------------------------------------
// tables for band selection and bittpattern calculation

//for IC-705 which has no 60M band:
//---------------------------------
// !!! pls adapt "NUM_BANDS" if changing the number of entries in the tables below !!!

// lower limits[kHz] of the bands: NOTE, these limits may not accord with band  edges in your country.
constexpr unsigned long lowlimits[NUM_BANDS] = {
  1000, 2751, 4501,  6001,  8501, 13001, 16001, 19501, 23001, 26001, 35001, 144000 , 430000
};
// upper limits[kHz] of the bands:  //see NOTE above.
constexpr unsigned long uplimits[NUM_BANDS] = {
  2750, 4500, 6000,  8500, 13000, 16000, 19500, 23000, 26000, 35000, 60000 ,148000 , 470000
};


// "xxM" display for the TFT display. ie show what band the unit is current on in "meters"
const String (band2string[NUM_BANDS + 1]) = {
    // 160     80   60    40     30      20     17      15     12     10      6     NDEF
      "160m"," 80m", " 60m",  " 40m"," 30m", " 20m"," 17m", " 15m"," 12m"," 10m","  6m", "  2m","70cm" ," Out"

};

//------------------------------------------------------------
// set the bitpattern in the HW

void set_HW(uint8_t BCDsetting) {

   

#ifdef debug
    // Test output to control the proper functioning:
    Serial.print(" Pins ");
    #endif

}

//-----------------------------------------------------------------------------------------
// get the bandnumber matching to the frequency (in kHz)

byte get_Band(unsigned long frq) {
    byte i;
    for (i = 0; i < NUM_BANDS; i++) {
        //for (i=1; i<NUM_BANDS; i++) {   
        if ((frq >= lowlimits[i]) && (frq <= uplimits[i])) {
            return i;
        }
    }
    return NUM_BANDS; // no valid band found -> return not defined
}

//------------------------------------------------------------------
//    Show frequency in 'kHz' and band in 'Meters' text on TFT vk3pe
//------------------------------------------------------------------
void show_Meters(void)
{
    if (G_overlayActive) return;

    tft.drawRoundRect(0, TFT_BOT_Y, TFT_BAND_W, TFT_BOT_H, 5, WHITE);
    if (sprReady) {
      spr.fillRect(0, 0, 97, 47, 0);
      spr.setTextColor(1, 0);
      spr.setFreeFont(&FreeSansBold18pt7b);
      spr.setTextSize(1);
      String bandStr = band2string[G_currentBand];
      bandStr.trim();
      spr.setCursor(2, 34);
      spr.print(bandStr);
      tft.setBitmapColor(WHITE, BLACK);
      spr.pushSprite(4, TFT_BOT_Y + 4, 0, 0, 97, 47);
    } else {
      tft.fillRect(0, TFT_BOT_Y, TFT_BAND_W, TFT_BOT_H, BLACK);
      tft.drawRoundRect(0, TFT_BOT_Y, TFT_BAND_W, TFT_BOT_H, 5, WHITE);
      tft.setTextColor(WHITE, BLACK);
      tft.setFreeFont(&FreeSansBold18pt7b);
      tft.setTextSize(1);
      String bandStr = band2string[G_currentBand];
      bandStr.trim();
      tft.setCursor(6, TFT_BOT_Y + 38);
      tft.print(bandStr);
    }
    tft.setFreeFont(NULL);
}

void show_Mode(uint8_t newModMode, uint8_t newRXfilter)
{
       if (G_overlayActive) return;
       String modStr = modModeStr[newModMode];
       String filStr = FilStr[newRXfilter];
       modStr.trim();
       filStr.trim();
       tft.drawRoundRect(TFT_MODE_X, TFT_BOT_Y, TFT_MODE_W, TFT_BOT_H, 5, WHITE);
       if (sprReady) {
         spr.fillRect(0, 0, TFT_MODE_W - 6, 47, 0);
         spr.setFreeFont(&FreeSans9pt7b);
         spr.setTextSize(1);
         spr.setTextColor(1, 0);
         spr.setCursor(2, 18);
         spr.print(modStr);
         spr.setCursor(2, 40);
         spr.print(filStr);
         tft.setBitmapColor(WHITE, BLACK);
         spr.pushSprite(TFT_MODE_X + 3, TFT_BOT_Y + 4, 0, 0, TFT_MODE_W - 6, 47);
       } else {
         tft.fillRect(TFT_MODE_X, TFT_BOT_Y, TFT_MODE_W, TFT_BOT_H, BLACK);
         tft.drawRoundRect(TFT_MODE_X, TFT_BOT_Y, TFT_MODE_W, TFT_BOT_H, 5, WHITE);
         tft.setFreeFont(&FreeSans9pt7b);
         tft.setTextSize(1);
         tft.setTextColor(WHITE, BLACK);
         tft.setCursor(TFT_MODE_X + 6, TFT_BOT_Y + 22);
         tft.print(modStr);
         tft.setCursor(TFT_MODE_X + 6, TFT_BOT_Y + 44);
         tft.print(filStr);
       }
       tft.setFreeFont(NULL);
}

void user_TXPWR(unsigned short getTXPWR) {
       if (G_overlayActive) return;
       unsigned long TXPWR_W;
       TXPWR_W=((getTXPWR*100)/255); // calculate in procent like IC705

       uint16_t fg = WHITE;
       if (getTXPWR > 101) {
         fg = YELLOW; // print TXPWR yellow if out > 4W for attention of PA max. input power
       }
       if (getTXPWR > 128) {
         fg = ORANGE; // print TXPWR orange if out > 5W for attention of PA max. input power
       }

       String pwr = String(0.1 * TXPWR_W, 1) + "W";
       tft.fillRect(TFT_TXPWR_X, 0, TFT_UI_WIDTH - TFT_TXPWR_X, TFT_HDR_LINE_Y, BLACK);
       tft.setFreeFont(&FreeSans9pt7b);
       tft.setTextSize(1);
       tft.setTextDatum(TR_DATUM);
       tft.setTextColor(fg, BLACK);
       tft.drawString(pwr, TFT_UI_WIDTH - 2, 0);
       tft.setTextDatum(TL_DATUM);
       tft.setFreeFont(NULL);
       tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);
}

#ifdef WIFI
void setup_wifi() {
     delay(1000);

    WiFi.mode(WIFI_STA); //Optional
    WiFi.begin(ssid, password);
    Serial.println("\nConnecting");
    int timeout_counter = 0;

    while(WiFi.status() != WL_CONNECTED){
        Serial.print(".");
        delay(200);
        timeout_counter++;
        if(timeout_counter >= CONNECTION_TIMEOUT*5){
        // ESP.restart();
        Serial.print("no WLAN connect...exit WiFi");
        return;
        }
    }

    Serial.println("\nConnected to the WiFi network");
    Serial.print("Local ESP32 IP: ");
    Serial.println(WiFi.localIP());
}
#endif

void init_DAC() {
  ledcSetup(ledChannel, freq, resolution);
  ledcAttachPin(LED, ledChannel);
}

static void Draw_RXTXLabel(bool tx) {
        const int x = TFT_TX_X;
        const int y = TFT_BOT_Y;
        const uint16_t fg = tx ? RED : GREEN;
        const char* label = tx ? "TX" : "RX";

        tft.fillRect(x, y, TFT_TX_W, TFT_BOT_H, BLACK);
        tft.drawRoundRect(x, y, TFT_TX_W, TFT_BOT_H, 5, WHITE);
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextSize(1);
        tft.setTextColor(fg, BLACK);
        tft.setCursor(x + (TFT_TX_W - tft.textWidth(label)) / 2, y + 36);
        tft.print(label);
        tft.setFreeFont(NULL);
        tft.setTextSize(1);
}

void Draw_TX() {
        Draw_RXTXLabel(true);
}

void Draw_RX() {
        Draw_RXTXLabel(false);
}

void Clear_Scr() {
        G_freqBgDrawn = false;
        tft.fillRect(0, TFT_HDR_LINE_Y + 1, 240, 135 - TFT_HDR_LINE_Y - 1, BLACK);
}

void BT_Conn_Status(const char* read_Conn_Status) {
    if (G_overlayActive) return;
    const char* Conn_Yes = strstr(read_Conn_Status, "R_ON");

    if (read_Conn_Status == Conn_Yes) {
      tft.fillRect(80, 0, TFT_TXPWR_X - 80, TFT_HDR_LINE_Y, BLACK);
      tft.setFreeFont(&FreeSans9pt7b);
      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextColor(GREEN, BLACK);
      tft.drawString("BT CAT", 82, 0);
      tft.setFreeFont(NULL);
      tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);
      Clear_Scr();
      if (G_frequency > 0) drawFrequencyBox(G_frequency, G_frequency / 1000);
      show_Meters();
      show_Mode(G_Mod, G_RXfilter);
      if (G_RXTX) Draw_TX(); else Draw_RX();
    } else {
      tft.fillRect(80, 0, TFT_UI_WIDTH - 80, TFT_HDR_LINE_Y, BLACK);
      tft.setFreeFont(&FreeSans9pt7b);
      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextColor(WHITE, BLACK);
      tft.drawString("OFFLINE", 82, 0);
      tft.setFreeFont(NULL);
      tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);
      Clear_Scr();
      tft.setFreeFont(&FreeSans12pt7b);
      tft.setTextSize(1);
      tft.setTextColor(WHITE, BLACK);
      tft.setCursor(4, 52);
      tft.print("Please pair");
      tft.setCursor(4, 78);
      tft.print("your IC-705");
      tft.setCursor(4, 104);
      tft.print("via Bluetooth");
      tft.setFreeFont(NULL);
    }
    G_lastWifiDotColor = 0x1234;
    drawWifiDot();
}

//------------------------------------------------------------
// calculate & output DAC band voltage (using NVS corrFact)
//------------------------------------------------------------
void applyBandVoltage(uint8_t bandcode) {
    int baseMv = 0;
    int corrMv = 0;

    if (bandcode < 11) {
        baseMv = PA_BASE_VOLTAGE[bandcode];
        corrMv = G_corrFact[bandcode];
        bandvoltage = baseMv + corrMv;
        if (bandvoltage < 0) bandvoltage = 0;
        if (bandvoltage > 3300) bandvoltage = 3300;
    } else {
        bandvoltage = 0;
    }

    int sendDAC = bandvoltage * 1024 / 3300; // 1024 ~= 3V3 without load
    if (sendDAC < 0) sendDAC = 0;
    if (sendDAC > 1023) sendDAC = 1023;

    G_lastBaseVoltage = baseMv;
    G_lastCorrFact    = corrMv;
    G_lastBandvoltage = bandvoltage;
    G_lastDAC         = sendDAC;

    Serial.print("Bandvoltage in mV for XIEGU-PA with LOAD: "); Serial.println(bandvoltage);
    Serial.print("Correct factor in mV                    : "); Serial.println(corrMv);
    Serial.print("Send value to DAC: ");     Serial.println(sendDAC);

    // set analog voltage for bandswitching on PA for XIEGU protocol, e.g. XPA125B or Micro PA50 at PIN 27
    ledcWrite(ledChannel, sendDAC); // send to ESP32-DAC
}

static String formatFreqIc705(unsigned long frequency) {
    unsigned long mhz = frequency / 1000000UL;
    unsigned long khz = (frequency / 1000UL) % 1000UL;
    unsigned long hz10 = (frequency / 10UL) % 100UL;
    char buf[16];
    snprintf(buf, sizeof(buf), "%lu.%03lu.%02lu", mhz, khz, hz10);
    return String(buf);
}

static void drawFrequencyBox(unsigned long frequency, unsigned long freq_kHz) {
    if (G_overlayActive) return;
    (void)freq_kHz;

    String freqStr = formatFreqIc705(frequency);
    const GFXfont* freqFont = &FreeSans24pt7b;
    int sprBaseline = 33;
    int tftBaseline = TFT_FREQ_Y + 35;
    tft.setFreeFont(freqFont);
    tft.setTextSize(1);
    int tw = tft.textWidth(freqStr);
    if (tw > TFT_UI_WIDTH - 4) {
      freqFont = &FreeSans18pt7b;
      sprBaseline = 31;
      tftBaseline = TFT_FREQ_Y + 33;
      tft.setFreeFont(freqFont);
      tw = tft.textWidth(freqStr);
    }
    int cx = 2 + ((TFT_UI_WIDTH - 4 - tw) / 2);
    if (cx < 2) cx = 2;

    if (sprReady) {
      if (!G_freqBgDrawn) {
        tft.fillRoundRect(0, TFT_FREQ_Y, TFT_UI_WIDTH, TFT_FREQ_H, 5, NAVY);
        G_freqBgDrawn = true;
      }
      spr.fillRect(0, 0, TFT_UI_WIDTH - 4, 36, 0);
      spr.setFreeFont(freqFont);
      spr.setTextSize(1);
      spr.setTextColor(1, 0);
      spr.setCursor(cx - 2, sprBaseline);
      spr.print(freqStr);
      tft.setBitmapColor(WHITE, NAVY);
      spr.pushSprite(2, TFT_FREQ_Y + 2, 0, 0, TFT_UI_WIDTH - 4, 36);
    } else {
      tft.fillRoundRect(0, TFT_FREQ_Y, TFT_UI_WIDTH, TFT_FREQ_H, 5, NAVY);
      tft.setFreeFont(freqFont);
      tft.setTextSize(1);
      tft.setTextColor(WHITE, NAVY);
      tft.setCursor(cx, tftBaseline);
      tft.print(freqStr);
    }
    tft.setFreeFont(NULL);
}

//------------------------------------------------------------
// process the frequency received from the radio
//------------------------------------------------------------

void set_PAbands(unsigned long frequency) {
    unsigned long freq_kHz;
    
    freq_kHz = G_frequency / 1000;            // frequency is now in kHz
    G_lastFreqKHz = freq_kHz;
    G_currentBand = get_Band(freq_kHz);     // get band according the current frequency

    drawFrequencyBox(frequency, freq_kHz);

#ifdef debug
    // Test-output to serial monitor:
    Serial.print("Frequency: ");  Serial.println(freq_kHz);
    Serial.print("Band: ");     Serial.println(G_currentBand);
    Serial.println(band2string[G_currentBand]);
 #endif

    if (freq_kHz > 0 && freq_kHz < 60000) {
        digitalWrite(C_RELAIS, LOW);
        HF_ptt_Enable = 1;
        VHF_ptt_Enable = 0;
        UHF_ptt_Enable = 0;
    }
    else if (freq_kHz > 144000 && freq_kHz < 148000) {
        digitalWrite(C_RELAIS, HIGH);
        HF_ptt_Enable = 0;
        VHF_ptt_Enable = 1;
        UHF_ptt_Enable = 0;
    }
    else if (freq_kHz > 430000 && freq_kHz < 470000) {
        digitalWrite(C_RELAIS, HIGH);
        HF_ptt_Enable = 0;
        VHF_ptt_Enable = 0;
        UHF_ptt_Enable = 1;
    }

    applyBandVoltage(G_currentBand);

    show_Meters();            //Show frequency in kHz and band in Meters (80m etc) on TFT
}

//=========================================================================================
// this is called, whenever there is new frequency information ...
// this is available in the global variable "G_frequency" ...
void userFrequency(unsigned long newFrequency) {

    set_PAbands(G_frequency);

}

//-----------------------------------------------------------------------------------------
// initialise the TFT display
//-----------------------------------------------------------------------------------------

void init_TFT(void)
{
    //tft.init(screen_heigth, screen_width) ;  //not used

    tft.init();
    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, HIGH);              // switch backlight on

    tft.fillScreen(BLACK);
    tft.setRotation(1);

    // Allocate one reusable 240x55 1-bit off-screen buffer (~1.65 KB instead of 26.4 KB!)
    // Keeps plenty of heap free for Classic Bluetooth + WiFi AP/STA + WebServer
    spr.setColorDepth(1);
    sprReady = (spr.createSprite(240, 55) != nullptr);

    drawMainHeader();
    G_lastWifiDotColor = 0x1234;
    drawWifiDot();
}

void drawMainHeader() {
    tft.fillRect(0, 0, 240, TFT_HDR_LINE_Y, BLACK);
    tft.setFreeFont(&FreeSans9pt7b);
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(WHITE, BLACK);
    tft.drawString("IC705", 4, 0);
    tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);
    tft.setFreeFont(NULL);
}

void redrawMainScreen() {
    G_freqBgDrawn = false;
    tft.fillScreen(BLACK);
    drawMainHeader();

    if (G_radioOn == RADIO_ON) {
      tft.fillRect(80, 0, TFT_TXPWR_X - 80, TFT_HDR_LINE_Y, BLACK);
      tft.setFreeFont(&FreeSans9pt7b);
      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextColor(GREEN, BLACK);
      tft.drawString("BT CAT", 82, 0);
      tft.setFreeFont(NULL);
      user_TXPWR(G_TXPWR);
      tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);
      if (G_frequency > 0) {
        tft.fillRoundRect(0, TFT_FREQ_Y, TFT_UI_WIDTH, TFT_FREQ_H, 5, NAVY);
        drawFrequencyBox(G_frequency, G_frequency / 1000);
      }
      show_Meters();
      show_Mode(G_Mod, G_RXfilter);
      if (G_RXTX) Draw_TX(); else Draw_RX();
    } else {
      tft.fillRect(80, 0, TFT_UI_WIDTH - 80, TFT_HDR_LINE_Y, BLACK);
      tft.setFreeFont(&FreeSans9pt7b);
      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextColor(WHITE, BLACK);
      tft.drawString("OFFLINE", 82, 0);
      tft.setFreeFont(NULL);
      tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);
      tft.setFreeFont(&FreeSans12pt7b);
      tft.setTextSize(1);
      tft.setTextColor(WHITE, BLACK);
      tft.setCursor(4, 52);
      tft.print("Please pair");
      tft.setCursor(4, 78);
      tft.print("your IC-705");
      tft.setCursor(4, 104);
      tft.print("via Bluetooth");
      tft.setFreeFont(NULL);
    }
    G_lastWifiDotColor = 0x1234;
    drawWifiDot();
}

//=========================================================================================
// this will be called in the setup after startup
void  userSetup() {

    Serial.println(VERSION_USER);

    // set the used HW pins (see defines.h!) as output and set it to 0V (at the Input of the PA!!) initially

    pinMode(PTTpin, OUTPUT);     //PTT out pin
    pinMode(PTTpinHF, OUTPUT);   //PTTHF out pin
    pinMode(PTTpinVHF, OUTPUT);  //PTTVHF out pin
    pinMode(PTTpinUHF, OUTPUT);  //PTTUHF out pin

    pinMode(C_RELAIS, OUTPUT);   // Coax Relais HF / VHF-UHF
    digitalWrite(PTTpin, LOW);       //set 'Rx mode' > high
    digitalWrite(PTTpinHF, LOW);
    digitalWrite(PTTpinVHF, LOW);
    digitalWrite(PTTpinUHF, LOW);
 


    init_TFT();  // initialize T-DISPLAY LILYGO TTGO v1.1
    
    init_DAC(); // initialize analog output

    userPTT(0);  // initialize the "RX" symbol in the screen

    webuiSetup(); // start WiFi (AP/STA/OFF), buttons & Webinterface

    #ifdef WIFI
    setup_wifi();
    #endif
}

//-------------------------------------------------------------------------------------
// this will be called in the baseloop every BASELOOP_TICK[ms]
void  userBaseLoop() {
    pttFailsafeLoop();
    webuiLoop();
#ifdef useBT
    btLinkLoop();
#endif
}
