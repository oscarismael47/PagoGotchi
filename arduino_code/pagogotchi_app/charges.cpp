#include "charges.h"

#include "config.h"
#include "lora_link.h"

namespace {

constexpr uint32_t DEMO_DELAY_MS = 1800;
constexpr uint32_t DEMO_PAYS_AFTER_MS = 14000;
constexpr uint32_t MIN_PUSH_SECONDS = 360;

struct {
  bool active;
  bool demo;
  Op op;
  uint32_t recordId;  // consultas
  uint32_t startedAt;
  Record draft;  // cobro nuevo
} task = {};

// En demo, el ultimo cobro creado "se paga" despues de unos segundos.
uint32_t demoRecord = 0;
uint32_t demoCreatedAt = 0;

bool copyField(const char*& in, char* out, size_t size) {
  size_t length = 0;
  while (*in && *in != ',' && *in != '\n') {
    if (length + 1 >= size) return false;
    out[length++] = *in++;
  }
  out[length] = '\0';
  if (*in == ',') ++in;
  return true;
}

QrError start(const PayParams& params, bool demo) {
  task.active = true;
  task.demo = demo;
  task.op = params.op;
  task.startedAt = millis();
  if (demo) {
    payCancel();
    return QrError::NONE;
  }
  const QrError error = payStart(params);
  if (error != QrError::NONE) task.active = false;
  return error;
}

// Marca como pagado un cobro con los datos de Pey.
bool settle(uint32_t recordId, const Payment& payment) {
  const Record* record = recordById(recordId);
  if (!record) return false;
  Record updated = *record;
  updated.status = PayStatus::PAID;
  if (payment.cents) updated.cents = payment.cents;
  if (payment.paidAt) updated.epoch = payment.paidAt;
  strlcpy(updated.txId, payment.txId, sizeof(updated.txId));
  return recordUpdate(updated);
}

// Un pago adicional (por ejemplo, un QR pagado dos veces) es otro registro.
Record addPayment(PayType type, const char* contact, const char* peyId,
                  const Payment& payment) {
  Record record = {};
  record.type = type;
  record.status = PayStatus::PAID;
  record.cents = payment.cents;
  record.epoch = payment.paidAt;
  strlcpy(record.contact, contact, sizeof(record.contact));
  strlcpy(record.peyId, peyId, sizeof(record.peyId));
  strlcpy(record.txId, payment.txId, sizeof(record.txId));
  recordAdd(record);
  return record;
}

// ------------------------------------------------------------- Resultados

void created(const char* text, Outcome& outcome) {
  const char* separator = strchr(text, '\n');
  if (!separator || separator == text ||
      static_cast<size_t>(separator - text) >= PEY_ID_SIZE) {
    outcome.type = EventType::FAILED;
    outcome.error = QrError::BAD_RESPONSE;
    return;
  }
  Record& record = task.draft;
  memcpy(record.peyId, text, separator - text);
  record.peyId[separator - text] = '\0';
  // El cobro se guarda aunque el QR no se pueda dibujar: ya existe en Pey.
  outcome.saved = recordAdd(record);
  outcome.recordId = record.id;
  outcome.type = EventType::CREATED;
  if (task.op != Op::CREATE_PUSH && !qrBuild(separator + 1)) {
    outcome.type = EventType::FAILED;
    outcome.error = QrError::TOO_LARGE;
  }
}

void checked(const char* text, Outcome& outcome) {
  const Record* found = recordById(task.recordId);
  if (!found) {
    outcome.type = EventType::FAILED;
    outcome.error = QrError::BAD_RESPONSE;
    return;
  }
  const Record original = *found;
  outcome.processing = strncmp(text, "PROCESSING", 10) == 0;
  outcome.type = EventType::NOT_PAID;
  if (strncmp(text, "PAID", 4) != 0) return;

  const char* position = nullptr;
  Payment payment;
  bool first = original.status != PayStatus::PAID;
  while (nextPayment(text, position, false, payment)) {
    if (recordByTx(payment.txId)) continue;
    if (first) {
      first = false;
      outcome.type = EventType::PAID;
      outcome.cents = payment.cents ? payment.cents : original.cents;
      outcome.saved = settle(task.recordId, payment);
    } else {
      addPayment(original.type, original.contact, original.peyId, payment);
    }
  }
}

void synced(const char* text, Outcome& outcome) {
  unsigned long count = 0, cents = 0;
  if (sscanf(text, "%lu,%lu", &count, &cents) != 2) {
    outcome.type = EventType::FAILED;
    outcome.error = QrError::BAD_RESPONSE;
    return;
  }
  outcome.type = EventType::SYNCED;
  outcome.todayCount = count;
  outcome.todayCents = cents;

  const uint32_t now = nowEpoch();
  const char* position = nullptr;
  Payment payment;
  while (nextPayment(text, position, true, payment)) {
    if (recordByTx(payment.txId)) continue;  // ya registrado
    // El cobro puede estar identificado por su id o por el de la transaccion.
    const Record* record = recordByPeyId(payment.payableId);
    if (!record) record = recordByPeyId(payment.txId);
    if (record && record->status != PayStatus::PAID) {
      settle(record->id, payment);
      ++outcome.settled;
      continue;
    }
    if (record && !record->txId[0]) {  // marcado a mano antes
      settle(record->id, payment);
      continue;
    }
    if (!record) {
      const Record* manual = recordUnlinked(payment.cents, payment.paidAt);
      if (manual) {
        settle(manual->id, payment);
        continue;
      }
    }
    // Solo se agregan pagos recientes, los que cuentan en los reportes.
    if (now && payment.paidAt + SYNC_ADD_SECONDS >= now) {
      const PayType type = payment.kind == 'P'   ? PayType::PHONE
                           : payment.kind == 'L' ? PayType::LINK
                                                 : PayType::QR;
      addPayment(type, "", payment.payableId, payment);
      ++outcome.added;
    }
  }
}

// ------------------------------------------------------------------- Demo

String demoResult() {
  if (task.op == Op::SYNC) return "0,0";
  if (isCreation(task.op)) {
    const String id = "DEMO-" + String(recordNextId()) + "-" +
                      String(linkRandom() % 100000);
    return id + "\nPagoGotchi DEMO - NO ES UN COBRO REAL - " + id;
  }
  const Record* record = recordById(task.recordId);
  if (!record) return "PENDING\n";
  const bool recent = record->id == demoRecord &&
                      millis() - demoCreatedAt < DEMO_PAYS_AFTER_MS;
  if (recent) return "PENDING\n";
  const uint32_t cents = record->cents ? record->cents : 5000;
  return "PAID\nDEMOTX-" + String(record->id) + "-" +
         String(linkRandom() % 100000) + "," + String(cents) + "," +
         String(nowEpoch()) + "\n";
}

}  // namespace

