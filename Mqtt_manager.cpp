#include "Mqtt_manager.h"
#include "Wifi_manager.h"
#include "Config.h"
#include <WiFi.h>
#include <PubSubClient.h>

static WiFiClient espClient;
static PubSubClient mqttClient(espClient);
static unsigned long ultimaTentativaMqtt = 0;
static char clientId[48];

static void montarClientId() {
  // Sufixo do MAC evita conflito de ID no broker público
  uint32_t sufixo = (uint32_t)(ESP.getEfuseMac() & 0xFFFFFF);
  snprintf(clientId, sizeof(clientId), "%s_%06X", MQTT_CLIENT_ID, sufixo);
}

static void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String mensagem;
  for (unsigned int i = 0; i < length; i++) mensagem += (char)payload[i];

  Serial.printf("[MQTT] Recebido em [%s]: %s\n", topic, mensagem.c_str());

  // Trate comandos aqui:
  // if (String(topic) == TOPIC_CMD) { ... }
}

void mqttInit() {
  montarClientId();
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(1024);
  mqttClient.setKeepAlive(MQTT_KEEPALIVE_S);
}

bool mqttConnect() {
  if (!wifiIsConnected()) return false;

  Serial.printf("[MQTT] Conectando como %s... ", clientId);

  const char* user = (strlen(MQTT_USER) > 0) ? MQTT_USER     : nullptr;
  const char* pass = (strlen(MQTT_USER) > 0) ? MQTT_PASSWORD : nullptr;

  // Last Will: se o ESP cair sem se despedir, o broker publica "offline" (retido, QoS 1)
  bool ok = mqttClient.connect(clientId, user, pass,
                               TOPIC_STATUS,   // willTopic
                               1,              // willQoS
                               true,           // willRetain
                               "offline");     // willMessage

  if (ok) {
    Serial.println("conectado!");
    mqttClient.publish(TOPIC_STATUS, "online", true);  // retido: sobrescreve o "offline"
    mqttClient.subscribe(TOPIC_CMD);
  } else {
    Serial.printf("falhou (rc=%d)\n", mqttClient.state());
  }
  return ok;
}

void mqttLoop() {
  if (!wifiIsConnected()) return;

  if (!mqttClient.connected()) {
    if (millis() - ultimaTentativaMqtt >= MQTT_RETRY_MS) {
      ultimaTentativaMqtt = millis();
      mqttConnect();
    }
  } else {
    mqttClient.loop();
  }
}

bool mqttIsConnected() {
  return mqttClient.connected();
}

bool mqttPublicar(const char* topico, const String& payload, bool reter) {
  if (!mqttClient.connected()) return false;
  return mqttClient.publish(topico, payload.c_str(), reter);
}
