// Sonidos de PagoGotchi por el amplificador MAX98357A (I2S).
#pragma once

#include <Arduino.h>

enum class Sfx : uint8_t {
  KEY,
  HELLO,
  WAKE,
  SLEEP,
  HUNGRY,
  LOVE,
  ASK,
  SAVED,
  QR_READY,
  SENT,
  NOT_YET,
  PAID,
  LEVEL_UP,
  GOAL,
  PENDING,
  CANCELED,
  EXPIRED,
  ERROR,
  COUNT
};

bool audioBegin();
bool audioReady();
void audioSetVolume(uint8_t level);  // 0 = silencio, AUDIO_MAX_LEVEL = maximo
// No bloquea. Un sonido interrumpe al actual solo si importa igual o mas: una
// tecla no corta el aviso de pago.
void audioPlay(Sfx sfx);
const char* audioName(Sfx sfx);