bool nextPayment(const char* text, const char*& position, bool withKind,
                 Payment& payment) {
  // La primera linea es el estado o el resumen.
  if (!position) {
    position = strchr(text, '\n');
    if (!position) return false;
    ++position;
  }
  while (*position) {
    const char* in = position;
    const char* end = strchr(in, '\n');
    position = end ? end + 1 : in + strlen(in);
    payment = {};
    char kind[2] = "";
    if (withKind && (!copyField(in, kind, sizeof(kind)) ||
                     !copyField(in, payment.payableId,
                                sizeof(payment.payableId)))) {
      continue;
    }
    char cents[12] = "";
    char paidAt[12] = "";
    if (!copyField(in, payment.txId, sizeof(payment.txId)) ||
        !copyField(in, cents, sizeof(cents)) ||
        !copyField(in, paidAt, sizeof(paidAt)) || !payment.txId[0]) {
      continue;
    }
    payment.kind = kind[0];
    payment.cents = strtoul(cents, nullptr, 10);
    payment.paidAt = strtoul(paidAt, nullptr, 10);
    return true;
  }
  return false;
}

QrError chargeCreate(PayType type, uint32_t cents, const char* phone,
                     const Settings& settings) {
  PayParams params = {};
  params.op = type == PayType::PHONE  ? Op::CREATE_PUSH
              : type == PayType::LINK ? Op::CREATE_LINK
                                      : Op::CREATE_QR;
  params.cents = cents;
  if (type != PayType::LINK) params.expiry = settings.validMinutes * 60UL;
  if (type == PayType::PHONE) {
    params.expiry = max(params.expiry, MIN_PUSH_SECONDS);
    strlcpy(params.phone, phone, sizeof(params.phone));
  }
  // La referencia numerica coincide con el numero del registro.
  params.numRef = recordNextId() % 10000000UL;
  strlcpy(params.label, "Cobro PagoGotchi", sizeof(params.label));

  Record draft = {};
  draft.type = type;
  draft.status = PayStatus::PENDING;
  draft.cents = cents;
  if (type == PayType::PHONE) {
    strlcpy(draft.contact, phone, sizeof(draft.contact));
  }
  const uint32_t now = nowEpoch();
  if (now && params.expiry) draft.expires = now + params.expiry;

  const QrError error = start(params, settings.demo);
  if (error == QrError::NONE) task.draft = draft;
  return error;
}

