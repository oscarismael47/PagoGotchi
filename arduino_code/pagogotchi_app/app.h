// Estado compartido entre el controlador y las pantallas.
#pragma once

#include <Arduino.h>

#include "config.h"
#include "storage.h"

enum class Screen : uint8_t {
  HOME,
  QR_AMOUNT,  // tambien para el enlace de pago (kind)
  QR_WAIT,    // creando un cobro de cualquier tipo
  QR_SHOW,    // QR o enlace en pantalla, esperando el pago
  SUCCESS,
  PHONE_NUMBER,
  PHONE_AMOUNT,
  PHONE_CONFIRM,
  PHONE_WAIT,  // solicitud enviada, esperando el pago
  HISTORY,
  RECORD,
  REPORTS,
  SETTINGS,
  INFO,
  SYNC
};

// Pregunta pendiente de confirmar con una segunda tecla.
enum class Confirm : uint8_t { NONE, PAID, CANCEL, CLEAR_DEMO, FREE_AMOUNT };

constexpr uint8_t ROWS_PER_PAGE = 5;
constexpr uint8_t REPORT_PAGES = 3;
constexpr uint8_t SETTINGS_ROWS = 7;

struct AppState {
  Screen screen = Screen::HOME;
  PayType kind = PayType::QR;  // cobro en curso
  uint32_t amount = 0;
  char phone[PHONE_DIGITS + 1] = "";
  uint8_t page = 0;
  uint32_t recordId = 0;
  Confirm confirm = Confirm::NONE;
  uint32_t secondsLeft = 0;  // vigencia restante del cobro en pantalla
  uint32_t lastCents = 0;
  bool lastSaved = false;
  bool lastConfirmed = false;  // el pago lo confirmo Pey
  PayStatus lastStatus = PayStatus::PAID;
  // Conciliacion
  bool syncBusy = false;
  bool syncOk = false;
  uint16_t syncSettled = 0;
  uint16_t syncAdded = 0;
  uint32_t syncTodayCount = 0;
  uint32_t syncTodayCents = 0;
  char syncError[32] = "";
  Settings settings = {false, DEFAULT_VALID_MINUTES, DEFAULT_VOLUME};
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

inline bool goalMet(const Summary& summary) {
  return summary.weekCount >= summary.weekGoal;
}

// Lo que falta para la meta semanal.
inline String goalText(const Summary& summary) {
  if (goalMet(summary)) return "Meta semanal cumplida!";
  const unsigned left = summary.weekGoal - summary.weekCount;
  return left == 1 ? String("Falta 1 cobro")
                   : "Faltan " + String(left) + " cobros";
}

// Avance de Gotchi antes de un pago, para celebrar lo que cambie.
struct Progress {
  uint8_t level;
  bool goalMet;
};

inline Progress progressOf(const Summary& summary) {
  return {petLevel(summary.xp), goalMet(summary)};
}
