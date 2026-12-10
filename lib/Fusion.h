#pragma once

#include <Arduino.h>
#include "Types.h"

// Tamanho de buffer suficiente para o JSON gerado (~190 bytes no pior caso)
#define FUSION_JSON_MAX 320

// Monta o JSON de telemetria no schema do site (ArduinoJson v7):
// {"dht":{"temp":..,"umid":..},"bmp":{"pressao":..,"temp":..},
//  "gps":{"lat":..,"lng":..,"alt_m":..,"speed_kmh":..},"rfid":{"uid":".."}}
// Sensor sem leitura válida -> null (rfid sem tag -> "").
// Retorna false se o buffer for pequeno demais.
bool Fusion_BuildTelemetry(const SensorsData& s, char* out, size_t outSize);