#include "touch.h"

#include <Arduino.h>
#include <Preferences.h>

#include "config.h"
#include "theme.h"

namespace {

constexpr uint16_t Z_PRESS = 350;       // presion minima de un toque
constexpr uint16_t CORNER_Z = 100;      // en las esquinas hay menos presion
constexpr uint32_t POLL_MS = 10;
constexpr uint32_t RELEASE_MS = 40;     // sin presion tanto tiempo = soltado
constexpr uint32_t HOLD_MS = 800;
constexpr uint32_t CORNER_WAIT_MS = 20000;
constexpr uint32_t FIRST_WAIT_MS = 10000;  // al encender, si no hay tactil
constexpr uint8_t SAMPLES = 8;
constexpr int16_t CROSS = 15;

TFT_eSPI* display = nullptr;
bool calibrated = false;
uint16_t pressure = 0;

bool pressed = false;
bool holdSent = false;
uint32_t pressedAt = 0;
uint32_t lastDownAt = 0;
uint32_t lastPoll = 0;
int16_t pressX = 0, pressY = 0;

bool validCalibration(const uint16_t (&data)[5]) {
  return data[1] >= 400 && data[3] >= 400 && data[0] < 4096 && data[2] < 4096;
}

void save(const uint16_t (&data)[5], bool skipped) {
  Preferences preferences;
  preferences.begin("tamacodi", false);
  if (skipped) {
    preferences.putBool("tskip", true);
  } else {
    preferences.putBytes("tcal", data, sizeof(data));
    preferences.remove("tskip");
  }
  preferences.end();
}

bool skippedBefore() {
  Preferences preferences;
  preferences.begin("tamacodi", true);
  const bool skipped = preferences.getBool("tskip", false);
  preferences.end();
  return skipped;
}

void drawCorner(int corner, uint16_t color) {
  const int16_t w = display->width(), h = display->height();
  const int16_t x = corner & 2 ? w - 1 : 0;
  const int16_t y = corner & 1 ? h - 1 : 0;
  const int16_t dx = x ? -CROSS : CROSS, dy = y ? -CROSS : CROSS;
  display->drawLine(x, y, x + dx, y, color);
  display->drawLine(x, y, x, y + dy, color);
  display->drawLine(x, y, x + dx, y + dy, color);
  display->drawCircle(x + dx / 2, y + dy / 2, 6, color);
}

bool waitRelease(uint32_t maxMs) {
  const uint32_t start = millis();
  uint32_t quiet = millis();
  while (millis() - start < maxMs) {
    if (display->getTouchRawZ() > Z_PRESS / 2) quiet = millis();
    if (millis() - quiet > 300) return true;
    delay(5);
  }
  return false;
}

// Promedio de varias lecturas firmes. false si pasa el tiempo sin toques.
bool sampleCorner(uint32_t waitMs, int32_t& sumX, int32_t& sumY) {
  const uint32_t start = millis();
  sumX = sumY = 0;
  uint8_t taken = 0;
  while (taken < SAMPLES) {
    if (millis() - start > waitMs) return false;
    delay(8);
    // Las esquinas responden menos: umbral mas bajo.
    if (display->getTouchRawZ() <= CORNER_Z) continue;
    uint16_t x1, y1, x2, y2;
    display->getTouchRaw(&x1, &y1);
    delay(3);
    display->getTouchRaw(&x2, &y2);
    if (abs(static_cast<int>(x1) - x2) > 20 ||
        abs(static_cast<int>(y1) - y2) > 20) {
      continue;
    }
    sumX += x2;
    sumY += y2;
    ++taken;
  }
  sumX /= SAMPLES;
  sumY /= SAMPLES;
  return true;
}

// Mismos calculos que TFT_eSPI::calibrateTouch, para que setTouch() los acepte.
void compute(const int32_t (&v)[8], uint16_t (&data)[5]) {
  int32_t x0, x1, y0, y1;
  bool rotate = false, invertX = false, invertY = false;
  if (abs(v[0] - v[2]) > abs(v[1] - v[3])) {
    rotate = true;
    x0 = (v[1] + v[3]) / 2;
    x1 = (v[5] + v[7]) / 2;
    y0 = (v[0] + v[4]) / 2;
    y1 = (v[2] + v[6]) / 2;
  } else {
    x0 = (v[0] + v[2]) / 2;
    x1 = (v[4] + v[6]) / 2;
    y0 = (v[1] + v[5]) / 2;
    y1 = (v[3] + v[7]) / 2;
  }
  if (x0 > x1) {
    const int32_t t = x0;
    x0 = x1;
    x1 = t;
    invertX = true;
  }
  if (y0 > y1) {
    const int32_t t = y0;
    y0 = y1;
    y1 = t;
    invertY = true;
  }
  x1 -= x0;
  y1 -= y0;
  data[0] = max<int32_t>(x0, 1);
  data[1] = max<int32_t>(x1, 1);
  data[2] = max<int32_t>(y0, 1);
  data[3] = max<int32_t>(y1, 1);
  data[4] = rotate | (invertX << 1) | (invertY << 2);
}

}  // namespace

