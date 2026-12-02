#include "keypad.h"
#include "config.h"

namespace {

constexpr uint32_t SCAN_MS = 5;
constexpr uint32_t DEBOUNCE_MS = 25;
constexpr uint32_t LONG_PRESS_MS = 800;
constexpr uint8_t QUEUE_SIZE = 16;
const char KEYS[4][3] = {
    {'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}};

QueueHandle_t events = nullptr;

// Las filas inactivas quedan en alta impedancia para que dos teclas a la vez
// no pongan en corto dos salidas.
char scan() {
  char found = 0;
  for (uint8_t row = 0; row < 4 && !found; ++row) {
    pinMode(KEYPAD_ROW_PINS[row], OUTPUT);
    digitalWrite(KEYPAD_ROW_PINS[row], LOW);
    delayMicroseconds(20);
    for (uint8_t col = 0; col < 3; ++col) {
      if (digitalRead(KEYPAD_COL_PINS[col]) == LOW) {
        found = KEYS[row][col];
        break;
      }
    }
    pinMode(KEYPAD_ROW_PINS[row], INPUT);
  }
  return found;
}

// El teclado se lee en su propia tarea: dibujar la pantalla tarda decenas de
// milisegundos y no debe perder pulsaciones rapidas.
void keypadTask(void*) {
  char lastReading = 0;
  char stableKey = 0;
  uint32_t changedAt = 0;
  uint32_t pressedAt = 0;
  bool longSent = false;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(SCAN_MS));
    const uint32_t now = millis();
    const char reading = scan();
    if (reading != lastReading) {
      lastReading = reading;
      changedAt = now;
    }
    if (now - changedAt < DEBOUNCE_MS) continue;

    if (reading != stableKey) {
      stableKey = reading;
      pressedAt = now;
      longSent = false;
      if (!stableKey) continue;
      const KeyEvent event = {stableKey, false};
      xQueueSend(events, &event, 0);
    } else if (stableKey && !longSent && now - pressedAt >= LONG_PRESS_MS) {
      longSent = true;
      const KeyEvent event = {stableKey, true};
      xQueueSend(events, &event, 0);
    }
  }
}

}  // namespace

void keypadBegin() {
  // Sin teclado, sus pines son del tactil y del GPS: no se tocan.
  if (!HAS_KEYPAD) return;
  for (uint8_t pin : KEYPAD_ROW_PINS) pinMode(pin, INPUT);
  for (uint8_t pin : KEYPAD_COL_PINS) pinMode(pin, INPUT_PULLUP);
  events = xQueueCreate(QUEUE_SIZE, sizeof(KeyEvent));
  // Prioridad mayor que loop(): se ejecuta aunque este dibujando.
  xTaskCreatePinnedToCore(keypadTask, "teclado", 3072, nullptr, 2, nullptr, 1);
}

bool keypadPoll(KeyEvent& event) {
  return events && xQueueReceive(events, &event, 0) == pdTRUE;
}
