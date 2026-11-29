#include "ui.h"

#include <math.h>
#include <time.h>

#include "blit.h"
#include "payments.h"
#include "theme.h"

namespace {

TFT_eSPI* screen = nullptr;
TFT_eSprite* canvas = nullptr;
char bubbleText[48] = "";

const GFXfont* const F_SMALL = &FreeSans9pt7b;
const GFXfont* const F_BOLD = &FreeSansBold9pt7b;
const GFXfont* const F_TITLE = &FreeSansBold12pt7b;
const GFXfont* const F_BIG = &FreeSansBold18pt7b;
const GFXfont* const F_HUGE = &FreeSansBold24pt7b;

constexpr int16_t MID_X = CONTENT_X + CONTENT_W / 2;

struct Hint {
  const char* key;
  const char* label;
};

// ---------------------------------------------------------------- Basicos

void flushArea(int16_t x, int16_t y, int16_t w, int16_t h) {
  blit(*screen, *canvas, x, y, w, h, x, y);
}

void text(const String& value, int16_t x, int16_t y, const GFXfont* font,
          uint16_t color, uint8_t datum = ML_DATUM) {
  canvas->setFreeFont(font);
  canvas->setTextColor(color);
  canvas->setTextDatum(datum);
  canvas->drawString(value, x, y);
}

// Fuente compacta integrada.
void tiny(const String& value, int16_t x, int16_t y, uint16_t color,
          uint8_t datum = ML_DATUM) {
  canvas->setTextColor(color);
  canvas->setTextDatum(datum);
  canvas->drawString(value, x, y, 2);
}

// Usa la fuente mas grande que quepa en el ancho.
void fitted(const String& value, int16_t x, int16_t y, int16_t width,
            uint16_t color) {
  const GFXfont* fonts[] = {F_HUGE, F_BIG, F_TITLE, F_BOLD};
  const GFXfont* chosen = F_BOLD;
  for (const GFXfont* font : fonts) {
    canvas->setFreeFont(font);
    if (canvas->textWidth(value) <= width) {
      chosen = font;
      break;
    }
  }
  text(value, x, y, chosen, color, MC_DATUM);
}

void card(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t fill,
          uint16_t edge) {
  canvas->fillRoundRect(x, y, w, h, 10, fill);
  canvas->drawRoundRect(x, y, w, h, 10, edge);
}

void chip(int16_t x, int16_t y, int16_t w, const String& label,
          uint16_t fill, uint16_t color) {
  canvas->fillRoundRect(x, y - 10, w, 20, 10, fill);
  tiny(label, x + w / 2, y + 1, color, MC_DATUM);
}

void bar(int16_t x, int16_t y, int16_t w, int16_t h, float ratio,
         uint16_t color) {
  canvas->fillRoundRect(x, y, w, h, h / 2, C_DARK);
  const int filled = w * constrain(ratio, 0.0f, 1.0f);
  if (filled >= h) {
    canvas->fillRoundRect(x, y, filled, h, h / 2, color);
  } else if (filled > 0) {
    canvas->fillCircle(x + h / 2, y + h / 2, h / 2, color);
  }
}

void button(int16_t y, const char* label, bool enabled, uint16_t color) {
  card(CONTENT_X + 24, y, CONTENT_W - 48, 40, enabled ? color : C_PANEL_HI,
       enabled ? color : C_EDGE);
  text(label, MID_X, y + 20, F_BOLD, enabled ? C_DARK : C_MUTED, MC_DATUM);
}

String phoneText(const char* digits, bool placeholders) {
  String out;
  const size_t length = strlen(digits);
  for (size_t i = 0; i < PHONE_DIGITS; ++i) {
    if (i == 2 || i == 6) out += ' ';
    if (i < length) {
      out += digits[i];
    } else if (placeholders) {
      out += '-';
    }
  }
  return out;
}

String dateText(uint32_t epoch) {
  if (!epoch) return "sin hora";
  const time_t value = epoch;
  tm local;
  localtime_r(&value, &local);
  char out[16];
  strftime(out, sizeof(out), "%d/%m %H:%M", &local);
  return out;
}

uint16_t statusColor(PayStatus status) {
  if (status == PayStatus::PAID) return C_MINT;
  return status == PayStatus::PENDING ? C_GOLD : C_CORAL;
}

float goalRatio(const AppState& state) {
  return state.settings.goalCents
             ? static_cast<float>(state.summary.todayCents) /
                   state.settings.goalCents
             : 0;
}

bool timeKnown() { return time(nullptr) > 1700000000; }

// ------------------------------------------------------------- Encabezado

uint16_t accentFor(Screen s) {
  switch (s) {
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_AMOUNT:
    case Screen::PHONE_CONFIRM:
      return C_SKY;
    case Screen::HISTORY:
    case Screen::RECORD:
      return C_GOLD;
    case Screen::CLIENTS:
    case Screen::CLIENT:
    case Screen::CLIENT_ADD:
      return C_VIOLET;
    case Screen::REPORTS:
      return C_ORANGE;
    case Screen::SETTINGS:
    case Screen::GOAL:
    case Screen::INFO:
      return C_PINK;
    default:
      return C_MINT;
  }
}

String titleFor(const AppState& state) {
  const size_t count = state.screen == Screen::CLIENTS ? clientCount()
                                                       : recordCount();
  const size_t pages = max<size_t>(1, (count + ROWS_PER_PAGE - 1) /
                                          ROWS_PER_PAGE);
  switch (state.screen) {
    case Screen::QR_AMOUNT:
      return "Cobro QR";
    case Screen::QR_WAIT:
      return "Generando";
    case Screen::QR_SHOW:
      return "Cobra " + uiMoney(state.amount);
    case Screen::SUCCESS:
      return "Listo";
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_AMOUNT:
    case Screen::PHONE_CONFIRM:
      return "Por telefono";
    case Screen::HISTORY:
      return "Historial " + String(state.page + 1) + "/" + String(pages);
    case Screen::RECORD:
      return "Cobro #" + String(state.recordId);
    case Screen::CLIENTS:
      return "Clientes " + String(state.page + 1) + "/" + String(pages);
    case Screen::CLIENT:
      return "Cliente";
    case Screen::CLIENT_ADD:
      return "Nuevo cliente";
    case Screen::REPORTS:
      return "Reportes " + String(state.page + 1) + "/" + String(REPORT_PAGES);
    case Screen::SETTINGS:
      return "Ajustes";
    case Screen::GOAL:
      return "Meta del dia";
    case Screen::INFO:
      return "Informacion";
    default:
      return "";
  }
}

void renderHeader(const AppState& state) {
  canvas->fillRect(0, 0, SCREEN_W, HEADER_H, C_PANEL);
  canvas->fillRect(0, HEADER_H - 2, SCREEN_W, 2, accentFor(state.screen));
  if (state.screen == Screen::HOME) {
    text("Tama", 12, 17, F_TITLE, C_MINT);
    canvas->setFreeFont(F_TITLE);
    text("CoDi", 12 + canvas->textWidth("Tama"), 17, F_TITLE, C_TEXT);
  } else {
    text(titleFor(state), 12, 17, F_TITLE, C_TEXT);
  }

  if (state.settings.demo) chip(300, 17, 54, "DEMO", C_CORAL, C_DARK);
  chip(362, 17, 48, "Nv " + String(petLevel(state.summary.xp)), C_VIOLET,
       C_DARK);

  const WifiState wifi = netState();
  const uint16_t wifiColor = wifi == WifiState::CONNECTED    ? C_MINT
                             : wifi == WifiState::CONNECTING ? C_GOLD
                                                             : C_CORAL;
  for (int i = 0; i < 4; ++i) {
    const int h = 5 + i * 4;
    const bool lit = wifi == WifiState::CONNECTED || i == 0;
    canvas->fillRect(420 + i * 6, 26 - h, 4, h, lit ? wifiColor : C_EDGE);
  }

  const uint16_t sdColor = storageReady() ? C_MINT : C_CORAL;
  canvas->fillRoundRect(452, 7, 18, 21, 3, sdColor);
  canvas->fillTriangle(452, 7, 457, 7, 452, 12, C_PANEL);
  tiny("SD", 461, 20, C_DARK, MC_DATUM);
}

// -------------------------------------------------------------------- Pie

void hintsFor(const AppState& state, Hint (&hints)[4]) {
  switch (state.screen) {
    case Screen::HOME:
      hints[0] = {"1-6", "Abrir"};
      hints[1] = {"0", "Acariciar a Codi"};
      break;
    case Screen::QR_AMOUNT:
      hints[0] = {"#", "Generar QR"};
      hints[1] = {"*", "Borrar"};
      hints[2] = {"*", "Mantener: inicio"};
      break;
    case Screen::QR_WAIT:
      hints[0] = {"*", "Cancelar"};
      break;
    case Screen::QR_SHOW:
      if (state.confirm == Confirm::PAID) {
        hints[0] = {"#", "Si, ya me pagaron"};
        hints[1] = {"*", "No, volver"};
      } else if (state.confirm == Confirm::CANCEL) {
        hints[0] = {"*", "Si, cancelar"};
        hints[1] = {"#", "No, volver"};
      } else {
        hints[0] = {"#", "Pagado"};
        hints[1] = {"0", "Dejar pendiente"};
        hints[2] = {"*", "Cancelar"};
      }
      break;
    case Screen::SUCCESS:
      hints[0] = {"#", "Otro cobro"};
      hints[1] = {"*", "Inicio"};
      break;
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_AMOUNT:
      hints[0] = {"#", "Siguiente"};
      hints[1] = {"*", "Borrar / volver"};
      break;
    case Screen::PHONE_CONFIRM:
      hints[0] = {"#", "Registrar"};
      hints[1] = {"*", "Volver"};
      break;
    case Screen::HISTORY:
      hints[0] = {"1-5", "Ver"};
      hints[1] = {"#", "Mas"};
      hints[2] = {"*", "Volver"};
      break;
    case Screen::RECORD: {
      const Record* record = recordById(state.recordId);
      if (record && record->status == PayStatus::PENDING) {
        hints[0] = {"#", "Marcar pagado"};
        hints[1] = {"0", "Cancelar cobro"};
        hints[2] = {"*", "Volver"};
      } else {
        hints[0] = {"*", "Volver"};
      }
      break;
    }
    case Screen::CLIENTS:
      hints[0] = {"1-5", "Elegir"};
      hints[1] = {"0", "Nuevo"};
      hints[2] = {"#", "Mas"};
      hints[3] = {"*", "Volver"};
      break;
    case Screen::CLIENT:
      hints[0] = {"#", "Cobrar con QR"};
      hints[1] = {"0", "Por telefono"};
      hints[2] = {"*", "Volver"};
      break;
    case Screen::CLIENT_ADD:
    case Screen::GOAL:
      hints[0] = {"#", "Guardar"};
      hints[1] = {"*", "Borrar / volver"};
      break;
    case Screen::REPORTS:
      hints[0] = {"#", "Siguiente"};
      hints[1] = {"*", "Volver"};
      break;
    case Screen::SETTINGS:
      hints[0] = {"1-6", "Cambiar"};
      hints[1] = {"*", "Volver"};
      break;
    case Screen::INFO:
      hints[0] = {"*", "Volver"};
      break;
  }
}

void renderFooter(const AppState& state) {
  Hint hints[4] = {};
  hintsFor(state, hints);
  canvas->fillRect(0, FOOTER_Y, SCREEN_W, SCREEN_H - FOOTER_Y, C_DARK);
  int16_t x = 10;
  for (const Hint& hint : hints) {
    if (!hint.key) continue;
    const int16_t keyWidth = canvas->textWidth(hint.key, 2) + 12;
    canvas->fillRoundRect(x, FOOTER_Y + 3, keyWidth, 18, 5, C_GOLD);
    tiny(hint.key, x + keyWidth / 2, FOOTER_Y + 13, C_DARK, MC_DATUM);
    x += keyWidth + 6;
    tiny(hint.label, x, FOOTER_Y + 13, C_MUTED);
    x += canvas->textWidth(hint.label, 2) + 18;
  }
}

// ---------------------------------------------------------- Panel mascota

void renderBubble() {
  const int16_t x = PANEL_X + 6, y = PANEL_Y + 5, w = PANEL_W - 12, h = 46;
  canvas->fillRect(PANEL_X + 2, PANEL_Y + 2, PANEL_W - 4, PET_Y - PANEL_Y - 2,
                   C_PANEL);
  if (!bubbleText[0]) return;
  canvas->fillRoundRect(x, y, w, h, 12, C_TEXT);
  canvas->fillTriangle(x + w / 2 - 8, y + h - 1, x + w / 2 + 8, y + h - 1,
                       x + w / 2 + 2, y + h + 6, C_TEXT);

  // Reparte el texto en un maximo de dos lineas.
  canvas->setFreeFont(F_SMALL);
  const String full(bubbleText);
  if (canvas->textWidth(full) <= w - 10) {
    text(full, x + w / 2, y + h / 2, F_SMALL, C_DARK, MC_DATUM);
    return;
  }
  int split = -1;
  for (int i = full.indexOf(' '); i >= 0; i = full.indexOf(' ', i + 1)) {
    if (canvas->textWidth(full.substring(0, i)) > w - 10) break;
    split = i;
  }
  const String first = split < 0 ? full : full.substring(0, split);
  const String second = split < 0 ? String() : full.substring(split + 1);
  text(first, x + w / 2, y + 13, F_SMALL, C_DARK, MC_DATUM);
  text(second, x + w / 2, y + 33, F_SMALL, C_DARK, MC_DATUM);
}

void renderStats(const AppState& state) {
  const int16_t x = PANEL_X + 8, y = PET_Y + PET_H + 3;
  canvas->fillRect(PANEL_X + 2, y, PANEL_W - 4, PANEL_Y + PANEL_H - y - 2,
                   C_PANEL);
  const uint16_t energy = state.satiety >= 50   ? C_MINT
                          : state.satiety >= 25 ? C_GOLD
                                                : C_CORAL;
  tiny("Energia", x, y + 9, C_MUTED);
  bar(x + 58, y + 5, 102, 9, state.satiety / 100.0f, energy);

  const uint8_t level = petLevel(state.summary.xp);
  const uint32_t from = levelStartXp(level), to = levelStartXp(level + 1);
  tiny("Nivel " + String(level), x, y + 27, C_MUTED);
  bar(x + 58, y + 23, 102, 9,
      static_cast<float>(state.summary.xp - from) / (to - from), C_VIOLET);
}

void renderPanel(const AppState& state) {
  card(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C_PANEL, C_EDGE);
  renderBubble();
  renderStats(state);
}

// El QR ocupa toda la altura a la izquierda para que cada modulo sea lo mas
// grande posible; monto, mascota y teclas quedan a la derecha.
void renderQrScreen(const AppState& state) {
  constexpr int16_t AREA_W = PANEL_X - 2;
  constexpr int16_t SIDE_X = PANEL_X + PANEL_W / 2;
  constexpr int16_t AREA_MID = AREA_W / 2;

  canvas->fillRect(0, 0, AREA_W, SCREEN_H, C_WHITE);
  const uint8_t size = qrSize();
  if (size) {
    const int scale = max(1, min<int>(AREA_W, SCREEN_H) / size);
    const int dimension = size * scale;
    const int x = (AREA_W - dimension) / 2;
    const int y = (SCREEN_H - dimension) / 2;
    for (uint8_t row = 0; row < size; ++row) {
      for (uint8_t column = 0; column < size; ++column) {
        if (qrModule(row, column)) {
          canvas->fillRect(x + column * scale, y + row * scale, scale, scale,
                           C_BLACK);
        }
      }
    }
  } else {
    text("QR no disponible", AREA_MID, 160, F_BOLD, C_CORAL, MC_DATUM);
  }

  if (state.settings.demo) {
    fitted(uiMoney(state.amount), SIDE_X - 28, 21, PANEL_W - 62, C_GOLD);
    chip(SCREEN_W - 58, 21, 52, "DEMO", C_CORAL, C_DARK);
  } else {
    fitted(uiMoney(state.amount), SIDE_X, 21, PANEL_W - 6, C_GOLD);
  }
  card(PANEL_X, PANEL_Y, PANEL_W, 212, C_PANEL, C_EDGE);
  renderBubble();

  Hint hints[4] = {};
  hintsFor(state, hints);
  int16_t y = 268;
  for (const Hint& hint : hints) {
    if (!hint.key) continue;
    canvas->fillRoundRect(PANEL_X + 4, y - 9, 22, 18, 5, C_GOLD);
    tiny(hint.key, PANEL_X + 15, y + 1, C_DARK, MC_DATUM);
    tiny(hint.label, PANEL_X + 34, y + 1, C_TEXT);
    y += 20;
  }

  if (state.confirm == Confirm::PAID) {
    card(10, 106, AREA_W - 20, 108, C_PANEL, C_MINT);
    text("Revisa tu banco", AREA_MID, 129, F_TITLE, C_MINT, MC_DATUM);
    tiny("TamaCoDi no verifica el pago.", AREA_MID, 156, C_TEXT, MC_DATUM);
    text("# = Ya me pagaron", AREA_MID, 186, F_BOLD, C_GOLD, MC_DATUM);
  } else if (state.confirm == Confirm::CANCEL) {
    card(10, 106, AREA_W - 20, 108, C_PANEL, C_CORAL);
    text("Cancelar cobro?", AREA_MID, 136, F_TITLE, C_CORAL, MC_DATUM);
    text("* = Si, cancelar", AREA_MID, 182, F_BOLD, C_GOLD, MC_DATUM);
  }
}

// ----------------------------------------------------------------- Iconos

void drawIcon(uint8_t index, int16_t x, int16_t y, uint16_t color) {
  switch (index) {
    case 0:  // QR
      for (const auto& corner : {std::pair<int, int>{-17, -17},
                                 std::pair<int, int>{3, -17},
                                 std::pair<int, int>{-17, 3}}) {
        canvas->fillRect(x + corner.first, y + corner.second, 14, 14, color);
        canvas->fillRect(x + corner.first + 3, y + corner.second + 3, 8, 8,
                         C_PANEL);
        canvas->fillRect(x + corner.first + 5, y + corner.second + 5, 4, 4,
                         color);
      }
      canvas->fillRect(x + 3, y + 3, 5, 5, color);
      canvas->fillRect(x + 12, y + 3, 5, 5, color);
      canvas->fillRect(x + 8, y + 8, 4, 4, color);
      canvas->fillRect(x + 3, y + 12, 5, 5, color);
      canvas->fillRect(x + 12, y + 12, 5, 5, color);
      break;
    case 1:  // Telefono
      canvas->fillRoundRect(x - 12, y - 19, 24, 38, 5, color);
      canvas->fillRect(x - 9, y - 14, 18, 25, C_PANEL);
      text("$", x, y - 2, F_BOLD, color, MC_DATUM);
      canvas->fillCircle(x, y + 15, 2, C_PANEL);
      break;
    case 2:  // Reloj
      canvas->fillCircle(x, y, 18, color);
      canvas->fillCircle(x, y, 14, C_PANEL);
      canvas->fillRect(x - 1, y - 10, 3, 12, C_TEXT);
      canvas->fillRect(x, y, 10, 3, C_TEXT);
      break;
    case 3:  // Personas
      canvas->fillCircle(x - 8, y - 8, 7, color);
      canvas->fillRoundRect(x - 19, y + 2, 22, 15, 7, color);
      canvas->fillCircle(x + 10, y - 5, 6, C_TEXT);
      canvas->fillRoundRect(x + 1, y + 5, 18, 12, 6, C_TEXT);
      break;
    case 4:  // Barras
      canvas->fillRoundRect(x - 17, y + 2, 9, 15, 2, color);
      canvas->fillRoundRect(x - 4, y - 8, 9, 25, 2, C_TEXT);
      canvas->fillRoundRect(x + 9, y - 18, 9, 35, 2, color);
      break;
    default:  // Engrane
      for (int i = 0; i < 8; ++i) {
        const float a = i * PI / 4;
        canvas->fillCircle(x + cosf(a) * 15, y + sinf(a) * 15, 4, color);
      }
      canvas->fillCircle(x, y, 14, color);
      canvas->fillCircle(x, y, 6, C_PANEL);
      break;
  }
}

// --------------------------------------------------------------- Pantallas

void renderHome() {
  const char* labels[] = {"Cobro QR",  "Por telefono", "Historial",
                          "Clientes",  "Reportes",     "Ajustes"};
  const uint16_t colors[] = {C_MINT, C_SKY, C_GOLD,
                             C_VIOLET, C_ORANGE, C_PINK};
  for (uint8_t i = 0; i < 6; ++i) {
    const int16_t x = CONTENT_X + (i % 2) * 145;
    const int16_t y = CONTENT_Y + (i / 2) * 85;
    card(x, y, 139, 79, C_PANEL, C_EDGE);
    canvas->fillRoundRect(x + 24, y + 75, 91, 4, 2, colors[i]);
    canvas->fillCircle(x + 18, y + 18, 11, colors[i]);
    text(String(i + 1), x + 18, y + 18, F_BOLD, C_DARK, MC_DATUM);
    drawIcon(i, x + 74, y + 30, colors[i]);
    text(labels[i], x + 69, y + 62, F_BOLD, C_TEXT, MC_DATUM);
  }
}

void renderAmountEntry(const AppState& state) {
  card(CONTENT_X + 10, 80, CONTENT_W - 20, 70, C_DARK,
       accentFor(state.screen));
  fitted(uiMoney(state.amount), MID_X, 116, CONTENT_W - 40,
         state.amount ? C_GOLD : C_MUTED);
  const char* label = state.screen == Screen::QR_AMOUNT ? "#  Generar QR"
                      : state.screen == Screen::GOAL    ? "#  Guardar meta"
                                                        : "#  Siguiente";
  button(198, label, state.amount > 0, accentFor(state.screen));
}

void renderPhoneEntry(const AppState& state) {
  card(CONTENT_X + 10, 90, CONTENT_W - 20, 66, C_DARK,
       accentFor(state.screen));
  fitted(phoneText(state.phone, true), MID_X, 123, CONTENT_W - 36,
         state.phone[0] ? C_TEXT : C_MUTED);
  const size_t length = strlen(state.phone);
  for (size_t i = 0; i < PHONE_DIGITS; ++i) {
    canvas->fillCircle(MID_X - 90 + i * 20, 176, 5,
                       i < length ? accentFor(state.screen) : C_EDGE);
  }
  button(204,
         state.screen == Screen::CLIENT_ADD ? "#  Guardar" : "#  Siguiente",
         length == PHONE_DIGITS, accentFor(state.screen));
}

void renderEntryScreen(const AppState& state) {
  switch (state.screen) {
    case Screen::QR_AMOUNT:
      text("Monto a cobrar", MID_X, 62, F_BOLD, C_MUTED, MC_DATUM);
      tiny(state.contact[0] ? "Cliente: " + String(state.contact)
                            : String("Cobro sin cliente"),
           MID_X, 172, C_TEXT, MC_DATUM);
      tiny(state.settings.demo ? "MODO DEMO: no es un cobro real"
                               : "Cobro real con Pey / CoDi",
           MID_X, 262, state.settings.demo ? C_CORAL : C_MUTED, MC_DATUM);
      renderAmountEntry(state);
      break;
    case Screen::PHONE_AMOUNT:
      text("Monto a cobrar", MID_X, 62, F_BOLD, C_MUTED, MC_DATUM);
      tiny("A: " + phoneText(state.phone, false), MID_X, 172, C_TEXT,
           MC_DATUM);
      renderAmountEntry(state);
      break;
    case Screen::GOAL:
      text("Cuanto quieres vender?", MID_X, 62, F_BOLD, C_MUTED, MC_DATUM);
      tiny("Actual: " + uiMoney(state.settings.goalCents), MID_X, 172, C_TEXT,
           MC_DATUM);
      renderAmountEntry(state);
      break;
    case Screen::PHONE_NUMBER:
      text("Numero a 10 digitos", MID_X, 66, F_BOLD, C_MUTED, MC_DATUM);
      renderPhoneEntry(state);
      break;
    default:
      text("Telefono del cliente", MID_X, 66, F_BOLD, C_MUTED, MC_DATUM);
      renderPhoneEntry(state);
      tiny("El nombre se edita en clientes.csv", MID_X, 266, C_MUTED,
           MC_DATUM);
      break;
  }
}

void renderSuccessAmount(const AppState& state, float progress) {
  canvas->fillRect(CONTENT_X + 10, 100, CONTENT_W - 20, 52, C_PANEL);
  const uint32_t shown = state.lastCents * constrain(progress, 0.0f, 1.0f);
  fitted(uiMoney(shown), MID_X, 126, CONTENT_W - 30, C_GOLD);
}

void renderSuccess(const AppState& state) {
  const char* title = state.lastStatus == PayStatus::PAID      ? "COBRADO!"
                      : state.lastStatus == PayStatus::PENDING ? "PENDIENTE"
                                                               : "CANCELADO";
  fitted(title, MID_X, 74, CONTENT_W - 30, statusColor(state.lastStatus));
  renderSuccessAmount(state, 1);
  tiny(state.lastSaved ? "Guardado en la microSD"
                       : "NO se guardo: revisa la microSD",
       MID_X, 166, state.lastSaved ? C_MUTED : C_CORAL, MC_DATUM);
  const Record* last = recordCount() ? &recordNewest(0) : nullptr;
  if (last && last->type == PayType::PHONE &&
      state.lastStatus == PayStatus::PENDING) {
    tiny("La solicitud aun no se envia sola.", MID_X, 186, C_GOLD, MC_DATUM);
  } else if (state.settings.demo) {
    tiny("Cobro de demostracion", MID_X, 186, C_CORAL, MC_DATUM);
  }
  tiny("Meta de hoy", CONTENT_X + 18, 220, C_MUTED);
  tiny(String(static_cast<int>(goalRatio(state) * 100)) + "%",
       CONTENT_X + CONTENT_W - 18, 220, C_TEXT, MR_DATUM);
  bar(CONTENT_X + 18, 234, CONTENT_W - 36, 18, goalRatio(state), C_MINT);
  tiny(uiMoney(state.summary.todayCents) + " de " +
           uiMoney(state.settings.goalCents),
       MID_X, 270, C_MUTED, MC_DATUM);
}

void renderPhoneConfirm(const AppState& state) {
  text("Solicitud de cobro", MID_X, 66, F_BOLD, C_MUTED, MC_DATUM);
  fitted(uiMoney(state.amount), MID_X, 112, CONTENT_W - 30, C_GOLD);
  text(phoneText(state.phone, false), MID_X, 154, F_TITLE, C_TEXT, MC_DATUM);
  if (strcmp(state.contact, state.phone) != 0 && state.contact[0]) {
    tiny(state.contact, MID_X, 178, C_MUTED, MC_DATUM);
  }
  button(194, "#  Registrar", true, C_SKY);
  tiny("Se guarda como pendiente.", MID_X, 252, C_GOLD, MC_DATUM);
  tiny("TamaCoDi aun no la envia.", MID_X, 270, C_GOLD, MC_DATUM);
}

void emptyList(const char* title, const char* detail) {
  card(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, C_PANEL, C_EDGE);
  text(title, MID_X, 150, F_TITLE, C_TEXT, MC_DATUM);
  tiny(detail, MID_X, 184, C_MUTED, MC_DATUM);
}

void renderHistory(const AppState& state) {
  if (!recordCount()) {
    emptyList("Sin cobros todavia", "Pulsa * y haz el primero");
    return;
  }
  for (uint8_t i = 0; i < ROWS_PER_PAGE; ++i) {
    const size_t index = state.page * ROWS_PER_PAGE + i;
    if (index >= recordCount()) break;
    const Record& record = recordNewest(index);
    const int16_t y = CONTENT_Y + i * 50;
    card(CONTENT_X, y, CONTENT_W, 47, C_PANEL, C_EDGE);
    canvas->fillCircle(CONTENT_X + 18, y + 23, 11, C_GOLD);
    text(String(i + 1), CONTENT_X + 18, y + 23, F_BOLD, C_DARK, MC_DATUM);
    text(uiMoney(record.cents), CONTENT_X + 38, y + 15, F_BOLD, C_TEXT);
    String detail = String(payTypeName(record.type)) + "  " +
                    dateText(record.epoch);
    tiny(detail, CONTENT_X + 38, y + 34, C_MUTED);
    const char* status = record.status == PayStatus::PAID      ? "Pagado"
                         : record.status == PayStatus::PENDING ? "Pendiente"
                                                               : "Cancelado";
    chip(CONTENT_X + CONTENT_W - 82, y + 15, 74, status,
         statusColor(record.status), C_DARK);
    if (!record.saved) {
      tiny("sin guardar", CONTENT_X + CONTENT_W - 10, y + 34, C_CORAL,
           MR_DATUM);
    }
  }
}

void renderRecord(const AppState& state) {
  const Record* record = recordById(state.recordId);
  if (!record) {
    text("No encontrado", MID_X, 166, F_TITLE, C_CORAL, MC_DATUM);
    return;
  }
  fitted(uiMoney(record->cents), MID_X, 84, CONTENT_W - 30, C_GOLD);
  chip(MID_X - 55, 124, 110, payStatusName(record->status),
       statusColor(record->status), C_DARK);
  const char* labels[] = {"Tipo", "Fecha", "Cliente", "Guardado"};
  const String values[] = {
      record->type == PayType::PHONE ? "Por telefono" : "Codigo QR",
      dateText(record->epoch),
      record->contact[0] ? String(record->contact) : String("-"),
      record->saved ? "En microSD" : "Solo en memoria"};
  for (int i = 0; i < 4; ++i) {
    const int16_t y = 160 + i * 30;
    tiny(labels[i], CONTENT_X + 20, y, C_MUTED);
    tiny(values[i], CONTENT_X + CONTENT_W - 20, y, C_TEXT, MR_DATUM);
    canvas->drawFastHLine(CONTENT_X + 20, y + 14, CONTENT_W - 40, C_EDGE);
  }
}

void renderClients(const AppState& state) {
  if (!clientCount()) {
    emptyList("Sin clientes", "Pulsa 0 para agregar uno");
    return;
  }
  const uint16_t colors[] = {C_VIOLET, C_SKY, C_PINK, C_ORANGE, C_MINT};
  for (uint8_t i = 0; i < ROWS_PER_PAGE; ++i) {
    const size_t index = state.page * ROWS_PER_PAGE + i;
    if (index >= clientCount()) break;
    const Contact& client = clientAt(index);
    const int16_t y = CONTENT_Y + i * 50;
    card(CONTENT_X, y, CONTENT_W, 47, C_PANEL, C_EDGE);
    canvas->fillCircle(CONTENT_X + 24, y + 23, 16, colors[index % 5]);
    text(String(i + 1), CONTENT_X + 24, y + 23, F_BOLD, C_DARK, MC_DATUM);
    text(client.name, CONTENT_X + 50, y + 15, F_BOLD, C_TEXT);
    tiny(phoneText(client.phone, false), CONTENT_X + 50, y + 34, C_MUTED);
  }
}

void renderClient(const AppState& state) {
  if (state.clientIndex >= clientCount()) return;
  const Contact& client = clientAt(state.clientIndex);
  canvas->fillCircle(MID_X, 84, 30, C_VIOLET);
  text(String(client.name[0]), MID_X, 84, F_BIG, C_DARK, MC_DATUM);
  fitted(client.name, MID_X, 138, CONTENT_W - 30, C_TEXT);
  text(phoneText(client.phone, false), MID_X, 172, F_BOLD, C_MUTED, MC_DATUM);

  uint32_t count = 0;
  uint64_t total = 0;
  for (size_t i = 0; i < recordCount(); ++i) {
    const Record& record = recordNewest(i);
    if (record.status == PayStatus::PAID &&
        strcmp(record.contact, client.name) == 0) {
      ++count;
      total += record.cents;
    }
  }
  card(CONTENT_X + 24, 198, CONTENT_W - 48, 72, C_DARK, C_EDGE);
  text(uiMoney(total), MID_X, 224, F_TITLE, C_GOLD, MC_DATUM);
  tiny(String(count) + " cobros pagados", MID_X, 252, C_MUTED, MC_DATUM);
}

String compactMoney(uint64_t cents) {
  const uint64_t pesos = cents / 100;
  if (pesos >= 10000) return String(static_cast<uint32_t>(pesos / 1000)) + "k";
  return String(static_cast<uint32_t>(pesos));
}

void renderWeek(const AppState& state, float growth) {
  canvas->fillRoundRect(CONTENT_X + 1, CONTENT_Y + 1, CONTENT_W - 2,
                        CONTENT_H - 2, 10, C_PANEL);
  text("Ultimos 7 dias (pesos)", MID_X, 62, F_BOLD, C_MUTED, MC_DATUM);
  uint64_t highest = 1;
  for (uint64_t value : state.summary.dayCents) highest = max(highest, value);

  const char* names[] = {"Dom", "Lun", "Mar", "Mie", "Jue", "Vie", "Sab"};
  const time_t now = time(nullptr);
  tm local = {};
  localtime_r(&now, &local);

  constexpr int16_t BASE = 264;
  canvas->drawFastHLine(CONTENT_X + 12, BASE, CONTENT_W - 24, C_EDGE);
  for (int slot = 0; slot < 7; ++slot) {
    const int age = 6 - slot;  // hoy queda a la derecha
    const int16_t x = CONTENT_X + 18 + slot * 37;
    const uint64_t value = state.summary.dayCents[age];
    const int height =
        value ? max<int>(4, 150.0f * value / highest * growth) : 0;
    const uint16_t color = age == 0 ? C_MINT : C_ORANGE;
    if (height) {
      canvas->fillRoundRect(x, BASE - height, 26, height, 4, color);
      tiny(compactMoney(value), x + 13, BASE - height - 10, C_TEXT, MC_DATUM);
    }
    String label = age == 0 ? String("Hoy") : "-" + String(age);
    if (age && timeKnown()) label = names[(local.tm_wday + 7 - age) % 7];
    tiny(label, x + 13, BASE + 14, age == 0 ? C_MINT : C_MUTED, MC_DATUM);
  }
}

void renderReports(const AppState& state) {
  const Summary& summary = state.summary;
  if (state.page == 1) {
    renderWeek(state, 1);
    return;
  }
  if (state.page == 0) {
    text(timeKnown() ? "Hoy llevas" : "En esta sesion", MID_X, 64, F_BOLD,
         C_MUTED, MC_DATUM);
    fitted(uiMoney(summary.todayCents), MID_X, 106, CONTENT_W - 30, C_GOLD);
    const uint64_t average =
        summary.todayCount ? summary.todayCents / summary.todayCount : 0;
    tiny(String(summary.todayCount) + " cobros    promedio " +
             uiMoney(average),
         MID_X, 144, C_TEXT, MC_DATUM);
    tiny("Meta " + uiMoney(state.settings.goalCents), CONTENT_X + 18, 182,
         C_MUTED);
    tiny(String(static_cast<int>(goalRatio(state) * 100)) + "%",
         CONTENT_X + CONTENT_W - 18, 182, C_TEXT, MR_DATUM);
    bar(CONTENT_X + 18, 196, CONTENT_W - 36, 22, goalRatio(state), C_MINT);
    const bool reached = summary.todayCents >= state.settings.goalCents;
    text(reached ? "Meta cumplida!"
                 : "Faltan " + uiMoney(state.settings.goalCents -
                                       summary.todayCents),
         MID_X, 250, F_BOLD, reached ? C_MINT : C_ORANGE, MC_DATUM);
    return;
  }
  text("Total cobrado", MID_X, 64, F_BOLD, C_MUTED, MC_DATUM);
  fitted(uiMoney(summary.paidCents), MID_X, 104, CONTENT_W - 30, C_GOLD);
  tiny(String(summary.paidCount) + " cobros pagados", MID_X, 138, C_TEXT,
       MC_DATUM);

  const uint32_t paid = summary.qrPaid + summary.phonePaid;
  bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18, paid ? 1 : 0, C_SKY);
  if (paid) {
    bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18,
        static_cast<float>(summary.qrPaid) / paid, C_MINT);
  }
  tiny("QR " + String(summary.qrPaid), CONTENT_X + 18, 198, C_MINT);
  tiny("Telefono " + String(summary.phonePaid), CONTENT_X + CONTENT_W - 18,
       198, C_SKY, MR_DATUM);

  card(CONTENT_X + 18, 218, CONTENT_W - 36, 56, C_DARK, C_GOLD);
  tiny(String(summary.pendingCount) + " pendientes", MID_X, 234, C_MUTED,
       MC_DATUM);
  text(uiMoney(summary.pendingCents), MID_X, 258, F_BOLD, C_GOLD, MC_DATUM);
}

