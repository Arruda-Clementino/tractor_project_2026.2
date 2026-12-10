#include <Arduino.h>
#include <ArduinoJson.h>
#include "Config.h"
#include "Wifi_manager.h"
#include "Mqtt_manager.h"
#include "BmpDriver.h"

// UART1 do ESP32-S3 <-> Serial3 do Arduino Mega
HardwareSerial SerialMega(1);

static const size_t MAX_LINHA = 900;
static String bufferLinha;
static unsigned long ultimoEnvioBmp = 0;

void publicarSubTopico(JsonDocument& doc, const char* chaveJson, const char* topicoDestino) {
  if (!doc[chaveJson].is<JsonVariant>()) return;

  String subPayload;
  serializeJson(doc[chaveJson], subPayload);

  if (mqttPublicar(topicoDestino, subPayload)) {
    Serial.printf("[MQTT] OK   -> %s\n", topicoDestino);
  } else {
    Serial.printf("[MQTT] FALHA -> %s\n", topicoDestino);
  }
}

// Publica a leitura local do BMP280 no TOPIC_BMP periodicamente
void publicarBmpPeriodico() {
  if (!mqttIsConnected()) return;

  unsigned long agora = millis();
  if (agora - ultimoEnvioBmp < BMP_PUB_INTERVAL) return;
  ultimoEnvioBmp = agora;

  Bmp280Data* bmp = BmpDriver_Get();
  if (!bmp->valid) return;

  JsonDocument docBmp;
  docBmp["t"]   = round(bmp->temperature * 100.0f) / 100.0f;
  docBmp["p"]   = round((bmp->pressure / 100.0f) * 100.0f) / 100.0f; // hPa
  docBmp["alt"] = round(bmp->altitude * 100.0f) / 100.0f;

  String payload;
  serializeJson(docBmp, payload);

  if (mqttPublicar(TOPIC_BMP, payload)) {
    Serial.printf("[MQTT] OK   -> %s (%s)\n", TOPIC_BMP, payload.c_str());
  }
}

void processarJsonDoMega(const String& jsonBruto) {
  JsonDocument doc;
  DeserializationError erro = deserializeJson(doc, jsonBruto);

  if (erro) {
    Serial.print("[JSON] Erro vindo do Mega: ");
    Serial.println(erro.c_str());
    return;
  }

  if (!mqttIsConnected()) {
    Serial.println("[MQTT] Offline - pacote descartado.");
    return;
  }

  // Injeta os dados locais do BMP280 no pacote consolidado (caso o sensor esteja válido)
  Bmp280Data* bmp = BmpDriver_Get();
  if (bmp->valid) {
    JsonObject bmpObj = doc["bmp"].to<JsonObject>();
    bmpObj["t"]   = round(bmp->temperature * 100.0f) / 100.0f;
    bmpObj["p"]   = round((bmp->pressure / 100.0f) * 100.0f) / 100.0f;
    bmpObj["alt"] = round(bmp->altitude * 100.0f) / 100.0f;
  }

  // 1. Publica o JSON consolidado (Mega + BMP280 do ESP32) no TOPIC_MERGE
  String mergePayload;
  serializeJson(doc, mergePayload);

  if (mqttPublicar(TOPIC_MERGE, mergePayload)) {
    Serial.println("[MQTT] OK   -> " TOPIC_MERGE);
  } else {
    Serial.println("[MQTT] FALHA -> " TOPIC_MERGE);
  }

  // 2. Publica os sensores vindos do Mega nos seus tópicos individuais
  publicarSubTopico(doc, "dht",  TOPIC_DHT);
  publicarSubTopico(doc, "gps",  TOPIC_GPS);
  publicarSubTopico(doc, "rfid", TOPIC_RFID);
}

void lerSerialMega() {
  while (SerialMega.available()) {
    char c = (char)SerialMega.read();

    if (c == '\n') {
      bufferLinha.trim();
      if (bufferLinha.startsWith("{") && bufferLinha.endsWith("}")) {
        Serial.print("[Mega] ");
        Serial.println(bufferLinha);
        processarJsonDoMega(bufferLinha);
      } else if (bufferLinha.length() > 0) {
        Serial.print("[Mega Ignorado] ");
        Serial.println(bufferLinha);
      }
      bufferLinha = "";
    } else if (c != '\r') {
      if (bufferLinha.length() < MAX_LINHA) {
        bufferLinha += c;
      } else {
        Serial.println("[Mega] Linha longa demais, descartada.");
        bufferLinha = "";
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== Gateway Telemetria Trator (ESP32-S3) ===");

  SerialMega.begin(SERIAL_BAUD, SERIAL_8N1, RX_ESP_PIN, TX_ESP_PIN);

  BmpDriver_Init();
  wifiInit();
  mqttInit();

  pinMode(LED_BACK, OUTPUT);
  pinMode(LED_FRONT, OUTPUT);
  digitalWrite(LED_BACK, HIGH);
  digitalWrite(LED_FRONT, HIGH);
}

void loop() {
  wifiLoop();
  mqttLoop();
  BmpDriver_Update();
  publicarBmpPeriodico();
  lerSerialMega();
}
