#include "storage.h"

#include <Preferences.h>
#include <SD.h>
#include <time.h>

#include "clips.h"
#include "config.h"

namespace {

// Carpeta con el nombre anterior del proyecto; se renombra al montar la tarjeta.
constexpr char OLD_DIR_PATH[] = "/tamakodi";
constexpr char DIR_PATH[] = "/pagogotchi";
constexpr char REAL_PATH[] = "/pagogotchi/cobros.csv";
constexpr char DEMO_PATH[] = "/pagogotchi/demo.csv";
constexpr size_t MAX_RECORDS = 1500;
constexpr size_t MAX_UNSAVED = 20;
constexpr uint8_t CSV_FIELDS = 9;
constexpr uint32_t SAME_PAYMENT_SECONDS = 86400;
constexpr int32_t GOAL_HISTORY_WEEKS = 104;

SPIClass* bus = nullptr;
Record* records = nullptr;
size_t recordsUsed = 0;
bool ready = false;
bool demoMode = false;
uint32_t nextId = 1;
uint32_t sessionFirstId = 1;  // sin hora, "hoy" son los cobros de esta sesion

const char* recordsPath() { return demoMode ? DEMO_PATH : REAL_PATH; }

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

// Sin comas ni saltos de linea para no romper el CSV.
void sanitize(char* text) {
  for (char* c = text; *c; ++c) {
    if (*c == ',' || *c == '\n' || *c == '\r') *c = ' ';
  }
}

// Linea: id,fecha,tipo,centavos,estado,contacto,idPey,idPago,vence
// Las lineas anteriores tienen solo los primeros seis campos.
bool parseRecord(String line, Record& record) {
  line.trim();
  String fields[CSV_FIELDS];
  uint8_t count = 0;
  int start = 0;
  while (count < CSV_FIELDS) {
    const int end = line.indexOf(',', start);
    fields[count++] =
        end < 0 ? line.substring(start) : line.substring(start, end);
    if (end < 0) break;
    start = end + 1;
  }
  if (count < 5) return false;
  record = {};
  record.id = strtoul(fields[0].c_str(), nullptr, 10);
  record.epoch = strtoul(fields[1].c_str(), nullptr, 10);
  record.cents = strtoul(fields[3].c_str(), nullptr, 10);
  if (record.id == 0 || record.cents > MAX_AMOUNT_CENTS) return false;
  record.type = fields[2] == "TEL"      ? PayType::PHONE
                : fields[2] == "ENLACE" ? PayType::LINK
                                        : PayType::QR;
  record.status = fields[4] == "PAGADO"      ? PayStatus::PAID
                  : fields[4] == "PENDIENTE" ? PayStatus::PENDING
                  : fields[4] == "VENCIDO"   ? PayStatus::EXPIRED
                                             : PayStatus::CANCELED;
  record.saved = true;
  strlcpy(record.contact, fields[5].c_str(), sizeof(record.contact));
  strlcpy(record.peyId, fields[6].c_str(), sizeof(record.peyId));
  strlcpy(record.txId, fields[7].c_str(), sizeof(record.txId));
  record.expires = strtoul(fields[8].c_str(), nullptr, 10);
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
      "%lu,%lu,%s,%lu,%s,%s,%s,%s,%lu\n",
      static_cast<unsigned long>(record.id),
      static_cast<unsigned long>(record.epoch), payTypeName(record.type),
      static_cast<unsigned long>(record.cents), payStatusName(record.status),
      record.contact, record.peyId, record.txId,
      static_cast<unsigned long>(record.expires));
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
    // Una linea posterior con el mismo id actualiza el cobro.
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

int32_t localDay(uint32_t epoch) {
  return (static_cast<int64_t>(epoch) + TIME_OFFSET_SECONDS) / 86400;
}

// Semanas de lunes a domingo; el dia 0 de Unix fue jueves.
int32_t localWeek(uint32_t epoch) { return (localDay(epoch) + 3) / 7; }

// Meta que sigue a una semana con "done" cobros cuya meta era "goal".
uint16_t nextWeeklyGoal(uint16_t goal, uint16_t done) {
  if (!done) return goal;  // una semana sin cobros no la cambia
  const uint32_t step = max<uint32_t>(1, goal / 5);
  if (done >= goal) {
    // Un poco mas que lo logrado, sin pasar del doble de la meta anterior.
    uint32_t next = max<uint32_t>(done + 1UL, goal + step);
    next = min<uint32_t>(next, goal * 2UL);
    return min<uint32_t>(next, MAX_WEEKLY_GOAL);
  }
  if (done < goal / 2) {
    // Quedo muy lejos: baja un poco para que vuelva a ser alcanzable.
    return max<uint32_t>(goal - step, FIRST_WEEKLY_GOAL);
  }
  return goal;
}

}  // namespace