bool touchBegin(TFT_eSPI& tft) {
  display = &tft;
  Preferences preferences;
  preferences.begin("tamacodi", true);
  uint16_t data[5] = {};
  const bool found =
      preferences.getBytes("tcal", data, sizeof(data)) == sizeof(data) &&
      validCalibration(data);
  preferences.end();
  if (found) tft.setTouch(data);
  calibrated = found;
  return found;
}

bool touchCalibrated() { return calibrated; }

uint16_t touchPressure() { return pressure; }

bool touchCalibrate(bool ask) {
  if (!display) return false;
  if (ask && skippedBefore()) return false;
  const int16_t w = display->width(), h = display->height();
  display->fillScreen(C_BG);
  display->setTextDatum(MC_DATUM);
  display->setTextColor(C_TEXT, C_BG);
  display->drawString("Calibrar pantalla tactil", w / 2, h / 2 - 34, 4);
  display->setTextColor(C_MUTED, C_BG);
  display->drawString("Toca con precision cada cruz", w / 2, h / 2, 2);
  if (ask) {
    display->drawString("Sin toques en 10 s, se omite", w / 2, h / 2 + 22, 2);
  }
  waitRelease(1500);

  int32_t values[8] = {};
  for (int corner = 0; corner < 4; ++corner) {
    drawCorner(corner, C_GOLD);
    int32_t x, y;
    const bool ok = sampleCorner(corner == 0 && ask ? FIRST_WAIT_MS
                                                    : CORNER_WAIT_MS,
                                 x, y);
    drawCorner(corner, C_BG);
    Serial.printf("TACTIL esquina %d: %s x=%ld y=%ld\n", corner,
                  ok ? "ok" : "sin toque", static_cast<long>(x),
                  static_cast<long>(y));
    if (!ok) {
      uint16_t none[5] = {};
      if (ask && corner == 0) save(none, true);  // no vuelve a preguntar
      display->fillScreen(C_BG);
      return false;
    }
    values[corner * 2] = x;
    values[corner * 2 + 1] = y;
    waitRelease(3000);
  }

  uint16_t data[5];
  compute(values, data);
  display->fillScreen(C_BG);
  if (!validCalibration(data)) {
    Serial.printf("TACTIL calibracion invalida: %u %u %u %u %u\n", data[0],
                  data[1], data[2], data[3], data[4]);
    return false;
  }
  display->setTouch(data);
  save(data, false);
  calibrated = true;
  Serial.printf("TACTIL calibrado: %u %u %u %u %u\n", data[0], data[1],
                data[2], data[3], data[4]);
  return true;
}

bool touchPoll(TouchEvent& event) {
  if (!display || !calibrated) return false;
  const uint32_t now = millis();
  if (now - lastPoll < POLL_MS) return false;
  lastPoll = now;

  pressure = display->getTouchRawZ();
  if (pressure <= Z_PRESS) {
    if (pressed && now - lastDownAt >= RELEASE_MS) pressed = false;
    return false;
  }
  lastDownAt = now;
  if (!pressed) {
    uint16_t x, y;
    if (!display->getTouch(&x, &y, Z_PRESS)) return false;  // aun no es firme
    pressed = true;
    holdSent = false;
    pressedAt = now;
    pressX = constrain(static_cast<int>(x), 0, display->width() - 1);
    pressY = constrain(static_cast<int>(y), 0, display->height() - 1);
    event = {pressX, pressY, false};
    return true;
  }
  if (!holdSent && now - pressedAt >= HOLD_MS) {
    holdSent = true;
    event = {pressX, pressY, true};
    return true;
  }
  return false;
}
