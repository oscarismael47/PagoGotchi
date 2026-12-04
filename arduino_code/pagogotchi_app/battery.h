// Nivel de la bateria, medido con el divisor de la Heltec V4.
#pragma once

#include <Arduino.h>

constexpr uint8_t BATTERY_LOW_PERCENT = 15;

void batteryBegin();
void batteryUpdate(uint32_t now);  // desde loop()
uint16_t batteryReadMv();          // lectura instantanea
uint16_t batteryMv();              // promediada
uint8_t batteryPercent();          // estimado por voltaje, en pasos de 5
// Hay una computadora en el USB: el voltaje es el de carga y no sirve para
// estimar el nivel. Un cargador de pared no se puede detectar.
bool batteryOnUsb();
