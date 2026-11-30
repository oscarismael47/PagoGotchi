#include "lora_link.h"

#include <esp_random.h>
#include <mbedtls/md.h>

#include "LoRaWan_APP.h"

#if __has_include("arduino_secrets.h")
#include "arduino_secrets.h"
#endif
#ifndef TAMA_LINK_KEY
#define TAMA_LINK_KEY ""
#endif

namespace {

// Mismos parametros de radio validados en la tercera prueba.
constexpr uint32_t RF_FREQUENCY = 915000000;
constexpr int8_t TX_POWER_DBM = 10;
constexpr uint32_t BANDWIDTH_125K = 0;
constexpr uint32_t SPREADING_FACTOR = 9;
constexpr uint8_t CODING_RATE_4_5 = 1;
constexpr uint16_t PREAMBLE = 8;

constexpr uint8_t VERSION = 2;
constexpr size_t HEADER = 10;
constexpr size_t TAG = 8;
constexpr size_t FRAME_MAX = HEADER + LINK_MAX_DATA + TAG;
constexpr uint32_t TURNAROUND_MS = 40;  // el otro nodo pasa a escuchar
constexpr uint32_t TX_LIMIT_MS = 5000;
constexpr size_t MIN_KEY_LENGTH = 16;

QueueHandle_t txQueue = nullptr;
QueueHandle_t rxQueue = nullptr;
volatile RadioState state = RadioState::STARTING;
volatile bool transmitting = false;
volatile uint32_t radioEntropy = 0;
RadioEvents_t events;

bool sign(const uint8_t* data, size_t length, uint8_t* tag) {
  uint8_t digest[32];
  const int result = mbedtls_md_hmac(
      mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
      reinterpret_cast<const uint8_t*>(TAMA_LINK_KEY), strlen(TAMA_LINK_KEY),
      data, length, digest);
  memcpy(tag, digest, TAG);
  return result == 0;
}

size_t encode(const LinkMessage& message, uint8_t* frame) {
  const size_t length = min<size_t>(message.length, LINK_MAX_DATA);
  frame[0] = 'T';
  frame[1] = 'C';
  frame[2] = VERSION;
  frame[3] = static_cast<uint8_t>(message.type);
  put32(frame + 4, message.id);
  frame[8] = message.seq;
  frame[9] = message.total;
  memcpy(frame + HEADER, message.data, length);
  if (!sign(frame, HEADER + length, frame + HEADER + length)) return 0;
  return HEADER + length + TAG;
}

bool decode(const uint8_t* frame, size_t size, LinkMessage& message) {
  if (size < HEADER + TAG || size > FRAME_MAX || frame[0] != 'T' ||
      frame[1] != 'C' || frame[2] != VERSION) {
    return false;
  }
  uint8_t expected[TAG];
  if (!sign(frame, size - TAG, expected)) return false;
  uint8_t difference = 0;
  for (size_t i = 0; i < TAG; ++i) {
    difference |= expected[i] ^ frame[size - TAG + i];
  }
  if (difference) return false;

  message.type = static_cast<Msg>(frame[3]);
  message.id = get32(frame + 4);
  message.seq = frame[8];
  message.total = frame[9];
  message.length = size - HEADER - TAG;
  memcpy(message.data, frame + HEADER, message.length);
  return true;
}

void onTxDone() {
  transmitting = false;
  Radio.Rx(0);
}

void onTxTimeout() {
  transmitting = false;
  Radio.Rx(0);
}

void onRxDone(uint8_t* payload, uint16_t size, int16_t rssi, int8_t snr) {
  static LinkMessage message;
  if (decode(payload, size, message)) {
    message.rssi = rssi;
    message.snr = snr;
    xQueueSend(rxQueue, &message, 0);
  } else {
    Serial.println("LORA: trama ignorada (formato o firma)");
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

  static LinkMessage outgoing;
  static uint8_t frame[FRAME_MAX];
  uint32_t startedAt = 0;
  for (;;) {
    Radio.IrqProcess();
    if (!transmitting && xQueueReceive(txQueue, &outgoing, 0) == pdTRUE) {
      vTaskDelay(pdMS_TO_TICKS(TURNAROUND_MS));
      const size_t size = encode(outgoing, frame);
      if (size) {
        transmitting = true;
        startedAt = millis();
        Radio.Send(frame, size);
      }
    }
    if (transmitting && millis() - startedAt > TX_LIMIT_MS) onTxTimeout();
    vTaskDelay(1);
  }
}

// Texto precedido por su longitud.
void packText(const char* value, uint8_t*& out) {
  const size_t length = strlen(value);
  *out++ = length;
  memcpy(out, value, length);
  out += length;
}

bool unpackText(const uint8_t*& in, const uint8_t* end, char* out,
                size_t size) {
  if (in >= end) return false;
  const size_t length = *in++;
  if (length >= size || in + length > end) return false;
  memcpy(out, in, length);
  out[length] = '\0';
  in += length;
  return true;
}

constexpr size_t PARAMS_FIXED = 18;

}  // namespace

void packParams(const PayParams& params, LinkMessage& message) {
  uint8_t* out = message.data;
  put32(out, params.bootId);
  out[4] = static_cast<uint8_t>(params.op);
  out[5] = params.flags;
  put32(out + 6, params.cents);
  put32(out + 10, params.expiry);
  put32(out + 14, params.numRef);
  out += PARAMS_FIXED;
  packText(params.phone, out);
  packText(params.label, out);
  packText(params.peyId, out);
  message.length = out - message.data;
}

bool unpackParams(const LinkMessage& message, PayParams& params) {
  if (message.length < PARAMS_FIXED) return false;
  const uint8_t* in = message.data;
  const uint8_t* end = message.data + message.length;
  params = {};
  params.bootId = get32(in);
  params.op = static_cast<Op>(in[4]);
  params.flags = in[5];
  params.cents = get32(in + 6);
  params.expiry = get32(in + 10);
  params.numRef = get32(in + 14);
  in += PARAMS_FIXED;
  return params.op >= Op::CREATE_QR && params.op <= Op::SYNC &&
         unpackText(in, end, params.phone, sizeof(params.phone)) &&
         unpackText(in, end, params.label, sizeof(params.label)) &&
         unpackText(in, end, params.peyId, sizeof(params.peyId));
}

void put32(uint8_t* out, uint32_t value) {
  for (int i = 0; i < 4; ++i) out[i] = (value >> (8 * i)) & 0xFF;
}

uint32_t get32(const uint8_t* in) {
  uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value |= static_cast<uint32_t>(in[i]) << (8 * i);
  return value;
}

void linkBegin() {
  if (strlen(TAMA_LINK_KEY) < MIN_KEY_LENGTH) {
    state = RadioState::NO_KEY;
    return;
  }
  txQueue = xQueueCreate(4, sizeof(LinkMessage));
  rxQueue = xQueueCreate(4, sizeof(LinkMessage));
  // Mismo nucleo y prioridad que loop(): comparten el tiempo.
  xTaskCreatePinnedToCore(radioTask, "lora", 8192, nullptr, 1, nullptr, 1);
}

RadioState linkRadioState() { return state; }

bool linkSend(const LinkMessage& message) {
  return state == RadioState::READY &&
         xQueueSend(txQueue, &message, 0) == pdTRUE;
}

bool linkReceive(LinkMessage& message) {
  return rxQueue && xQueueReceive(rxQueue, &message, 0) == pdTRUE;
}

uint32_t linkRandom() {
  const uint32_t value = esp_random() ^ radioEntropy;
  return value ? value : 1;
}
