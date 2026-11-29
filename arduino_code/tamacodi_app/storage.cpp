#include "storage.h"

#include <Preferences.h>
#include <SD.h>
#include <time.h>

#include "config.h"

namespace {

constexpr char DIR_PATH[] = "/tamacodi";
constexpr char REAL_PATH[] = "/tamacodi/cobros.csv";
constexpr char DEMO_PATH[] = "/tamacodi/demo.csv";
constexpr char CLIENTS_PATH[] = "/tamacodi/clientes.csv";
constexpr char DEMO_CLIENTS_PATH[] = "/tamacodi/demo_clientes.csv";
constexpr size_t MAX_RECORDS = 1500;
constexpr size_t MAX_CLIENTS = 60;
constexpr size_t MAX_UNSAVED = 20;

SPIClass* bus = nullptr;
Record* records = nullptr;
size_t recordsUsed = 0;
Contact clients[MAX_CLIENTS];
size_t clientsUsed = 0;
bool ready = false;
bool demoMode = false;
uint32_t nextId = 1;
uint32_t sessionFirstId = 1;  // sin hora, "hoy" son los cobros de esta sesion

const char* recordsPath() { return demoMode ? DEMO_PATH : REAL_PATH; }

const char* clientsPath() {
  return demoMode ? DEMO_CLIENTS_PATH : CLIENTS_PATH;
}

void push(const Record& record) {
  if (recordsUsed == MAX_RECORDS) {
    // El archivo conserva todo; en memoria se descarta el mas antiguo.
    memmove(records, records + 1, (MAX_RECORDS - 1) * sizeof(Record));
    --recordsUsed;
  }
  records[recordsUsed++] = record;
}

Record* findById(uint32_t id) {
  for (size_t i = recordsUsed; i > 0; --i) {
    if (records[i - 1].id == id) return &records[i - 1];
  }
  return nullptr;
}

// Linea: id,fecha,tipo,centavos,estado,contacto
bool parseRecord(const String& line, Record& record) {
  unsigned long id = 0, epoch = 0, cents = 0;
  char type[8] = "";
  char status[12] = "";
  char contact[24] = "";
  const int fields =
      sscanf(line.c_str(), "%lu,%lu,%7[^,],%lu,%11[^,\r],%23[^\r\n]", &id,
             &epoch, type, &cents, status, contact);
  if (fields < 5 || id == 0 || cents > MAX_AMOUNT_CENTS) return false;
  record = {};
  record.id = id;
  record.epoch = epoch;
  record.cents = cents;
  record.type = strcmp(type, "TEL") == 0 ? PayType::PHONE : PayType::QR;
  record.status = strcmp(status, "PAGADO") == 0      ? PayStatus::PAID
                  : strcmp(status, "PENDIENTE") == 0 ? PayStatus::PENDING
                                                     : PayStatus::CANCELED;
  record.saved = true;
  strlcpy(record.contact, contact, sizeof(record.contact));
  return true;
}

bool appendLine(const Record& record) {
  if (!ready) return false;
  File file = SD.open(recordsPath(), FILE_APPEND);
  if (!file) {
    ready = false;
    return false;
  }
  const size_t written = file.printf(
      "%lu,%lu,%s,%lu,%s,%s\n", static_cast<unsigned long>(record.id),
      static_cast<unsigned long>(record.epoch), payTypeName(record.type),
      static_cast<unsigned long>(record.cents), payStatusName(record.status),
      record.contact);
  file.close();
  if (written == 0) ready = false;
  return written > 0;
}

void loadRecords() {
  recordsUsed = 0;
  nextId = 1;
  sessionFirstId = 1;
  if (!ready) return;
  File file = SD.open(recordsPath(), FILE_READ);
  if (!file) return;
  while (file.available()) {
    const String line = file.readStringUntil('\n');
    Record record;
    if (!parseRecord(line, record)) continue;
    // Una linea posterior con el mismo id actualiza el estado.
    Record* existing = findById(record.id);
    if (existing) {
      *existing = record;
    } else {
      push(record);
    }
    if (record.id >= nextId) nextId = record.id + 1;
  }
  file.close();
  sessionFirstId = nextId;
}

void loadClients() {
  clientsUsed = 0;
  if (!ready) return;
  File file = SD.open(clientsPath(), FILE_READ);
  if (!file) {
    file = SD.open(clientsPath(), FILE_WRITE);
    if (file) {
      file.println("nombre,telefono");
      file.close();
    }
    return;
  }
  while (file.available() && clientsUsed < MAX_CLIENTS) {
    const String line = file.readStringUntil('\n');
    char name[20] = "";
    char phone[11] = "";
    if (sscanf(line.c_str(), "%19[^,],%10[0-9]", name, phone) != 2) continue;
    if (strlen(phone) != PHONE_DIGITS) continue;
    strlcpy(clients[clientsUsed].name, name, sizeof(clients[0].name));
    strlcpy(clients[clientsUsed].phone, phone, sizeof(clients[0].phone));
    ++clientsUsed;
  }
  file.close();
}

int32_t localDay(uint32_t epoch) {
  return (static_cast<int64_t>(epoch) + TIME_OFFSET_SECONDS) / 86400;
}

}  // namespace

const char* payStatusName(PayStatus status) {
  switch (status) {
    case PayStatus::PAID:
      return "PAGADO";
    case PayStatus::PENDING:
      return "PENDIENTE";
    default:
      return "CANCELADO";
  }
}

const char* payTypeName(PayType type) {
  return type == PayType::PHONE ? "TEL" : "QR";
}

