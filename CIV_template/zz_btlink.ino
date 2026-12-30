/*
 * zz_btlink.ino - Bluetooth reconnect to the IC-705
 *
 * CIVmasterLib starts Classic Bluetooth as SPP slave. The IC-705 then has to
 * initiate the link (Pairing/Connect). After an ESP32 reboot the radio does
 * not always reconnect by itself.
 *
 * Strategy:
 *   1. Boot as slave so a first pairing / radio-side Auto Connect still works.
 *   2. Remember the radio MAC after the first successful link (NVS + bond list).
 *   3. If still disconnected, switch to master and connect to that MAC.
 *   4. If master connect fails, return to slave so the radio can connect again.
 */

#include <Preferences.h>
#include <esp_gap_bt_api.h>
#include <esp_spp_api.h>

extern CIV civ;
extern volatile bool G_btBusy;

static const char* BT_PREFS_NS = "xpa125b";
static const char* BT_MAC_KEY  = "btMac";
static const uint32_t BT_SLAVE_GRACE_MS = 8000;
static const uint32_t BT_RETRY_MS       = 6000;
static const uint32_t BT_PAIR_TIMEOUT_MS = 90000;

static uint8_t  G_radioBtAddr[6] = {0};
static bool     G_radioBtAddrValid = false;
static volatile bool G_btAddrDirty = false;
static uint8_t  G_pendingBtAddr[6] = {0};
static bool     G_btMasterMode = false;
static unsigned long G_btBootMs = 0;
static unsigned long G_btLastAttemptMs = 0;
static TaskHandle_t G_btTaskHandle = nullptr;

static volatile bool G_btPairingMode = false;
static unsigned long G_btPairStartMs = 0;
static volatile bool G_btPairCodeValid = false;
static volatile uint32_t G_btPairCode = 0;
static volatile bool G_btUiDirty = false;

static bool btAddrIsZero(const uint8_t addr[6]) {
  for (int i = 0; i < 6; i++) {
    if (addr[i] != 0) return false;
  }
  return true;
}

static String btAddrToString(const uint8_t addr[6]) {
  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
           addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
  return String(buf);
}

static void btRememberAddr(const uint8_t addr[6]) {
  if (addr == nullptr || btAddrIsZero(addr)) return;
  memcpy(G_pendingBtAddr, addr, 6);
  G_btAddrDirty = true;
}

static void btSaveAddrIfNeeded() {
  if (!G_btAddrDirty) return;
  G_btAddrDirty = false;
  memcpy(G_radioBtAddr, G_pendingBtAddr, 6);
  G_radioBtAddrValid = true;

  Preferences prefs;
  prefs.begin(BT_PREFS_NS, false);
  prefs.putBytes(BT_MAC_KEY, G_radioBtAddr, 6);
  prefs.end();

#ifdef debug
  Serial.print("[BT] Radio MAC gespeichert: ");
  Serial.println(btAddrToString(G_radioBtAddr));
#endif
}

static bool btLoadSavedAddr() {
  Preferences prefs;
  prefs.begin(BT_PREFS_NS, true);
  size_t got = 0;
  if (prefs.isKey(BT_MAC_KEY)) {
    got = prefs.getBytes(BT_MAC_KEY, G_radioBtAddr, 6);
  }
  prefs.end();
  if (got == 6 && !btAddrIsZero(G_radioBtAddr)) {
    G_radioBtAddrValid = true;
    return true;
  }
  G_radioBtAddrValid = false;
  return false;
}

static bool btLoadBondedAddr() {
  int n = esp_bt_gap_get_bond_device_num();
  if (n <= 0) return false;
  if (n > 8) n = 8;

  esp_bd_addr_t list[8];
  int got = n;
  if (esp_bt_gap_get_bond_device_list(&got, list) != ESP_OK || got <= 0) return false;

  if (G_radioBtAddrValid) {
    for (int i = 0; i < got; i++) {
      if (memcmp(list[i], G_radioBtAddr, 6) == 0) return true;
    }
  }

  memcpy(G_radioBtAddr, list[0], 6);
  G_radioBtAddrValid = true;
  memcpy(G_pendingBtAddr, G_radioBtAddr, 6);
  G_btAddrDirty = true;
  return true;
}

static void btSppCallback(esp_spp_cb_event_t event, esp_spp_cb_param_t* param) {
  if (param == nullptr) return;
  if (event == ESP_SPP_SRV_OPEN_EVT && param->srv_open.status == ESP_SPP_SUCCESS) {
    btRememberAddr(param->srv_open.rem_bda);
    G_btPairingMode = false;
    G_btPairCodeValid = false;
    G_btUiDirty = true;
  } else if (event == ESP_SPP_OPEN_EVT && param->open.status == ESP_SPP_SUCCESS) {
    btRememberAddr(param->open.rem_bda);
    G_btPairingMode = false;
    G_btPairCodeValid = false;
    G_btUiDirty = true;
  } else if (event == ESP_SPP_CLOSE_EVT) {
    G_btUiDirty = true;
  }
}

