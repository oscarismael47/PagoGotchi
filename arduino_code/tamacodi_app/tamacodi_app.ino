// TamaCoDi: mascota virtual para gestionar cobros.
// Heltec WiFi LoRa 32 V4 + TFT ILI9488 + teclado matricial + microSD.
#include <TFT_eSPI.h>

#include "app.h"
#include "config.h"
#include "keypad.h"
#include "payments.h"
#include "pet.h"
#include "storage.h"
#include "theme.h"
#include "ui.h"

#if !ARDUINO_USB_CDC_ON_BOOT
#error "Activa USB CDC On Boot: los GPIO 43 y 44 los usa el teclado."
#endif
#ifndef BOARD_HAS_PSRAM
#error "Activa la PSRAM (opcion PSRAM=enabled): la pantalla la necesita."
#endif
#if TFT_CS != 38 || TFT_MISO != 6
#error "TFT_eSPI no esta usando tft_setup.h de esta carpeta."
#endif

constexpr uint32_t SATIETY_STEP_MS = 20000;
constexpr uint8_t SATIETY_PER_PAYMENT = 35;
constexpr uint8_t HUNGRY_BELOW = 25;
constexpr uint32_t DEMO_WAIT_MS = 1800;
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
WifiState shownWifi = WifiState::NOT_CONFIGURED;
bool shownSd = false;
bool shownTime = false;
uint32_t petFrameMs = 0;  // diagnostico de la animacion
uint16_t petFrames = 0;
uint16_t petFps = 0;
uint32_t fpsSince = 0;

// ------------------------------------------------------------ Utilidades

bool isHungry() { return state.satiety < HUNGRY_BELOW; }

const char* defaultLine() {
  switch (state.screen) {
    case Screen::QR_AMOUNT:
      return "Cuanto vamos a cobrar?";
    case Screen::QR_WAIT:
      return "Buscando tu QR...";
    case Screen::QR_SHOW:
      return "Muestrale el QR a tu cliente";
    case Screen::SUCCESS:
      if (state.lastStatus == PayStatus::PAID) return "Nam nam! Rico cobro";
      return state.lastStatus == PayStatus::PENDING
                 ? "Lo apunto como pendiente"
                 : "Sera la proxima";
    case Screen::PHONE_NUMBER:
      return "Dime el numero";
    case Screen::PHONE_AMOUNT:
      return "Y cuanto es?";
    case Screen::PHONE_CONFIRM:
      return "Esta todo bien?";
    case Screen::HISTORY:
    case Screen::RECORD:
      return "Aqui lo tengo anotado";
    case Screen::CLIENTS:
    case Screen::CLIENT:
      return "Tus clientes!";
    case Screen::CLIENT_ADD:
      return "Un nuevo amigo!";
    case Screen::REPORTS:
      return "Mira como vamos!";
    case Screen::SETTINGS:
    case Screen::INFO:
      return "Ajustemos tuercas";
    case Screen::GOAL:
      return "Apunta alto!";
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
    case Screen::GOAL:
      return Activity::CALC;
    case Screen::QR_WAIT:
      return Activity::SEARCH;
    case Screen::QR_SHOW:
      return Activity::SIGN;
    case Screen::SUCCESS:
      return state.lastStatus == PayStatus::PAID ? Activity::PARTY
                                                 : Activity::IDLE;
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_CONFIRM:
      return Activity::PHONE;
    case Screen::HISTORY:
    case Screen::RECORD:
      return Activity::READ;
    case Screen::CLIENTS:
    case Screen::CLIENT:
    case Screen::CLIENT_ADD:
      return Activity::WAVE;
    case Screen::REPORTS:
      return Activity::CHART;
    case Screen::SETTINGS:
    case Screen::INFO:
      return Activity::TOOLS;
    default:
      return Activity::IDLE;
  }
}

void refreshSummary() {
  state.summary = recordSummary();
  const uint8_t level = petLevel(state.summary.xp);
  petSetStage(level >= 10 ? 3 : level >= 6 ? 2 : level >= 3 ? 1 : 0);
}

void redraw() {
  uiDrawScreen(state);
  petRender(millis(), PET_X, PET_Y, C_PANEL, &uiCanvas(), false);
  uiFlush();
}

void go(Screen screen) {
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
  petReact(Reaction::ERROR);
  say(message, 3500);
}

// --------------------------------------------------------------- Cobros

void startQrCharge(const char* contact) {
  state.amount = 0;
  strlcpy(state.contact, contact, sizeof(state.contact));
  go(Screen::QR_AMOUNT);
}

