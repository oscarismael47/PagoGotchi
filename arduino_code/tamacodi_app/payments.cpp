#include "payments.h"

#include <qrcode.h>
#include <sys/time.h>
#include <time.h>

#include "config.h"
#include "lora_link.h"

namespace {

constexpr uint8_t QR_MAX_MODULES = 121;
constexpr uint8_t QR_PACKED_BYTES = (QR_MAX_MODULES + 7) / 8;
constexpr uint8_t QR_MAX_VERSION = 24;

constexpr uint32_t REPLY_TIMEOUT_MS = 3500;
constexpr uint32_t POLL_MS = 8000;  // mientras el servidor consulta a Pey
constexpr uint32_t JOB_LIMIT_MS = 45000;
constexpr uint8_t MAX_RETRIES = 4;
constexpr uint32_t REUSE_ID_MS = 120000;
constexpr uint32_t ONLINE_FOR_MS = 120000;
constexpr uint32_t PING_ONLINE_MS = 45000;
constexpr uint32_t PING_SEARCH_MS = 10000;
constexpr uint32_t PING_JITTER_MS = 5000;  // evita que varios equipos coincidan
constexpr uint32_t RADIO_START_LIMIT_MS = 10000;

enum class Step : uint8_t { IDLE, REQUESTING, WAITING, FETCHING, DONE };

struct {
  Step step;
  uint32_t id;
  PayParams params;
  uint8_t next;  // siguiente parte esperada
  uint8_t total;
  uint8_t retries;
  uint32_t startedAt;
  uint32_t sentAt;
  QrError error;
} job = {};

// Un cobro nuevo sin respuesta se repite con la misma referencia si se vuelve a
// pedir enseguida: el servidor contesta lo que ya tenia, sin duplicarlo.
struct {
  uint32_t id;
  PayParams params;
  uint32_t at;
} unanswered = {};

struct {
  bool pending;
  uint32_t id;
  ServerNotice data;
} notice = {};

uint8_t blob[RESULT_MAX + 1];
size_t blobLength = 0;
char progress[40] = "";
int httpStatus = 0;

uint8_t serverStatus = PONG_READY;
uint32_t pingId = 0;
uint32_t pingSentAt = 0;
uint32_t pingJitter = 0;
uint32_t lastReplyAt = 0;
bool replied = false;
int16_t lastRssi = 0;
int8_t lastSnr = 0;
uint32_t beganAt = 0;

uint8_t matrix[QR_MAX_MODULES][QR_PACKED_BYTES];
uint8_t matrixSize = 0;

// ------------------------------------------------------------------- Hora

void syncClock(uint32_t epoch) {
  if (epoch < 1700000000) return;
  const int64_t drift = static_cast<int64_t>(time(nullptr)) - epoch;
  if (drift > -3 && drift < 3) return;
  const timeval value = {static_cast<time_t>(epoch), 0};
  settimeofday(&value, nullptr);
}

// ----------------------------------------------------------------- Envios

bool sameCharge(const PayParams& a, const PayParams& b) {
  return a.op == b.op && a.test == b.test && a.cents == b.cents &&
         strcmp(a.phone, b.phone) == 0 && strcmp(a.label, b.label) == 0;
}

void sendRequest() {
  uint8_t data[MESSAGE_DATA];
  const size_t length = packRequest(job.params, data);
  protocolSend(Msg::REQUEST, job.id, data, length);
  job.sentAt = millis();
}

void requestPart() {
  protocolSend(Msg::GET_PART, job.id, &job.next, 1);
  job.sentAt = millis();
}

void finish(QrError error) {
  job.step = Step::DONE;
  job.error = error;
  if (isCreation(job.params.op)) {
    if (error == QrError::NO_REPLY) {
      unanswered = {job.id, job.params, millis()};
    } else {
      unanswered = {};
    }
  }
  Serial.printf("LORA: fin op=%u, resultado=%u, %lu ms\n",
                static_cast<unsigned>(job.params.op),
                static_cast<unsigned>(error),
                static_cast<unsigned long>(millis() - job.startedAt));
}

// --------------------------------------------------------------- Recepcion

QrError errorFor(Fail failure) {
  switch (failure) {
    case Fail::BUSY:
      return QrError::BUSY;
    case Fail::CONNECTION:
      return QrError::CONNECTION;
    case Fail::HTTP:
      return QrError::HTTP;
    case Fail::BAD_RESPONSE:
      return QrError::BAD_RESPONSE;
    case Fail::TOO_LARGE:
      return QrError::TOO_LARGE;
    case Fail::NO_ACCOUNT:
      return QrError::NO_ACCOUNT;
    case Fail::UNKNOWN_RESULT:
      return QrError::UNKNOWN_RESULT;
    case Fail::ACCOUNT_LOCKED:
      return QrError::ACCOUNT_LOCKED;
    default:
      return QrError::REJECTED;
  }
}

void handleFail(const Message& message) {
  if (message.length < 3) return;
  httpStatus = static_cast<int16_t>(message.data[1] | (message.data[2] << 8));
  finish(errorFor(static_cast<Fail>(message.data[0])));
}

void handlePart(const Message& message) {
  if (message.length < 2) return;
  const uint8_t part = message.data[0];
  const uint8_t total = message.data[1];
  const size_t size = message.length - 2;
  if (part != job.next || total == 0) return;
  if (job.next == 0) {
    job.total = total;
    blobLength = 0;
  }
  if (total != job.total || blobLength + size > RESULT_MAX) {
    finish(QrError::TOO_LARGE);
    return;
  }
  memcpy(blob + blobLength, message.data + 2, size);
  blobLength += size;
  ++job.next;
  Serial.printf("LORA: parte %u/%u recibida, rssi=%d snr=%d\n", job.next,
                job.total, message.rssi, message.snr);

  if (job.next < job.total) {
    job.step = Step::FETCHING;
    job.retries = 0;
    snprintf(progress, sizeof(progress), "Recibiendo %u de %u", job.next + 1,
             job.total);
    requestPart();
    return;
  }
  if (blobLength < 4) {
    finish(QrError::BAD_RESPONSE);
    return;
  }
  blob[blobLength] = '\0';
  syncClock(get32(blob));
  finish(QrError::NONE);
}

// Texto precedido por su longitud.
bool readText(const uint8_t*& in, const uint8_t* end, char* out, size_t size) {
  if (in >= end) return false;
  const size_t length = *in++;
  if (length >= size || in + length > end) return false;
  memcpy(out, in, length);
  out[length] = '\0';
  in += length;
  return true;
}

void handleNotice(const Message& message) {
  // Mientras uno espera, los demas se dejan: el servidor los repite.
  if (notice.pending || message.length < 2) return;
  const uint8_t* in = message.data + 1;
  const uint8_t* end = message.data + message.length;
  ServerNotice data = {};
  if (message.data[0] == NOTICE_ACCOUNT) {
    data.account = true;
    if (!readText(in, end, data.status, sizeof(data.status))) return;
  } else if (message.data[0] == NOTICE_PAYMENT) {
    if (!readText(in, end, data.peyId, sizeof(data.peyId)) ||
        !readText(in, end, data.txId, sizeof(data.txId)) || end - in != 8) {
      return;
    }
    data.cents = get32(in);
    data.paidAt = get32(in + 4);
  } else {
    return;
  }
  notice = {true, message.ref, data};
}

void handleMessage(const Message& message) {
  const bool active = job.step == Step::REQUESTING ||
                      job.step == Step::WAITING || job.step == Step::FETCHING;
  // Solo cuentan los avisos y las respuestas a algo que se pidio ahora.
  const bool incoming = message.type == Msg::NOTICE;
  const bool pong = message.type == Msg::PONG && message.ref == pingId &&
                    pingId != 0 && message.length >= 5;
  const bool answer = active && message.ref == job.id &&
                      (message.type == Msg::WORKING ||
                       message.type == Msg::PART || message.type == Msg::FAIL);
  if (!incoming && !pong && !answer) return;

  replied = true;
  lastReplyAt = millis();
  lastRssi = message.rssi;
  lastSnr = message.snr;

  if (incoming) {
    handleNotice(message);
  } else if (pong) {
    pingId = 0;
    syncClock(get32(message.data));
    serverStatus = message.data[4];
    Serial.printf("LORA: servidor responde, rssi=%d snr=%d estado=%u\n",
                  lastRssi, lastSnr, serverStatus);
  } else if (message.type == Msg::WORKING) {
    if (job.step == Step::REQUESTING) job.step = Step::WAITING;
    job.retries = 0;
    job.sentAt = millis();
    strlcpy(progress, "Consultando a Pey", sizeof(progress));
  } else if (message.type == Msg::PART) {
    handlePart(message);
  } else {
    handleFail(message);
  }
}

void checkTimeouts(uint32_t now) {
  const uint32_t quiet = now - job.sentAt;
  if (job.step == Step::REQUESTING || job.step == Step::FETCHING) {
    if (quiet < REPLY_TIMEOUT_MS) return;
    if (++job.retries > MAX_RETRIES) {
      finish(QrError::NO_REPLY);
      return;
    }
    Serial.printf("LORA: sin respuesta, reintento %u\n", job.retries);
    snprintf(progress, sizeof(progress), "Reintento %u de %u", job.retries,
             MAX_RETRIES);
    if (job.step == Step::REQUESTING) {
      sendRequest();
    } else {
      requestPart();
    }
  } else if (job.step == Step::WAITING) {
    if (now - job.startedAt >= JOB_LIMIT_MS) {
      finish(QrError::NO_REPLY);
    } else if (quiet >= POLL_MS) {
      // Preguntar de nuevo no repite la operacion: la referencia es la misma.
      if (++job.retries > MAX_RETRIES) {
        finish(QrError::NO_REPLY);
      } else {
        sendRequest();
      }
    }
  }
}

void captureMatrix(esp_qrcode_handle_t code) {
  const int modules = esp_qrcode_get_size(code);
  if (modules < 21 || modules + 8 > QR_MAX_MODULES) return;
  memset(matrix, 0, sizeof(matrix));
  matrixSize = modules + 8;
  for (int row = 0; row < modules; ++row) {
    for (int column = 0; column < modules; ++column) {
      if (!esp_qrcode_get_module(code, column, row)) continue;
      const uint8_t c = column + 4;
      matrix[row + 4][c / 8] |= static_cast<uint8_t>(1U << (7 - c % 8));
    }
  }
}

}  // namespace

