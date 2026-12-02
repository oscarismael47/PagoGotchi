// Estado compartido entre el controlador y las pantallas.
#pragma once

#include <Arduino.h>

#include "config.h"
#include "pet.h"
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
constexpr uint8_t SETTINGS_ROWS = HAS_TOUCH ? 9 : 8;  // la 9 calibra el tactil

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
  Settings settings = {false, DEFAULT_VALID_MINUTES, DEFAULT_VOLUME,
                       DEFAULT_BRIGHTNESS};
  Summary summary = {};
  uint8_t satiety = 60;  // 0 a 100: baja con el tiempo y sube al cobrar
};

// Cada cobro pagado es una interaccion y vale lo mismo, sin importar el monto.
// Cada nivel pide un cobro mas que el anterior: 1, 3, 6, 10... hasta 45.
inline uint32_t levelStartCharges(uint8_t level) {
  return level * (level - 1UL) / 2;
}

inline uint8_t petLevel(uint32_t paid) {
  uint8_t level = 1;
  while (level < PET_MAX_LEVEL && paid >= levelStartCharges(level + 1)) {
    ++level;
  }
  return level;
}

// En el ultimo nivel, cada tantos cobros cambia el color del aura.
constexpr uint32_t AURA_CHARGES = 10;

inline uint8_t petAura(uint32_t paid) {
  const uint32_t top = levelStartCharges(PET_MAX_LEVEL);
  return paid < top ? 0 : (paid - top) / AURA_CHARGES;
}

// Avance (0 a 1) hacia el siguiente nivel; en el ultimo, hacia el siguiente
// color del aura.
inline float levelProgress(uint32_t paid) {
  const uint8_t level = petLevel(paid);
  const uint32_t from = levelStartCharges(level);
  if (level >= PET_MAX_LEVEL) {
    return ((paid - from) % AURA_CHARGES) / static_cast<float>(AURA_CHARGES);
  }
  return static_cast<float>(paid - from) /
         (levelStartCharges(level + 1) - from);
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
  bool goalMet;
};

inline Progress progressOf(const Summary& summary) {
  return {goalMet(summary)};
}
