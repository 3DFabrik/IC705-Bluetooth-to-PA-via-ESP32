/*
 * zz_webui.ino - WiFi (AP/STA/OFF), Button handling, NVS settings & Webinterface
 * for ESP32-IC705BT-PA (LilyGO TTGO T-Display v1.1)
 *
 * Buttons on TTGO T-Display v1.1 (landscape, tft.setRotation(1), Tasten rechts):
 *   GPIO 35 (oben, active LOW, input-only with external pull-up on board)
 *     - short press : cycle pages Main -> WiFi -> Bluetooth -> Main
 *     - long press  : toggle WiFi mode AP <-> STA (persisted in NVS)
 *   GPIO 0  (unten / BOOT, active LOW, INPUT_PULLUP)
 *     - short press : on Bluetooth page start pairing
 *     - long press  : toggle WiFi OFF <-> last active mode (AP/STA)
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <esp_coexist.h>
#include "web_ui.h"

// ============================================================================
// Constants & Configuration
// ============================================================================

#define BTN_TOP_PIN    35  // Obere Taste (input-only, external pull-up on TTGO)
#define BTN_BOTTOM_PIN 0   // Untere Taste / BOOT (internal pull-up available)

#define BTN_DEBOUNCE_MS      40
#define BTN_LONG_PRESS_MS    1500
#define OVERLAY_TIMEOUT_MS   8000
#define STA_CONNECT_TIMEOUT  15000
#define WIFI_MDNS_NAME       "xpa125b"

#define PA_NUM_DAC_BANDS 11
#define CORR_MIN_MV      -500
#define CORR_MAX_MV      500

// XPA125B manual nominal band voltages in mV (160m .. 6m)
extern const int16_t PA_BASE_VOLTAGE[PA_NUM_DAC_BANDS] = {
  230, 460, 690, 920, 1150, 1380, 1610, 1840, 2070, 2300, 2530
};

// Default DL1BZ correction factors in mV (160m .. 6m)
constexpr int16_t PA_DEFAULT_CORR[PA_NUM_DAC_BANDS] = {
  6, 14, 19, 26, 30, 35, 44, 58, 55, 63, 71
};

enum wifiAppMode_t : uint8_t {
  WMODE_OFF = 0,
  WMODE_AP  = 1,
  WMODE_STA = 2
};

// ============================================================================
// State
// ============================================================================

static Preferences G_prefs;
static WebServer   G_web(80);
static bool        G_webStarted = false;
static bool        G_mdnsStarted = false;

static wifiAppMode_t G_wifiMode       = WMODE_AP;   // Currently active/target mode
static wifiAppMode_t G_lastActiveMode = WMODE_AP;   // Used when toggling OFF -> ON
static bool          G_staConnecting  = false;
static bool          G_staFallbackAP  = false;
static unsigned long G_staStartMs     = 0;
static bool          G_wifiDirtyApply = false;
static unsigned long G_wifiApplyAtMs  = 0;
static bool          G_lastStaConnected = false;

static String G_apSsid  = "ESP32-XPA125B";
static String G_apPass  = "12345678";
static String G_staSsid = "";
static String G_staPass = "";

// Active band voltage correction values (loaded from NVS)
int16_t G_corrFact[PA_NUM_DAC_BANDS] = {
  6, 14, 19, 26, 30, 35, 44, 58, 55, 63, 71
};

// Live PA telemetry mirrors (updated by set_PAbands / applyBandVoltage)
int           G_lastBaseVoltage = 0;
int           G_lastCorrFact    = 0;
int           G_lastBandvoltage = 0;
int           G_lastDAC         = 0;
unsigned long G_lastFreqKHz     = 0;
static bool   G_pendingCorrApply = false;

enum uiPage_t : uint8_t {
  PAGE_MAIN = 0,
  PAGE_WIFI = 1,
  PAGE_BT   = 2
};

// TFT overlay state
bool          G_overlayActive = false;
static uiPage_t G_uiPage = PAGE_MAIN;
static unsigned long G_overlayStartMs = 0;
static unsigned long G_overlayRedrawMs = 0;
static bool G_btPageWaitConnect = false;

// Button debounce / long-press tracking
struct ButtonState {
  uint8_t       pin;
  bool          rawLast;
  bool          stable;
  unsigned long lastChangeMs;
  unsigned long pressStartMs;
  bool          longFired;
};

static ButtonState G_btnTop    = { BTN_TOP_PIN,    HIGH, HIGH, 0, 0, false };
static ButtonState G_btnBottom = { BTN_BOTTOM_PIN, HIGH, HIGH, 0, 0, false };

// ============================================================================
// Helper: JSON escaping & tiny parser (no ArduinoJson dependency needed)
// ============================================================================

static String jsonEscape(const String& s) {
  String out;
  out.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else out += c;
  }
  return out;
}

static bool extractJsonString(const String& body, const char* key, String& out) {
  String pat = String("\"") + key + "\"";
  int p = body.indexOf(pat);
  if (p < 0) return false;
  p = body.indexOf(':', p + pat.length());
  if (p < 0) return false;
  p++;
  while (p < (int)body.length() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\r' || body[p] == '\n')) p++;
  if (p >= (int)body.length() || body[p] != '"') return false;
  p++;
  String res;
  while (p < (int)body.length()) {
    char c = body[p++];
    if (c == '\\' && p < (int)body.length()) {
      char n = body[p++];
      if (n == 'n') res += '\n';
      else if (n == 'r') res += '\r';
      else if (n == 't') res += '\t';
      else res += n;
    } else if (c == '"') {
      out = res;
      return true;
    } else {
      res += c;
    }
  }
  return false;
}

static bool extractJsonIntArray(const String& body, const char* key, int16_t* arr, int expectedLen) {
  String pat = String("\"") + key + "\"";
  int p = body.indexOf(pat);
  if (p < 0) return false;
  p = body.indexOf('[', p + pat.length());
  if (p < 0) return false;
  int end = body.indexOf(']', p + 1);
  if (end < 0) return false;
  String inner = body.substring(p + 1, end);

  int idx = 0;
  int pos = 0;
  while (idx < expectedLen) {
    int comma = inner.indexOf(',', pos);
    String tok = (comma < 0) ? inner.substring(pos) : inner.substring(pos, comma);
    tok.trim();
    if (tok.length() == 0) return false;
    char* endptr = nullptr;
    long v = strtol(tok.c_str(), &endptr, 10);
    if (endptr == tok.c_str() || *endptr != '\0') return false;
    if (v < CORR_MIN_MV) v = CORR_MIN_MV;
    if (v > CORR_MAX_MV) v = CORR_MAX_MV;
    arr[idx++] = (int16_t)v;
    if (comma < 0) break;
    pos = comma + 1;
  }
  return idx == expectedLen;
}

// ============================================================================
// NVS Storage
// ============================================================================

static void loadSettings() {
  G_prefs.begin("xpa125b", false);
  uint8_t m = G_prefs.getUChar("wmode", (uint8_t)WMODE_AP);
  if (m > WMODE_STA) m = WMODE_AP;
  G_wifiMode = (wifiAppMode_t)m;
  G_lastActiveMode = (G_wifiMode == WMODE_OFF) ? WMODE_AP : G_wifiMode;

  G_apSsid  = G_prefs.getString("apSsid", "ESP32-XPA125B");
  if (G_apSsid.length() == 0) G_apSsid = "ESP32-XPA125B";
  G_apPass  = G_prefs.getString("apPass", "12345678");
  G_staSsid = G_prefs.getString("staSsid", "");
  G_staPass = G_prefs.getString("staPass", "");

  if (G_prefs.isKey("corr")) {
    size_t got = G_prefs.getBytes("corr", G_corrFact, sizeof(G_corrFact));
    if (got != sizeof(G_corrFact)) {
      memcpy(G_corrFact, PA_DEFAULT_CORR, sizeof(G_corrFact));
    }
  } else {
    memcpy(G_corrFact, PA_DEFAULT_CORR, sizeof(G_corrFact));
  }
  G_prefs.end();

  for (int i = 0; i < PA_NUM_DAC_BANDS; i++) {
    if (G_corrFact[i] < CORR_MIN_MV) G_corrFact[i] = CORR_MIN_MV;
    if (G_corrFact[i] > CORR_MAX_MV) G_corrFact[i] = CORR_MAX_MV;
  }
}

static void saveCorrSettings() {
  G_prefs.begin("xpa125b", false);
  G_prefs.putBytes("corr", G_corrFact, sizeof(G_corrFact));
  G_prefs.end();
}

static void saveWifiSettings() {
  G_prefs.begin("xpa125b", false);
  G_prefs.putUChar("wmode", (uint8_t)G_wifiMode);
  G_prefs.putString("apSsid", G_apSsid);
  G_prefs.putString("apPass", G_apPass);
  G_prefs.putString("staSsid", G_staSsid);
  G_prefs.putString("staPass", G_staPass);
  G_prefs.end();
}

// ============================================================================
// TFT WiFi Indicator & Info Overlay
// ============================================================================

static const char* wifiModeShort() {
  if (G_wifiMode == WMODE_OFF) return "OFF";
  if (G_wifiMode == WMODE_STA) {
    if (WiFi.status() == WL_CONNECTED) return "STA";
    if (G_staFallbackAP) return "AP*";
    return "STA?";
  }
  return "AP";
}

static String wifiCurrentIp() {
  if (G_wifiMode == WMODE_OFF) return "-";
  if (G_wifiMode == WMODE_STA && WiFi.status() == WL_CONNECTED) {
    return WiFi.localIP().toString();
  }
  if (G_wifiMode == WMODE_AP || G_staFallbackAP) {
    return WiFi.softAPIP().toString();
  }
  return "connecting...";
}

static String wifiActiveSsid() {
  if (G_wifiMode == WMODE_OFF) return "";
  if (G_wifiMode == WMODE_STA && WiFi.status() == WL_CONNECTED) {
    return WiFi.SSID();
  }
  if (G_wifiMode == WMODE_AP || G_staFallbackAP) {
    return G_apSsid;
  }
  return G_staSsid;
}

void drawWifiDot() {
  if (G_overlayActive) return;
  uint16_t color = DARKGREY;
  if (G_wifiMode == WMODE_AP) {
    color = CYAN;
  } else if (G_wifiMode == WMODE_STA) {
    if (WiFi.status() == WL_CONNECTED) color = GREEN;
    else if (G_staFallbackAP) color = ORANGE;
    else color = YELLOW;
  }
  if (color == G_lastWifiDotColor) return;
  G_lastWifiDotColor = color;
  tft.fillCircle(62, 9, 4, color);
}

static String G_lastOverlaySig = "";

static String uiFitSans9(const String& text, int maxW) {
  tft.setFreeFont(&FreeSans9pt7b);
  tft.setTextSize(1);
  if (tft.textWidth(text) <= maxW) return text;
  String cut = text;
  while (cut.length() > 1 && tft.textWidth(cut + ".") > maxW) {
    cut.remove(cut.length() - 1);
  }
  return cut + ".";
}

static void drawOverlayRow(int y, const char* label, const String& value) {
  tft.fillRect(0, y, TFT_UI_WIDTH, 18, BLACK);
  tft.setFreeFont(&FreeSans9pt7b);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(WHITE, BLACK);
  tft.drawString(label, 6, y);
  tft.drawString(uiFitSans9(value, TFT_UI_WIDTH - 68), 64, y);
  tft.setFreeFont(NULL);
}

static void drawWifiOverlay(bool fullRedraw = true) {
  String modeStr = wifiModeShort();
  String ssidStr = wifiActiveSsid();
  if (ssidStr.length() == 0) ssidStr = "-";
  String ipStr = wifiCurrentIp();
  String extraLabel, extraVal;
  if (G_wifiMode == WMODE_AP || G_staFallbackAP) {
    extraLabel = "PASS:";
    extraVal = G_apPass.length() ? G_apPass : "(offen)";
  } else if (G_wifiMode == WMODE_STA) {
    extraLabel = "URL:";
    extraVal = String("http://") + WIFI_MDNS_NAME + ".local";
  } else {
    extraLabel = "URL:";
    extraVal = "-";
  }
  String bandStr = band2string[G_currentBand];
  bandStr.trim();
  String bandLine = bandStr + " " + String(G_lastBandvoltage) + "mV " +
                    (G_lastCorrFact >= 0 ? "+" : "") + String(G_lastCorrFact) +
                    " DAC " + String(G_lastDAC);

  String sig = modeStr + "|" + ssidStr + "|" + ipStr + "|" + extraVal + "|" + bandLine;
  if (!fullRedraw && sig == G_lastOverlaySig) {
    return; // Nothing changed -> zero SPI writes, zero flicker
  }
  G_lastOverlaySig = sig;

  if (fullRedraw) {
    tft.fillScreen(BLACK);
  }

  tft.fillRect(0, 0, 240, TFT_HDR_LINE_Y, BLACK);
  tft.setFreeFont(&FreeSans12pt7b);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(WHITE, BLACK);
  tft.drawString(String("WLAN: ") + modeStr, 8, 0);
  tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);
  tft.setFreeFont(NULL);

  drawOverlayRow(24, "SSID:", ssidStr);
  drawOverlayRow(42, "IP:", ipStr);
  drawOverlayRow(60, extraLabel.c_str(), extraVal);
  tft.drawFastHLine(4, 80, TFT_UI_WIDTH - 8, DARKGREY);
  drawOverlayRow(84, "Band:", bandLine);
  tft.drawFastHLine(4, 104, TFT_UI_WIDTH - 8, DARKGREY);
  tft.fillRect(0, 106, TFT_UI_WIDTH, 20, BLACK);
  tft.setFreeFont(&FreeSans9pt7b);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(WHITE, BLACK);
  tft.drawString("Oben Seiten, unten WLAN", 6, 108);
  tft.setFreeFont(NULL);
}

static String G_lastBtSig = "";

enum btFont_t : uint8_t {
  BT_FONT_9 = 0,
  BT_FONT_12,
  BT_FONT_18,
  BT_FONT_B18
};

static void drawBtSmooth(int x, int y, const String& text, uint16_t color, uint8_t fontId, uint8_t datum) {
  if (fontId == BT_FONT_12) tft.setFreeFont(&FreeSans12pt7b);
  else if (fontId == BT_FONT_18) tft.setFreeFont(&FreeSans18pt7b);
  else if (fontId == BT_FONT_B18) tft.setFreeFont(&FreeSansBold18pt7b);
  else tft.setFreeFont(&FreeSans9pt7b);
  tft.setTextSize(1);
  tft.setTextDatum(datum);
  tft.setTextColor(color, BLACK);
  tft.drawString(text, x, y);
}

static void drawBtPage(bool fullRedraw = true) {
  bool connected = btLinkConnected();
  bool pairing = btLinkPairing();
  bool codeOk = btLinkPairCodeValid();
  String macStr = btLinkMacText();
  String statusStr = pairing ? "Pairing" : (connected ? "verbunden" : "getrennt");
  String codeStr = "-";
  if (codeOk) {
    char buf[8];
    snprintf(buf, sizeof(buf), "%06lu", (unsigned long)btLinkPairCode());
    codeStr = buf;
  }
  uint32_t remainSec = (btLinkPairRemainMs() + 999) / 1000;
  if (pairing) {
    statusStr += "  ";
    statusStr += String(remainSec);
    statusStr += "s";
  }

  String footerStr = "";
  if (!pairing && !codeOk) footerStr = "Unten: neu pairen";

  String sig = statusStr + "|" + macStr + "|" + codeStr + "|" + footerStr;
  if (!fullRedraw && sig == G_lastBtSig) {
    return;
  }
  G_lastBtSig = sig;

  if (fullRedraw) {
    tft.fillScreen(BLACK);
  }

  tft.fillRect(0, 0, 240, TFT_HDR_LINE_Y, BLACK);
  drawBtSmooth(8, 0, "BT", WHITE, BT_FONT_12, TL_DATUM);
  tft.drawFastHLine(0, TFT_HDR_LINE_Y, TFT_UI_WIDTH, WHITE);

  tft.fillRect(0, 23, TFT_UI_WIDTH, 54, BLACK);
  drawBtSmooth(6, 23, "Status", WHITE, BT_FONT_9, TL_DATUM);
  drawBtSmooth(62, 23, uiFitSans9(statusStr, TFT_UI_WIDTH - 66), WHITE, BT_FONT_9, TL_DATUM);
  drawBtSmooth(6, 42, "MAC", WHITE, BT_FONT_9, TL_DATUM);
  drawBtSmooth(50, 42, uiFitSans9(macStr, TFT_UI_WIDTH - 52), WHITE, BT_FONT_9, TL_DATUM);
  drawBtSmooth(6, 61, "Name", WHITE, BT_FONT_9, TL_DATUM);
  drawBtSmooth(58, 61, "ESP32-XPA125B", WHITE, BT_FONT_9, TL_DATUM);
  // FreeSans9 background boxes reach y=78 and would erase a line there.
  tft.drawFastHLine(4, 80, TFT_UI_WIDTH - 8, DARKGREY);

  // Lower area: Pairing/code use the footer space. Do not clear a footer
  // line afterwards, otherwise the descender of "g" is wiped.
  tft.fillRect(0, 82, TFT_UI_WIDTH, TFT_UI_HEIGHT - 82, BLACK);
  if (codeOk) {
    drawBtSmooth(TFT_UI_WIDTH / 2, 88, codeStr, WHITE, BT_FONT_B18, TC_DATUM);
  } else if (pairing) {
    drawBtSmooth(TFT_UI_WIDTH / 2, 88, "Pairing", WHITE, BT_FONT_18, TC_DATUM);
  } else if (footerStr.length() > 0) {
    drawBtSmooth(6, 108, footerStr, WHITE, BT_FONT_9, TL_DATUM);
  }

  tft.setFreeFont(NULL);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
}

static void showPage(uint8_t page) {
  G_uiPage = (uiPage_t)page;
  G_overlayActive = (page != PAGE_MAIN);
  G_overlayStartMs = millis();
  G_overlayRedrawMs = G_overlayStartMs;
  G_lastOverlaySig = "";
  G_lastBtSig = "";
  if (page == PAGE_WIFI) {
    drawWifiOverlay(true);
  } else if (page == PAGE_BT) {
    G_btPageWaitConnect = !btLinkConnected();
    drawBtPage(true);
  } else {
    G_overlayActive = false;
    redrawMainScreen();
    drawWifiDot();
  }
}

static void showOverlay() {
  showPage(PAGE_WIFI);
}

static void hideOverlay() {
  if (!G_overlayActive) return;
  showPage(PAGE_MAIN);
}

// ============================================================================
// WiFi Management (non-blocking)
// ============================================================================

static void stopMdns() {
  if (G_mdnsStarted) {
    MDNS.end();
    G_mdnsStarted = false;
  }
}

static void startMdns() {
  stopMdns();
  if (MDNS.begin(WIFI_MDNS_NAME)) {
    MDNS.addService("http", "tcp", 80);
    G_mdnsStarted = true;
  }
}

static void startApMode() {
  WiFi.mode(WIFI_AP);
  // Ensure clean static AP subnet & DHCP server
  bool cfgOk = WiFi.softAPConfig(IPAddress(192, 168, 4, 1),
                                 IPAddress(192, 168, 4, 1),
                                 IPAddress(255, 255, 255, 0));
  bool apOk;
  if (G_apPass.length() >= 8) {
    apOk = WiFi.softAP(G_apSsid.c_str(), G_apPass.c_str(), 1, 0, 4);
  } else {
    apOk = WiFi.softAP(G_apSsid.c_str(), nullptr, 1, 0, 4);
  }
  // Balance Classic BT (IC-705 CI-V) and WiFi airtime, narrow channel to HT20
  esp_err_t coexErr = esp_coex_preference_set(ESP_COEX_PREFER_BALANCE);
  esp_err_t bwErr   = esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
  startMdns();
#ifdef debug
  Serial.printf("[WiFi] AP started: %s IP=%s (cfg=%d ap=%d coex=%d bw=%d)\n",
                G_apSsid.c_str(), WiFi.softAPIP().toString().c_str(),
                (int)cfgOk, (int)apOk, (int)coexErr, (int)bwErr);
#endif
}

static void applyWifiMode() {
  G_staConnecting = false;
  G_staFallbackAP = false;
  G_lastStaConnected = false;
  stopMdns();

  if (G_wifiMode == WMODE_OFF) {
    if (WiFi.getMode() != WIFI_OFF) {
      WiFi.softAPdisconnect(true);
      WiFi.disconnect(true, false);
      WiFi.mode(WIFI_OFF);
    }
#ifdef debug
    Serial.println("[WiFi] OFF");
#endif
    drawWifiDot();
    return;
  }

  G_lastActiveMode = G_wifiMode;

  if (G_wifiMode == WMODE_AP) {
    startApMode();
  } else { // WMODE_STA
    if (G_staSsid.length() == 0) {
#ifdef debug
      Serial.println("[WiFi] No STA SSID configured -> fallback to AP");
#endif
      G_staFallbackAP = true;
      startApMode();
    } else {
      WiFi.mode(WIFI_STA);
      esp_coex_preference_set(ESP_COEX_PREFER_BALANCE);
      esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
      WiFi.setSleep(true); // Required by IDF in STA+BT coexistence
      WiFi.begin(G_staSsid.c_str(), G_staPass.c_str());
      G_staConnecting = true;
      G_staStartMs = millis();
#ifdef debug
      Serial.print("[WiFi] Connecting STA to: ");
      Serial.println(G_staSsid);
#endif
    }
  }

  if (G_webStarted) {
    G_web.begin();
  } else {
    setupWebRoutes();
  }
  drawWifiDot();
  if (G_uiPage == PAGE_WIFI) {
    G_overlayStartMs = millis();
    drawWifiOverlay();
  } else if (G_uiPage == PAGE_BT) {
    drawBtPage(true);
  }
}

static void toggleApSta() {
  if (G_wifiMode == WMODE_STA) {
    G_wifiMode = WMODE_AP;
  } else {
    if (G_staSsid.length() == 0) {
      // No STA SSID configured yet -> stay in AP mode
      G_wifiMode = WMODE_AP;
      showOverlay();
      return;
    }
    G_wifiMode = WMODE_STA;
  }
  saveWifiSettings();
  applyWifiMode();
  showOverlay();
}

static void toggleWifiOffOn() {
  if (G_wifiMode == WMODE_OFF) {
    G_wifiMode = G_lastActiveMode;
  } else {
    G_lastActiveMode = G_wifiMode;
    G_wifiMode = WMODE_OFF;
  }
  saveWifiSettings();
  applyWifiMode();
  showOverlay();
}

// ============================================================================
// HTTP Route Handlers
// ============================================================================

static void handleRoot() {
  G_web.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

static void handleApiStatus() {
  String j;
  j.reserve(900);

  const char* rStr = "R_NDEF";
#ifdef debug
  if (G_radioOn <= RADIO_TOGGLE) rStr = radioOnOffStr[G_radioOn].c_str();
#else
  rStr = (G_radioOn == RADIO_ON) ? "R_ON" : "R_OFF";
#endif

  const char* mStr = "NDEF";
  const char* fStr = "NDEF";
#if defined(debug) && defined(modmode)
  if (G_Mod <= MOD_NDEF) mStr = modModeStr[G_Mod].c_str();
  if (G_RXfilter <= FIL3) fStr = FilStr[G_RXfilter].c_str();
#endif

  const char* activeModeStr = (G_wifiMode == WMODE_OFF) ? "off" :
                              (G_wifiMode == WMODE_STA && WiFi.status() == WL_CONNECTED) ? "sta" : "ap";
  const char* cfgModeStr = (G_wifiMode == WMODE_OFF) ? "off" :
                           (G_wifiMode == WMODE_STA) ? "sta" : "ap";

  j += "{\"btName\":\"ESP32-XPA125B\"";
  j += ",\"radioState\":\""; j += rStr; j += "\"";
  j += ",\"freqHz\":"; j += String(G_frequency);
  j += ",\"bandIdx\":"; j += String(G_currentBand);
  j += ",\"bandName\":\""; j += jsonEscape(band2string[G_currentBand]); j += "\"";
  j += ",\"mode\":\""; j += jsonEscape(String(mStr)); j += "\"";
  j += ",\"filter\":\""; j += jsonEscape(String(fStr)); j += "\"";
  j += ",\"tx\":"; j += (G_RXTX ? "1" : "0");
  j += ",\"txPowerRaw\":"; j += String(G_TXPWR);
  j += ",\"baseMv\":"; j += String(G_lastBaseVoltage);
  j += ",\"corrMv\":"; j += String(G_lastCorrFact);
  j += ",\"targetMv\":"; j += String(G_lastBandvoltage);
  j += ",\"dac\":"; j += String(G_lastDAC);
  j += ",\"hfEn\":"; j += (HF_ptt_Enable ? "1" : "0");
  j += ",\"vhfEn\":"; j += (VHF_ptt_Enable ? "1" : "0");
  j += ",\"uhfEn\":"; j += (UHF_ptt_Enable ? "1" : "0");
  j += ",\"relais\":"; j += (digitalRead(C_RELAIS) ? "1" : "0");

  j += ",\"wifiConfigMode\":\""; j += cfgModeStr; j += "\"";
  j += ",\"wifiActiveMode\":\""; j += activeModeStr; j += "\"";
  j += ",\"staFallback\":"; j += (G_staFallbackAP ? "true" : "false");
  j += ",\"ip\":\""; j += jsonEscape(wifiCurrentIp()); j += "\"";
  j += ",\"activeSsid\":\""; j += jsonEscape(wifiActiveSsid()); j += "\"";
  j += ",\"apSsid\":\""; j += jsonEscape(G_apSsid); j += "\"";
  j += ",\"apPassSet\":"; j += (G_apPass.length() > 0 ? "true" : "false");
  j += ",\"staSsid\":\""; j += jsonEscape(G_staSsid); j += "\"";
  j += ",\"staPassSet\":"; j += (G_staPass.length() > 0 ? "true" : "false");

  j += ",\"bandNames\":[";
  for (int i = 0; i < PA_NUM_DAC_BANDS; i++) {
    if (i) j += ",";
    j += "\""; j += jsonEscape(band2string[i]); j += "\"";
  }
  j += "],\"baseVoltages\":[";
  for (int i = 0; i < PA_NUM_DAC_BANDS; i++) {
    if (i) j += ",";
    j += String(PA_BASE_VOLTAGE[i]);
  }
  j += "],\"corrFacts\":[";
  for (int i = 0; i < PA_NUM_DAC_BANDS; i++) {
    if (i) j += ",";
    j += String(G_corrFact[i]);
  }
  j += "]}";

  G_web.send(200, "application/json", j);
}

static void handleApiCorrections() {
  if (!G_web.hasArg("plain")) {
    G_web.send(400, "application/json", "{\"error\":\"Leerer Body\"}");
    return;
  }
  int16_t tmp[PA_NUM_DAC_BANDS];
  if (!extractJsonIntArray(G_web.arg("plain"), "corr", tmp, PA_NUM_DAC_BANDS)) {
    G_web.send(400, "application/json", "{\"error\":\"Ungültige Korrekturwerte (11 Zahlen erwartet)\"}");
    return;
  }
  memcpy(G_corrFact, tmp, sizeof(G_corrFact));
  saveCorrSettings();

  bool deferredTx = false;
  if (G_RXTX) {
    deferredTx = true;
    G_pendingCorrApply = true;
  } else {
    G_pendingCorrApply = false;
    applyBandVoltage(G_currentBand);
  }
  String resp = String("{\"ok\":true,\"deferredTx\":") + (deferredTx ? "true" : "false") + "}";
  G_web.send(200, "application/json", resp);
}

static void handleApiCorrectionsReset() {
  memcpy(G_corrFact, PA_DEFAULT_CORR, sizeof(G_corrFact));
  saveCorrSettings();
  if (G_RXTX) {
    G_pendingCorrApply = true;
  } else {
    G_pendingCorrApply = false;
    applyBandVoltage(G_currentBand);
  }
  G_web.send(200, "application/json", "{\"ok\":true}");
}

static void handleApiWifi() {
  if (!G_web.hasArg("plain")) {
    G_web.send(400, "application/json", "{\"error\":\"Leerer Body\"}");
    return;
  }
  String body = G_web.arg("plain");
  String modeStr, newApSsid, newApPass, newStaSsid, newStaPass;

  if (!extractJsonString(body, "mode", modeStr)) {
    G_web.send(400, "application/json", "{\"error\":\"Feld 'mode' fehlt\"}");
    return;
  }

  wifiAppMode_t newMode = WMODE_AP;
  if (modeStr == "ap") newMode = WMODE_AP;
  else if (modeStr == "sta") newMode = WMODE_STA;
  else if (modeStr == "off") newMode = WMODE_OFF;
  else {
    G_web.send(400, "application/json", "{\"error\":\"Ungültiger Modus\"}");
    return;
  }

  if (extractJsonString(body, "apSsid", newApSsid)) {
    newApSsid.trim();
    if (newApSsid.length() > 0 && newApSsid.length() <= 32) G_apSsid = newApSsid;
  }
  if (extractJsonString(body, "apPass", newApPass)) {
    if (newApPass.length() > 0 && newApPass.length() < 8) {
      G_web.send(400, "application/json", "{\"error\":\"AP-Passwort min. 8 Zeichen oder leer\"}");
      return;
    }
    if (newApPass.length() >= 8) G_apPass = newApPass;
  }
  if (extractJsonString(body, "staSsid", newStaSsid)) {
    newStaSsid.trim();
    if (newStaSsid.length() <= 32) G_staSsid = newStaSsid;
  }
  if (extractJsonString(body, "staPass", newStaPass)) {
    if (newStaPass.length() > 0 && newStaPass.length() <= 63) G_staPass = newStaPass;
  }

  if (newMode == WMODE_STA && G_staSsid.length() == 0) {
    G_web.send(400, "application/json", "{\"error\":\"Heimnetz-SSID erforderlich\"}");
    return;
  }

  G_wifiMode = newMode;
  saveWifiSettings();

  // Defer actual WiFi switch slightly so HTTP response reaches the browser first
  G_wifiDirtyApply = true;
  G_wifiApplyAtMs = millis() + 400;

  const char* msg = (newMode == WMODE_OFF) ? "WLAN wird ausgeschaltet. Untere Taste lang druecken zum Einschalten." :
                    (newMode == WMODE_AP)  ? "Wechsle in AP-Modus..." :
                                             "Verbinde mit Heimnetzwerk (bei Fehler Fallback auf AP)...";
  G_web.send(200, "application/json", String("{\"ok\":true,\"message\":\"") + msg + "\"}");
}

static void handleNotFound() {
  G_web.send(404, "text/plain", "Not found");
}

static void setupWebRoutes() {
  G_web.on("/", HTTP_GET, handleRoot);
  G_web.on("/api/status", HTTP_GET, handleApiStatus);
  G_web.on("/api/corrections", HTTP_POST, handleApiCorrections);
  G_web.on("/api/corrections/reset", HTTP_POST, handleApiCorrectionsReset);
  G_web.on("/api/wifi", HTTP_POST, handleApiWifi);
  G_web.onNotFound(handleNotFound);
  G_web.begin();
  G_webStarted = true;
}

// ============================================================================
// Button Polling (non-blocking)
// ============================================================================

static void pollButton(ButtonState& btn, void (*onShort)(), void (*onLong)()) {
  unsigned long now = millis();
  bool raw = digitalRead(btn.pin);

  if (raw != btn.rawLast) {
    btn.rawLast = raw;
    btn.lastChangeMs = now;
  }

  if ((now - btn.lastChangeMs) >= BTN_DEBOUNCE_MS) {
    if (raw != btn.stable) {
      btn.stable = raw;
      if (btn.stable == LOW) {
        btn.pressStartMs = now;
        btn.longFired = false;
      } else {
        // Released
        if (!btn.longFired && onShort) {
          onShort();
        }
      }
    } else if (btn.stable == LOW && !btn.longFired && (now - btn.pressStartMs) >= BTN_LONG_PRESS_MS) {
      btn.longFired = true;
      if (onLong) onLong();
    }
  }
}

static void onTopShortPress() {
  if (G_uiPage == PAGE_MAIN) showPage(PAGE_WIFI);
  else if (G_uiPage == PAGE_WIFI) showPage(PAGE_BT);
  else showPage(PAGE_MAIN);
}

static void onBottomShortPress() {
  if (G_uiPage != PAGE_BT) return;
  btLinkArmPairing();
  G_btPageWaitConnect = true;
  G_overlayStartMs = millis();
  drawBtPage(true);
  btLinkStartPairing();
}

// ============================================================================
// Public Hooks (called from z_userprog.ino)
// ============================================================================

void webuiSetup() {
  pinMode(0, INPUT_PULLUP);  // BOOT / untere Taste
  pinMode(35, INPUT);        // obere Taste, input-only with external pull-up

  loadSettings();
  applyWifiMode(); // Initialize WiFi/LwIP BEFORE starting WebServer
}

void webuiLoop() {
  unsigned long now = millis();

  // 1. Poll physical buttons
  pollButton(G_btnTop,    onTopShortPress,    toggleApSta);
  pollButton(G_btnBottom, onBottomShortPress, toggleWifiOffOn);

  // 1b. Apply deferred band voltage correction once back in RX
  if (G_pendingCorrApply && !G_RXTX) {
    G_pendingCorrApply = false;
    applyBandVoltage(G_currentBand);
  }

  // 2. Deferred WiFi mode switch requested via Web UI
  if (G_wifiDirtyApply && (long)(now - G_wifiApplyAtMs) >= 0) {
    G_wifiDirtyApply = false;
    applyWifiMode();
  }

  // 3. Non-blocking STA connection check & AP fallback
  if (G_wifiMode == WMODE_STA) {
    bool connected = (WiFi.status() == WL_CONNECTED);
    if (connected && !G_lastStaConnected) {
      G_lastStaConnected = true;
      G_staConnecting = false;
      G_staFallbackAP = false;
      startMdns();
      drawWifiDot();
      if (G_uiPage == PAGE_WIFI) drawWifiOverlay(false);
#ifdef debug
      Serial.print("[WiFi] STA connected! IP=");
      Serial.println(WiFi.localIP());
#endif
    } else if (!connected && G_lastStaConnected) {
      G_lastStaConnected = false;
      drawWifiDot();
    }

    if (G_staConnecting && !connected && (now - G_staStartMs) >= STA_CONNECT_TIMEOUT) {
      G_staConnecting = false;
      G_staFallbackAP = true;
      startApMode();
      drawWifiDot();
      if (G_uiPage == PAGE_WIFI) drawWifiOverlay(false);
#ifdef debug
      Serial.println("[WiFi] STA timeout -> fallback AP active");
#endif
    }
  }

  // 4. Handle HTTP requests when WiFi is active
  if (G_wifiMode != WMODE_OFF && G_webStarted) {
    G_web.handleClient();
  }

  // 5. WiFi page auto-closes after timeout. BT page stays open.
  //    Pairing code / link changes redraw immediately.
  if (G_uiPage == PAGE_WIFI) {
    if ((now - G_overlayStartMs) >= OVERLAY_TIMEOUT_MS) {
      hideOverlay();
    } else if ((now - G_overlayRedrawMs) >= 1000) {
      G_overlayRedrawMs = now;
      drawWifiOverlay(false);
    }
  } else if (G_uiPage == PAGE_BT) {
    bool dirty = btLinkTakeUiDirty();
    if (!btLinkConnected()) {
      G_btPageWaitConnect = true;
    } else if (G_btPageWaitConnect) {
      showPage(PAGE_MAIN);
      return;
    }
    if (dirty || (now - G_overlayRedrawMs) >= 500) {
      G_overlayRedrawMs = now;
      drawBtPage(dirty);
    }
  } else {
    btLinkTakeUiDirty();
  }
}