void netBegin() {
  setenv("TZ", TIME_ZONE, 1);
  tzset();
  beganAt = millis();
  protocolBegin();
  linkBegin();
}

void netPing() {
  if (linkRadioState() != RadioState::READY || !protocolReady()) return;
  pingId = linkRandom();
  pingSentAt = millis();
  pingJitter = linkRandom() % PING_JITTER_MS;
  protocolSend(Msg::PING, pingId);
}

void netUpdate() {
  static Message message;
  while (protocolReceive(message)) handleMessage(message);

  const uint32_t now = millis();
  if (payBusy()) {
    checkTimeouts(now);
    return;
  }
  const uint32_t every = pingJitter + (netState() == LinkStatus::SEARCHING
                                           ? PING_SEARCH_MS
                                           : PING_ONLINE_MS);
  if (!pingSentAt || now - pingSentAt >= every) netPing();
}

LinkStatus netState() {
  if (!protocolReady()) return LinkStatus::NO_KEY;
  if (linkRadioState() == RadioState::STARTING) {
    return millis() - beganAt > RADIO_START_LIMIT_MS ? LinkStatus::STUCK
                                                     : LinkStatus::STARTING;
  }
  if (!replied || millis() - lastReplyAt > ONLINE_FOR_MS) {
    return LinkStatus::SEARCHING;
  }
  return serverStatus & PONG_READY ? LinkStatus::ONLINE
                                   : LinkStatus::NO_ACCOUNT;
}

