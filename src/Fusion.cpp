#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>

#include "../lib/Fusion.h"

// Arredonda para n casas e devolve NaN se o valor não for finito.
// (ArduinoJson serializa NaN como null, então nunca sai "nan" no JSON.)
static float roundTo(float v, uint8_t casas) {
  if (isnan(v) || isinf(v)) return NAN;
  float k = 1.0f;
  while (casas--) k *= 10.0f;
  return roundf(v * k) / k;
}

// Grava `v` na chave, ou null se não for um número válido.
static void setNum(JsonObject obj, const char* key, float v) {
  if (isnan(v)) obj[key] = nullptr;
  else          obj[key] = v;
}

// Schema (ordem e nomes exatamente como o site espera):
// {
//   "dht":  {"temp":null,"umid":null},
//   "bmp":  {"pressao":null,"temp":null},
//   "gps":  {"lat":..,"lng":..,"alt_m":..,"speed_kmh":..},
//   "rfid": {"uid":""}
// }
bool Fusion_BuildTelemetry(const SensorsData& s, char* out, size_t outSize) {
  if (!out || outSize == 0) return false;

  JsonDocument doc;

  // ----- DHT22 -----
  JsonObject dht = doc["dht"].to<JsonObject>();
  if (s.dht.valid) {
    setNum(dht, "temp", roundTo(s.dht.temp_c, 1));
    setNum(dht, "umid", roundTo(s.dht.humidity_pct, 1));
  } else {
    dht["temp"] = nullptr;
    dht["umid"] = nullptr;
  }

//   // ----- BMP280 -----
//   JsonObject bmp = doc["bmp"].to<JsonObject>();
//   if (s.bmp.valid) {
//     setNum(bmp, "pressao", roundTo(s.bmp.pressure_hpa, 2));
//     setNum(bmp, "temp",    roundTo(s.bmp.temp_c, 2));
//   } else {
//     bmp["pressao"] = nullptr;
//     bmp["temp"]    = nullptr;
//   }

  // ----- GPS -----
  JsonObject gps = doc["gps"].to<JsonObject>();
  if (s.gps.fix) {
    gps["lat"] = s.gps.lat;
    gps["lng"] = s.gps.lon;
    setNum(gps, "alt_m",     roundTo(s.gps.alt_m, 1));
    setNum(gps, "speed_kmh", roundTo(s.gps.speed_kmh, 1));
  } else {
    gps["lat"]       = nullptr;
    gps["lng"]       = nullptr;
    gps["alt_m"]     = nullptr;
    gps["speed_kmh"] = nullptr;
  }

  // ----- RFID -----
  JsonObject rfid = doc["rfid"].to<JsonObject>();
  if (s.rfid.tipo != IMPLEMENTO_NENHUM) {
    rfid["uid"] = s.rfid.uid;
  } else {
    rfid["uid"] = "";
  }

  size_t written = serializeJson(doc, out, outSize);
  return (written > 0 && written < outSize);
}
