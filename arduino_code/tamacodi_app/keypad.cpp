#include "keypad.h"
#include "config.h"

namespace {

constexpr uint32_t DEBOUNCE_MS = 25;
constexpr uint32_t LONG_PRESS_MS = 800;
const char KEYS[4][3] = {
    {'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}};

char lastReading = 0;
char stableKey = 0;
uint32_t changedAt = 0;
uint32_t pressedAt = 0;
bool longSent = false;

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

}  // namespace

void keypadBegin() {
  for (uint8_t pin : KEYPAD_ROW_PINS) pinMode(pin, INPUT);
  for (uint8_t pin : KEYPAD_COL_PINS) pinMode(pin, INPUT_PULLUP);
}

bool keypadPoll(KeyEvent& event) {
  const uint32_t now = millis();
  const char reading = scan();
  if (reading != lastReading) {
    lastReading = reading;
    changedAt = now;
  }
  if (now - changedAt < DEBOUNCE_MS) return false;

  if (reading != stableKey) {
    stableKey = reading;
    pressedAt = now;
    longSent = false;
    if (!stableKey) return false;
    event = {stableKey, false};
    return true;
  }

  if (stableKey && !longSent && now - pressedAt >= LONG_PRESS_MS) {
    longSent = true;
    event = {stableKey, true};
    return true;
  }
  return false;
}
