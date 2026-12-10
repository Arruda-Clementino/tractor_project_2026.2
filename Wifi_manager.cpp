#include "Wifi_manager.h"
#include "Config.h"
#include <WiFi.h>

static unsigned long ultimaTentativaWifi = 0;

void wifiInit() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  ultimaTentativaWifi = millis();
  
  Serial.print("[WiFi] Conectando a ");
  Serial.println(WIFI_SSID);
}

void wifiLoop() {
  if (WiFi.status() != WL_CONNECTED) {
    unsigned long agora = millis();
    if (agora - ultimaTentativaWifi >= WIFI_TIMEOUT_MS) {
      ultimaTentativaWifi = agora;
      Serial.println("[WiFi] Timeout ou desconectado. Reiniciando tentativa...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    }
  }
}

bool wifiIsConnected() {
  return WiFi.status() == WL_CONNECTED;
}