bool storageBegin(SPIClass& spi, bool demo) {
  bus = &spi;
  demoMode = demo;
  records = static_cast<Record*>(ps_malloc(MAX_RECORDS * sizeof(Record)));
  if (!records) {
    records = static_cast<Record*>(malloc(MAX_RECORDS * sizeof(Record)));
  }
  if (!records) return false;
  return storageMount();
}

bool storageMount() {
  if (!bus || !records) return false;

  // Los cobros que no se pudieron escribir se conservan para guardarlos.
  Record pending[MAX_UNSAVED];
  size_t pendingCount = 0;
  for (size_t i = 0; i < recordsUsed && pendingCount < MAX_UNSAVED; ++i) {
    if (!records[i].saved) pending[pendingCount++] = records[i];
  }

  SD.end();
  ready = SD.begin(SD_CS_PIN, *bus, SD_FREQUENCY);
  if (ready && !SD.exists(DIR_PATH) && !SD.mkdir(DIR_PATH)) ready = false;
  // Sin tarjeta se conserva lo que haya en memoria.
  if (!ready) return false;

  loadRecords();
  loadClients();
  for (size_t i = 0; i < pendingCount; ++i) {
    pending[i].id = nextId++;
    pending[i].saved = appendLine(pending[i]);
    push(pending[i]);
  }
  return ready;
}

bool storageReady() { return ready; }

uint32_t storageSizeMb() {
  return ready ? static_cast<uint32_t>(SD.cardSize() >> 20) : 0;
}

void storageSetDemo(bool demo) {
  demoMode = demo;
  loadRecords();
  loadClients();
}

bool storageClearDemo() {
  if (!ready) return false;
  if (SD.exists(DEMO_PATH) && !SD.remove(DEMO_PATH)) return false;
  if (SD.exists(DEMO_CLIENTS_PATH) && !SD.remove(DEMO_CLIENTS_PATH)) {
    return false;
  }
  if (demoMode) {
    loadRecords();
    loadClients();
  }
  return true;
}

size_t recordCount() { return recordsUsed; }

const Record& recordNewest(size_t index) {
  return records[recordsUsed - 1 - index];
}

const Record* recordById(uint32_t id) { return findById(id); }

bool recordAdd(Record& record) {
  if (!records) return false;
  if (!ready) storageMount();
  const time_t now = time(nullptr);
  record.epoch = now > 1700000000 ? static_cast<uint32_t>(now) : 0;
  record.id = nextId++;
  // Sin comas ni saltos de linea para no romper el CSV.
  for (char* c = record.contact; *c; ++c) {
    if (*c == ',' || *c == '\n' || *c == '\r') *c = ' ';
  }
  record.saved = appendLine(record);
  push(record);
  return record.saved;
}

bool recordSetStatus(uint32_t id, PayStatus status) {
  Record* record = findById(id);
  if (!record) return false;
  Record updated = *record;
  updated.status = status;
  if (!appendLine(updated)) return false;
  updated.saved = true;
  *record = updated;
  return true;
}

Summary recordSummary() {
  Summary summary = {};
  const time_t now = time(nullptr);
  const bool dated = now > 1700000000;
  const int32_t today = dated ? localDay(now) : 0;

  for (size_t i = 0; i < recordsUsed; ++i) {
    const Record& record = records[i];
    if (record.status == PayStatus::PENDING) {
      ++summary.pendingCount;
      summary.pendingCents += record.cents;
    }
    if (record.status != PayStatus::PAID) continue;

    ++summary.paidCount;
    summary.paidCents += record.cents;
    summary.xp += 20 + min<uint32_t>(record.cents / 1000, 100);
    if (record.type == PayType::PHONE) {
      ++summary.phonePaid;
    } else {
      ++summary.qrPaid;
    }

    int32_t age = -1;
    if (dated && record.epoch) {
      age = today - localDay(record.epoch);
    } else if (record.id >= sessionFirstId) {
      age = 0;
    }
    if (age >= 0 && age < 7) summary.dayCents[age] += record.cents;
    if (age == 0) {
      ++summary.todayCount;
      summary.todayCents += record.cents;
    }
  }
  return summary;
}

size_t clientCount() { return clientsUsed; }

const Contact& clientAt(size_t index) { return clients[index]; }

bool clientAdd(const char* phone) {
  if (!ready || clientsUsed >= MAX_CLIENTS || strlen(phone) != PHONE_DIGITS) {
    return false;
  }
  for (size_t i = 0; i < clientsUsed; ++i) {
    if (strcmp(clients[i].phone, phone) == 0) return false;
  }
  Contact client = {};
  snprintf(client.name, sizeof(client.name), "Cliente %u",
           static_cast<unsigned>(clientsUsed + 1));
  strlcpy(client.phone, phone, sizeof(client.phone));

  File file = SD.open(clientsPath(), FILE_APPEND);
  if (!file) {
    ready = false;
    return false;
  }
  // Salto inicial por si el archivo se edito sin salto de linea final; las
  // lineas vacias se ignoran al leer.
  const bool ok = file.printf("\n%s,%s", client.name, client.phone) > 0;
  file.close();
  if (ok) clients[clientsUsed++] = client;
  return ok;
}

void settingsLoad(Settings& settings, bool tokenConfigured) {
  Preferences preferences;
  preferences.begin("tamacodi", false);
  settings.demo = preferences.getBool("demo", !tokenConfigured);
  settings.goalCents = preferences.getUInt("goal", DEFAULT_GOAL_CENTS);
  preferences.end();
}

void settingsSave(const Settings& settings) {
  Preferences preferences;
  preferences.begin("tamacodi", false);
  preferences.putBool("demo", settings.demo);
  preferences.putUInt("goal", settings.goalCents);
  preferences.end();
}