void generateQr() {
  if (state.amount == 0) {
    fail("Pon un monto primero");
    return;
  }
  if (!state.settings.demo) {
    const QrError error = peyStart(state.amount);
    if (error != QrError::NONE) {
      fail(qrErrorText(error));
      return;
    }
  }
  go(Screen::QR_WAIT);
}

void finishCharge(PayType type, PayStatus status) {
  const uint8_t levelBefore = petLevel(state.summary.xp);
  Record record = {};
  record.cents = state.amount;
  record.type = type;
  record.status = status;
  strlcpy(record.contact, state.contact, sizeof(record.contact));
  state.lastSaved = recordAdd(record);
  state.lastCents = state.amount;
  state.lastStatus = status;
  refreshSummary();
  if (status == PayStatus::PAID) {
    state.satiety = min(100, state.satiety + SATIETY_PER_PAYMENT);
  }
  petSetHungry(isHungry());
  go(Screen::SUCCESS);

  if (status == PayStatus::PAID) petReact(Reaction::FEED);
  const uint8_t level = petLevel(state.summary.xp);
  if (!state.lastSaved) {
    say("Ojo! No pude guardarlo", 6000);
  } else if (level > levelBefore) {
    say("Subi a nivel " + String(level) + "!", 6000);
  } else if (status == PayStatus::PAID &&
             state.summary.todayCents >= state.settings.goalCents) {
    say("Meta del dia cumplida!", 6000);
  }
}

void settlePending(PayStatus status) {
  const Record* record = recordById(state.recordId);
  if (!record || record->status != PayStatus::PENDING) return;
  const uint8_t levelBefore = petLevel(state.summary.xp);
  if (!recordSetStatus(state.recordId, status)) {
    fail("No pude guardar");
    return;
  }
  refreshSummary();
  redraw();
  if (status == PayStatus::PAID) {
    state.satiety = min(100, state.satiety + SATIETY_PER_PAYMENT);
    petSetHungry(isHungry());
    uiDrawStats(state);
    petReact(Reaction::FEED);
    const uint8_t level = petLevel(state.summary.xp);
    if (level > levelBefore) {
      say("Subi a nivel " + String(level) + "!", 6000);
    } else {
      say("Por fin! Nam nam", 4000);
    }
  } else {
    say("Cobro cancelado");
  }
}

// --------------------------------------------------------------- Teclado

bool editAmount(char key) {
  if (key >= '0' && key <= '9') {
    const uint64_t next =
        static_cast<uint64_t>(state.amount) * 10 + (key - '0');
    if (next <= MAX_AMOUNT_CENTS) state.amount = next;
  } else if (key == '*' && state.amount > 0) {
    state.amount /= 10;
  } else {
    return false;
  }
  uiDrawEntry(state);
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
      startQrCharge("");
      break;
    case '2':
      state.phone[0] = '\0';
      state.contact[0] = '\0';
      go(Screen::PHONE_NUMBER);
      break;
    case '3':
      openList(Screen::HISTORY);
      break;
    case '4':
      openList(Screen::CLIENTS);
      break;
    case '5':
      openList(Screen::REPORTS);
      break;
    case '6':
      go(Screen::SETTINGS);
      break;
    case '0':
      petReact(Reaction::LOVE);
      say(isHungry() ? "Gracias... y un cobrito?" : "Jiji! Te quiero");
      break;
    default:
      say("Elige del 1 al 6");
      break;
  }
}

void keyQrShow(char key) {
  if (state.confirm == Confirm::PAID) {
    if (key == '#') {
      finishCharge(PayType::QR, PayStatus::PAID);
      return;
    }
    if (key != '*') return;
    state.confirm = Confirm::NONE;
  } else if (state.confirm == Confirm::CANCEL) {
    if (key == '*') {
      finishCharge(PayType::QR, PayStatus::CANCELED);
      return;
    }
    if (key != '#') return;
    state.confirm = Confirm::NONE;
  } else if (key == '#') {
    state.confirm = Confirm::PAID;
    say("Revisa tu banco antes", CONFIRM_TIMEOUT_MS, false);
  } else if (key == '*') {
    state.confirm = Confirm::CANCEL;
    say("Seguro?", CONFIRM_TIMEOUT_MS, false);
  } else if (key == '0') {
    finishCharge(PayType::QR, PayStatus::PENDING);
    return;
  } else {
    return;
  }
  confirmSince = millis();
  redraw();
}