uint32_t nowEpoch() {
  const time_t now = time(nullptr);
  return now > 1700000000 ? static_cast<uint32_t>(now) : 0;
}

int32_t weekNow() {
  const uint32_t now = nowEpoch();
  return now ? localWeek(now) : -1;
}

const char* payStatusName(PayStatus status) {
  switch (status) {
    case PayStatus::PAID:
      return "PAGADO";
    case PayStatus::PENDING:
      return "PENDIENTE";
    case PayStatus::EXPIRED:
      return "VENCIDO";
    default:
      return "CANCELADO";
  }
}

const char* payTypeName(PayType type) {
  switch (type) {
    case PayType::PHONE:
      return "TEL";
    case PayType::LINK:
      return "ENLACE";
    default:
      return "QR";
  }
}

bool storageBegin(SPIClass& spi, bool demo) {
  bus = &spi;
  demoMode = demo;
  records = static_cast<Record*>(ps_malloc(MAX_RECORDS * sizeof(Record)));
  if (!records) return false;
  return storageMount();
}

bool storageMount() {
  if (!bus || !records) return false;

  // Los cobros que no se pudieron escribir se conservan para guardarlos.
  static Record pending[MAX_UNSAVED];
  size_t pendingCount = 0;
  for (size_t i = 0; i < recordsUsed && pendingCount < MAX_UNSAVED; ++i) {
    if (!records[i].saved) pending[pendingCount++] = records[i];
  }

  clipsClose();  // un archivo abierto deja de valer al volver a montar
  SD.end();
  ready = SD.begin(SD_CS_PIN, *bus, SD_FREQUENCY);
  // Si no se puede renombrar, se avisa del fallo en vez de empezar sin historial.
  if (ready && !SD.exists(DIR_PATH)) {
    ready = SD.exists(OLD_DIR_PATH) ? SD.rename(OLD_DIR_PATH, DIR_PATH)
                                    : SD.mkdir(DIR_PATH);
  }
  // Sin tarjeta se conserva lo que haya en memoria.
  if (!ready) return false;

  loadRecords();
  for (size_t i = 0; i < pendingCount; ++i) {
    Record* existing = findById(pending[i].id);
    // Si ya existia en la tarjeta, es una actualizacion; si no, es nuevo.
    if (!existing || strcmp(existing->peyId, pending[i].peyId) != 0) {
      pending[i].id = nextId++;
      existing = nullptr;
    }
    pending[i].saved = appendLine(pending[i]);
    if (existing) {
      *existing = pending[i];
    } else {
      push(pending[i]);
    }
  }
  return ready;
}

bool storageReady() { return ready; }

uint32_t storageSizeMb() {
  return ready ? static_cast<uint32_t>(SD.cardSize() >> 20) : 0;
}

void storageSetDemo(bool demo) {
  demoMode = demo;
  recordsUsed = 0;  // no mezclar los cobros de un modo con el otro
  loadRecords();
}

bool storageClearDemo() {
  if (!ready) return false;
  if (SD.exists(DEMO_PATH) && !SD.remove(DEMO_PATH)) return false;
  if (demoMode) loadRecords();
  return true;
}

size_t recordCount() { return recordsUsed; }

const Record& recordNewest(size_t index) {
  return records[recordsUsed - 1 - index];
}

const Record* recordById(uint32_t id) { return findById(id); }

const Record* recordByTx(const char* txId) {
  if (!txId[0]) return nullptr;
  for (size_t i = recordsUsed; i > 0; --i) {
    if (strcmp(records[i - 1].txId, txId) == 0) return &records[i - 1];
  }
  return nullptr;
}

const Record* recordByPeyId(const char* peyId) {
  if (!peyId[0]) return nullptr;
  for (size_t i = recordsUsed; i > 0; --i) {
    if (strcmp(records[i - 1].peyId, peyId) == 0) return &records[i - 1];
  }
  return nullptr;
}

