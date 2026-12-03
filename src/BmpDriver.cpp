// ---------------------------------------------------------------
// BmpDriver.cpp - BMP280 por SPI software (bit-bang), SEM biblioteca.
//
// Por que sem lib: a Adafruit_BMP280 so aceita chip ID 0x58 e, se o ID
// for outro (modulos "BMP280" que na verdade sao BME280 = 0x60, ou
// clones 0x56/0x57), begin() retorna false e o driver desistia pra
// sempre, sem avisar nada -> o JSON saia com "bmp": null.
//
// Aqui: aceita 0x56/0x57/0x58 (BMP280) e 0x60 (BME280, mesmos
// registradores de temp/pressao), tenta de novo a cada 5 s se nao
// achar o sensor e imprime o diagnostico na Serial (USB).
//
// Pinos (Pinout.h): CS=24, SCK=26, MOSI=28 (SDA/SDI), MISO=30 (SDO)
// ---------------------------------------------------------------
#include <Arduino.h>

#include "../lib/BmpDriver.h"
#include "../lib/Pinout.h"

#ifndef BMP_DEBUG
  #define BMP_DEBUG 1          // 1 = imprime diagnostico na Serial (USB)
#endif

static const uint32_t BMP_READ_INTERVAL_MS  = 1000;   // leitura a cada 1 s
static const uint32_t BMP_RETRY_INTERVAL_MS = 5000;   // nova tentativa de init
static const uint8_t  BMP_MAX_FAILS         = 5;      // falhas seguidas -> reinicia o sensor

// Registradores
#define REG_CALIB     0x88     // 24 bytes de calibracao (0x88..0x9F)
#define REG_ID        0xD0
#define REG_RESET     0xE0
#define REG_CTRL_MEAS 0xF4
#define REG_CONFIG    0xF5
#define REG_PRESS_MSB 0xF7     // press[3] + temp[3]

// ---------- estado ----------
static Bmp280Data data;
static bool       sensorOk   = false;
static uint32_t   lastReadMs = 0;
static uint32_t   lastTryMs  = 0;
static uint8_t    failCount  = 0;

// Coeficientes de calibracao
static uint16_t dig_T1;  static int16_t dig_T2, dig_T3;
static uint16_t dig_P1;  static int16_t dig_P2, dig_P3, dig_P4, dig_P5,
                                        dig_P6, dig_P7, dig_P8, dig_P9;
static int32_t  t_fine;

// ---------------------------------------------------------------
// SPI software, modo 0 (SCK parado em LOW), MSB primeiro
// ---------------------------------------------------------------
static uint8_t spiByte(uint8_t out) {
  uint8_t in = 0;
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_BMP_MOSI, (out & 0x80) ? HIGH : LOW);
    out <<= 1;
    digitalWrite(PIN_BMP_SCK, HIGH);
    in = (uint8_t)((in << 1) | (digitalRead(PIN_BMP_MISO) ? 1 : 0));
    digitalWrite(PIN_BMP_SCK, LOW);
  }
  return in;
}

static void readRegs(uint8_t reg, uint8_t* buf, uint8_t len) {
  digitalWrite(PIN_BMP_CS, LOW);
  spiByte(reg | 0x80);                       // bit 7 = 1 -> leitura
  for (uint8_t i = 0; i < len; i++) buf[i] = spiByte(0x00);
  digitalWrite(PIN_BMP_CS, HIGH);
}

static uint8_t readReg8(uint8_t reg) {
  uint8_t v = 0;
  readRegs(reg, &v, 1);
  return v;
}

static void writeReg8(uint8_t reg, uint8_t val) {
  digitalWrite(PIN_BMP_CS, LOW);
  spiByte(reg & 0x7F);                       // bit 7 = 0 -> escrita
  spiByte(val);
  digitalWrite(PIN_BMP_CS, HIGH);
}

// ---------------------------------------------------------------
// Inicializacao (retorna true se achou e configurou o sensor)
// ---------------------------------------------------------------
static bool bmpBegin() {
  pinMode(PIN_BMP_CS,   OUTPUT);
  pinMode(PIN_BMP_SCK,  OUTPUT);
  pinMode(PIN_BMP_MOSI, OUTPUT);
  pinMode(PIN_BMP_MISO, INPUT);
  digitalWrite(PIN_BMP_CS,  HIGH);
  digitalWrite(PIN_BMP_SCK, LOW);
  digitalWrite(PIN_BMP_MOSI, LOW);
  delay(5);

  // Reset por software e espera o sensor subir
  writeReg8(REG_RESET, 0xB6);
  delay(20);

  // Le o ID algumas vezes (o 1o acesso pode vir sujo)
  uint8_t id = 0x00;
  for (uint8_t i = 0; i < 5; i++) {
    id = readReg8(REG_ID);
    if (id == 0x56 || id == 0x57 || id == 0x58 || id == 0x60) break;
    delay(10);
  }

#if BMP_DEBUG
  Serial.print(F("[BMP] chip ID = 0x"));
  Serial.println(id, HEX);
#endif

  if (!(id == 0x56 || id == 0x57 || id == 0x58 || id == 0x60)) {
#if BMP_DEBUG
    if (id == 0x00 || id == 0xFF) {
      Serial.println(F("[BMP] sem resposta: confira fiacao (CSB/SCL/SDA/SDO), 3V3 e GND"));
      Serial.println(F("[BMP] obs: modulo de 4 pinos (VCC GND SCL SDA) e so I2C, nao serve p/ SPI"));
    } else {
      Serial.println(F("[BMP] ID desconhecido"));
    }
#endif
    return false;
  }

  // Calibracao (little-endian)
  uint8_t c[24];
  readRegs(REG_CALIB, c, 24);
  dig_T1 = (uint16_t)(c[1]  << 8 | c[0]);
  dig_T2 = (int16_t) (c[3]  << 8 | c[2]);
  dig_T3 = (int16_t) (c[5]  << 8 | c[4]);
  dig_P1 = (uint16_t)(c[7]  << 8 | c[6]);
  dig_P2 = (int16_t) (c[9]  << 8 | c[8]);
  dig_P3 = (int16_t) (c[11] << 8 | c[10]);
  dig_P4 = (int16_t) (c[13] << 8 | c[12]);
  dig_P5 = (int16_t) (c[15] << 8 | c[14]);
  dig_P6 = (int16_t) (c[17] << 8 | c[16]);
  dig_P7 = (int16_t) (c[19] << 8 | c[18]);
  dig_P8 = (int16_t) (c[21] << 8 | c[20]);
  dig_P9 = (int16_t) (c[23] << 8 | c[22]);

  if (dig_T1 == 0 || dig_T1 == 0xFFFF) {
#if BMP_DEBUG
    Serial.println(F("[BMP] calibracao invalida (leitura SPI corrompida)"));
#endif
    return false;
  }

  // filtro IIR x4, standby 0,5 ms
  writeReg8(REG_CONFIG,    0x08);
  // temp x2, pressao x16, modo normal
  writeReg8(REG_CTRL_MEAS, 0x57);
  delay(50);   // primeira conversao

#if BMP_DEBUG
  Serial.println(F("[BMP] sensor OK"));
#endif
  return true;
}