void keySettings(char key) {
  if (key != '6') state.confirm = Confirm::NONE;
  switch (key) {
    case '1':
      state.settings.demo = !state.settings.demo;
      settingsSave(state.settings);
      storageSetDemo(state.settings.demo);
      refreshSummary();
      redraw();
      if (state.settings.demo) {
        say("Modo demo: jugamos");
      } else {
        say(peyConfigured() ? "Cobros reales activos" : "Falta el token Pey");
      }
      break;
    case '2':
      state.amount = 0;
      go(Screen::GOAL);
      break;
    case '3':
      netReconnect();
      redraw();
      say("Reconectando...");
      break;
    case '4': {
      const bool ok = storageMount();
      refreshSummary();
      redraw();
      if (ok) {
        say("microSD lista!");
      } else {
        fail("No veo la microSD");
      }
      break;
    }
    case '5':
      go(Screen::INFO);
      break;
    case '6':
      if (state.confirm != Confirm::CLEAR_DEMO) {
        state.confirm = Confirm::CLEAR_DEMO;
        confirmSince = millis();
        redraw();
        say("Pulsa 6 para borrar");
      } else {
        state.confirm = Confirm::NONE;
        const bool ok = storageClearDemo();
        refreshSummary();
        redraw();
        if (ok) {
          say("Demo borrada");
        } else {
          fail("No pude borrar");
        }
      }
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
      if (editAmount(key)) break;
      if (key == '#') generateQr();
      if (key == '*') go(Screen::HOME);
      break;
    case Screen::QR_WAIT:
      if (key == '*') {
        peyCancel();
        go(Screen::QR_AMOUNT);
      }
      break;
    case Screen::QR_SHOW:
      keyQrShow(key);
      break;
    case Screen::SUCCESS:
      if (key == '#') startQrCharge("");
      if (key == '*') go(Screen::HOME);
      break;
    case Screen::PHONE_NUMBER:
      if (editPhone(key)) break;
      if (key == '*') go(Screen::HOME);
      if (key == '#') {
        if (strlen(state.phone) != PHONE_DIGITS) {
          fail("Faltan digitos");
          break;
        }
        // Si el numero es de un cliente, el cobro queda a su nombre.
        strlcpy(state.contact, state.phone, sizeof(state.contact));
        for (size_t i = 0; i < clientCount(); ++i) {
          if (strcmp(clientAt(i).phone, state.phone) == 0) {
            strlcpy(state.contact, clientAt(i).name, sizeof(state.contact));
          }
        }
        state.amount = 0;
        go(Screen::PHONE_AMOUNT);
      }
      break;
    case Screen::PHONE_AMOUNT:
      if (editAmount(key)) break;
      if (key == '*') go(Screen::PHONE_NUMBER);
      if (key == '#') {
        if (state.amount == 0) {
          fail("Pon un monto primero");
        } else {
          go(Screen::PHONE_CONFIRM);
        }
      }
      break;
    case Screen::PHONE_CONFIRM:
      if (key == '#') finishCharge(PayType::PHONE, PayStatus::PENDING);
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
    case Screen::RECORD:
      if (key == '#') settlePending(PayStatus::PAID);
      if (key == '0') settlePending(PayStatus::CANCELED);
      if (key == '*') go(Screen::HISTORY);
      break;
    case Screen::CLIENTS: {
      size_t index;
      if (pickRow(key, clientCount(), index)) {
        state.clientIndex = index;
        go(Screen::CLIENT);
      } else if (key == '0') {
        state.phone[0] = '\0';
        go(Screen::CLIENT_ADD);
      } else if (key == '#') {
        nextPage(clientCount());
      } else if (key == '*') {
        go(Screen::HOME);
      }
      break;
    }
    case Screen::CLIENT:
      if (key == '*') go(Screen::CLIENTS);
      if (state.clientIndex >= clientCount()) break;
      if (key == '#') startQrCharge(clientAt(state.clientIndex).name);
      if (key == '0') {
        const Contact& client = clientAt(state.clientIndex);
        strlcpy(state.phone, client.phone, sizeof(state.phone));
        strlcpy(state.contact, client.name, sizeof(state.contact));
        state.amount = 0;
        go(Screen::PHONE_AMOUNT);
      }
      break;
    case Screen::CLIENT_ADD:
      if (editPhone(key)) break;
      if (key == '*') go(Screen::CLIENTS);
      if (key == '#') {
        if (strlen(state.phone) != PHONE_DIGITS) {
          fail("Faltan digitos");
        } else if (!clientAdd(state.phone)) {
          fail(storageReady() ? "Ese numero ya existe" : "No veo la microSD");
        } else {
          openList(Screen::CLIENTS);
          petReact(Reaction::LOVE);
          say("Cliente guardado!");
        }
      }
      break;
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
    case Screen::GOAL:
      if (editAmount(key)) break;
      if (key == '*') go(Screen::SETTINGS);
      if (key == '#' && state.amount > 0) {
        state.settings.goalCents = state.amount;
        settingsSave(state.settings);
        go(Screen::SETTINGS);
        petReact(Reaction::LOVE);
        say("Meta guardada!");
      }
      break;
    case Screen::INFO:
      if (key == '*') go(Screen::SETTINGS);
      break;
  }
}

