#pragma once
#include <Arduino.h>

struct Bmp280Data {
  float temperature; // °C
  float pressure;    // Pa (dividir por 100.0f para hPa)
  float altitude;    // metros
  bool  valid;       // true se o sensor respondeu corretamente
};

void BmpDriver_Init();
void BmpDriver_Update();
Bmp280Data* BmpDriver_Get();
