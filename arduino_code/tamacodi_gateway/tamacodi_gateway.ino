// Gateway de TamaKodi: recibe solicitudes por LoRa, consulta a Pey por Wi-Fi y
// devuelve la respuesta por LoRa. Heltec WiFi LoRa 32 V4.
#include "HT_SSD1306Wire.h"
#include "lora_link.h"
#include "pey.h"

constexpr uint32_t MAX_AMOUNT_CENTS = 99999999;
constexpr uint32_t CREATE_GAP_MS = 3000;  // limita las llamadas a Pey
constexpr uint32_t QUERY_GAP_MS = 1500;
constexpr size_t HISTORY = 64;

enum class JobState : uint8_t { NONE, RUNNING, READY, FAILED };

// Una respuesta guardada para cobros nuevos y otra para consultas. Asi un
// reintento se contesta sin volver a llamar a Pey (ni crear otro cobro).
struct Slot {
  uint32_t id;
  Op op;
  JobState state;
  Fail failure;
  int httpStatus;
  uint8_t blob[RESULT_MAX];
  size_t length;
};
Slot creationSlot = {};
Slot querySlot = {};
Slot* running = nullptr;

SSD1306Wire oled(0x3c, 500000, SDA_OLED, SCL_OLED, GEOMETRY_128_64, RST_OLED);

uint32_t bootId = 0;
uint32_t seenIds[HISTORY] = {};
size_t seenNext = 0;
uint32_t lastCreate = 0;
uint32_t lastQuery = 0;
uint32_t requestCount = 0;
int16_t lastRssi = 0;
int8_t lastSnr = 0;
bool heard = false;
uint32_t lastDraw = 0;
String lastEvent = "Sin solicitudes";

const char* opName(Op op) {
  switch (op) {
    case Op::CREATE_QR:
      return "QR";
    case Op::CREATE_PUSH:
      return "Telefono";
    case Op::CREATE_LINK:
      return "Enlace";
    case Op::SYNC:
      return "Conciliar";
    default:
      return "Consulta";
  }
}

// ----------------------------------------------------------------- Envios

LinkMessage makeMessage(Msg type, uint32_t id) {
  LinkMessage message = {};
  message.type = type;
  message.id = id;
  return message;
}

void sendFail(uint32_t id, Fail failure, int httpStatus = 0) {
  LinkMessage message = makeMessage(Msg::FAIL, id);
  message.data[0] = static_cast<uint8_t>(failure);
  message.data[1] = httpStatus & 0xFF;
  message.data[2] = (httpStatus >> 8) & 0xFF;
  put32(message.data + 3, bootId);
  message.length = 7;
  linkSend(message);
  Serial.printf("LORA: error %u enviado, id=%08lX\n",
                static_cast<unsigned>(failure),
                static_cast<unsigned long>(id));
}

void sendPart(const Slot& slot, uint8_t seq) {
  const size_t offset = seq * RESULT_CHUNK;
  if (offset >= slot.length) return;
  LinkMessage message = makeMessage(Msg::PART, slot.id);
  message.seq = seq;
  message.total = (slot.length + RESULT_CHUNK - 1) / RESULT_CHUNK;
  message.length = min(RESULT_CHUNK, slot.length - offset);
  memcpy(message.data, slot.blob + offset, message.length);
  linkSend(message);
  Serial.printf("LORA: parte %u/%u enviada\n", seq + 1, message.total);
}

void sendPong(uint32_t id) {
  LinkMessage message = makeMessage(Msg::PONG, id);
  put32(message.data, bootId);
  put32(message.data + 4, currentEpoch());
  message.data[8] = (wifiOnline() ? STATUS_WIFI : 0) |
                    (tokenConfigured() ? STATUS_TOKEN : 0);
  message.length = 9;
  linkSend(message);
}

// ------------------------------------------------------------- Solicitudes

void complete(Slot& slot, const char* text) {
  put32(slot.blob, currentEpoch());
  const size_t length = strnlen(text, RESULT_MAX - 4);
  memcpy(slot.blob + 4, text, length);
  slot.length = length + 4;
  slot.state = JobState::READY;
  sendPart(slot, 0);
}

void failSlot(Slot& slot, Fail failure, int httpStatus = 0) {
  slot.state = JobState::FAILED;
  slot.failure = failure;
  slot.httpStatus = httpStatus;
  lastEvent = String(opName(slot.op)) + ": error " +
              String(httpStatus ? httpStatus : static_cast<int>(failure));
  sendFail(slot.id, failure, httpStatus);
}

// Reintento de una solicitud ya recibida.
void repeatAnswer(const Slot& slot) {
  if (slot.state == JobState::RUNNING) {
    linkSend(makeMessage(Msg::WORKING, slot.id));
  } else if (slot.state == JobState::READY) {
    sendPart(slot, 0);
  } else {
    sendFail(slot.id, slot.failure, slot.httpStatus);
  }
}