void onKey(const KeyEvent& event) {
  lastKeyAt = millis();
  if (event.longPress) {
    // Mantener * regresa al inicio, salvo con un QR en curso.
    if (event.key == '*' && state.screen != Screen::HOME &&
        state.screen != Screen::QR_WAIT && state.screen != Screen::QR_SHOW) {
      go(Screen::HOME);
    }
    return;
  }
  if (petSleeping()) {
    petSetSleeping(false);
    petReact(Reaction::WAKE);
    say("Ya desperte!");
  } else {
    petReact(Reaction::KEY);
  }
  handleKey(event.key);
}

// ------------------------------------------------------- Tareas periodicas

void updateQr(uint32_t now) {
  if (state.screen != Screen::QR_WAIT) return;
  QrError error = QrError::NONE;
  if (state.settings.demo) {
    if (now - screenSince < DEMO_WAIT_MS) return;
    const String payload =
        "TamaCoDi DEMO - NO ES UN COBRO REAL - " + uiMoney(state.amount);
    if (!qrBuild(payload.c_str())) error = QrError::TOO_LARGE;
  } else if (!peyPoll(error)) {
    return;
  }
  lastKeyAt = now;
  if (error == QrError::NONE) {
    go(Screen::QR_SHOW);
    petReact(Reaction::WAKE);
  } else {
    go(Screen::QR_AMOUNT);
    fail(qrErrorText(error));
  }
}

