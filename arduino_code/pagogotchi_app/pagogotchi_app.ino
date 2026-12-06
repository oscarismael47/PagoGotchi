// PagoGotchi: mascota virtual para gestionar cobros.
// Heltec WiFi LoRa 32 V4 + TFT ILI9488 tactil (o teclado matricial) + microSD +
// amplificador MAX98357A.
// Los cobros se piden por LoRa a pagogotchi_gateway; no usa Wi-Fi.
#include <TFT_eSPI.h>

#include "app.h"
#include "audio.h"
#include "battery.h"
#include "charges.h"
#include "clips.h"
#include "config.h"
#include "diag.h"
#include "keypad.h"
#include "payments.h"
#include "pet.h"
#include "splash.h"
#include "storage.h"
#include "theme.h"
#include "touch.h"
#include "transfer.h"
#include "ui.h"

#if !ARDUINO_USB_CDC_ON_BOOT
#error "Activa USB CDC On Boot: el GPIO 44 ya no es el puerto serie UART."
#endif
#ifndef BOARD_HAS_PSRAM
#error "Activa la PSRAM (opcion PSRAM=enabled): la pantalla la necesita."
#endif
#if TFT_CS != 3 || TFT_MISO != 6
#error "TFT_eSPI no esta usando tft_setup.h de esta carpeta."
#endif
#ifndef TOUCH_CS
#error "Falta TOUCH_CS en tft_setup.h."
#endif
static_assert(TOUCH_CS == TOUCH_CS_PIN, "TOUCH_CS y TOUCH_CS_PIN deben coincidir.");
static_assert(!HAS_KEYPAD, "La TFT usa los pines del teclado: sin teclado.");

constexpr uint32_t SATIETY_STEP_MS = 20000;
constexpr uint8_t SATIETY_PER_PAYMENT = 35;
constexpr uint8_t HUNGRY_BELOW = 25;
constexpr uint32_t CONFIRM_TIMEOUT_MS = 8000;
constexpr uint32_t SUCCESS_TIMEOUT_MS = 20000;
constexpr uint32_t CHATTER_MS = 8000;

TFT_eSPI tft = TFT_eSPI();
AppState state;

uint32_t screenSince = 0;
uint32_t lastKeyAt = 0;
uint32_t lastPetFrame = 0;
uint32_t lastSatietyTick = 0;
uint32_t lastStatusCheck = 0;
uint32_t confirmSince = 0;
uint32_t bubbleUntil = 0;
uint32_t lastChatter = 0;
uint8_t chatterIndex = 0;
LinkStatus shownLink = LinkStatus::STARTING;
bool shownSd = false;
int32_t shownWeek = -1;
bool testNoticeSeen = false;  // prueba del enlace
int32_t proposedWeek = -1;  // semana cuya meta ya propuso Gotchi
uint32_t petFrameMs = 0;  // diagnostico de la animacion
uint16_t petFrames = 0;
uint16_t petFps = 0;
uint32_t fpsSince = 0;
uint32_t revealAt = 0;  // cuando la evolucion muestra la forma nueva; 0 = no
uint8_t revealLevel = 1;
uint32_t previewUntil = 0;  // fin de una evolucion de prueba; 0 = no hay

// Cobro en pantalla que se esta vigilando.
struct {
  uint32_t startedAt;
  uint32_t seconds;  // vigencia; 0 = sin vencimiento
  uint32_t nextCheck;
  bool finalCheck;  // ultima consulta tras vencer
} watch = {};

// ------------------------------------------------------------ Utilidades

bool isHungry() { return state.satiety < HUNGRY_BELOW; }

bool watching() {
  return state.screen == Screen::QR_SHOW || state.screen == Screen::PHONE_WAIT;
}

String clockLine() {
  char out[32];
  if (!watch.seconds) {
    strlcpy(out, "Esperando el pago", sizeof(out));
  } else {
    snprintf(out, sizeof(out), "Esperando pago %lu:%02lu",
             static_cast<unsigned long>(state.secondsLeft / 60),
             static_cast<unsigned long>(state.secondsLeft % 60));
  }
  return out;
}

const char* defaultLine() {
  switch (state.screen) {
    case Screen::QR_AMOUNT:
      return "Cuanto vamos a cobrar?";
    case Screen::QR_WAIT:
      return "Un momento...";
    case Screen::QR_SHOW: {
      static String line;
      line = clockLine();
      return line.c_str();
    }
    case Screen::SUCCESS:
      if (state.lastStatus == PayStatus::PAID) return "Nam nam! Rico cobro";
      if (state.lastStatus == PayStatus::EXPIRED) return "Se acabo el tiempo";
      return state.lastStatus == PayStatus::PENDING
                 ? "Lo apunto como pendiente"
                 : "Sera la proxima";
    case Screen::PHONE_NUMBER:
      return "Dime el numero";
    case Screen::PHONE_AMOUNT:
      return "Y cuanto es?";
    case Screen::PHONE_CONFIRM:
      return "Esta todo bien?";
    case Screen::PHONE_WAIT:
      return "Esperando su respuesta";
    case Screen::HISTORY:
    case Screen::RECORD:
      return "Aqui lo tengo anotado";
    case Screen::REPORTS:
      return "Mira como vamos!";
    case Screen::SETTINGS:
    case Screen::INFO:
      return "Ajustemos tuercas";
    case Screen::SYNC:
      return "Cuadrando cuentas";
    default:
      return isHungry() ? "Tengo hambre, cobramos?"
                        : "Hola! Que cobramos?";
  }
}

void say(const String& line, uint32_t duration = 3000, bool show = true) {
  uiSetBubble(line.c_str(), show);
  bubbleUntil = millis() + duration;
  lastChatter = millis();
}

Activity activityFor(Screen screen) {
  switch (screen) {
    case Screen::QR_AMOUNT:
    case Screen::PHONE_AMOUNT:
      return Activity::CALC;
    case Screen::QR_WAIT:
    case Screen::SYNC:
      return Activity::SEARCH;
    case Screen::QR_SHOW:
      return Activity::SIGN;
    case Screen::SUCCESS:
      return state.lastStatus == PayStatus::PAID ? Activity::PARTY
                                                 : Activity::IDLE;
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_CONFIRM:
    case Screen::PHONE_WAIT:
      return Activity::PHONE;
    case Screen::HISTORY:
    case Screen::RECORD:
      return Activity::READ;
    case Screen::REPORTS:
      return Activity::CHART;
    case Screen::SETTINGS:
    case Screen::INFO:
      return Activity::TOOLS;
    default:
      return Activity::IDLE;
  }
}

// Gotchi come, sube de nivel y, al aparecer el pato coronado, lo anuncia.
void startEvolution(uint8_t from, uint8_t to) {
  revealAt = millis() + petLevelUp(from);
  revealLevel = to;
}