bool netSimulated() { return replied && (serverStatus & PONG_SIMULATED); }

bool netNotice(ServerNotice& out) {
  if (!notice.pending) return false;
  out = notice.data;
  return true;
}

void netNoticeDone(bool confirm) {
  if (notice.pending && confirm) protocolSend(Msg::NOTICE_ACK, notice.id);
  notice.pending = false;
}

int16_t netRssi() { return lastRssi; }

int8_t netSnr() { return lastSnr; }

int32_t netSecondsSinceReply() {
  return replied ? static_cast<int32_t>((millis() - lastReplyAt) / 1000) : -1;
}

QrError payStart(const PayParams& params) {
  if (!protocolReady()) return QrError::NO_KEY;
  if (linkRadioState() != RadioState::READY) return QrError::NO_RADIO;
  job = {};
  job.step = Step::REQUESTING;
  job.params = params;
  job.startedAt = millis();
  if (unanswered.id && isCreation(params.op) &&
      millis() - unanswered.at < REUSE_ID_MS &&
      sameCharge(unanswered.params, params)) {
    job.id = unanswered.id;
    job.params = unanswered.params;
  } else {
    job.id = linkRandom();
  }
  httpStatus = 0;
  strlcpy(progress, "Enviando por LoRa", sizeof(progress));
  sendRequest();
  return QrError::NONE;
}