void updateBubble(uint32_t now) {
  if (petSleeping()) return;
  if (bubbleUntil && static_cast<int32_t>(now - bubbleUntil) >= 0) {
    bubbleUntil = 0;
    lastChatter = now;
    uiSetBubble(defaultLine(), true);
    return;
  }
  // En el inicio Codi conversa solo.
  if (state.screen != Screen::HOME || bubbleUntil ||
      now - lastChatter < CHATTER_MS) {
    return;
  }
  lastChatter = now;
  String line;
  switch (chatterIndex++ % 5) {
    case 0:
      line = state.summary.todayCents >= state.settings.goalCents
                 ? String("Meta cumplida!")
                 : "Faltan " + uiMoney(state.settings.goalCents -
                                       state.summary.todayCents);
      break;
    case 1:
      line = state.summary.pendingCount
                 ? String(state.summary.pendingCount) + " cobros pendientes"
                 : String("Nada pendiente!");
      break;
    case 2:
      line = "Pulsa 0 y acariciame";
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
  const WifiState wifi = netState();
  const bool sd = storageReady();
  const bool timeOk = time(nullptr) > 1700000000;
  if (timeOk != shownTime) {
    // Con hora de internet se puede saber que cobros son de hoy.
    shownTime = timeOk;
    refreshSummary();
    uiDrawStats(state);
  }
  if (wifi != shownWifi || sd != shownSd) {
    shownWifi = wifi;
    shownSd = sd;
    uiDrawHeader(state);
    if (state.screen == Screen::SETTINGS) uiDrawContent(state);
  }
  if (state.screen == Screen::INFO) uiDrawContent(state);
}

void updatePet(uint32_t now) {
  if (now - lastSatietyTick >= SATIETY_STEP_MS) {
    lastSatietyTick = now;
    if (state.satiety > 0) {
      --state.satiety;
      petSetHungry(isHungry());
      uiDrawStats(state);
    }
  }
  const bool canSleep = state.screen != Screen::QR_SHOW &&
                        state.screen != Screen::QR_WAIT;
  if (!petSleeping() && canSleep && now - lastKeyAt >= SLEEP_AFTER_MS) {
    petSetSleeping(true);
    uiSetBubble("Zzz...", true);
    bubbleUntil = 0;
  }
  if (now - lastPetFrame >= PET_FRAME_MS) {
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
    state.confirm = Confirm::NONE;
    redraw();
  }
  if (state.screen == Screen::SUCCESS &&
      now - screenSince >= SUCCESS_TIMEOUT_MS) {
    go(Screen::HOME);
  }
}

// --------------------------------------------- Pruebas por el puerto serie

// Envia la imagen actual comprimida, para revisarla desde la computadora.
void sendScreenshot() {
  petRender(millis(), PET_X, PET_Y, C_PANEL, &uiCanvas(), false);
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

// Las teclas tambien se pueden escribir en el Monitor Serie.
// H = mantener *, S = captura, ? = estado.
void processSerialInput() {
  if (!Serial.available()) return;
  const char c = Serial.read();
  if (SERIAL_TEST_KEYS &&
      ((c >= '0' && c <= '9') || c == '*' || c == '#')) {
    onKey({c, false});
  } else if (SERIAL_TEST_KEYS && c == 'H') {
    onKey({'*', true});
  } else if (c == 'S') {
    sendScreenshot();
  } else if (c == '?') {
    Serial.printf(
        "STATE screen=%u demo=%d amount=%lu records=%u sd=%d wifi=%u "
        "heap=%lu psram=%lu fps=%u cuadro_ms=%lu\n",
        static_cast<unsigned>(state.screen), state.settings.demo,
        static_cast<unsigned long>(state.amount),
        static_cast<unsigned>(recordCount()), storageReady(),
        static_cast<unsigned>(netState()),
        static_cast<unsigned long>(ESP.getFreeHeap()),
        static_cast<unsigned long>(ESP.getFreePsram()), petFps,
        static_cast<unsigned long>(petFrameMs));
  }
}

// ------------------------------------------------------------------ Inicio

void showSplash() {
  tft.fillScreen(C_BG);
  petSetActivity(Activity::PARTY);
  const char* title = "TamaCoDi";
  tft.setFreeFont(&FreeSansBold24pt7b);
  int16_t x = (SCREEN_W - tft.textWidth(title)) / 2;
  tft.setTextDatum(ML_DATUM);

  const uint32_t start = millis();
  uint8_t letters = 0;
  while (millis() - start < 2200) {
    const float t = (millis() - start) / 1000.0f;
    // Codi cae desde arriba y rebota hasta quedarse quieto.
    const float fall = t < 0.45f
                           ? t / 0.45f
                           : 1.0f - fabsf(sinf((t - 0.45f) * 9)) * 0.18f *
                                        max(0.0f, 1.0f - (t - 0.45f));
    const int16_t y = -20 + static_cast<int16_t>(70 * fall);
    petRender(millis(), (SCREEN_W - PET_W) / 2, y, C_BG, nullptr, true);
    if (letters < strlen(title) && t > 0.5f + letters * 0.09f) {
      const char letter[2] = {title[letters], '\0'};
      tft.setTextColor(letters < 4 ? C_MINT : C_TEXT, C_BG);
      tft.drawString(letter, x, 232);
      x += tft.textWidth(letter);
      ++letters;
    }
    delay(20);
  }
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_MUTED, C_BG);
  tft.drawString("Tu mascota de cobros", SCREEN_W / 2, 280, 4);
  delay(500);
}

void setup() {
  Serial.begin(115200);
  // Sin computadora conectada, imprimir no debe detener la aplicacion.
  Serial.setTxTimeoutMs(5);
  delay(300);
  Serial.println("Iniciando TamaCoDi...");

  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // alimenta la microSD (pin Ve)
  // La tarjeta debe ignorar el bus mientras se inicia la pantalla.
  pinMode(SD_CS_PIN, OUTPUT);
  digitalWrite(SD_CS_PIN, HIGH);
  keypadBegin();

  tft.init();
  tft.setRotation(1);
  if (!uiBegin(tft) || !petBegin(tft)) {
    tft.fillScreen(C_BG);
    tft.setTextColor(C_CORAL, C_BG);
    tft.drawString("Sin memoria para la pantalla", 20, 150, 4);
    Serial.println("ERROR: sin memoria para la pantalla.");
    while (true) delay(1000);
  }

  settingsLoad(state.settings, peyConfigured());
  showSplash();
  if (!storageBegin(tft.getSPIinstance(), state.settings.demo)) {
    Serial.println("AVISO: microSD no disponible.");
  }
  netBegin();

  refreshSummary();
  petSetHungry(isHungry());
  shownSd = storageReady();
  shownWifi = netState();
  lastKeyAt = lastSatietyTick = millis();
  go(Screen::HOME);
  petReact(Reaction::WAKE);
  Serial.println("TamaCoDi listo.");
}

void loop() {
  KeyEvent event;
  if (keypadPoll(event)) onKey(event);
  processSerialInput();

  const uint32_t now = millis();
  updateQr(now);
  updateTimeouts(millis());
  updateStatus(millis());
  updateBubble(millis());
  updatePet(millis());
  uiAnimate(state, millis(), millis() - screenSince);
  delay(2);
}
