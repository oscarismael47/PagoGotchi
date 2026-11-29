// Teclado matricial 4x3 sin bloquear el programa.
#pragma once

#include <Arduino.h>

struct KeyEvent {
  char key;
  bool longPress;  // segundo evento al mantener la tecla
};

void keypadBegin();
bool keypadPoll(KeyEvent& event);