static void btOnPairConfirm(uint32_t numVal) {
  G_btPairCode = numVal;
  G_btPairCodeValid = true;
  G_btUiDirty = true;
  civ.btConfirmReply(true);
#ifdef debug
  Serial.printf("[BT] Pairing-Code: %06lu\n", (unsigned long)numVal);
#endif
}

static void btReconnectTask(void* /*arg*/) {
  for (;;) {
    btSaveAddrIfNeeded();

    if (G_btBusy) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    if (civ.btHasClient()) {
      if (G_btMasterMode) {
        // Link is up; stay master until it drops.
      }
      vTaskDelay(pdMS_TO_TICKS(400));
      continue;
    }

    unsigned long now = millis();
    if (G_btPairingMode) {
      if ((now - G_btPairStartMs) >= BT_PAIR_TIMEOUT_MS) {
        G_btPairingMode = false;
        G_btPairCodeValid = false;
        G_btUiDirty = true;
#ifdef debug
        Serial.println("[BT] Pairing-Zeit abgelaufen");
#endif
      }
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }

    if ((now - G_btBootMs) < BT_SLAVE_GRACE_MS) {
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }

    if (!G_radioBtAddrValid) {
      btLoadBondedAddr();
    }
    if (!G_radioBtAddrValid) {
      // First pairing still happens from the radio while we stay slave.
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if ((now - G_btLastAttemptMs) < BT_RETRY_MS && G_btLastAttemptMs != 0) {
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    G_btLastAttemptMs = now;

#ifdef debug
    Serial.print("[BT] Verbinde als Master mit IC-705 ");
    Serial.println(btAddrToString(G_radioBtAddr));
#endif

    G_btBusy = true;
    civ.btRestart(true);
    G_btMasterMode = true;
    bool ok = civ.btConnect(G_radioBtAddr);
    if (!ok || !civ.btHasClient()) {
#ifdef debug
      Serial.println("[BT] Master-Connect fehlgeschlagen, zurueck in Slave-Modus");
#endif
      civ.btRestart(false);
      G_btMasterMode = false;
    } else {
#ifdef debug
      Serial.println("[BT] IC-705 verbunden");
#endif
    }
    G_btBusy = false;
    vTaskDelay(pdMS_TO_TICKS(300));
  }
}

void btLinkSetup() {
  G_btBootMs = millis();
  btLoadSavedAddr();
  civ.btRegisterCallback(btSppCallback);
  civ.btOnConfirmRequest(btOnPairConfirm);
  civ.btEnableSSP();

#ifdef debug
  if (G_radioBtAddrValid) {
    Serial.print("[BT] Bekannte IC-705 MAC: ");
    Serial.println(btAddrToString(G_radioBtAddr));
  } else {
    Serial.println("[BT] Noch keine IC-705 MAC, warte auf Pairing vom TRX");
  }
#endif

  xTaskCreatePinnedToCore(btReconnectTask, "btRecon", 4096, nullptr, 1, &G_btTaskHandle, 0);
}

void btLinkLoop() {
  btSaveAddrIfNeeded();
  if (!G_radioBtAddrValid) {
    btLoadBondedAddr();
  }
}

bool btLinkConnected() {
  return civ.btHasClient();
}

bool btLinkPairing() {
  return G_btPairingMode;
}

bool btLinkPairCodeValid() {
  return G_btPairCodeValid;
}

uint32_t btLinkPairCode() {
  return G_btPairCode;
}

String btLinkMacText() {
  if (!G_radioBtAddrValid) return "-";
  return btAddrToString(G_radioBtAddr);
}

uint32_t btLinkPairRemainMs() {
  if (!G_btPairingMode) return 0;
  unsigned long elapsed = millis() - G_btPairStartMs;
  if (elapsed >= BT_PAIR_TIMEOUT_MS) return 0;
  return BT_PAIR_TIMEOUT_MS - elapsed;
}

static void btUnpairAllBonded() {
  int n = esp_bt_gap_get_bond_device_num();
  if (n > 8) n = 8;
  if (n > 0) {
    esp_bd_addr_t list[8];
    int got = n;
    if (esp_bt_gap_get_bond_device_list(&got, list) == ESP_OK) {
      for (int i = 0; i < got; i++) {
        civ.btUnpair(list[i]);
      }
    }
  }
  if (G_radioBtAddrValid) {
    civ.btUnpair(G_radioBtAddr);
  }
}

bool btLinkTakeUiDirty() {
  if (!G_btUiDirty) return false;
  G_btUiDirty = false;
  return true;
}

void btLinkArmPairing() {
  G_btPairingMode = true;
  G_btPairStartMs = millis();
  G_btPairCodeValid = false;
  G_btPairCode = 0;
  G_btUiDirty = true;
}

void btLinkStartPairing() {
  if (!G_btPairingMode) btLinkArmPairing();

  unsigned long waitStart = millis();
  while (G_btBusy && (millis() - waitStart) < 12000) {
    delay(20);
  }

  G_btBusy = true;

  if (civ.btHasClient()) {
    civ.btDisconnect();
    delay(150);
  }
  btUnpairAllBonded();

  civ.btRestart(false);
  G_btMasterMode = false;
  G_btBusy = false;

#ifdef debug
  Serial.println("[BT] Pairing-Modus: warte auf IC-705");
#endif
}
