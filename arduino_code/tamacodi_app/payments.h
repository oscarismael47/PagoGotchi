// Wi-Fi, hora, solicitud del QR a Pey (en otra tarea) y matriz del QR.
#pragma once

#include <Arduino.h>

enum class WifiState : uint8_t { NOT_CONFIGURED, CONNECTING, CONNECTED };

enum class QrError : uint8_t {
  NONE,
  NO_WIFI,
  NO_TOKEN,
  BUSY,
  CONNECTION,
  HTTP,
  BAD_RESPONSE,
  TOO_LARGE
};

void netBegin();
void netReconnect();
WifiState netState();
String netIp();

bool peyConfigured();
// Inicia la solicitud sin bloquear; la mascota sigue animada.
QrError peyStart(uint32_t cents);
// Devuelve true una sola vez cuando termina la solicitud vigente.
bool peyPoll(QrError& error);
void peyCancel();

bool qrBuild(const char* payload);
uint8_t qrSize();  // incluye el margen blanco
bool qrModule(uint8_t row, uint8_t column);

const char* qrErrorText(QrError error);
