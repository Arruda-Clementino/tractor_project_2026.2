#include <Arduino.h>

#include "../lib/SensorsDriver.h"
#include "../lib/GpsDriver.h"
#include "../lib/Dht22Driver.h"
// #include "../lib/BmpDriver.h"
#include "../lib/RfidDriver.h"

void SensorsDriver_Init() {
  GpsDriver_Init();
  Dht22Driver_Init();
//   BmpDriver_Init();
  RfidDriver_Init();
}

bool SensorsDriver_Update() {
  bool newTag = false;

  // GPS: todo ciclo, para não perder bytes da serial
  GpsDriver_Update();

  // DHT22 e BMP280: o intervalo é controlado dentro de cada driver
  Dht22Driver_Update();
//   BmpDriver_Update();

  // RFID: máquina de estados não-bloqueante. Chamada em TODO ciclo: cada passo
  // custa poucos microssegundos e o driver cuida do próprio intervalo entre
  // varreduras (antes, chamar só a cada 30 ms deixava uma leitura levar ~200 ms).
  newTag = RfidDriver_Update();

  return newTag;
}

SensorsData SensorsDriver_Get() {
  SensorsData d;
  d.gps  = GpsDriver_Get();
  d.dht  = Dht22Driver_Get();
//   d.bmp  = BmpDriver_Get();
  d.rfid = RfidDriver_Get();
  return d;
}