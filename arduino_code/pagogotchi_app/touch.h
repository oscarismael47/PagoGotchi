// Panel tactil XPT2046 de la TFT. Se lee desde loop(): comparte el bus SPI con
// la TFT y la microSD, asi que nunca debe leerse desde otra tarea.
#pragma once

#include <TFT_eSPI.h>

enum class TouchPhase : uint8_t { DOWN, MOVE, UP };

struct TouchEvent {
  int16_t x, y;  // coordenadas de la pantalla (480 x 320)
  TouchPhase phase;
};

// Carga la calibracion guardada. Devuelve false si falta.
bool touchBegin(TFT_eSPI& tft);
bool touchCalibrated();
// Pide tocar las cuatro esquinas, dibujando directo en la pantalla. Con
// `ask`, si no hay toques en `firstMs` se rinde y no vuelve a preguntar al
// encender. Devuelve true si quedo calibrada.
bool touchCalibrate(bool ask = false);
// Un evento por llamada: DOWN al tocar, MOVE al arrastrar y UP al soltar.
bool touchPoll(TouchEvent& event);
// Ultima lectura de presion, para diagnostico.
uint16_t touchPressure();
