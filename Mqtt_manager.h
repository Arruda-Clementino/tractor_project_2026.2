#pragma once
#include <Arduino.h>

void mqttInit();
bool mqttConnect();
void mqttLoop();
bool mqttIsConnected();
bool mqttPublicar(const char* topico, const String& payload, bool reter = false);
