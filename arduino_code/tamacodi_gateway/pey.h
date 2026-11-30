// Wi-Fi, hora y llamadas a la API de Pey en una tarea aparte.
#pragma once

#include <Arduino.h>

#include "lora_link.h"

void peyBegin();
bool wifiOnline();
bool wifiConfigured();
bool tokenConfigured();
String wifiIp();
uint32_t currentEpoch();  // 0 si todavia no hay hora de internet

// Inicia la operacion sin bloquear. Devuelve false si ya hay una en curso.
bool peyStart(const PayParams& params);
// Devuelve true una vez al terminar. Si ok, result contiene el texto de
// respuesta descrito en lora_link.h.
bool peyPoll(bool& ok, Fail& failure, int& httpStatus, const char*& result);