void renderSettings(const AppState& state) {
  const char* labels[] = {"Modo demo",       "Meta del dia",
                          "Reconectar Wi-Fi", "Revisar microSD",
                          "Informacion",      "Borrar datos demo"};
  const WifiState wifi = netState();
  const String values[] = {
      state.settings.demo ? "SI" : "NO",
      uiMoney(state.settings.goalCents),
      wifi == WifiState::CONNECTED    ? "Conectado"
      : wifi == WifiState::CONNECTING ? "Buscando"
                                      : "Sin datos",
      storageReady() ? "OK" : "No hay",
      ">",
      state.confirm == Confirm::CLEAR_DEMO ? "6 = Si" : ""};
  for (int i = 0; i < 6; ++i) {
    const int16_t y = CONTENT_Y + i * 42;
    const bool asking = i == 5 && state.confirm == Confirm::CLEAR_DEMO;
    card(CONTENT_X, y, CONTENT_W, 39, C_PANEL, asking ? C_CORAL : C_EDGE);
    canvas->fillCircle(CONTENT_X + 18, y + 19, 11, C_PINK);
    text(String(i + 1), CONTENT_X + 18, y + 19, F_BOLD, C_DARK, MC_DATUM);
    text(labels[i], CONTENT_X + 38, y + 19, F_SMALL, C_TEXT);
    tiny(values[i], CONTENT_X + CONTENT_W - 10, y + 20,
         asking ? C_CORAL : C_GOLD, MR_DATUM);
  }
}

