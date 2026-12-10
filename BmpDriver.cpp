#include "BmpDriver.h"
#include "Config.h"
#include <Wire.h>
#include <Adafruit_BMP280.h>

static Adafruit_BMP280 bmp;
static Bmp280Data cachedData = {0.0f, 0.0f, 0.0f, false};
static bool sensorInicializado = false;
static unsigned long ultimaLeitura = 0;

static bool conectarSensor() {
  // Tenta no endereço configurado (0x76) e, se falhar, tenta o alternativo (0x77)
  if (bmp.begin(BMP280_ADDR) || bmp.begin(0x77)) {
    bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                    Adafruit_BMP280::SAMPLING_X2,     // Temperatura
                    Adafruit_BMP280::SAMPLING_X16,    // Pressão
                    Adafruit_BMP280::FILTER_X16,      // Filtro contra ruído/vibração
                    Adafruit_BMP280::STANDBY_MS_250);
    sensorInicializado = true;
    Serial.println("[BMP280] Sensor detectado e configurado.");
    return true;
  }
  sensorInicializado = false;
  cachedData.valid = false;
  return false;
}

void BmpDriver_Init() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  if (!conectarSensor()) {
    Serial.println("[BMP280] Nao encontrado no boot. Tentara reconectar no loop...");
  }
}

void BmpDriver_Update() {
  unsigned long agora = millis();
  
  if (agora - ultimaLeitura < BMP_READ_INTERVAL) {
    return;
  }
  
  ultimaLeitura = agora;

  if (!sensorInicializado) {
    conectarSensor();
    return;
  }

  float t = bmp.readTemperature();
  float p = bmp.readPressure();

  // Validação contra desconexão brusca no barramento I2C (NaN ou pressão zerada/absurda)
  if (isnan(t) || isnan(p) || p <= 30000.0f || p >= 120000.0f) {
    Serial.println("[BMP280] Falha na leitura. Reiniciando barramento...");
    sensorInicializado = false;
    cachedData.valid = false;
    return;
  }

  cachedData.temperature = t;
  cachedData.pressure    = p;
  cachedData.altitude    = bmp.readAltitude(SEA_LEVEL_HPA);
  cachedData.valid       = true;
}

Bmp280Data* BmpDriver_Get() {
  return &cachedData;
}