// ---------------------------------------------------------------
// Compensacao (formulas inteiras do datasheet Bosch BMP280)
// ---------------------------------------------------------------
static float compensateTemp(int32_t adc_T) {
  int32_t var1 = ((((adc_T >> 3) - ((int32_t)dig_T1 << 1))) * (int32_t)dig_T2) >> 11;
  int32_t d    = (adc_T >> 4) - (int32_t)dig_T1;
  int32_t var2 = (((d * d) >> 12) * (int32_t)dig_T3) >> 14;
  t_fine = var1 + var2;
  return ((t_fine * 5 + 128) >> 8) / 100.0f;           // graus C
}

static float compensatePress(int32_t adc_P) {
  int64_t var1 = (int64_t)t_fine - 128000;
  int64_t var2 = var1 * var1 * (int64_t)dig_P6;
  var2 = var2 + ((var1 * (int64_t)dig_P5) << 17);
  var2 = var2 + (((int64_t)dig_P4) << 35);
  var1 = ((var1 * var1 * (int64_t)dig_P3) >> 8) + ((var1 * (int64_t)dig_P2) << 12);
  var1 = (((((int64_t)1) << 47) + var1) * (int64_t)dig_P1) >> 33;
  if (var1 == 0) return NAN;

  int64_t p = 1048576 - adc_P;
  p = (((p << 31) - var2) * 3125) / var1;
  var1 = (((int64_t)dig_P9) * (p >> 13) * (p >> 13)) >> 25;
  var2 = (((int64_t)dig_P8) * p) >> 19;
  p = ((p + var1 + var2) >> 8) + (((int64_t)dig_P7) << 4);
  return (float)p / 256.0f / 100.0f;                   // Pa (Q24.8) -> hPa
}

// ---------------------------------------------------------------
// API publica (mesmo .h de antes)
// ---------------------------------------------------------------
void BmpDriver_Init() {
  data.valid        = false;
  data.temp_c       = 0.0f;
  data.pressure_hpa = 0.0f;

  failCount  = 0;
  sensorOk   = bmpBegin();
  lastTryMs  = millis();
  lastReadMs = millis() - BMP_READ_INTERVAL_MS;   // le ja no primeiro Update()
}

void BmpDriver_Update() {
  uint32_t now = millis();

  // Sensor nao achado: tenta de novo a cada 5 s (nao desiste mais)
  if (!sensorOk) {
    if (now - lastTryMs < BMP_RETRY_INTERVAL_MS) return;
    lastTryMs = now;
    sensorOk  = bmpBegin();
    if (!sensorOk) return;
    failCount = 0;
  }

  if (now - lastReadMs < BMP_READ_INTERVAL_MS) return;
  lastReadMs = now;

  uint8_t raw[6];
  readRegs(REG_PRESS_MSB, raw, 6);

  int32_t adc_P = ((int32_t)raw[0] << 12) | ((int32_t)raw[1] << 4) | (raw[2] >> 4);
  int32_t adc_T = ((int32_t)raw[3] << 12) | ((int32_t)raw[4] << 4) | (raw[5] >> 4);

  float t = NAN, p = NAN;
  // 0x80000 = medicao pulada/ainda nao pronta; 0xFFFFF = barramento sem resposta
  if (adc_T != 0x80000 && adc_T != 0xFFFFF && adc_P != 0x80000 && adc_P != 0xFFFFF) {
    t = compensateTemp(adc_T);
    p = compensatePress(adc_P);
  }

  bool ok = !isnan(t) && !isnan(p) &&
            t > -40.0f && t < 85.0f &&
            p > 300.0f && p < 1100.0f;

  if (!ok) {
    data.valid = false;
    if (++failCount >= BMP_MAX_FAILS) {      // sensor travou/desconectou: reinicia
#if BMP_DEBUG
      Serial.println(F("[BMP] leituras invalidas, reiniciando sensor"));
#endif
      sensorOk  = false;
      lastTryMs = now - BMP_RETRY_INTERVAL_MS;
    }
    return;
  }

  failCount         = 0;
  data.temp_c       = t;
  data.pressure_hpa = p;
  data.valid        = true;
}

Bmp280Data BmpDriver_Get() {
  return data;
}