void renderInfo() {
  const time_t now = time(nullptr);
  const char* labels[] = {"Wi-Fi", "IP",    "Token Pey", "microSD",
                          "Hora",  "RAM",   "PSRAM"};
  const String values[] = {
      netState() == WifiState::CONNECTED ? "Conectado" : "Sin conexion",
      netIp(),
      peyConfigured() ? "Configurado" : "Falta",
      storageReady() ? String(storageSizeMb()) + " MB" : String("No hay"),
      timeKnown() ? dateText(now) : String("Sin sincronizar"),
      String(ESP.getFreeHeap() / 1024) + " KB libres",
      String(ESP.getFreePsram() / 1024) + " KB libres"};
  for (int i = 0; i < 7; ++i) {
    const int16_t y = 62 + i * 32;
    tiny(labels[i], CONTENT_X + 16, y, C_MUTED);
    tiny(values[i], CONTENT_X + CONTENT_W - 16, y, C_TEXT, MR_DATUM);
    canvas->drawFastHLine(CONTENT_X + 16, y + 15, CONTENT_W - 32, C_EDGE);
  }
}

void renderWait(const AppState& state) {
  text("Preparando tu QR", MID_X, 72, F_TITLE, C_TEXT, MC_DATUM);
  fitted(uiMoney(state.amount), MID_X, 238, CONTENT_W - 30, C_GOLD);
  tiny(state.settings.demo ? "QR de demostracion" : "Esperando a Pey...",
       MID_X, 276, C_MUTED, MC_DATUM);
}