// Con `paid`, subir de nivel se anima. Al encender o al
// cambiar de tarjeta o de modo, el nivel cambia sin animacion.
void refreshSummary(bool paid = false) {
  const uint8_t previous = petLevel(state.summary.paidCount);
  state.summary = recordSummary();
  const uint8_t level = petLevel(state.summary.paidCount);
  previewUntil = 0;
  petSetLevel(level, petAura(state.summary.paidCount));
  if (paid && level > previous) startEvolution(previous, level);
}

// Gotchi se dibuja en todas las pantallas.
bool petVisible(Screen) { return true; }

uint8_t backlightNow = 0;  // ciclo de trabajo actual

// Ciclo de trabajo del PWM de la luz (0 = apagada, 255 = maxima).
void backlightDuty(uint8_t duty) {
  static bool attached = false;
  if (!attached) attached = ledcAttach(BACKLIGHT_PIN, 5000, 8);
  backlightNow = duty;
  ledcWrite(BACKLIGHT_PIN, BACKLIGHT_ACTIVE_HIGH ? duty : 255 - duty);
}

// Apaga la luz poco a poco: el cambio de pantalla se dibuja a oscuras.
void backlightFadeOut(uint16_t fadeMs) {
  const uint8_t steps = fadeMs / 16;
  const uint32_t from = backlightNow;
  for (uint8_t i = steps; i > 0; --i) {
    backlightDuty(from * i * i / (steps * steps));
    delay(16);
  }
  backlightDuty(0);
}

// Brillo de la pantalla por PWM (nivel 1 a BRIGHTNESS_LEVELS). Con `fadeMs` la
// luz sube poco a poco desde apagada.
void backlightSet(uint8_t level, uint16_t fadeMs = 0) {
  const uint8_t duties[BRIGHTNESS_LEVELS] = {25, 65, 115, 180, 255};
  const uint8_t duty = duties[constrain(level, 1, BRIGHTNESS_LEVELS) - 1];
  const uint8_t steps = fadeMs / 16;
  for (uint8_t i = 1; i <= steps; ++i) {
    // El ojo ve el brillo de forma no lineal: la rampa es cuadratica.
    const uint32_t part = static_cast<uint32_t>(i) * i * duty / (steps * steps);
    backlightDuty(part);
    delay(16);
  }
  backlightDuty(duty);
}

void redraw() {
  uiDrawScreen(state);
  if (petVisible(state.screen)) {
    petRender(millis(), PET_X, PET_Y, C_PANEL, &uiCanvas(), false);
  }
  uiFlush();
}

void go(Screen screen) {
  if (screen == Screen::SETTINGS && state.screen != Screen::SETTINGS) {
    uiScrollReset();
  }
  state.screen = screen;
  state.confirm = Confirm::NONE;
  petSetActivity(activityFor(screen));
  uiSetBubble(defaultLine(), false);
  bubbleUntil = 0;
  lastChatter = millis();
  redraw();
  screenSince = millis();
}

void fail(const char* message) {
  audioPlay(Sfx::ERROR);
  petReact(Reaction::ERROR);
  say(message, 3500);
}

// Reaccion de Gotchi a un cobro pagado.
void feed(const Progress& before) {
  state.satiety = min(100, state.satiety + SATIETY_PER_PAYMENT);
  petSetHungry(isHungry());
  uiDrawStats(state);
  petReact(Reaction::FEED);  // no interrumpe una evolucion
  Sfx sound = Sfx::PAID;
  if (goalMet(state.summary) && !before.goalMet) {
    sound = Sfx::GOAL;
    say("Meta semanal cumplida!", 6000);
  }
  audioPlay(sound);
}

// --------------------------------------------------------------- Cobros

void startAmount(PayType kind) {
  state.kind = kind;
  state.amount = 0;
  go(Screen::QR_AMOUNT);
}

void createCharge() {
  const QrError error =
      chargeCreate(state.kind, state.amount, state.phone, state.settings);
  if (error != QrError::NONE) {
    fail(qrErrorText(error));
    return;
  }
  go(Screen::QR_WAIT);
}

void backFromWait() {
  go(state.kind == PayType::PHONE ? Screen::PHONE_CONFIRM
                                  : Screen::QR_AMOUNT);
}

// Muestra el resultado del cobro en curso.
void showResult(PayStatus status, uint32_t cents, bool saved,
                bool confirmed, const Progress& before) {
  chargesCancel();
  state.lastStatus = status;
  state.lastCents = cents;
  state.lastSaved = saved;
  state.lastConfirmed = confirmed;
  refreshSummary(status == PayStatus::PAID);
  go(Screen::SUCCESS);
  if (status == PayStatus::PAID) {
    feed(before);
  } else if (status == PayStatus::EXPIRED) {
    petReact(Reaction::UNPAID);
    audioPlay(Sfx::EXPIRED);
  } else if (status == PayStatus::CANCELED) {
    petReact(Reaction::UNPAID);
    audioPlay(Sfx::CANCELED);
  } else {
    audioPlay(Sfx::PENDING);
  }
  if (!saved) say("Ojo! No pude guardarlo", 6000);
}

// Decision de la persona sobre el cobro en pantalla.
void finishCharge(PayStatus status) {
  const Progress before = progressOf(state.summary);
  bool saved = true;
  if (status == PayStatus::PENDING) {
    const Record* record = recordById(state.recordId);
    saved = record && record->saved;
  } else {
    saved = recordSetStatus(state.recordId, status);
  }
  showResult(status, state.amount, saved, false, before);
}

uint32_t checkEvery() {
  return state.settings.demo ? DEMO_CHECK_MS : CHECK_EVERY_MS;
}

void startWatching() {
  const Record* record = recordById(state.recordId);
  watch = {};
  watch.startedAt = millis();
  if (record && record->type != PayType::LINK) {
    uint32_t minutes = state.settings.validMinutes;
    if (record->type == PayType::PHONE) minutes = max<uint32_t>(minutes, 6);
    watch.seconds = minutes * 60;
  }
  watch.nextCheck = millis() + checkEvery();
  state.secondsLeft = watch.seconds;
}

// Cobros de la pantalla de detalle.
void settleFromRecord(PayStatus status) {
  const Record* record = recordById(state.recordId);
  if (!record || record->status != PayStatus::PENDING) return;
  const Progress before = progressOf(state.summary);
  chargesCancel();
  const bool saved = recordSetStatus(state.recordId, status);
  refreshSummary(status == PayStatus::PAID);
  redraw();
  if (status == PayStatus::PAID) {
    say("Anotado como pagado");
    feed(before);
  } else {
    petReact(Reaction::UNPAID);
    audioPlay(Sfx::CANCELED);
    say("Cobro cancelado");
  }
  if (!saved) fail("No pude guardar");
}

void startSync() {
  state.syncBusy = true;
  state.syncOk = false;
  const QrError error = chargeSync(state.settings);
  if (error != QrError::NONE) {
    state.syncBusy = false;
    strlcpy(state.syncError, qrErrorText(error), sizeof(state.syncError));
    audioPlay(Sfx::ERROR);
  }
  go(Screen::SYNC);
}

