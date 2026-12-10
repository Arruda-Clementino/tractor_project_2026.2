#pragma once

// ----- Wi-Fi -----
#define WIFI_SSID       "luis"
#define WIFI_PASSWORD   "jojoelulu"
#define WIFI_TIMEOUT_MS 15000

// ----- MQTT ------
#define MQTT_BROKER       "broker.hivemq.com"
#define MQTT_PORT         1883
#define MQTT_USER         ""
#define MQTT_PASSWORD     ""
#define MQTT_CLIENT_ID    "ESP32_S3_Trator"  
#define MQTT_RETRY_MS     5000
#define MQTT_KEEPALIVE_S  15                 

// ----- TOPICOS ----
#define TOPIC_DHT       "trator/sensor/dht"
#define TOPIC_BMP       "trator/sensor/bmp"
#define TOPIC_GPS       "trator/sensor/gps"
#define TOPIC_RFID      "trator/sensor/rfid"
#define TOPIC_MERGE     "trator/merge"
#define TOPIC_STATUS    "trator/status"      // "online" / "offline" (Last Will)
#define TOPIC_CMD       "trator/cmd"         

// ----- PINOS SERIAL DO ESP32-S3 (UART1) -----
#define RX_ESP_PIN      18      // Recebe do TX3 (Pino 14) do Mega
#define TX_ESP_PIN      17      // Envia para o RX3 (Pino 15) do Mega
#define SERIAL_BAUD     115200
#define LED_FRONT       1
#define LED_BACK        2

// ----- SENSOR BMP -----
#define I2C_SDA_PIN         8
#define I2C_SCL_PIN         9
#define BMP280_ADDR         0x76    
#define SEA_LEVEL_HPA       1013.25f
#define BMP_READ_INTERVAL   500     
#define BMP_PUB_INTERVAL    2000
