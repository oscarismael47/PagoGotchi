// Registro de arranques para diagnosticar la alimentacion: motivo del reinicio,
// etapa alcanzada, duracion y voltaje de la bateria. Vive en la memoria interna.
#pragma once

#include <Arduino.h>

enum class BootStage : uint8_t { START, SCREEN, AUDIO, STORAGE, RADIO, READY };

void diagBegin();  // al principio de setup()
void diagStage(BootStage stage);
void diagUpdate(uint32_t now);  // desde loop()
void diagPrint();               // al puerto serie
