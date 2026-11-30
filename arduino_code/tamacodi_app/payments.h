// Solicitudes al gateway por LoRa, hora y matriz del QR.
// TamaKodi no usa Wi-Fi ni conoce el token de Pey.
#pragma once

#include <Arduino.h>

#include "lora_link.h"

enum class LinkStatus : uint8_t {
  STARTING,    // la radio esta iniciando
  NO_KEY,      // falta TAMA_LINK_KEY
  STUCK,       // la radio no inicia (normalmente, licencia de Heltec)
  SEARCHING,   // sin respuesta reciente del gateway
  ONLINE,      // gateway disponible y con internet
  NO_INTERNET  // gateway disponible, pero sin Wi-Fi o sin token
};

enum class QrError : uint8_t {
  NONE,
  NO_RADIO,
  NO_KEY,
  NO_REPLY,
  GATEWAY_WIFI,
  GATEWAY_TOKEN,
  GATEWAY_BUSY,
  CONNECTION,
  HTTP,
  BAD_RESPONSE,
  TOO_LARGE,
  REJECTED
};

void netBegin();
void netUpdate();  // llamar en cada vuelta de loop()
void netPing();
LinkStatus netState();
int16_t netRssi();
int8_t netSnr();
int32_t netSecondsSinceReply();  // -1 si nunca respondio

// Envia una solicitud sin bloquear (una a la vez; reemplaza la anterior).
QrError payStart(const PayParams& params);
// Devuelve true una sola vez al terminar. text es la respuesta descrita en
// lora_link.h y es valido hasta la siguiente solicitud.
bool payPoll(QrError& error, const char*& text);
void payCancel();
bool payBusy();
int payHttpStatus();  // del ultimo error HTTP
const char* qrProgress();

bool qrBuild(const char* payload);
uint8_t qrSize();  // incluye el margen blanco
bool qrModule(uint8_t row, uint8_t column);

const char* qrErrorText(QrError error);