bool payPoll(QrError& error, const char*& text) {
  if (job.step != Step::DONE) return false;
  job.step = Step::IDLE;
  error = job.error;
  text = error == QrError::NONE ? reinterpret_cast<const char*>(blob + 4) : "";
  return true;
}

void payCancel() { job.step = Step::IDLE; }

bool payBusy() {
  return job.step == Step::REQUESTING || job.step == Step::WAITING ||
         job.step == Step::FETCHING;
}

int payHttpStatus() { return httpStatus; }

const char* qrProgress() { return progress; }

bool qrBuild(const char* payload) {
  matrixSize = 0;
  esp_qrcode_config_t config = ESP_QRCODE_CONFIG_DEFAULT();
  config.display_func = captureMatrix;
  config.max_qrcode_version = QR_MAX_VERSION;
  config.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
  const bool ok =
      esp_qrcode_generate(&config, payload) == ESP_OK && matrixSize > 0;
  if (ok) {
    Serial.printf("QR: %u modulos por lado (con margen)\n", matrixSize);
  } else {
    Serial.println("ERR:QR_NO_CABE");
  }
  return ok;
}

uint8_t qrSize() { return matrixSize; }

bool qrModule(uint8_t row, uint8_t column) {
  return (matrix[row][column / 8] & (1U << (7 - column % 8))) != 0;
}

const char* qrErrorText(QrError error) {
  switch (error) {
    case QrError::NO_RADIO:
      return "La radio no esta lista";
    case QrError::NO_KEY:
      return "Falta la clave";
    case QrError::NO_REPLY:
      return "El servidor no responde";
    case QrError::BUSY:
      return "Muy seguido, espera";
    case QrError::CONNECTION:
      return "No se llega a Pey";
    case QrError::NO_ACCOUNT:
      return "Sin cuenta activa";
    case QrError::UNKNOWN_RESULT:
      return "Revisa con Conciliar";
    case QrError::ACCOUNT_LOCKED:
      return "Cuenta ya registrada";
    case QrError::HTTP: {
      if (httpStatus == 429) return "Limite de llamadas Pey";
      static char message[32];
      snprintf(message, sizeof(message), "Pey respondio %d", httpStatus);
      return message;
    }
    case QrError::BAD_RESPONSE:
      return "Respuesta no valida";
    case QrError::TOO_LARGE:
      return "QR demasiado grande";
    case QrError::REJECTED:
      return "Solicitud rechazada";
    default:
      return "";
  }
}
