#include "diag.h"

#include <Preferences.h>
#include <esp_system.h>

namespace {

// Divisor de la bateria en la Heltec V4 (390 k y 100 k); GPIO 37 lo activa.
constexpr uint8_t VBAT_PIN = 1;
constexpr uint8_t VBAT_CTRL_PIN = 37;
constexpr uint8_t ENTRIES = 12;
constexpr uint32_t SAMPLE_MS = 20;

struct Boot {
  uint32_t number;
  uint32_t seconds;  // tiempo encendido que alcanzo a guardarse
  uint16_t firstMv;
  uint16_t minMv;
  uint8_t reason;
  uint8_t stage;
};

Preferences store;
Boot boots[ENTRIES] = {};  // boots[0] es el arranque actual
uint32_t lastSample = 0;
uint32_t lastSave = 0;

uint16_t readMv() { return analogReadMilliVolts(VBAT_PIN) * 49 / 10; }

void sample() {
  const uint16_t mv = readMv();
  if (mv < boots[0].minMv) boots[0].minMv = mv;
}

void save() {
  boots[0].seconds = millis() / 1000;
  store.putBytes("log", boots, sizeof(boots));
  lastSave = millis();
}

const char* reasonText(uint8_t reason) {
  switch (static_cast<esp_reset_reason_t>(reason)) {
    case ESP_RST_POWERON: return "encendido (o se corto la energia)";
    case ESP_RST_BROWNOUT: return "BAJO VOLTAJE";
    case ESP_RST_SW: return "reinicio por programa";
    case ESP_RST_PANIC: return "error del programa";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_EXT: return "pin RST";
    case ESP_RST_USB: return "puerto USB";
    default: return "otro";
  }
}

const char* stageText(uint8_t stage) {
  constexpr const char* NAMES[] = {"inicio", "pantalla", "audio",
                                   "microSD", "radio", "listo"};
  return stage < 6 ? NAMES[stage] : "?";
}

}  // namespace

void diagBegin() {
  pinMode(VBAT_CTRL_PIN, OUTPUT);
  digitalWrite(VBAT_CTRL_PIN, HIGH);
  delay(5);
  store.begin("diag", false);
  if (store.getBytesLength("log") == sizeof(boots)) {
    store.getBytes("log", boots, sizeof(boots));
  }
  const uint32_t number = boots[0].number + 1;
  memmove(boots + 1, boots, sizeof(Boot) * (ENTRIES - 1));
  const uint16_t mv = readMv();
  boots[0] = {number, 0, mv, mv, static_cast<uint8_t>(esp_reset_reason()),
              static_cast<uint8_t>(BootStage::START)};
  save();
}

void diagStage(BootStage stage) {
  sample();
  boots[0].stage = static_cast<uint8_t>(stage);
  save();
}

void diagUpdate(uint32_t now) {
  if (now - lastSample < SAMPLE_MS) return;
  lastSample = now;
  sample();
  // Seguido al principio y despues cada minuto, para no gastar la memoria.
  if (now - lastSave >= (now < 120000 ? 2000UL : 60000UL)) save();
}

void diagPrint() {
  Serial.printf("DIAG bateria ahora: %u mV\n", readMv());
  for (const Boot& boot : boots) {
    if (!boot.number) break;
    Serial.printf(
        "DIAG arranque %lu: motivo=%s etapa=%s duro=%lu s bateria=%u mV "
        "minima=%u mV\n",
        static_cast<unsigned long>(boot.number), reasonText(boot.reason),
        stageText(boot.stage), static_cast<unsigned long>(boot.seconds),
        boot.firstMv, boot.minMv);
  }
}
