#include "lora_link.h"

#include <esp_random.h>

#include "LoRaWan_APP.h"

namespace {

// Mismos parametros de radio validados en la tercera prueba.
constexpr uint32_t RF_FREQUENCY = 915000000;
constexpr int8_t TX_POWER_DBM = 10;
constexpr uint32_t BANDWIDTH_125K = 0;
constexpr uint32_t SPREADING_FACTOR = 9;
constexpr uint8_t CODING_RATE_4_5 = 1;
constexpr uint16_t PREAMBLE = 8;

constexpr uint32_t TURNAROUND_MS = 40;  // el otro nodo pasa a escuchar
constexpr uint32_t TX_LIMIT_MS = 5000;

// Escuchar antes de transmitir: si el canal tiene bastante mas energia que el
// ruido de fondo, otro nodo esta hablando. El ruido de fondo no es fijo (en una
// mesa de pruebas se midieron -65 dBm; en campo abierto ronda -115), asi que se
// mide: se toma el maximo de cada ventana de 400 ms y el menor de las ultimas 8,
// porque una trama ocupa pocas ventanas. Si el canal esta ocupado se espera un
// tiempo al azar y se vuelve a mirar; pasado el limite se transmite de todos
// modos.
constexpr int16_t BUSY_MARGIN_DB = 12;
constexpr int16_t FLOOR_DEFAULT_DBM = -100;
constexpr uint32_t FLOOR_WINDOW_MS = 400;
constexpr uint8_t FLOOR_WINDOWS = 8;
constexpr uint32_t BACKOFF_MIN_MS = 15;
constexpr uint32_t BACKOFF_SPAN_MS = 70;
constexpr uint32_t BUSY_LIMIT_MS = 2000;
constexpr UBaseType_t QUEUE_LENGTH = 6;

QueueHandle_t txQueue = nullptr;
QueueHandle_t rxQueue = nullptr;
volatile RadioState state = RadioState::STARTING;
volatile bool transmitting = false;
volatile uint32_t radioEntropy = 0;
RadioEvents_t events;

void onTxDone() {
  transmitting = false;
  Radio.Rx(0);
}

void onTxTimeout() {
  transmitting = false;
  Radio.Rx(0);
}

void onRxDone(uint8_t* payload, uint16_t size, int16_t rssi, int8_t snr) {
  static LinkFrame frame;
  if (isFrame(payload, size)) {
    frame.length = size;
    memcpy(frame.data, payload, size);
    frame.rssi = rssi;
    frame.snr = snr;
    xQueueSend(rxQueue, &frame, 0);
  }
  Radio.Rx(0);
}

void onRxError() { Radio.Rx(0); }

void radioTask(void*) {
  // Sin licencia de Heltec esta llamada no regresa; solo se detiene la radio.
  Mcu.begin(HELTEC_BOARD, SLOW_CLK_TPYE);

  events.TxDone = onTxDone;
  events.TxTimeout = onTxTimeout;
  events.RxDone = onRxDone;
  events.RxError = onRxError;
  Radio.Init(&events);
  radioEntropy = Radio.Random();
  Radio.SetChannel(RF_FREQUENCY);
  Radio.SetTxConfig(MODEM_LORA, TX_POWER_DBM, 0, BANDWIDTH_125K,
                    SPREADING_FACTOR, CODING_RATE_4_5, PREAMBLE, false, true,
                    0, 0, false, TX_LIMIT_MS);
  Radio.SetRxConfig(MODEM_LORA, BANDWIDTH_125K, SPREADING_FACTOR,
                    CODING_RATE_4_5, 0, PREAMBLE, 0, false, 0, true, 0, 0,
                    false, true);
  Radio.Rx(0);
  state = RadioState::READY;

  static LinkFrame outgoing;
  bool queued = false;       // hay una trama esperando su turno
  uint32_t queuedAt = 0;
  uint32_t notBefore = 0;    // no transmitir antes de este momento
  uint32_t startedAt = 0;
  int16_t maxima[FLOOR_WINDOWS];
  uint8_t filled = 0, slot = 0;
  int16_t floorDbm = FLOOR_DEFAULT_DBM;
  int16_t windowMax = -128;
  uint32_t windowStart = millis();
  for (;;) {
    Radio.IrqProcess();
    if (!transmitting) {
      const int16_t sample = Radio.Rssi(MODEM_LORA);
      if (sample > windowMax) windowMax = sample;
      if (millis() - windowStart >= FLOOR_WINDOW_MS) {
        maxima[slot] = windowMax;
        slot = (slot + 1) % FLOOR_WINDOWS;
        if (filled < FLOOR_WINDOWS) ++filled;
        windowMax = -128;
        windowStart = millis();
        if (filled >= 3) {
          floorDbm = maxima[0];
          for (uint8_t i = 1; i < filled; ++i) {
            if (maxima[i] < floorDbm) floorDbm = maxima[i];
          }
        }
      }
    }
    if (!transmitting && !queued &&
        xQueueReceive(txQueue, &outgoing, 0) == pdTRUE) {
      queued = true;
      queuedAt = millis();
      notBefore = queuedAt + TURNAROUND_MS;
    }
    if (queued && !transmitting &&
        static_cast<int32_t>(millis() - notBefore) >= 0) {
      const bool busy = Radio.Rssi(MODEM_LORA) > floorDbm + BUSY_MARGIN_DB;
      if (busy && millis() - queuedAt < BUSY_LIMIT_MS) {
        // El canal se desocupa para varios a la vez: cada quien espera distinto.
        notBefore = millis() + BACKOFF_MIN_MS + esp_random() % BACKOFF_SPAN_MS;
      } else {
        queued = false;
        transmitting = true;
        startedAt = millis();
        Radio.Send(outgoing.data, outgoing.length);
      }
    }
    if (transmitting && millis() - startedAt > TX_LIMIT_MS) onTxTimeout();
    vTaskDelay(1);
  }
}

}  // namespace

bool isFrame(const uint8_t* data, size_t length) {
  return length >= FRAME_MIN && length <= FRAME_MAX && data[0] == FRAME_MAGIC &&
         data[1] == FRAME_VERSION;
}

void linkBegin() {
  txQueue = xQueueCreate(QUEUE_LENGTH, sizeof(LinkFrame));
  rxQueue = xQueueCreate(QUEUE_LENGTH, sizeof(LinkFrame));
  // Mismo nucleo y prioridad que loop(): comparten el tiempo.
  xTaskCreatePinnedToCore(radioTask, "lora", 8192, nullptr, 1, nullptr, 1);
}

RadioState linkRadioState() { return state; }

bool linkSend(const LinkFrame& frame) {
  return state == RadioState::READY &&
         xQueueSend(txQueue, &frame, 0) == pdTRUE;
}

bool linkReceive(LinkFrame& frame) {
  return rxQueue && xQueueReceive(rxQueue, &frame, 0) == pdTRUE;
}

uint32_t linkRandom() {
  const uint32_t value = esp_random() ^ radioEntropy;
  return value ? value : 1;
}
