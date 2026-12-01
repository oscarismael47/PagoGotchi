// Solicitudes al servidor por LoRa, avisos de pago, hora y matriz del QR.
// PagoGotchi no usa Wi-Fi ni conoce el token de Pey.
#pragma once

#include <Arduino.h>

#include "protocol.h"

enum class LinkStatus : uint8_t {
  STARTING,   // la radio esta iniciando
  NO_KEY,     // falta server_secrets.h
  STUCK,      // la radio no inicia (normalmente, licencia de Heltec)
  SEARCHING,  // sin respuesta reciente del servidor
  ONLINE,     // servidor disponible y cuenta activa
  NO_ACCOUNT  // servidor disponible, pero sin cuenta para cobrar
};

enum class QrError : uint8_t {
  NONE,
  NO_RADIO,
  NO_KEY,
  NO_REPLY,
  BUSY,
  CONNECTION,
  HTTP,
  BAD_RESPONSE,
  TOO_LARGE,
  REJECTED,
  NO_ACCOUNT,
  UNKNOWN_RESULT,
  ACCOUNT_LOCKED
};

// Aviso del servidor que espera a que la aplicacion lo atienda.
struct ServerNotice {
  bool account;  // cambio la cuenta; si no, es un pago
  char status[13];
  char peyId[PEY_ID_SIZE];
  char txId[TX_ID_SIZE];
  uint32_t cents;
  uint32_t paidAt;
};

void netBegin();
void netUpdate();  // llamar en cada vuelta de loop()
void netPing();
LinkStatus netState();
bool netSimulated();  // el servidor usa Pey simulado
int16_t netRssi();
int8_t netSnr();
int32_t netSecondsSinceReply();  // -1 si nunca respondio

bool netNotice(ServerNotice& notice);  // true mientras haya uno sin atender
// confirm = false deja que el servidor lo repita mas tarde.
void netNoticeDone(bool confirm);

// Envia una solicitud sin bloquear (una a la vez; reemplaza la anterior).
QrError payStart(const PayParams& params);
// Devuelve true una sola vez al terminar. text es la respuesta descrita en
// protocol.h y es valido hasta la siguiente solicitud.
bool payPoll(QrError& error, const char*& text);
void payCancel();
bool payBusy();
int payHttpStatus();  // del ultimo error HTTP
const char* qrProgress();

bool qrBuild(const char* payload);
uint8_t qrSize();  // incluye el margen blanco
bool qrModule(uint8_t row, uint8_t column);

const char* qrErrorText(QrError error);
