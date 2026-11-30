// Coordina cada operacion de cobro: la pide al gateway (o la simula en modo
// demo), actualiza los registros y avisa lo que ocurrio.
#pragma once

#include <Arduino.h>

#include "payments.h"
#include "storage.h"

enum class EventType : uint8_t {
  NONE,
  CREATED,       // cobro nuevo guardado como pendiente
  PAID,          // Pey confirmo un pago
  NOT_PAID,      // consulta correcta: sin pago
  SYNCED,        // conciliacion terminada
  FAILED         // la operacion no se completo
};

struct Outcome {
  EventType type;
  QrError error;
  Op op;
  uint32_t recordId;
  uint32_t cents;    // monto pagado
  bool saved;        // quedo escrito en la microSD
  bool processing;   // Pey aun procesa el pago
  uint16_t settled;  // conciliacion: pendientes que ya estaban pagados
  uint16_t added;    // conciliacion: pagos que no estaban registrados
  uint32_t todayCount;  // segun Pey
  uint32_t todayCents;
};

// Texto de respuesta de una consulta o de una conciliacion.
struct Payment {
  char kind;  // solo conciliacion: Q, P o L
  char payableId[PEY_ID_SIZE];
  char txId[TX_ID_SIZE];
  uint32_t cents;
  uint32_t paidAt;
};
// Recorre las lineas de pagos; position inicia en nullptr.
bool nextPayment(const char* text, const char*& position, bool withKind,
                 Payment& payment);

// Devuelven NONE si la operacion empezo.
// phone solo se usa en los cobros por telefono.
QrError chargeCreate(PayType type, uint32_t cents, const char* phone,
                     const Settings& settings);
QrError chargeCheck(uint32_t recordId, const Settings& settings);
QrError chargeSync(const Settings& settings);
// Registra un pago avisado por el servidor. Devuelve true si se puede confirmar
// el aviso; outcome queda en PAID cuando hay algo que celebrar.
bool chargeNotice(const ServerNotice& notice, bool demo, Outcome& outcome);
void chargesCancel();
bool chargesBusy();
// Llamar en cada vuelta; true cuando hay algo que contar.
bool chargesPoll(Outcome& outcome);
