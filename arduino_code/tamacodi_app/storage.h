// Cobros y clientes en la microSD; ajustes en la memoria interna (NVS).
#pragma once

#include <Arduino.h>
#include <SPI.h>

enum class PayType : uint8_t { QR, PHONE };
enum class PayStatus : uint8_t { PAID, PENDING, CANCELED };

struct Record {
  uint32_t id;
  uint32_t epoch;  // 0 si no habia hora de internet
  uint32_t cents;
  PayType type;
  PayStatus status;
  bool saved;
  char contact[24];
};

struct Contact {
  char name[20];
  char phone[11];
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
  uint32_t xp;
};

struct Settings {
  bool demo;
  uint32_t goalCents;
};

// Los cobros y clientes de demostracion usan archivos aparte y no se mezclan
// con los reales.
bool storageBegin(SPIClass& spi, bool demo);
bool storageMount();
bool storageReady();
uint32_t storageSizeMb();
void storageSetDemo(bool demo);
bool storageClearDemo();

size_t recordCount();
const Record& recordNewest(size_t index);  // 0 = el mas reciente
const Record* recordById(uint32_t id);
// Completa id y hora. Devuelve false si solo quedo en memoria.
bool recordAdd(Record& record);
bool recordSetStatus(uint32_t id, PayStatus status);
Summary recordSummary();

size_t clientCount();
const Contact& clientAt(size_t index);
bool clientAdd(const char* phone);

void settingsLoad(Settings& settings, bool tokenConfigured);
void settingsSave(const Settings& settings);

const char* payStatusName(PayStatus status);
const char* payTypeName(PayType type);