// --------------------------------------------------------------- Teclado

bool editAmount(char key) {
  const bool wasZero = state.amount == 0;
  if (key >= '0' && key <= '9') {
    const uint64_t next =
        static_cast<uint64_t>(state.amount) * 10 + (key - '0');
    if (next <= MAX_AMOUNT_CENTS) state.amount = next;
  } else if (key == '*' && state.amount > 0) {
    state.amount /= 10;
  } else {
    return false;
  }
  if (state.confirm == Confirm::FREE_AMOUNT) {
    state.confirm = Confirm::NONE;
    say(defaultLine(), 100);
  }
  uiDrawEntry(state);
  if (wasZero != (state.amount == 0)) uiDrawContent(state);
  return true;
}

bool editPhone(char key) {
  const size_t length = strlen(state.phone);
  if (key >= '0' && key <= '9') {
    if (length < PHONE_DIGITS) {
      state.phone[length] = key;
      state.phone[length + 1] = '\0';
    }
  } else if (key == '*' && length > 0) {
    state.phone[length - 1] = '\0';
  } else {
    return false;
  }
  uiDrawEntry(state);
  return true;
}

// Selecciona una fila 1-5 de la pagina actual.
bool pickRow(char key, size_t count, size_t& index) {
  if (key < '1' || key >= '1' + ROWS_PER_PAGE) return false;
  index = state.page * ROWS_PER_PAGE + (key - '1');
  return index < count;
}