QrError chargeCheck(uint32_t recordId, const Settings& settings) {
  const Record* record = recordById(recordId);
  if (!record || !record->peyId[0]) return QrError::REJECTED;
  PayParams params = {};
  params.op = record->type == PayType::PHONE  ? Op::PUSH_STATUS
              : record->type == PayType::LINK ? Op::LINK_STATUS
                                              : Op::QR_STATUS;
  strlcpy(params.peyId, record->peyId, sizeof(params.peyId));
  const QrError error = start(params, settings.demo);
  if (error == QrError::NONE) task.recordId = recordId;
  return error;
}

QrError chargeSync(const Settings& settings) {
  PayParams params = {};
  params.op = Op::SYNC;
  return start(params, settings.demo);
}

bool chargeNotice(const ServerNotice& notice, bool demo, Outcome& outcome) {
  outcome = {};
  if (strncmp(notice.peyId, "TEST", 4) == 0) return true;  // no se guarda
  if (demo) return false;  // es de los cobros reales: que llegue despues
  const Record* known = recordByTx(notice.txId);
  if (known) return known->saved;

  Payment payment = {};
  strlcpy(payment.txId, notice.txId, sizeof(payment.txId));
  strlcpy(payment.payableId, notice.peyId, sizeof(payment.payableId));
  payment.cents = notice.cents;
  payment.paidAt = notice.paidAt;
  const Record* record = recordByPeyId(notice.peyId);
  if (record && record->status == PayStatus::PAID && !record->txId[0]) {
    return settle(record->id, payment);  // ya se habia marcado a mano
  }
  outcome.type = EventType::PAID;
  outcome.cents = notice.cents;
  if (record && record->status != PayStatus::PAID) {
    outcome.recordId = record->id;
    outcome.saved = settle(record->id, payment);
  } else {
    // Otro pago del mismo QR, o un cobro cuya respuesta no llego.
    const Record added =
        addPayment(record ? record->type : PayType::QR,
                   record ? record->contact : "", notice.peyId, payment);
    outcome.recordId = added.id;
    outcome.saved = added.saved;
  }
  return outcome.saved;
}

void chargesCancel() {
  task.active = false;
  payCancel();
}

bool chargesBusy() { return task.active; }

bool chargesPoll(Outcome& outcome) {
  if (!task.active) return false;
  QrError error = QrError::NONE;
  const char* text = "";
  static String demo;
  if (task.demo) {
    if (millis() - task.startedAt < DEMO_DELAY_MS) return false;
    demo = demoResult();
    text = demo.c_str();
  } else if (!payPoll(error, text)) {
    return false;
  }
  task.active = false;
  outcome = {};
  outcome.op = task.op;
  outcome.saved = true;
  outcome.recordId = isCreation(task.op) ? 0 : task.recordId;
  if (error != QrError::NONE) {
    outcome.type = EventType::FAILED;
    outcome.error = error;
  } else if (isCreation(task.op)) {
    created(text, outcome);
    if (task.demo) {
      demoRecord = outcome.recordId;
      demoCreatedAt = millis();
    }
  } else if (task.op == Op::SYNC) {
    synced(text, outcome);
  } else {
    checked(text, outcome);
  }
  return true;
}
