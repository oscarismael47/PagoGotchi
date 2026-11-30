// Enlace LoRa firmado entre TamaCoDi y el gateway.
// Este archivo y lora_link.cpp deben ser IDENTICOS en tamacodi_app y en
// tamacodi_gateway.
//
// Trama: 'T' 'C' version tipo id(4) parte total datos(0-200) firma(8)
// La firma es HMAC-SHA256 recortado, con la clave TAMA_LINK_KEY. Autentica los
// mensajes; no cifra su contenido.
#pragma once

#include <Arduino.h>

constexpr size_t LINK_MAX_DATA = 200;
// La respuesta (hora de 4 bytes + texto) se divide en partes.
constexpr size_t RESULT_CHUNK = 192;
constexpr size_t RESULT_MAX = 1604;

constexpr size_t PHONE_SIZE = 11;
constexpr size_t CONCEPT_SIZE = 41;  // Pey admite 40 caracteres
constexpr size_t PEY_ID_SIZE = 48;

enum class Msg : uint8_t {
  PING = 1,   // TamaCoDi -> gateway
  PONG,       // datos: arranque(4) hora(4) estado(1)
  REQUEST,    // operacion y parametros (PayParams)
  WORKING,    // el gateway esta consultando a Pey
  PART,       // parte de la respuesta
  GET_PART,   // TamaCoDi pide una parte
  FAIL        // datos: causa(1) http(2) arranque(4)
};

// Operaciones y texto de respuesta (lineas separadas por '\n').
enum class Op : uint8_t {
  CREATE_QR = 1,  // "id\nqrString"
  CREATE_PUSH,    // "transactionId\ncodiId"
  CREATE_LINK,    // "id\nurl"
  QR_STATUS,      // "estado\n" y una linea "tx,centavos,fecha" por pago
  PUSH_STATUS,    // igual que QR_STATUS
  LINK_STATUS,    // igual que QR_STATUS
  SYNC  // "cobrosHoy,centavosHoy\n" y lineas "tipo,idCobro,tx,centavos,fecha"
};

inline bool isCreation(Op op) {
  return op == Op::CREATE_QR || op == Op::CREATE_PUSH || op == Op::CREATE_LINK;
}

enum class Fail : uint8_t {
  STALE = 1,  // el gateway se reinicio: repetir con el nuevo arranque
  NO_WIFI,
  NO_TOKEN,
  BUSY,
  CONNECTION,
  HTTP,
  BAD_RESPONSE,
  TOO_LARGE,
  BAD_REQUEST
};

// Respuestas simuladas en el gateway, sin llamar a Pey.
constexpr uint8_t REQUEST_TEST = 0x01;
constexpr uint8_t STATUS_WIFI = 0x01;
constexpr uint8_t STATUS_TOKEN = 0x02;

struct PayParams {
  uint32_t bootId;
  Op op;
  uint8_t flags;
  uint32_t cents;   // 0 en un QR = monto libre
  uint32_t expiry;  // segundos de vigencia; 0 = sin vencimiento
  uint32_t numRef;  // 1 a 7 digitos
  char phone[PHONE_SIZE];
  char label[CONCEPT_SIZE];  // concepto del cobro
  char peyId[PEY_ID_SIZE];  // para consultar un cobro
};

struct LinkMessage {
  Msg type;
  uint32_t id;
  uint8_t seq;
  uint8_t total;
  uint8_t length;
  uint8_t data[LINK_MAX_DATA];
  int16_t rssi;  // solo en mensajes recibidos
  int8_t snr;
};

enum class RadioState : uint8_t { STARTING, READY, NO_KEY };

// La radio corre en su propia tarea para responder a tiempo aunque el
// programa este dibujando o esperando a la red.
void linkBegin();
RadioState linkRadioState();
bool linkSend(const LinkMessage& message);
bool linkReceive(LinkMessage& message);  // solo mensajes con firma valida
uint32_t linkRandom();                   // nunca devuelve 0

void packParams(const PayParams& params, LinkMessage& message);
bool unpackParams(const LinkMessage& message, PayParams& params);

void put32(uint8_t* out, uint32_t value);
uint32_t get32(const uint8_t* in);