const Record* recordUnlinked(uint32_t cents, uint32_t epoch) {
  for (size_t i = recordsUsed; i > 0; --i) {
    const Record& record = records[i - 1];
    if (record.status != PayStatus::PAID || record.peyId[0] ||
        record.txId[0] || record.cents != cents || !record.epoch) {
      continue;
    }
    const uint32_t apart = record.epoch > epoch ? record.epoch - epoch
                                                : epoch - record.epoch;
    if (apart < SAME_PAYMENT_SECONDS) return &record;
  }
  return nullptr;
}

uint32_t recordNextId() { return nextId; }

bool recordAdd(Record& record) {
  if (!records) return false;
  if (!ready) storageMount();
  if (!record.epoch) record.epoch = nowEpoch();
  record.id = nextId++;
  sanitize(record.contact);
  sanitize(record.peyId);
  sanitize(record.txId);
  record.saved = appendLine(record);
  push(record);
  return record.saved;
}

bool recordUpdate(const Record& changed) {
  if (!findById(changed.id)) return false;
  Record updated = changed;
  sanitize(updated.txId);
  if (!ready) storageMount();
  updated.saved = appendLine(updated);
  // Aunque la tarjeta falle, el estado nuevo queda en memoria.
  Record* record = findById(updated.id);
  if (record) {
    *record = updated;
  } else {
    push(updated);
  }
  return updated.saved;
}

bool recordSetStatus(uint32_t id, PayStatus status) {
  const Record* record = findById(id);
  if (!record) return false;
  Record updated = *record;
  updated.status = status;
  return recordUpdate(updated);
}

Summary recordSummary() {
  Summary summary = {};
  const uint32_t now = nowEpoch();
  const int32_t today = now ? localDay(now) : 0;

  // Sin hora, se toma como semana actual la del ultimo pago registrado.
  int32_t week = now ? localWeek(now) : 0;
  for (size_t i = 0; !now && i < recordsUsed; ++i) {
    if (records[i].status == PayStatus::PAID && records[i].epoch) {
      week = max(week, localWeek(records[i].epoch));
    }
  }
  static uint16_t perWeek[GOAL_HISTORY_WEEKS + 1];  // indice: semanas atras
  memset(perWeek, 0, sizeof(perWeek));

  for (size_t i = 0; i < recordsUsed; ++i) {
    const Record& record = records[i];
    if (record.status == PayStatus::PENDING) {
      ++summary.pendingCount;
      summary.pendingCents += record.cents;
    }
    if (record.status != PayStatus::PAID) continue;

    ++summary.paidCount;
    summary.paidCents += record.cents;
    if (record.type == PayType::PHONE) {
      ++summary.phonePaid;
    } else if (record.type == PayType::LINK) {
      ++summary.linkPaid;
    } else {
      ++summary.qrPaid;
    }

    const int32_t weeksAgo =
        record.epoch ? week - localWeek(record.epoch) : -1;
    const bool thisSession = record.id >= sessionFirstId;
    if (now && record.epoch ? weeksAgo == 0 : thisSession) {
      ++summary.weekCount;
    }
    if (weeksAgo >= 1 && weeksAgo <= GOAL_HISTORY_WEEKS) ++perWeek[weeksAgo];

    int32_t age = -1;
    if (now && record.epoch) {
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

  uint16_t goal = FIRST_WEEKLY_GOAL;
  uint16_t previous = goal;
  for (int32_t ago = GOAL_HISTORY_WEEKS; ago >= 1; --ago) {
    previous = goal;
    goal = nextWeeklyGoal(goal, perWeek[ago]);
  }
  summary.weekGoal = goal;
  summary.goalRaised = goal > previous;
  return summary;
}

// El espacio de ajustes conserva el nombre anterior para no perderlos.
void settingsLoad(Settings& settings) {
  Preferences preferences;
  preferences.begin("tamacodi", false);
  settings.demo = preferences.getBool("demo", false);
  settings.validMinutes = preferences.getUChar("vig", DEFAULT_VALID_MINUTES);
  settings.volume =
      min(preferences.getUChar("vol", DEFAULT_VOLUME), AUDIO_MAX_LEVEL);
  settings.brightness = constrain(
      preferences.getUChar("bri", DEFAULT_BRIGHTNESS), 1, BRIGHTNESS_LEVELS);
  preferences.end();
}

void settingsSave(const Settings& settings) {
  Preferences preferences;
  preferences.begin("tamacodi", false);
  preferences.putBool("demo", settings.demo);
  preferences.putUChar("vig", settings.validMinutes);
  preferences.putUChar("vol", settings.volume);
  preferences.putUChar("bri", settings.brightness);
  preferences.end();
}
