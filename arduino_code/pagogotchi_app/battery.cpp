#include "battery.h"

#include <HWCDC.h>

namespace {

// Divisor de 390 k y 100 k en el GPIO 1; el GPIO 37 lo activa.
constexpr uint8_t VBAT_PIN = 1;
constexpr uint8_t VBAT_CTRL_PIN = 37;
constexpr uint32_t SAMPLE_MS = 250;

// Curva aproximada de una celda LiPo de 3.7 V con poco consumo.
struct Point {
  uint16_t mv;
  uint8_t percent;
};
constexpr Point CURVE[] = {{3300, 0},  {3500, 5},  {3600, 10}, {3700, 25},
                           {3750, 35}, {3800, 45}, {3850, 55}, {3900, 65},
                           {3950, 73}, {4000, 80}, {4100, 92}, {4170, 100}};

float average = 0;
uint8_t shown = 0;
uint32_t lastSample = 0;

float estimate(float mv) {
  if (mv <= CURVE[0].mv) return 0;
  for (size_t i = 1; i < sizeof(CURVE) / sizeof(CURVE[0]); ++i) {
    const Point &a = CURVE[i - 1], &b = CURVE[i];
    if (mv <= b.mv) {
      return a.percent +
             (mv - a.mv) * (b.percent - a.percent) / (b.mv - a.mv);
    }
  }
  return 100;
}

uint8_t rounded(float percent) {
  return static_cast<uint8_t>((percent + 2.5f) / 5) * 5;
}

}  // namespace

void batteryBegin() {
  pinMode(VBAT_CTRL_PIN, OUTPUT);
  digitalWrite(VBAT_CTRL_PIN, HIGH);
  delay(5);
  average = batteryReadMv();
  shown = rounded(estimate(average));
}

void batteryUpdate(uint32_t now) {
  if (now - lastSample < SAMPLE_MS) return;
  lastSample = now;
  average += (batteryReadMv() - average) * 0.05f;  // unos 5 s de promedio
  // Solo cambia si se aleja lo suficiente, para que el numero no brinque.
  const float percent = estimate(average);
  if (fabsf(percent - shown) >= 4) shown = rounded(percent);
}

uint16_t batteryReadMv() { return analogReadMilliVolts(VBAT_PIN) * 49 / 10; }
uint16_t batteryMv() { return average; }
uint8_t batteryPercent() { return shown; }
bool batteryOnUsb() { return HWCDC::isPlugged(); }
