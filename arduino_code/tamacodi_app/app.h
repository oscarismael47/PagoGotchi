// Estado compartido entre el controlador y las pantallas.
#pragma once

#include <Arduino.h>

#include "config.h"
#include "storage.h"

enum class Screen : uint8_t {
  HOME,
  QR_AMOUNT,
  QR_WAIT,
  QR_SHOW,
  SUCCESS,
  PHONE_NUMBER,
  PHONE_AMOUNT,
  PHONE_CONFIRM,
  HISTORY,
  RECORD,
  CLIENTS,
  CLIENT,
  CLIENT_ADD,
  REPORTS,
  SETTINGS,
  GOAL,
  INFO
};

// Pregunta pendiente de confirmar con una segunda tecla.
enum class Confirm : uint8_t { NONE, PAID, CANCEL, CLEAR_DEMO };

constexpr uint8_t ROWS_PER_PAGE = 5;
constexpr uint8_t REPORT_PAGES = 3;

struct AppState {
  Screen screen = Screen::HOME;
  uint32_t amount = 0;
  char phone[PHONE_DIGITS + 1] = "";
  char contact[24] = "";  // cliente o telefono del cobro en curso
  uint8_t page = 0;
  uint32_t recordId = 0;
  size_t clientIndex = 0;
  Confirm confirm = Confirm::NONE;
  uint32_t lastCents = 0;
  bool lastSaved = false;
  PayStatus lastStatus = PayStatus::PAID;
  Settings settings = {false, DEFAULT_GOAL_CENTS};
  Summary summary = {};
  uint8_t satiety = 60;  // 0 a 100: baja con el tiempo y sube al cobrar
};

inline uint8_t petLevel(uint32_t xp) {
  uint8_t level = 1;
  while (level < 99 && xp >= 40UL * level * level) ++level;
  return level;
}

inline uint32_t levelStartXp(uint8_t level) {
  return 40UL * (level - 1) * (level - 1);
}