void renderContent(const AppState& state) {
  canvas->fillRect(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, C_BG);
  switch (state.screen) {
    case Screen::HOME:
      renderHome();
      return;
    case Screen::HISTORY:
      renderHistory(state);
      return;
    case Screen::CLIENTS:
      renderClients(state);
      return;
    case Screen::SETTINGS:
      renderSettings(state);
      return;
    default:
      break;
  }
  card(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, C_PANEL, C_EDGE);
  switch (state.screen) {
    case Screen::QR_AMOUNT:
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_AMOUNT:
    case Screen::CLIENT_ADD:
    case Screen::GOAL:
      renderEntryScreen(state);
      break;
    case Screen::QR_WAIT:
      renderWait(state);
      break;
    case Screen::SUCCESS:
      renderSuccess(state);
      break;
    case Screen::PHONE_CONFIRM:
      renderPhoneConfirm(state);
      break;
    case Screen::RECORD:
      renderRecord(state);
      break;
    case Screen::CLIENT:
      renderClient(state);
      break;
    case Screen::REPORTS:
      renderReports(state);
      break;
    case Screen::INFO:
      renderInfo();
      break;
    default:
      break;
  }
}

}  // namespace

String uiMoney(uint64_t cents) {
  char digits[24];
  snprintf(digits, sizeof(digits), "%llu",
           static_cast<unsigned long long>(cents / 100));
  String out = "$";
  const size_t length = strlen(digits);
  for (size_t i = 0; i < length; ++i) {
    if (i && (length - i) % 3 == 0) out += ',';
    out += digits[i];
  }
  char decimals[4];
  snprintf(decimals, sizeof(decimals), ".%02u",
           static_cast<unsigned>(cents % 100));
  return out + decimals;
}