void handleRequest(const LinkMessage& message) {
  PayParams params;
  if (!unpackParams(message, params)) {
    sendFail(message.id, Fail::BAD_REQUEST);
    return;
  }
  if (params.bootId != bootId) {
    // Peticion de antes de un reinicio (o repetida por un tercero).
    sendFail(message.id, Fail::STALE);
    return;
  }
  for (Slot* slot : {&creationSlot, &querySlot}) {
    if (slot->state != JobState::NONE && slot->id == message.id) {
      repeatAnswer(*slot);
      return;
    }
  }
  for (uint32_t seen : seenIds) {
    if (seen == message.id) return;
  }
  if (running) {
    sendFail(message.id, Fail::BUSY);
    return;
  }

  const bool creating = isCreation(params.op);
  const bool test = params.flags & REQUEST_TEST;
  uint32_t& last = creating ? lastCreate : lastQuery;
  if (!test && last &&
      millis() - last < (creating ? CREATE_GAP_MS : QUERY_GAP_MS)) {
    sendFail(message.id, Fail::BUSY);
    return;
  }

  seenIds[seenNext] = message.id;
  seenNext = (seenNext + 1) % HISTORY;
  Slot& slot = creating ? creationSlot : querySlot;
  slot.id = message.id;
  slot.op = params.op;
  slot.length = 0;
  ++requestCount;
  Serial.printf("LORA: %s id=%08lX, centavos=%lu%s\n", opName(params.op),
                static_cast<unsigned long>(message.id),
                static_cast<unsigned long>(params.cents),
                test ? " (prueba)" : "");

  if (params.cents > MAX_AMOUNT_CENTS) {
    failSlot(slot, Fail::BAD_REQUEST);
  } else if (!test && !wifiOnline()) {
    failSlot(slot, Fail::NO_WIFI);
  } else if (!test && !tokenConfigured()) {
    failSlot(slot, Fail::NO_TOKEN);
  } else if (!peyStart(params)) {
    failSlot(slot, Fail::BUSY);
  } else {
    last = millis();
    slot.state = JobState::RUNNING;
    running = &slot;
    lastEvent = String(opName(params.op)) + (test ? " (prueba)" : "...");
    // Las respuestas de prueba son inmediatas.
    if (!test) linkSend(makeMessage(Msg::WORKING, slot.id));
  }
}

void handleMessage(const LinkMessage& message) {
  // Solo se atienden los mensajes que envia TamaKodi.
  if (message.type != Msg::PING && message.type != Msg::REQUEST &&
      message.type != Msg::GET_PART) {
    return;
  }
  heard = true;
  lastRssi = message.rssi;
  lastSnr = message.snr;
  if (message.type == Msg::PING) {
    sendPong(message.id);
  } else if (message.type == Msg::REQUEST) {
    handleRequest(message);
  } else {
    for (Slot* slot : {&creationSlot, &querySlot}) {
      if (slot->state == JobState::READY && slot->id == message.id) {
        sendPart(*slot, message.seq);
      }
    }
  }
}

void updatePey() {
  bool ok = false;
  Fail failure = Fail::CONNECTION;
  int httpStatus = 0;
  const char* text = "";
  if (!peyPoll(ok, failure, httpStatus, text) || !running) return;
  Slot& slot = *running;
  running = nullptr;
  if (ok) {
    lastEvent = String(opName(slot.op)) + " listo";
    complete(slot, text);
  } else {
    failSlot(slot, failure, httpStatus);
  }
}

// ------------------------------------------------------------------- OLED

const char* radioText() {
  switch (linkRadioState()) {
    case RadioState::READY:
      return "Radio lista";
    case RadioState::NO_KEY:
      return "Falta TAMA_LINK_KEY";
    default:
      return "Radio iniciando (licencia?)";
  }
}

void drawOled() {
  oled.clear();
  oled.drawString(0, 0, "TamaKodi GATEWAY");
  oled.drawHorizontalLine(0, 12, oled.width());
  oled.drawString(0, 13, wifiOnline() ? "WiFi " + wifiIp()
                                      : String("WiFi: conectando..."));
  oled.drawString(0, 25, radioText());
  oled.drawString(0, 37, lastEvent);
  String signal = "Sin senal de TamaKodi";
  if (heard) {
    signal = "RSSI " + String(lastRssi) + "  SNR " + String(lastSnr) + "  #" +
             String(requestCount);
  }
  oled.drawString(0, 49, signal);
  oled.display();
}

// ------------------------------------------------------------------ Inicio

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(5);
  delay(300);
  Serial.println("Iniciando gateway TamaKodi...");

  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // alimenta la OLED
  delay(100);
  oled.init();
  oled.setFont(ArialMT_Plain_10);

  linkBegin();
  peyBegin();
  bootId = linkRandom();
  drawOled();
  Serial.println("Gateway listo. Escribe ? para ver el estado.");
}

void loop() {
  LinkMessage message;
  while (linkReceive(message)) handleMessage(message);
  updatePey();

  if (millis() - lastDraw >= 500) {
    lastDraw = millis();
    drawOled();
  }
  if (linkRadioState() != RadioState::STARTING && Serial.available() &&
      Serial.read() == '?') {
    Serial.printf("GATEWAY radio=%u wifi=%d token=%d hora=%lu solicitudes=%lu "
                  "rssi=%d snr=%d\n",
                  static_cast<unsigned>(linkRadioState()), wifiOnline(),
                  tokenConfigured(),
                  static_cast<unsigned long>(currentEpoch()),
                  static_cast<unsigned long>(requestCount), lastRssi, lastSnr);
  }
  delay(2);
}
