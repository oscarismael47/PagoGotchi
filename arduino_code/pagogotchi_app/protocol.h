// Protocolo PagoGotchi 3: mensajes cifrados entre PagoGotchi y el servidor.
// Referencia: servidor_pagogotchi/PROTOCOLO.md y protocolo.py.
#pragma once

#include <Arduino.h>

constexpr size_t MESSAGE_DATA = 195;  // 200 menos tipo y referencia
// El resultado (hora de 4 bytes + texto) llega en partes.
constexpr size_t RESULT_MAX = 1604;

constexpr size_t PHONE_SIZE = 11;
constexpr size_t CONCEPT_SIZE = 41;  // Pey admite 40 caracteres
constexpr size_t PEY_ID_SIZE = 48;
constexpr size_t TX_ID_SIZE = 32;

enum class Msg : uint8_t {
  PING = 1,
  PONG,        // hora(4) estado(1)
  REQUEST,     // operacion y parametros (PayParams)
  WORKING,     // el servidor esta consultando a Pey
  PART,        // parte(1) total(1) datos
  GET_PART,    // parte(1)
  FAIL,        // causa(1) http(2)
  NOTICE,      // pago o cambio de la cuenta, sin que se pida
  NOTICE_ACK
};

// Operaciones y texto de respuesta (lineas separadas por '\n').
enum class Op : uint8_t {
  CREATE_QR = 1,   // "id\nqrString"
  CREATE_PUSH,     // "transactionId\ncodiId"
  CREATE_LINK,     // "id\nurl"
  QR_STATUS,       // "estado\n" y una linea "tx,centavos,fecha" por pago
  PUSH_STATUS,     // igual que QR_STATUS
  LINK_STATUS,     // igual que QR_STATUS
  SYNC,  // "cobrosHoy,centavosHoy\n" y lineas "tipo,idCobro,tx,centavos,fecha"
  REGISTER_ACCOUNT,  // aun no se usa desde el equipo
  ACCOUNT_STATUS     // "estado\ndigitos\nmotivo"
};

inline bool isCreation(Op op) {
  return op == Op::CREATE_QR || op == Op::CREATE_PUSH || op == Op::CREATE_LINK;
}

enum class Fail : uint8_t {
  BUSY = 4,
  CONNECTION,
  HTTP,
  BAD_RESPONSE,
  TOO_LARGE,
  BAD_REQUEST,
  NO_ACCOUNT,
  UNKNOWN_RESULT,
  ACCOUNT_LOCKED
};

constexpr uint8_t PONG_READY = 0x01;      // el equipo tiene cuenta activa
constexpr uint8_t PONG_SIMULATED = 0x02;  // Pey simulado: cobros no reales
constexpr uint8_t NOTICE_PAYMENT = 1;
constexpr uint8_t NOTICE_ACCOUNT = 2;

struct PayParams {
  Op op;
  bool test;        // respuesta ficticia del servidor, sin Pey
  uint32_t cents;   // 0 en un QR = monto libre
  uint32_t expiry;  // segundos de vigencia; 0 = sin vencimiento
  uint32_t numRef;  // 1 a 7 digitos
  char phone[PHONE_SIZE];
  char label[CONCEPT_SIZE];  // concepto del cobro
  char peyId[PEY_ID_SIZE];   // para consultar un cobro
};

struct Message {
  Msg type;
  uint32_t ref;
  uint8_t length;
  uint8_t data[MESSAGE_DATA];
  int16_t rssi;  // solo en mensajes recibidos
  int8_t snr;
};

// Carga la clave del equipo y comprueba el cifrado. Llamar antes de linkBegin.
void protocolBegin();
bool protocolReady();  // hay clave valida y el cifrado funciona
bool protocolSend(Msg type, uint32_t ref, const uint8_t* data = nullptr,
                  size_t length = 0);
bool protocolReceive(Message& message);  // solo mensajes autenticos y nuevos
size_t packRequest(const PayParams& params, uint8_t* out);
uint32_t get32(const uint8_t* in);