bool uiBegin(TFT_eSPI& tft) {
  screen = &tft;
  static TFT_eSprite instance(&tft);
  canvas = &instance;
  canvas->setColorDepth(16);
  return canvas->createSprite(SCREEN_W, SCREEN_H) != nullptr;
}

TFT_eSprite& uiCanvas() { return *canvas; }

void uiDrawScreen(const AppState& state) {
  canvas->fillSprite(C_BG);
  if (state.screen == Screen::QR_SHOW) {
    renderQrScreen(state);
    return;
  }
  renderHeader(state);
  renderContent(state);
  renderPanel(state);
  renderFooter(state);
}

void uiFlush() { flushArea(0, 0, SCREEN_W, SCREEN_H); }

void uiDrawContent(const AppState& state) {
  renderContent(state);
  flushArea(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H);
}

void uiDrawEntry(const AppState& state) {
  const bool phone = state.screen == Screen::PHONE_NUMBER ||
                     state.screen == Screen::CLIENT_ADD;
  if (phone) {
    renderPhoneEntry(state);
    flushArea(CONTENT_X + 10, 90, CONTENT_W - 20, 156);
  } else {
    renderAmountEntry(state);
    flushArea(CONTENT_X + 10, 80, CONTENT_W - 20, 70);
    flushArea(CONTENT_X + 24, 198, CONTENT_W - 48, 40);
  }
}