void nextPage(size_t count) {
  const size_t pages =
      max<size_t>(1, (count + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
  state.page = (state.page + 1) % pages;
  go(state.screen);
}

void openList(Screen screen) {
  state.page = 0;
  go(screen);
}

void keyHome(char key) {
  switch (key) {
    case '1':
      startAmount(PayType::QR);
      break;
    case '2':
      state.kind = PayType::PHONE;
      state.phone[0] = '\0';
      go(Screen::PHONE_NUMBER);
      break;
    case '3':
      startAmount(PayType::LINK);
      break;
    case '4':
      openList(Screen::HISTORY);
      break;
    case '5':
      openList(Screen::REPORTS);
      break;
    case '6':
      startSync();
      break;
    case '7':
      go(Screen::SETTINGS);
      break;
    case '0':
      audioPlay(Sfx::LOVE);
      petReact(Reaction::LOVE);
      say(isHungry() ? "Gracias... y un cobrito?" : "Jiji! Te quiero");
      break;
    default:
      say("Toca una opcion");
      break;
  }
}

void keyAmount(char key) {
  if (editAmount(key)) return;
  if (key == '*') {
    // Con tactil, Borrar sin nada que borrar no saca de la pantalla.
    if (!HAS_TOUCH) go(Screen::HOME);
    return;
  }
  if (key != '#') return;
  if (state.amount == 0) {
    if (state.kind == PayType::LINK) {
      fail("Pon un monto primero");
      return;
    }
    // Monto libre: se pide una segunda confirmacion.
    if (state.confirm != Confirm::FREE_AMOUNT) {
      state.confirm = Confirm::FREE_AMOUNT;
      confirmSince = millis();
      audioPlay(Sfx::ASK);
      say("Monto libre? Toca OK otra vez", CONFIRM_TIMEOUT_MS);
      return;
    }
  }
  createCharge();
}

void ask(Confirm confirm, const char* line) {
  state.confirm = confirm;
  confirmSince = millis();
  audioPlay(Sfx::ASK);
  say(line, CONFIRM_TIMEOUT_MS, false);
  redraw();
}

void closeQuestion() {
  state.confirm = Confirm::NONE;
  uiSetBubble(defaultLine(), false);
  bubbleUntil = 0;
  redraw();
}

void keyQrShow(char key) {
  if (state.confirm == Confirm::PAID) {
    if (key == '#') finishCharge(PayStatus::PAID);
    if (key == '*') closeQuestion();
  } else if (state.confirm == Confirm::CANCEL) {
    if (key == '*') finishCharge(PayStatus::CANCELED);
    if (key == '#') closeQuestion();
  } else if (key == '#') {
    if (state.amount == 0) {
      say("Pey dira el monto pagado");
      return;
    }
    ask(Confirm::PAID, "Revisa tu banco antes");
  } else if (key == '*') {
    ask(Confirm::CANCEL, "Seguro?");
  } else if (key == '0') {
    finishCharge(PayStatus::PENDING);
  }
}

void keyPhoneWait(char key) {
  if (state.confirm == Confirm::CANCEL) {
    if (key == '0') finishCharge(PayStatus::CANCELED);
    if (key == '*') closeQuestion();
  } else if (key == '#') {
    watch.nextCheck = millis();
    say("Preguntando...");
  } else if (key == '*') {
    finishCharge(PayStatus::PENDING);
  } else if (key == '0') {
    ask(Confirm::CANCEL, "Seguro?");
  }
}

void keySettings(char key) {
  if (key != '5') state.confirm = Confirm::NONE;
  switch (key) {
    case '1':
      chargesCancel();
      state.settings.demo = !state.settings.demo;
      settingsSave(state.settings);
      storageSetDemo(state.settings.demo);
      refreshSummary();
      redraw();
      say(state.settings.demo ? "Modo demo: jugamos"
                              : "Cobros reales activos");
      break;
    case '2':
      netPing();
      redraw();
      say("Llamando al servidor");
      break;
    case '3': {
      const bool ok = storageMount();
      refreshSummary();
      redraw();
      if (ok) {
        audioPlay(Sfx::SAVED);
        say("microSD lista!");
      } else {
        fail("No veo la microSD");
      }
      break;
    }
    case '4':
      go(Screen::INFO);
      break;
    case '5':
      if (state.confirm != Confirm::CLEAR_DEMO) {
        state.confirm = Confirm::CLEAR_DEMO;
        confirmSince = millis();
        redraw();
        audioPlay(Sfx::ASK);
        say("Toca otra vez para borrar");
      } else {
        state.confirm = Confirm::NONE;
        const bool ok = storageClearDemo();
        refreshSummary();
        redraw();
        if (ok) {
          audioPlay(Sfx::SAVED);
          say("Demo borrada");
        } else {
          fail("No pude borrar");
        }
      }
      break;
    case '6':
      state.settings.validMinutes =
          state.settings.validMinutes == 10   ? 30
          : state.settings.validMinutes == 30 ? 60
                                              : 10;
      settingsSave(state.settings);
      redraw();
      break;
    case '7':
      // Sube hasta el maximo, pasa a silencio y vuelve a empezar.
      state.settings.volume =
          (state.settings.volume + 1) % (AUDIO_MAX_LEVEL + 1);
      settingsSave(state.settings);
      audioSetVolume(state.settings.volume);
      redraw();
      audioPlay(Sfx::SAVED);  // para oir el nuevo nivel
      break;
    case '8':
      state.settings.brightness =
          state.settings.brightness % BRIGHTNESS_LEVELS + 1;
      settingsSave(state.settings);
      backlightSet(state.settings.brightness);
      redraw();
      break;
    case '9':
      if (!HAS_TOUCH) break;
      touchCalibrate();
      redraw();
      say(touchCalibrated() ? "Tactil calibrado!" : "No hubo toques", 3500);
      break;
    case '*':
      go(Screen::HOME);
      break;
  }
}

void handleKey(char key) {
  switch (state.screen) {
    case Screen::HOME:
      keyHome(key);
      break;
    case Screen::QR_AMOUNT:
      keyAmount(key);
      break;
    case Screen::QR_WAIT:
      if (key == '*') {
        chargesCancel();
        backFromWait();
        if (state.kind == PayType::PHONE && !state.settings.demo) {
          say("Quiza ya se envio", 4000);
        }
      }
      break;
    case Screen::QR_SHOW:
      keyQrShow(key);
      break;
    case Screen::PHONE_WAIT:
      keyPhoneWait(key);
      break;
    case Screen::SUCCESS:
      if (key == '#') startAmount(PayType::QR);
      if (key == '*') go(Screen::HOME);
      break;
    case Screen::PHONE_NUMBER:
      if (editPhone(key)) break;
      if (key == '*' && !HAS_TOUCH) go(Screen::HOME);
      if (key == '#') {
        if (strlen(state.phone) != PHONE_DIGITS) {
          fail("Faltan digitos");
          break;
        }
        state.amount = 0;
        go(Screen::PHONE_AMOUNT);
      }
      break;
    case Screen::PHONE_AMOUNT:
      if (editAmount(key)) break;
      if (key == '*' && !HAS_TOUCH) go(Screen::PHONE_NUMBER);
      if (key == '#') {
        if (state.amount == 0) {
          fail("Pon un monto primero");
        } else {
          go(Screen::PHONE_CONFIRM);
        }
      }
      break;
    case Screen::PHONE_CONFIRM:
      if (key == '#') createCharge();
      if (key == '*') go(Screen::PHONE_AMOUNT);
      break;
    case Screen::HISTORY: {
      size_t index;
      if (pickRow(key, recordCount(), index)) {
        state.recordId = recordNewest(index).id;
        go(Screen::RECORD);
      } else if (key == '#') {
        nextPage(recordCount());
      } else if (key == '*') {
        go(Screen::HOME);
      }
      break;
    }
    case Screen::RECORD: {
      const Record* record = recordById(state.recordId);
      if (key == '#' && record && record->status != PayStatus::PAID &&
          record->peyId[0]) {
        const QrError error = chargeCheck(state.recordId, state.settings);
        if (error != QrError::NONE) {
          fail(qrErrorText(error));
        } else {
          say("Preguntando a Pey...", 30000);
        }
      }
      if (key == '1' && record) {
        if (record->cents == 0) {
          say("Consulta Pey: monto libre");
        } else {
          settleFromRecord(PayStatus::PAID);
        }
      }
      if (key == '0') settleFromRecord(PayStatus::CANCELED);
      if (key == '*') {
        chargesCancel();
        go(Screen::HISTORY);
      }
      break;
    }
    case Screen::REPORTS:
      if (key == '#') {
        state.page = (state.page + 1) % REPORT_PAGES;
        go(Screen::REPORTS);
      }
      if (key == '*') go(Screen::HOME);
      break;
    case Screen::SETTINGS:
      keySettings(key);
      break;
    case Screen::INFO:
      if (key == '*') go(Screen::SETTINGS);
      break;
    case Screen::SYNC:
      if (key == '#' && !state.syncBusy) startSync();
      if (key == '*') {
        chargesCancel();
        state.syncBusy = false;
        go(Screen::HOME);
      }
      break;
  }
}

void onKey(const KeyEvent& event) {
  lastKeyAt = millis();
  if (event.longPress) {
    // Mantener * regresa al inicio, salvo con un cobro en curso.
    if (event.key == '*' && state.screen != Screen::HOME && !watching() &&
        state.screen != Screen::QR_WAIT) {
      chargesCancel();
      state.syncBusy = false;
      go(Screen::HOME);
    }
    return;
  }
  if (petSleeping()) {
    petSetSleeping(false);
    audioPlay(Sfx::WAKE);
    petReact(Reaction::WAKE);
    say("Ya desperte!");
  } else {
    audioPlay(Sfx::KEY);
    petReact(Reaction::KEY);
  }
  handleKey(event.key);
}

// Ejecuta lo que hay en ese punto. Teclas internas: 'H' Inicio, 'G' engrane,
// 'N' Mas en Ajustes.
void touchAction(int16_t x, int16_t y) {
  char key;
  if (!uiTouchKey(x, y, key)) {
    // Un toque en vacio solo despierta a Gotchi.
    lastKeyAt = millis();
    if (petSleeping()) {
      petSetSleeping(false);
      audioPlay(Sfx::WAKE);
      petReact(Reaction::WAKE);
      say("Ya desperte!");
    }
    return;
  }
  if (key == 'H') {
    onKey({'*', true});  // Inicio
  } else if (key == 'N') {
    // Mas: siguiente pagina de Ajustes.
    audioPlay(Sfx::KEY);
    uiScrollPage(state);
  } else if (key == 'G') {
    // Engrane del encabezado: abre Ajustes salvo con un cobro en curso.
    lastKeyAt = millis();
    if (watching() || state.screen == Screen::QR_WAIT || state.syncBusy) {
      say("Termina o cancela primero");
    } else {
      audioPlay(Sfx::KEY);
      chargesCancel();
      go(Screen::SETTINGS);
    }
  } else {
    onKey({key, false});
  }
}

// Cada pulsacion se ejecuta al tocar y deja un destello suave.
void onTouch(const TouchEvent& touch) {
  if (touch.phase != TouchPhase::DOWN) return;
  lastKeyAt = millis();
  uiTouchFlash(touch.x, touch.y);
  touchAction(touch.x, touch.y);
}

// ------------------------------------------------- Resultados del gateway

void onCreated(const Outcome& outcome) {
  state.recordId = outcome.recordId;
  state.kind = recordById(outcome.recordId)->type;
  startWatching();
  refreshSummary();
  go(state.kind == PayType::PHONE ? Screen::PHONE_WAIT : Screen::QR_SHOW);
  audioPlay(state.kind == PayType::PHONE ? Sfx::SENT : Sfx::QR_READY);
  petReact(Reaction::WAKE);
  if (!outcome.saved) fail("Ojo! No pude guardarlo");
}

void onFailed(const Outcome& outcome) {
  const char* message = qrErrorText(outcome.error);
  if (state.screen == Screen::QR_WAIT) {
    backFromWait();
    fail(message);
  } else if (state.screen == Screen::SYNC) {
    state.syncBusy = false;
    strlcpy(state.syncError, message, sizeof(state.syncError));
    redraw();
    audioPlay(Sfx::ERROR);
    petReact(Reaction::ERROR);
  } else if (watching()) {
    if (watch.finalCheck) {
      finishCharge(PayStatus::PENDING);
      say("No pude verificarlo", 6000);
      return;
    }
    // Se sigue intentando; con limite de llamadas, mas despacio.
    const bool limited =
        outcome.error == QrError::HTTP && payHttpStatus() == 429;
    watch.nextCheck = millis() + (limited ? CHECK_SLOW_MS : checkEvery());
    if (state.confirm == Confirm::NONE) say(message, 3000);
  } else if (state.screen == Screen::RECORD) {
    fail(message);
  }
}

void onChecked(const Outcome& outcome) {
  const Progress before = progressOf(state.summary);
  const bool current = outcome.recordId == state.recordId;

  if (outcome.type == EventType::PAID) {
    refreshSummary(true);
    if (watching() && current) {
      showResult(PayStatus::PAID, outcome.cents, outcome.saved, true,
                 before);
      return;
    }
    redraw();
    say("Pey confirmo el pago!", 5000);
    feed(before);
    return;
  }

  // Sin pago todavia.
  if (watching() && current) {
    if (watch.finalCheck && !outcome.processing) {
      const bool saved =
          recordSetStatus(state.recordId, PayStatus::EXPIRED);
      showResult(PayStatus::EXPIRED, state.amount, saved, false, before);
    }
    return;
  }
  if (state.screen == Screen::RECORD && current) {
    const Record* record = recordById(state.recordId);
    const uint32_t now = nowEpoch();
    if (outcome.processing) {
      audioPlay(Sfx::NOT_YET);
      say("Pey lo esta procesando");
    } else if (record && record->status == PayStatus::PENDING &&
               record->expires && now > record->expires) {
      recordSetStatus(state.recordId, PayStatus::EXPIRED);
      refreshSummary();
      redraw();
      petReact(Reaction::UNPAID);
      audioPlay(Sfx::EXPIRED);
      say("Vencio sin pago");
    } else {
      audioPlay(Sfx::NOT_YET);
      say("Aun no hay pago");
    }
  }
}

void onSynced(const Outcome& outcome) {
  const Progress before = progressOf(state.summary);
  state.syncBusy = false;
  state.syncOk = true;
  state.syncSettled = outcome.settled;
  state.syncAdded = outcome.added;
  state.syncTodayCount = outcome.todayCount;
  state.syncTodayCents = outcome.todayCents;
  refreshSummary(true);
  redraw();
  if (outcome.settled || outcome.added) {
    say("Encontre dinero!", 5000);
    feed(before);
  } else {
    audioPlay(Sfx::SAVED);
    say("Todo cuadra!", 4000);
  }
}

void updateCharges() {
  Outcome outcome;
  if (!chargesPoll(outcome)) return;
  lastKeyAt = millis();
  switch (outcome.type) {
    case EventType::CREATED:
      if (state.screen == Screen::QR_WAIT) onCreated(outcome);
      break;
    case EventType::PAID:
    case EventType::NOT_PAID:
      onChecked(outcome);
      break;
    case EventType::SYNCED:
      if (state.screen == Screen::SYNC) {
        onSynced(outcome);
      } else {
        refreshSummary(true);
      }
      break;
    case EventType::FAILED:
      onFailed(outcome);
      break;
    default:
      break;
  }
}

// Avisos que manda el servidor sin que se le pregunte.
void updateNotices() {
  // Primero termina de crearse el cobro en curso.
  if (state.screen == Screen::QR_WAIT) return;
  ServerNotice notice;
  if (!netNotice(notice)) return;
  if (notice.account) {
    netNoticeDone(true);
    audioPlay(Sfx::SAVED);
    say(String("Cuenta: ") + notice.status, 6000);
    return;
  }
  Outcome outcome;
  const bool confirm = chargeNotice(notice, state.settings.demo, outcome);
  netNoticeDone(confirm);
  if (strncmp(notice.peyId, "TEST", 4) == 0) testNoticeSeen = true;
  Serial.printf("AVISO: pago %s, %s\n", notice.peyId,
                confirm ? "confirmado" : "pendiente");
  if (outcome.type != EventType::PAID) return;
  lastKeyAt = millis();
  if (petSleeping()) petSetSleeping(false);
  onChecked(outcome);
}

// Vigila el pago del cobro en pantalla hasta que venza.
void updateWatch(uint32_t now) {
  if (!watching()) return;
  const uint32_t elapsed = (now - watch.startedAt) / 1000;
  const uint32_t left =
      watch.seconds > elapsed ? watch.seconds - elapsed : 0;
  if (watch.seconds && left != state.secondsLeft) {
    state.secondsLeft = left;
    if (state.screen == Screen::QR_SHOW && !bubbleUntil) {
      uiSetBubble(defaultLine(), true);
    }
  }
  if (state.confirm != Confirm::NONE || chargesBusy()) return;

  const bool expired = watch.seconds && left == 0;
  // El enlace no vence: se deja de vigilar y queda pendiente.
  if (!watch.seconds && elapsed >= LINK_WATCH_SECONDS) {
    finishCharge(PayStatus::PENDING);
    return;
  }
  if (watch.seconds && elapsed >= watch.seconds + FINAL_CHECK_SECONDS) {
    finishCharge(PayStatus::PENDING);
    return;
  }
  const bool firstFinal = expired && !watch.finalCheck;
  if (!firstFinal && static_cast<int32_t>(now - watch.nextCheck) < 0) return;
  watch.finalCheck = expired;
  watch.nextCheck = now + checkEvery();
  if (chargeCheck(state.recordId, state.settings) != QrError::NONE &&
      expired) {
    finishCharge(PayStatus::PENDING);
  }
}

// ------------------------------------------------------- Tareas periodicas

void updateBubble(uint32_t now) {
  if (petSleeping()) return;
  if (bubbleUntil && static_cast<int32_t>(now - bubbleUntil) >= 0) {
    bubbleUntil = 0;
    lastChatter = now;
    uiSetBubble(defaultLine(), true);
    return;
  }
  // En el inicio Gotchi conversa solo.
  if (state.screen != Screen::HOME || bubbleUntil ||
      now - lastChatter < CHATTER_MS) {
    return;
  }
  lastChatter = now;
  String line;
  switch (chatterIndex++ % 5) {
    case 0:
      line = goalText(state.summary);
      break;
    case 1:
      line = state.summary.pendingCount
                 ? String(state.summary.pendingCount) + " cobros pendientes"
                 : String("Nada pendiente!");
      break;
    case 2:
      line = "Tocame y te acaricio";
      break;
    case 3:
      line = "Hoy: " + String(state.summary.todayCount) + " cobros";
      break;
    default:
      line = defaultLine();
      break;
  }
  uiSetBubble(line.c_str(), true);
}

void updateStatus(uint32_t now) {
  if (now - lastStatusCheck < 1000) return;
  lastStatusCheck = now;
  const LinkStatus link = netState();
  const bool sd = storageReady();
  const int32_t week = weekNow();
  if (week != shownWeek) {
    // Llego la hora o empezo otra semana: cambian los totales y la meta.
    shownWeek = week;
    refreshSummary();
    uiDrawStats(state);
  }
  // Gotchi propone la meta al encender y cada lunes.
  if (week >= 0 && week != proposedWeek && state.screen == Screen::HOME &&
      !petSleeping() && !bubbleUntil) {
    proposedWeek = week;
    const String goal = String(state.summary.weekGoal) + " cobros";
    if (goalMet(state.summary)) {
      say(goalText(state.summary), 6000);
    } else if (state.summary.goalRaised) {
      say("Subimos la meta: " + goal, 6000);
    } else {
      say("Meta semanal: " + goal, 6000);
    }
    audioPlay(Sfx::SAVED);
  }
  if (link != shownLink || sd != shownSd) {
    shownLink = link;
    shownSd = sd;
    if (state.screen == Screen::SETTINGS) uiDrawContent(state);
  }
  // Gotchi avisa una vez cuando queda poca bateria.
  static bool warned = false;
  const bool low = !batteryOnUsb() && batteryPercent() <= BATTERY_LOW_PERCENT;
  if (low && !warned && state.screen == Screen::HOME && !petSleeping() &&
      !bubbleUntil) {
    warned = true;
    say("Bateria baja: cargame", 6000);
    audioPlay(Sfx::SAVED);
  } else if (batteryPercent() > BATTERY_LOW_PERCENT + 10) {
    warned = false;
  }
  uiDrawHeader(state);  // bateria, microSD y etiquetas
  if (state.screen == Screen::INFO) uiDrawContent(state);
}

void updatePet(uint32_t now) {
  if (now - lastSatietyTick >= SATIETY_STEP_MS) {
    lastSatietyTick = now;
    if (state.satiety > 0) {
      --state.satiety;
      petSetHungry(isHungry());
      uiDrawStats(state);
      // Una sola vez, al empezar a tener hambre.
      if (state.satiety == HUNGRY_BELOW - 1 && !watching()) {
        audioPlay(Sfx::HUNGRY);
      }
    }
  }
  if (revealAt && static_cast<int32_t>(now - revealAt) >= 0) {
    revealAt = 0;
    audioPlay(Sfx::LEVEL_UP);
    say("Subi de nivel! Nivel " + String(revealLevel), 6000);
  }
  if (previewUntil && static_cast<int32_t>(now - previewUntil) >= 0) {
    refreshSummary();  // vuelve la forma real
    uiDrawStats(state);
  }
  const bool canSleep = !watching() && state.screen != Screen::QR_WAIT &&
                        !chargesBusy();
  if (!petSleeping() && canSleep && now - lastKeyAt >= SLEEP_AFTER_MS) {
    petSetSleeping(true);
    audioPlay(Sfx::SLEEP);
    uiSetBubble("Zzz...", true);
    bubbleUntil = 0;
  }
  if (now - lastPetFrame >= PET_FRAME_MS && petVisible(state.screen)) {
    lastPetFrame = now;
    const uint32_t started = millis();
    petRender(now, PET_X, PET_Y, C_PANEL, nullptr, true);
    petFrameMs = millis() - started;
    ++petFrames;
  }
  if (now - fpsSince >= 1000) {
    petFps = petFrames;
    petFrames = 0;
    fpsSince = now;
  }
}

void updateTimeouts(uint32_t now) {
  if (state.confirm != Confirm::NONE &&
      now - confirmSince >= CONFIRM_TIMEOUT_MS) {
    closeQuestion();
  }
  if (state.screen == Screen::SUCCESS &&
      now - screenSince >= SUCCESS_TIMEOUT_MS) {
    go(Screen::HOME);
  }
}

// --------------------------------------------- Pruebas por el puerto serie

// Envia la imagen del lienzo comprimida, para revisarla desde la computadora.
void sendCanvas() {
  Serial.setTxTimeoutMs(2000);
  Serial.printf("SHOT BEGIN %d %d\n", SCREEN_W, SCREEN_H);
  TFT_eSprite& canvas = uiCanvas();
  for (int y = 0; y < SCREEN_H; ++y) {
    Serial.printf("R %d ", y);
    uint16_t color = canvas.readPixel(0, y);
    int run = 1;
    for (int x = 1; x <= SCREEN_W; ++x) {
      const uint16_t next = x < SCREEN_W ? canvas.readPixel(x, y) : ~color;
      if (next == color) {
        ++run;
        continue;
      }
      Serial.printf("%04X:%d,", color, run);
      color = next;
      run = 1;
    }
    Serial.println();
  }
  Serial.println("SHOT END");
  Serial.setTxTimeoutMs(5);
}

void sendScreenshot() {
  if (petVisible(state.screen)) {
    petRender(millis(), PET_X, PET_Y, C_PANEL, &uiCanvas(), false);
  }
  sendCanvas();
}

// Dibuja en memoria las pantallas nuevas con datos de ejemplo, sin ejecutar
// ninguna accion, y las envia. Al final restaura la pantalla actual.
void sendPreviews() {
  const AppState saved = state;
  AppState sample = state;
  sample.amount = 12500;
  sample.lastCents = 12500;
  sample.lastSaved = true;
  sample.lastConfirmed = true;
  sample.lastStatus = PayStatus::PAID;
  strlcpy(sample.phone, "5512345678", sizeof(sample.phone));
  sample.secondsLeft = 581;
  sample.syncOk = true;
  sample.syncSettled = 2;
  sample.syncAdded = 1;
  sample.syncTodayCount = 7;
  sample.syncTodayCents = 154050;
  qrBuild("PagoGotchi VISTA PREVIA - NO ES UN COBRO");

  const Screen screens[] = {Screen::HOME,          Screen::QR_AMOUNT,
                            Screen::QR_SHOW,       Screen::PHONE_CONFIRM,
                            Screen::PHONE_WAIT,    Screen::SUCCESS,
                            Screen::RECORD,        Screen::SYNC,
                            Screen::SETTINGS};
  if (recordCount()) sample.recordId = recordNewest(0).id;
  for (const Screen screen : screens) {
    sample.screen = screen;
    uiSetBubble("Vista previa", false);
    uiDrawScreen(sample);
    petSetActivity(activityFor(screen));
    if (petVisible(screen)) {
      petRender(millis(), PET_X, PET_Y, C_PANEL, &uiCanvas(), false);
    }
    sendCanvas();
  }
  state = saved;
  go(state.screen);
}

// Prueba de todo el protocolo con respuestas ficticias del servidor: no llama a
// Pey ni escribe en la microSD.
struct {
  bool active;
  uint8_t step;
  uint8_t polls;
  uint32_t since;
  uint8_t passed;
} selfTest = {};

const Op TEST_OPS[] = {Op::CREATE_QR,   Op::QR_STATUS,   Op::CREATE_PUSH,
                       Op::PUSH_STATUS, Op::CREATE_LINK, Op::LINK_STATUS,
                       Op::SYNC,        Op::ACCOUNT_STATUS};
constexpr uint8_t TEST_OP_COUNT = sizeof(TEST_OPS) / sizeof(TEST_OPS[0]);
// El ultimo paso espera el aviso que manda el servidor.
constexpr uint8_t TEST_STEPS = TEST_OP_COUNT + 1;
constexpr uint32_t TEST_NOTICE_MS = 30000;

void testStep() {
  if (selfTest.step >= TEST_STEPS) {
    Serial.printf("PRUEBA: terminada, %u de %u pasos correctos\n",
                  selfTest.passed, TEST_STEPS);
    selfTest.active = false;
    return;
  }
  if (selfTest.step == TEST_OP_COUNT) {
    selfTest.since = millis();
    return;
  }
  PayParams params = {};
  params.op = TEST_OPS[selfTest.step];
  params.test = true;
  params.cents = 12345;
  params.expiry = 600;
  params.numRef = 1;
  strlcpy(params.phone, "5500000000", sizeof(params.phone));
  strlcpy(params.label, "Prueba", sizeof(params.label));
  strlcpy(params.peyId, "TEST0001", sizeof(params.peyId));
  selfTest.since = millis();
  const QrError error = payStart(params);
  if (error != QrError::NONE) {
    Serial.printf("PRUEBA: %s\n", qrErrorText(error));
    selfTest.active = false;
  }
}

void startSelfTest() {
  if (state.screen != Screen::HOME || chargesBusy()) {
    Serial.println("PRUEBA: solo desde el inicio.");
    return;
  }
  testNoticeSeen = false;
  selfTest = {true, 0, 0, 0, 0};
  testStep();
}

void updateSelfTest() {
  if (!selfTest.active) return;
  // Si alguien usa el equipo, la prueba se abandona.
  if (state.screen != Screen::HOME) {
    selfTest.active = false;
    return;
  }
  if (selfTest.step == TEST_OP_COUNT) {
    const uint32_t waited = millis() - selfTest.since;
    if (!testNoticeSeen && waited < TEST_NOTICE_MS) return;
    Serial.printf("PRUEBA %u aviso: %s en %lu ms\n", selfTest.step + 1,
                  testNoticeSeen ? "OK" : "FALLO",
                  static_cast<unsigned long>(waited));
    if (testNoticeSeen) ++selfTest.passed;
    ++selfTest.step;
    testStep();
    return;
  }
  QrError error = QrError::NONE;
  const char* text = "";
  if (!payPoll(error, text)) return;
  const Op op = TEST_OPS[selfTest.step];
  bool ok = error == QrError::NONE;
  String detail = ok ? String() : String(qrErrorText(error));
  const bool statusStep = op == Op::QR_STATUS || op == Op::PUSH_STATUS ||
                          op == Op::LINK_STATUS;
  if (ok && statusStep) {
    const bool paid = strncmp(text, "PAID", 4) == 0;
    if (!paid && ++selfTest.polls < 4) {
      testStep();
      return;
    }
    const char* position = nullptr;
    Payment payment;
    ok = paid && nextPayment(text, position, false, payment) &&
         payment.cents == 12345;
    detail = "consultas=" + String(selfTest.polls + 1) +
             " pago=" + (ok ? String(payment.txId) : String("no valido"));
  } else if (ok && op == Op::SYNC) {
    const char* position = nullptr;
    Payment payment;
    int items = 0;
    while (nextPayment(text, position, true, payment)) ++items;
    ok = items > 0;
    detail = String(items) + " pagos, " + String(strlen(text)) + " bytes";
  } else if (ok) {
    const char* separator = strchr(text, '\n');
    ok = separator != nullptr;
    if (ok && op == Op::CREATE_QR) ok = qrBuild(separator + 1);
    detail = String(strlen(text)) + " bytes";
  }
  Serial.printf("PRUEBA %u op=%u: %s en %lu ms, %s\n", selfTest.step + 1,
                static_cast<unsigned>(op), ok ? "OK" : "FALLO",
                static_cast<unsigned long>(millis() - selfTest.since),
                detail.c_str());
  if (ok) ++selfTest.passed;
  ++selfTest.step;
  selfTest.polls = 0;
  testStep();
}

// Muestra la subida al siguiente nivel sin tocar la microSD; unos segundos
// despues de la ultima vuelve la forma real.
void previewEvolution() {
  static uint8_t from = 1;
  petSetSleeping(false);
  lastKeyAt = millis();
  petSetLevel(from + 1, 0);
  startEvolution(from, from + 1);
  previewUntil = revealAt + 6000;
  audioPlay(Sfx::PAID);
  Serial.printf("SUBIDA de nivel de prueba: nivel %u a %u\n", from, from + 1);
  from = from + 1 < PET_MAX_LEVEL ? from + 1 : 1;
}

// Las teclas tambien se pueden escribir en el Monitor Serie.
// H = mantener *, S = captura, V = vistas de ejemplo, ? = estado,
// T = probar el protocolo LoRa sin llamar a Pey, A = siguiente sonido,
// E = siguiente subida de nivel de prueba, P = animacion de cobro sin cobrar,
// F = recibir un archivo de la mascota, C = calibrar el tactil,
// D = registro de arranques y voltaje de la bateria,
// X<x>,<y> = simular un toque, W<ms>,<salto> = captura del arranque.
void processSerialInput() {
  if (!Serial.available()) return;
  const char c = Serial.read();
  if (SERIAL_TEST_KEYS &&
      ((c >= '0' && c <= '9') || c == '*' || c == '#')) {
    onKey({c, false});
  } else if (SERIAL_TEST_KEYS && c == 'H') {
    onKey({'*', true});
  } else if (c == 'T') {
    startSelfTest();
  } else if (c == 'A') {
    // Recorre los sonidos sin ejecutar ninguna accion.
    static uint8_t next = 0;
    const Sfx sound = static_cast<Sfx>(next);
    next = (next + 1) % static_cast<uint8_t>(Sfx::COUNT);
    audioPlay(sound);
    Serial.printf("SONIDO %s vol=%u\n", audioName(sound),
                  state.settings.volume);
  } else if (c == 'E' && state.screen == Screen::HOME) {
    previewEvolution();
  } else if (c == 'P' && state.screen == Screen::HOME) {
    petSetSleeping(false);
    lastKeyAt = millis();
    petReact(Reaction::FEED);
    audioPlay(Sfx::PAID);
  } else if (c == 'F') {
    const bool allowed = state.screen == Screen::HOME && !chargesBusy();
    if (allowed) {
      lastKeyAt = millis();
      say("Recibiendo archivos...", 5000);
    }
    transferReceive(allowed);
  } else if (c == 'C' && HAS_TOUCH && state.screen == Screen::HOME) {
    // Calibra el tactil; con un cobro en curso no se permite.
    if (!chargesBusy()) {
      lastKeyAt = millis();
      touchCalibrate();
      redraw();
    }
  } else if (c == 'Z' && HAS_TOUCH) {
    // Diagnostico: lecturas crudas del XPT2046 durante 12 s (toca la pantalla).
    for (uint32_t end = millis() + 12000; millis() < end; delay(250)) {
      uint16_t rx = 0, ry = 0;
      const uint16_t z = tft.getTouchRawZ();
      tft.getTouchRaw(&rx, &ry);
      Serial.printf("TOUCHRAW z=%u x=%u y=%u\n", z, rx, ry);
    }
  } else if (c == 'X' && HAS_TOUCH) {
    // Simula un toque: X<x>,<y>. Sirve para probar las zonas sin dedo.
    Serial.setTimeout(100);
    const int x = Serial.parseInt();
    const int y = Serial.parseInt();
    char key = 0;
    const bool found = uiTouchKey(x, y, key);
    Serial.printf("TOQUE %d,%d -> %c\n", x, y, found ? key : '-');
    if (found) onKey({key, false});
  } else if (c == 'W' && state.screen == Screen::HOME) {
    // W<ms>,<salto>: como se ve el arranque a los <ms> ms, sin tocar la
    // pantalla (<salto> = cada cuantos cuadros se dibujan; 0 = todos). Al final
    // se restaura la pantalla actual.
    Serial.setTimeout(100);
    const long ms = Serial.parseInt();  // constrain() lo leeria varias veces
    const long stride = Serial.parseInt();  // cada cuantos cuadros (0 = 1)
    splashPreview(tft, constrain(ms, 0, 4000), constrain(stride, 0, 30));
    sendCanvas();
    redraw();
  } else if (c == 'D') {
    diagPrint();
  } else if (c == 'S') {
    sendScreenshot();
  } else if (c == 'V' && state.screen == Screen::HOME) {
    sendPreviews();
  } else if (c == '?') {
    Serial.printf(
        "STATE screen=%u demo=%d amount=%lu records=%u sd=%d enlace=%u "
        "heap=%lu psram=%lu fps=%u cuadro_ms=%lu audio=%d vol=%u "
        "semana=%u meta=%u simulado=%d tactil=%d z=%u bat=%u mV %u%% usb=%d\n",
        static_cast<unsigned>(state.screen), state.settings.demo,
        static_cast<unsigned long>(state.amount),
        static_cast<unsigned>(recordCount()), storageReady(),
        static_cast<unsigned>(netState()),
        static_cast<unsigned long>(ESP.getFreeHeap()),
        static_cast<unsigned long>(ESP.getFreePsram()), petFps,
        static_cast<unsigned long>(petFrameMs), audioReady(),
        state.settings.volume, state.summary.weekCount,
        state.summary.weekGoal, netSimulated(), touchCalibrated(),
        touchPressure(), batteryMv(), batteryPercent(), batteryOnUsb());
  }
}

// ------------------------------------------------------------------ Inicio

// La radio arranca a la mitad de la animacion de bienvenida.
void startRadio() {
  diagStage(BootStage::RADIO);
  netBegin();
}

void setup() {
  Serial.setRxBufferSize(8192);  // caben los bloques que envia enviar.py
  Serial.begin(115200);
  // Sin computadora conectada, imprimir no debe detener la aplicacion.
  Serial.setTxTimeoutMs(5);
  delay(300);
  Serial.println("Iniciando PagoGotchi...");
  diagBegin();

  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, LOW);
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // alimenta la microSD (pin Ve)
  // La tarjeta debe ignorar el bus mientras se inicia la pantalla.
  pinMode(SD_CS_PIN, OUTPUT);
  digitalWrite(SD_CS_PIN, HIGH);
  keypadBegin();
  // La luz sigue apagada hasta que la pantalla tenga algo bonito que mostrar:
  // la memoria de la TFT recien iniciada trae basura o blanco.
  backlightDuty(0);

  tft.init();
  tft.setRotation(SCREEN_ROTATION);
  tft.fillScreen(C_SPLASH);
  if (HAS_TOUCH) touchBegin(tft);  // despues de girar la pantalla
  if (!uiBegin(tft) || !petBegin(tft)) {
    backlightSet(DEFAULT_BRIGHTNESS);
    tft.fillScreen(C_BG);
    tft.setTextColor(C_CORAL, C_BG);
    tft.drawString("Sin memoria para la pantalla", 20, 150, 4);
    Serial.println("ERROR: sin memoria para la pantalla.");
    while (true) delay(1000);
  }

  diagStage(BootStage::SCREEN);

  settingsLoad(state.settings);
  audioSetVolume(state.settings.volume);
  if (!audioBegin()) Serial.println("AVISO: audio no disponible.");
  diagStage(BootStage::AUDIO);
  splashBegin(tft);
  backlightSet(state.settings.brightness, 320);  // aparece con el pato de pie
  if (!storageBegin(tft.getSPIinstance(), state.settings.demo)) {
    Serial.println("AVISO: microSD no disponible.");
  }
  diagStage(BootStage::STORAGE);
  const uint32_t paid = recordSummary().paidCount;
  petSetLevel(petLevel(paid), petAura(paid));
  splashRun(tft, startRadio);  // incluye el "cuac, cuac" del saludo
  // La primera vez pide tocar las esquinas; si no hay toques se rinde y no
  // vuelve a preguntar (Ajustes 8 o la tecla C del puerto serie lo repiten).
  if (HAS_TOUCH && !touchCalibrated()) touchCalibrate(true);

  // Del arranque al inicio con un fundido a negro: asi no se ve como se pinta
  // la pantalla nueva (tarda casi 0.2 s en llegar por el bus).
  backlightFadeOut(160);
  refreshSummary();
  petSetHungry(isHungry());
  shownSd = storageReady();
  shownLink = netState();
  lastKeyAt = lastSatietyTick = millis();
  go(Screen::HOME);
  backlightSet(state.settings.brightness, 240);
  petReact(Reaction::WAKE);
  diagStage(BootStage::READY);
  Serial.println("PagoGotchi listo.");
}

void loop() {
  batteryUpdate(millis());
  diagUpdate(millis());
  netUpdate();
  updateSelfTest();
  KeyEvent event;
  if (keypadPoll(event)) onKey(event);
  TouchEvent touch;
  if (touchPoll(touch)) onTouch(touch);
  uiTouchFlashUpdate(millis());
  processSerialInput();

  updateCharges();
  updateNotices();
  updateWatch(millis());
  updateTimeouts(millis());
  updateStatus(millis());
  updateBubble(millis());
  updatePet(millis());
  uiAnimate(state, millis(), millis() - screenSince);
  delay(2);
}
