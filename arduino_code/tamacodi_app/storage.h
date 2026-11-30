// Cobros en la microSD; ajustes en la memoria interna (NVS).
#pragma once

#include <Arduino.h>
#include <SPI.h>

#include "lora_link.h"

enum class PayType : uint8_t { QR, PHONE, LINK };
enum class PayStatus : uint8_t { PAID, PENDING, CANCELED, EXPIRED };

constexpr size_t TX_ID_SIZE = 32;

struct Record {
  uint32_t id;
  uint32_t epoch;  // creacion o, si Pey lo confirmo, fecha de pago; 0 sin hora
  uint32_t cents;  // 0 = monto libre aun sin pagar
  PayType type;
  PayStatus status;
  bool saved;
  char contact[24];         // telefono en los cobros por telefono
  char peyId[PEY_ID_SIZE];  // QR, solicitud o enlace en Pey
  char txId[TX_ID_SIZE];    // pago confirmado por Pey
  uint32_t expires;         // fecha de vencimiento; 0 = sin vencimiento
};

struct Summary {
  uint32_t paidCount;
  uint64_t paidCents;
  uint32_t todayCount;
  uint64_t todayCents;
  uint32_t pendingCount;
  uint64_t pendingCents;
  uint64_t dayCents[7];  // 0 = hoy, 6 = hace seis dias
  uint32_t qrPaid;
  uint32_t phonePaid;
  uint32_t linkPaid;
  uint32_t xp;
  uint16_t weekCount;  // cobros pagados en la semana (lunes a domingo)
  uint16_t weekGoal;   // meta de esta semana, segun las anteriores
  bool goalRaised;     // la semana pasada hizo subir la meta
};

struct Settings {
  bool demo;
  uint8_t validMinutes;  // vigencia de los cobros QR y por telefono
  uint8_t volume;        // 0 (silencio) a AUDIO_MAX_LEVEL
};

// Los cobros de demostracion usan un archivo aparte y no se mezclan con los
// reales.
bool storageBegin(SPIClass& spi, bool demo);
bool storageMount();
bool storageReady();
uint32_t storageSizeMb();
void storageSetDemo(bool demo);
bool storageClearDemo();

size_t recordCount();
const Record& recordNewest(size_t index);  // 0 = el mas reciente
const Record* recordById(uint32_t id);
const Record* recordByTx(const char* txId);
// Busca por el identificador del cobro en Pey.
const Record* recordByPeyId(const char* peyId);
// Cobro pagado sin identificadores con el mismo monto y fecha cercana.
const Record* recordUnlinked(uint32_t cents, uint32_t epoch);
uint32_t recordNextId();
// Completa id y, si falta, la hora. Devuelve false si solo quedo en memoria.
bool recordAdd(Record& record);
// Guarda los cambios de un cobro existente.
bool recordUpdate(const Record& record);
bool recordSetStatus(uint32_t id, PayStatus status);
Summary recordSummary();

void settingsLoad(Settings& settings);
void settingsSave(const Settings& settings);

const char* payStatusName(PayStatus status);
const char* payTypeName(PayType type);
uint32_t nowEpoch();  // 0 si no hay hora
int32_t weekNow();    // numero de semana local; -1 si no hay hora