void uiDrawHeader(const AppState& state) {
  if (state.screen == Screen::QR_SHOW) return;  // el QR ocupa esa zona
  renderHeader(state);
  flushArea(0, 0, SCREEN_W, HEADER_H);
}

void uiDrawStats(const AppState& state) {
  if (state.screen == Screen::QR_SHOW) return;  // ahi van las teclas
  renderStats(state);
  flushArea(PANEL_X + 2, PET_Y + PET_H + 3, PANEL_W - 4, 34);
}

void uiSetBubble(const char* value, bool show) {
  strlcpy(bubbleText, value, sizeof(bubbleText));
  if (!show) return;
  renderBubble();
  flushArea(PANEL_X + 2, PANEL_Y + 2, PANEL_W - 4, PET_Y - PANEL_Y - 2);
}

void uiAnimate(const AppState& state, uint32_t now, uint32_t screenAge) {
  static uint32_t last = 0;
  if (now - last < 90) return;

  if (state.screen == Screen::QR_WAIT) {
    last = now;
    canvas->fillRect(MID_X - 60, 100, 120, 120, C_PANEL);
    const int active = (now / 110) % 10;
    for (int i = 0; i < 10; ++i) {
      const float a = i * 2 * PI / 10;
      const int distance = (active - i + 10) % 10;
      const int radius = max(3, 12 - distance);
      canvas->fillCircle(MID_X + cosf(a) * 45, 160 + sinf(a) * 45, radius,
                         distance < 3 ? C_GOLD : C_EDGE);
    }
    text("$", MID_X, 161, F_BIG, C_GOLD, MC_DATUM);
    flushArea(MID_X - 60, 100, 120, 120);
  } else if (state.screen == Screen::SUCCESS &&
             state.lastStatus == PayStatus::PAID && screenAge < 900) {
    last = now;
    renderSuccessAmount(state, screenAge / 700.0f);
    flushArea(CONTENT_X + 10, 100, CONTENT_W - 20, 52);
  } else if (state.screen == Screen::REPORTS && state.page == 1 &&
             screenAge < 900) {
    last = now;
    renderWeek(state, min(1.0f, screenAge / 700.0f));
    flushArea(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H);
  }
}
