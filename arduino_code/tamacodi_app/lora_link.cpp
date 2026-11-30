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
  uint32_t startedAt = 0;
  for (;;) {
    Radio.IrqProcess();
    if (!transmitting && xQueueReceive(txQueue, &outgoing, 0) == pdTRUE) {
      vTaskDelay(pdMS_TO_TICKS(TURNAROUND_MS));
      transmitting = true;
      startedAt = millis();
      Radio.Send(outgoing.data, outgoing.length);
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
