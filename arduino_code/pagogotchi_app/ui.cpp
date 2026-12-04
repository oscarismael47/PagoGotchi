#include "ui.h"

#include <math.h>
#include <time.h>

#include "battery.h"
#include "blit.h"
#include "payments.h"
#include "theme.h"
#include "touch.h"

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

// Zonas que responden al tacto, cada una con la tecla interna que ejecuta.
// Se reunen al dibujar la pantalla completa; las ultimas ganan.
struct Zone {
  int16_t x, y, w, h;
  char key;
  bool scroll;  // la tecla sale de la fila de Ajustes que cae en ese punto
};

constexpr uint8_t MAX_ZONES = 32;
Zone zones[MAX_ZONES];
uint8_t zoneCount = 0;
bool collecting = false;

void addZone(int16_t x, int16_t y, int16_t w, int16_t h, char key) {
  if (!HAS_TOUCH || !collecting || zoneCount >= MAX_ZONES) return;
  zones[zoneCount++] = {x, y, w, h, key, false};
}

// Ajustes se desplaza: una sola zona cubre el contenido y la fila se calcula
// con el desplazamiento actual.
constexpr int16_t SETTINGS_STEP = 52;  // alto de cada fila
constexpr int16_t SETTINGS_PAD = 4;
int16_t settingsScroll = 0;

int16_t settingsMaxScroll() {
  return max<int16_t>(0, SETTINGS_ROWS * SETTINGS_STEP + SETTINGS_PAD -
                             CONTENT_H);
}

void addScrollZone(int16_t x, int16_t y, int16_t w, int16_t h) {
  if (!HAS_TOUCH || !collecting || zoneCount >= MAX_ZONES) return;
  zones[zoneCount++] = {x, y, w, h, '\0', true};
}

// Teclado numerico en el area de contenido de las pantallas de captura.
constexpr int16_t ENTRY_BOX_Y = 48;
constexpr int16_t ENTRY_BOX_H = 54;
constexpr int16_t NUMPAD_X = CONTENT_X + 8;
constexpr int16_t NUMPAD_Y = 108;
constexpr int16_t NUMPAD_KEY_W = 86;
constexpr int16_t NUMPAD_GAP = 5;
constexpr int16_t NUMPAD_KEY_H = 47;
constexpr int16_t NUMPAD_STEP_Y = 51;

// Botones bajo la mascota.
constexpr int16_t ACTION_X = PANEL_X + 6;
constexpr int16_t ACTION_Y = PET_Y + PET_H + 3;
constexpr int16_t ACTION_W = PANEL_W - 12;
constexpr int16_t ACTION_H = PANEL_Y + PANEL_H - ACTION_Y - 5;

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

String phoneText(const char* digits, bool placeholders) {
  String out;
  const size_t length = strlen(digits);
  // Ciudad de Mexico, Guadalajara y Monterrey usan lada de 2 digitos
  // (55 1234 5678); el resto del pais, de 3 (477 123 4567).
  const bool shortArea =
      length >= 2 &&
      (!strncmp(digits, "55", 2) || !strncmp(digits, "56", 2) ||
       !strncmp(digits, "33", 2) || !strncmp(digits, "81", 2));
  const size_t firstSpace = shortArea ? 2 : 3;
  for (size_t i = 0; i < PHONE_DIGITS; ++i) {
    if (i == firstSpace || i == 6) out += ' ';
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
  switch (status) {
    case PayStatus::PAID:
      return C_MINT;
    case PayStatus::PENDING:
      return C_GOLD;
    case PayStatus::EXPIRED:
      return C_ORANGE;
    default:
      return C_CORAL;
  }
}

const char* statusLabel(PayStatus status) {
  switch (status) {
    case PayStatus::PAID:
      return "Pagado";
    case PayStatus::PENDING:
      return "Pendiente";
    case PayStatus::EXPIRED:
      return "Vencido";
    default:
      return "Cancelado";
  }
}

const char* typeLabel(PayType type) {
  switch (type) {
    case PayType::PHONE:
      return "Por telefono";
    case PayType::LINK:
      return "Enlace de pago";
    default:
      return "Codigo QR";
  }
}

String clockText(uint32_t seconds) {
  char out[12];
  snprintf(out, sizeof(out), "%lu:%02lu",
           static_cast<unsigned long>(seconds / 60),
           static_cast<unsigned long>(seconds % 60));
  return out;
}

float goalRatio(const AppState& state) {
  return state.summary.weekGoal
             ? static_cast<float>(state.summary.weekCount) /
                   state.summary.weekGoal
             : 0;
}

bool timeKnown() { return time(nullptr) > 1700000000; }

// ------------------------------------------------------------- Encabezado

uint16_t accentFor(Screen s) {
  switch (s) {
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_AMOUNT:
    case Screen::PHONE_CONFIRM:
    case Screen::PHONE_WAIT:
    case Screen::SYNC:
      return C_SKY;
    case Screen::HISTORY:
    case Screen::RECORD:
      return C_GOLD;
    case Screen::REPORTS:
      return C_ORANGE;
    case Screen::SETTINGS:
    case Screen::INFO:
      return C_PINK;
    default:
      return C_MINT;
  }
}

String titleFor(const AppState& state) {
  const size_t pages = max<size_t>(1, (recordCount() + ROWS_PER_PAGE - 1) /
                                          ROWS_PER_PAGE);
  switch (state.screen) {
    case Screen::QR_AMOUNT:
      return state.kind == PayType::LINK ? "Enlace de pago" : "Cobro QR";
    case Screen::QR_WAIT:
      return "Generando";
    case Screen::PHONE_WAIT:
      return "Esperando pago";
    case Screen::SYNC:
      return "Conciliar";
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
    case Screen::REPORTS:
      return "Reportes " + String(state.page + 1) + "/" + String(REPORT_PAGES);
    case Screen::SETTINGS:
      return "Ajustes";
    case Screen::INFO:
      return "Informacion";
    default:
      return "";
  }
}

// Barras segun la intensidad con que se escucha al gateway.
void drawSignal() {
  const LinkStatus link = netState();
  const bool online =
      link == LinkStatus::ONLINE || link == LinkStatus::NO_ACCOUNT;
  const uint16_t color = link == LinkStatus::ONLINE        ? C_MINT
                         : link == LinkStatus::NO_ACCOUNT  ? C_GOLD
                         : link == LinkStatus::SEARCHING   ? C_GOLD
                                                           : C_CORAL;
  const int16_t rssi = netRssi();
  const int bars = !online       ? 1
                   : rssi > -70  ? 4
                   : rssi > -90  ? 3
                   : rssi > -110 ? 2
                                 : 1;
  for (int i = 0; i < 4; ++i) {
    const int h = 5 + i * 4;
    canvas->fillRect(384 + i * 6, 26 - h, 4, h, i < bars ? color : C_EDGE);
  }
}

const char* linkText() {
  switch (netState()) {
    case LinkStatus::ONLINE:
      return "Conectado";
    case LinkStatus::NO_ACCOUNT:
      return "Sin cuenta";
    case LinkStatus::SEARCHING:
      return "Buscando";
    case LinkStatus::NO_KEY:
      return "Sin clave";
    case LinkStatus::STUCK:
      return "Radio detenida";
    default:
      return "Iniciando";
  }
}

// Pila con el porcentaje estimado; con una computadora en el USB dice "USB".
void drawBattery() {
  constexpr int16_t X = 332, Y = 8, W = 40, H = 19;
  const bool usb = batteryOnUsb();
  const uint8_t percent = batteryPercent();
  const uint16_t color = usb                              ? C_GOLD
                         : percent <= BATTERY_LOW_PERCENT ? C_CORAL
                                                          : C_MINT;
  canvas->drawRoundRect(X, Y, W, H, 4, color);
  canvas->fillRect(X + W, Y + 5, 3, H - 10, color);
  if (!usb) {
    canvas->fillRect(X + 2, Y + H - 4, (W - 4) * percent / 100, 2, color);
  }
  tiny(usb ? String("USB") : String(percent) + "%", X + W / 2, Y + 8, C_TEXT,
       MC_DATUM);
}

void renderHeader(const AppState& state) {
  canvas->fillRect(0, 0, SCREEN_W, HEADER_H, C_PANEL);
  canvas->fillRect(0, HEADER_H - 2, SCREEN_W, 2, accentFor(state.screen));
  if (state.screen == Screen::HOME) {
    text("Pago", 12, 17, F_TITLE, C_MINT);
    canvas->setFreeFont(F_TITLE);
    text("Gotchi", 12 + canvas->textWidth("Pago"), 17, F_TITLE, C_TEXT);
  } else {
    text(titleFor(state), 12, 17, F_TITLE, C_TEXT);
  }

  if (state.settings.demo) {
    chip(222, 17, 52, "DEMO", C_CORAL, C_DARK);
  } else if (netSimulated()) {
    chip(222, 17, 52, "SIMUL", C_GOLD, C_DARK);
  }
  chip(280, 17, 44, "Nv " + String(petLevel(state.summary.paidCount)), C_VIOLET,
       C_DARK);

  drawBattery();

  drawSignal();

  const uint16_t sdColor = storageReady() ? C_MINT : C_CORAL;
  const int16_t sdX = 414;
  canvas->fillRoundRect(sdX, 7, 18, 21, 3, sdColor);
  canvas->fillTriangle(sdX, 7, sdX + 5, 7, sdX, 12, C_PANEL);
  tiny("SD", sdX + 9, 20, C_DARK, MC_DATUM);

  // Ajustes: en todas las pantallas con encabezado, arriba a la derecha.
  {
    constexpr int16_t GX = 442, GY = 3, GS = 32;
    const int16_t cx = GX + GS / 2, cy = GY + GS / 2;
    for (int i = 0; i < 8; ++i) {
      const float a = i * PI / 4;
      canvas->fillCircle(cx + cosf(a) * 9, cy + sinf(a) * 9, 2, C_PINK);
    }
    canvas->fillCircle(cx, cy, 8, C_PINK);
    canvas->fillCircle(cx, cy, 3, C_PANEL);
    if (state.screen != Screen::SETTINGS) {
      addZone(GX - 4, 0, GS + 8, HEADER_H, 'G');
    }
  }
}

// ---------------------------------------------------------------- Botones

// Botones bajo la mascota. `key` es la tecla interna que ejecutan; 'H' vuelve
// al inicio. Nunca se dibuja: el usuario solo ve la etiqueta.
enum class Look : uint8_t { MAIN, PLAIN, DANGER, OFF };

struct Action {
  const char* label;
  char key;
  Look look;
};

constexpr uint8_t MAX_ACTIONS = 4;

void actionsFor(const AppState& state, Action (&actions)[MAX_ACTIONS]) {
  switch (state.screen) {
    case Screen::HOME:
      break;
    case Screen::QR_AMOUNT:
    case Screen::PHONE_NUMBER:
    case Screen::PHONE_AMOUNT: {
      const bool qr = state.screen == Screen::QR_AMOUNT;
      const bool enabled =
          state.screen == Screen::PHONE_NUMBER
              ? strlen(state.phone) == PHONE_DIGITS
              : state.amount > 0 || (qr && state.kind == PayType::QR);
      const char* label = state.screen == Screen::PHONE_NUMBER ? "Siguiente"
                          : !qr                                ? "Siguiente"
                          : state.kind == PayType::LINK ? "Crear enlace"
                          : !state.amount               ? "Monto libre"
                                                        : "Generar QR";
      actions[0] = {label, '#', enabled ? Look::MAIN : Look::OFF};
      actions[1] = {"Inicio", 'H', Look::PLAIN};
      break;
    }
    case Screen::QR_WAIT:
      actions[0] = {"Cancelar", '*', Look::DANGER};
      break;
    case Screen::QR_SHOW:
      if (state.confirm == Confirm::PAID) {
        actions[0] = {"Si, pagaron", '#', Look::MAIN};
        actions[1] = {"No, volver", '*', Look::PLAIN};
      } else if (state.confirm == Confirm::CANCEL) {
        actions[0] = {"Si, cancelar", '*', Look::DANGER};
        actions[1] = {"No, volver", '#', Look::PLAIN};
      } else {
        actions[0] = {"Ya pagado", '#', Look::MAIN};
        actions[1] = {"Pendiente", '0', Look::PLAIN};
        actions[2] = {"Cancelar", '*', Look::DANGER};
      }
      break;
    case Screen::PHONE_WAIT:
      if (state.confirm == Confirm::CANCEL) {
        actions[0] = {"Si, cancelar", '0', Look::DANGER};
        actions[1] = {"No, volver", '*', Look::PLAIN};
      } else {
        actions[0] = {"Pendiente", '*', Look::PLAIN};
        actions[1] = {"Cancelar", '0', Look::DANGER};
      }
      break;
    case Screen::SYNC:
      if (state.syncBusy) {
        actions[0] = {"Cancelar", '*', Look::DANGER};
      } else if (!state.syncOk) {
        actions[0] = {"Repetir", '#', Look::MAIN};
        actions[1] = {"Inicio", '*', Look::PLAIN};
      } else {
        actions[0] = {"Inicio", '*', Look::PLAIN};
      }
      break;
    case Screen::SUCCESS:
      actions[0] = {"Otro cobro", '#', Look::MAIN};
      actions[1] = {"Inicio", '*', Look::PLAIN};
      break;
    case Screen::PHONE_CONFIRM:
      actions[0] = {"Enviar", '#', Look::MAIN};
      actions[1] = {"Volver", '*', Look::PLAIN};
      break;
    case Screen::HISTORY: {
      uint8_t n = 0;
      if (recordCount() > ROWS_PER_PAGE) {
        actions[n++] = {"Mas", '#', Look::MAIN};
      }
      actions[n] = {"Inicio", '*', Look::PLAIN};
      break;
    }
    case Screen::RECORD: {
      const Record* record = recordById(state.recordId);
      uint8_t n = 0;
      if (record && record->status != PayStatus::PAID && record->peyId[0]) {
        actions[n++] = {"Consultar", '#', Look::MAIN};
      }
      if (record && record->status == PayStatus::PENDING) {
        actions[n++] = {"Pagado", '1', Look::PLAIN};
        actions[n++] = {"Cancelar", '0', Look::DANGER};
      }
      actions[n] = {"Volver", '*', Look::PLAIN};
      break;
    }
    case Screen::REPORTS:
      actions[0] = {"Siguiente", '#', Look::MAIN};
      actions[1] = {"Inicio", '*', Look::PLAIN};
      break;
    case Screen::SETTINGS:
      actions[0] = {"Mas", 'N', Look::MAIN};
      actions[1] = {"Inicio", '*', Look::PLAIN};
      break;
    case Screen::INFO:
      actions[0] = {"Volver", '*', Look::PLAIN};
      break;
  }
}

// Reparte los botones en el area: uno o dos van en una fila; tres o cuatro, en
// dos filas (el tercero ocupa todo el ancho).
void renderActions(const AppState& state, int16_t x, int16_t y, int16_t w,
                   int16_t h) {
  Action actions[MAX_ACTIONS] = {};
  actionsFor(state, actions);
  uint8_t count = 0;
  while (count < MAX_ACTIONS && actions[count].label) ++count;
  if (!count) return;

  constexpr int16_t GAP = 4;
  const uint8_t rows = count <= 2 ? 1 : 2;
  const int16_t rowH = (h - (rows - 1) * GAP) / rows;
  for (uint8_t i = 0; i < count; ++i) {
    const uint8_t row = count <= 2 ? 0 : i / 2;
    const bool full = count == 1 || (count == 3 && i == 2);
    int16_t bx = x, bw = w;
    if (!full) {
      // Cada pareja de botones reparte el ancho segun sus textos.
      const uint8_t first = i & ~1;
      canvas->setFreeFont(F_SMALL);
      const int need0 = canvas->textWidth(actions[first].label) + 18;
      const int need1 = canvas->textWidth(actions[first + 1].label) + 18;
      const int16_t firstW = constrain((w - GAP) * need0 / (need0 + need1), 56,
                                       w - GAP - 56);
      bx = i % 2 == 0 ? x : x + firstW + GAP;
      bw = i % 2 == 0 ? firstW : w - firstW - GAP;
    }
    const int16_t by = y + row * (rowH + GAP);
    const Action& action = actions[i];
    const uint16_t fill = action.look == Look::MAIN ? C_GOLD : C_PANEL_HI;
    const uint16_t edge = action.look == Look::MAIN     ? C_GOLD
                          : action.look == Look::DANGER ? C_CORAL
                                                        : C_EDGE;
    const uint16_t ink = action.look == Look::MAIN     ? C_DARK
                         : action.look == Look::DANGER ? C_CORAL
                         : action.look == Look::OFF    ? C_MUTED
                                                       : C_TEXT;
    card(bx, by, bw, rowH, fill, edge);
    const int16_t cx = bx + bw / 2, cy = by + rowH / 2;
    const GFXfont* fonts[] = {F_BOLD, F_SMALL};
    bool drawn = false;
    for (const GFXfont* font : fonts) {
      canvas->setFreeFont(font);
      if (canvas->textWidth(action.label) <= bw - 10) {
        text(action.label, cx, cy, font, ink, MC_DATUM);
        drawn = true;
        break;
      }
    }
    if (!drawn) {
      // Si no cabe, se parte en dos lineas cuando el boton es alto.
      const String full(action.label);
      const int space = full.indexOf(' ');
      if (rowH >= 40 && space > 0) {
        text(full.substring(0, space), cx, cy - 11, F_SMALL, ink, MC_DATUM);
        text(full.substring(space + 1), cx, cy + 11, F_SMALL, ink, MC_DATUM);
      } else {
        tiny(full, cx, cy + 1, ink, MC_DATUM);
      }
    }
    addZone(bx, by, bw, rowH, action.key);
  }
}

// ---------------------------------------------------------- Panel mascota

void renderBubble() {
  const int16_t x = PANEL_X + 6, y = PANEL_Y + 3, w = PANEL_W - 12, h = 36;
  canvas->fillRect(PANEL_X + 2, PANEL_Y + 2, PANEL_W - 4, PET_Y - PANEL_Y - 2,
                   C_PANEL);
  if (!bubbleText[0]) return;
  canvas->fillRoundRect(x, y, w, h, 12, C_TEXT);
  canvas->fillTriangle(x + w / 2 - 7, y + h - 1, x + w / 2 + 7, y + h - 1,
                       x + w / 2 + 2, y + h + 4, C_TEXT);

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
  text(first, x + w / 2, y + 10, F_SMALL, C_DARK, MC_DATUM);
  text(second, x + w / 2, y + 26, F_SMALL, C_DARK, MC_DATUM);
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

  const uint32_t paid = state.summary.paidCount;
  tiny("Nivel " + String(petLevel(paid)), x, y + 27, C_MUTED);
  bar(x + 58, y + 23, 102, 9, levelProgress(paid), C_VIOLET);
}

// Teclado grande de la pantalla de captura: 1 a 9, Borrar y 0 (dos columnas).
void renderNumpad() {
  const char keys[] = "123456789*0";
  for (uint8_t i = 0; i < 11; ++i) {
    const char key = keys[i];
    const int16_t x = NUMPAD_X + (i % 3) * (NUMPAD_KEY_W + NUMPAD_GAP);
    const int16_t y = NUMPAD_Y + (i / 3) * NUMPAD_STEP_Y;
    const int16_t w =
        key == '0' ? NUMPAD_KEY_W * 2 + NUMPAD_GAP : NUMPAD_KEY_W;
    card(x, y, w, NUMPAD_KEY_H, key == '*' ? C_PANEL_HI : C_DARK, C_EDGE);
    if (key == '*') {
      text("Borrar", x + w / 2, y + NUMPAD_KEY_H / 2, F_BOLD, C_CORAL,
           MC_DATUM);
    } else {
      text(String(key), x + w / 2, y + NUMPAD_KEY_H / 2, F_BIG, C_TEXT,
           MC_DATUM);
    }
    addZone(x, y, w, NUMPAD_KEY_H, key);
  }
}

void renderPanel(const AppState& state) {
  card(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C_PANEL, C_EDGE);
  renderBubble();
  if (state.screen == Screen::HOME) {
    renderStats(state);
    // Tocar a Gotchi lo acaricia.
    addZone(PET_X, PET_Y, PET_W, PET_H, '0');
  } else {
    renderActions(state, ACTION_X, ACTION_Y, ACTION_W, ACTION_H);
  }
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

  const String amount =
      state.amount ? uiMoney(state.amount) : String("Monto libre");
  if (state.settings.demo) {
    fitted(amount, SIDE_X - 28, 21, PANEL_W - 62, C_GOLD);
    chip(SCREEN_W - 58, 21, 52, "DEMO", C_CORAL, C_DARK);
  } else {
    fitted(amount, SIDE_X, 21, PANEL_W - 6, C_GOLD);
  }
  card(PANEL_X, PANEL_Y, PANEL_W, 194, C_PANEL, C_EDGE);
  renderBubble();

  renderActions(state, PANEL_X + 6, 240, PANEL_W - 12, 74);

  if (state.confirm == Confirm::PAID) {
    card(10, 106, AREA_W - 20, 108, C_PANEL, C_MINT);
    text("Revisa tu banco", AREA_MID, 129, F_TITLE, C_MINT, MC_DATUM);
    tiny("Pey aun no lo ha confirmado.", AREA_MID, 156, C_TEXT, MC_DATUM);
    text("Toca \"Si, pagaron\"", AREA_MID, 186, F_BOLD, C_GOLD, MC_DATUM);
  } else if (state.confirm == Confirm::CANCEL) {
    card(10, 106, AREA_W - 20, 108, C_PANEL, C_CORAL);
    text("Cancelar cobro?", AREA_MID, 129, F_TITLE, C_CORAL, MC_DATUM);
    tiny(state.secondsLeft && state.kind == PayType::QR
             ? "El QR sigue pagable hasta vencer."
             : "Pey no permite anularlo.",
         AREA_MID, 156, C_TEXT, MC_DATUM);
    text("Toca \"Si, cancelar\"", AREA_MID, 188, F_BOLD, C_GOLD, MC_DATUM);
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
    case 4:  // Barras
      canvas->fillRoundRect(x - 17, y + 2, 9, 15, 2, color);
      canvas->fillRoundRect(x - 4, y - 8, 9, 25, 2, C_TEXT);
      canvas->fillRoundRect(x + 9, y - 18, 9, 35, 2, color);
      break;
    case 6:  // Eslabones
      canvas->drawSmoothRoundRect(x - 18, y - 8, 8, 5, 22, 16, color, C_PANEL);
      canvas->drawSmoothRoundRect(x - 4, y - 8, 8, 5, 22, 16, C_TEXT, C_PANEL);
      break;
    case 7:  // Flechas de ida y vuelta
      canvas->fillRect(x - 14, y - 9, 22, 5, color);
      canvas->fillTriangle(x + 7, y - 15, x + 7, y + 1, x + 18, y - 7, color);
      canvas->fillRect(x - 8, y + 6, 22, 5, C_TEXT);
      canvas->fillTriangle(x - 7, y, x - 7, y + 16, x - 18, y + 8, C_TEXT);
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

// Seis accesos en dos columnas; Ajustes esta en el encabezado.
void renderHome() {
  const char* first[] = {"Cobro", "Por", "Enlace", "Historial", "Reportes",
                         "Conciliar"};
  const char* second[] = {"QR", "telefono", "de pago", "", "", ""};
  const uint8_t icons[] = {0, 1, 6, 2, 4, 7};
  const uint16_t colors[] = {C_MINT, C_SKY, C_CORAL, C_GOLD, C_ORANGE, C_SKY};
  constexpr int16_t CARD_H = 85, STEP = 91;
  for (uint8_t i = 0; i < 6; ++i) {
    const int16_t x = CONTENT_X + (i % 2) * 145;
    const int16_t y = CONTENT_Y + (i / 2) * STEP;
    const int16_t mid = y + CARD_H / 2;
    card(x, y, 139, CARD_H, C_PANEL, C_EDGE);
    addZone(x, y, 139, CARD_H, '1' + i);
    canvas->fillRoundRect(x + 2, mid - 14, 4, 28, 2, colors[i]);
    drawIcon(icons[i], x + 36, mid, colors[i]);
    if (second[i][0]) {
      text(first[i], x + 59, mid - 10, F_BOLD, C_TEXT);
      text(second[i], x + 59, mid + 10, F_BOLD, C_TEXT);
    } else {
      text(first[i], x + 59, mid, F_BOLD, C_TEXT);
    }
  }
}

// Monto o telefono tecleado: la fuente mas grande que quepa, sin pasar de 18 pt
// para dejar sitio a la linea de ayuda.
void entryText(const String& value, uint16_t color) {
  const GFXfont* fonts[] = {F_BIG, F_TITLE, F_BOLD};
  const GFXfont* chosen = F_BOLD;
  for (const GFXfont* font : fonts) {
    canvas->setFreeFont(font);
    if (canvas->textWidth(value) <= CONTENT_W - 36) {
      chosen = font;
      break;
    }
  }
  text(value, MID_X, ENTRY_BOX_Y + 20, chosen, color, MC_DATUM);
}

// Monto o telefono que se esta tecleando, con una linea de ayuda.
void renderEntryBox(const AppState& state) {
  card(CONTENT_X + 8, ENTRY_BOX_Y, CONTENT_W - 16, ENTRY_BOX_H, C_DARK,
       accentFor(state.screen));
  String hint;
  uint16_t hintColor = C_MUTED;
  if (state.screen == Screen::PHONE_NUMBER) {
    entryText(phoneText(state.phone, true), state.phone[0] ? C_TEXT : C_MUTED);
    hint = String(strlen(state.phone)) + " de " + String(PHONE_DIGITS) +
           " digitos";
  } else {
    entryText(uiMoney(state.amount), state.amount ? C_GOLD : C_MUTED);
    if (state.screen == Screen::PHONE_AMOUNT) {
      hint = "A: " + phoneText(state.phone, false);
    } else if (state.settings.demo) {
      hint = "MODO DEMO: no es un cobro real";
      hintColor = C_CORAL;
    } else if (netSimulated()) {
      hint = "SERVIDOR SIMULADO: no es real";
      hintColor = C_CORAL;
    } else if (state.kind == PayType::LINK) {
      hint = "El enlace no vence";
    } else {
      hint = "Vigencia: " + String(state.settings.validMinutes) + " min";
    }
  }
  tiny(hint, MID_X, ENTRY_BOX_Y + 43, hintColor, MC_DATUM);
}

void renderEntryScreen(const AppState& state) {
  renderEntryBox(state);
  renderNumpad();
}

void renderSuccessAmount(const AppState& state, float progress) {
  canvas->fillRect(CONTENT_X + 10, 100, CONTENT_W - 20, 52, C_PANEL);
  const uint32_t shown = state.lastCents * constrain(progress, 0.0f, 1.0f);
  fitted(state.lastCents ? uiMoney(shown) : String("Monto libre"), MID_X, 126,
         CONTENT_W - 30, C_GOLD);
}

void renderSuccess(const AppState& state) {
  const char* title = state.lastStatus == PayStatus::PAID      ? "COBRADO!"
                      : state.lastStatus == PayStatus::PENDING ? "PENDIENTE"
                      : state.lastStatus == PayStatus::EXPIRED ? "VENCIDO"
                                                               : "CANCELADO";
  fitted(title, MID_X, 74, CONTENT_W - 30, statusColor(state.lastStatus));
  renderSuccessAmount(state, 1);
  tiny(state.lastSaved ? "Guardado en la microSD"
                       : "NO se guardo: revisa la microSD",
       MID_X, 166, state.lastSaved ? C_MUTED : C_CORAL, MC_DATUM);
  const char* note = "";
  if (state.lastStatus == PayStatus::PAID) {
    note = state.lastConfirmed ? "Confirmado por Pey" : "Marcado a mano";
  } else if (state.lastStatus == PayStatus::PENDING) {
    note = "Revisalo en Historial o Conciliar";
  } else if (state.lastStatus == PayStatus::CANCELED) {
    note = "En Pey aun puede pagarse";
  }
  if (state.settings.demo) note = "Cobro de demostracion";
  tiny(note, MID_X, 186,
       state.lastConfirmed && !state.settings.demo ? C_MINT : C_GOLD, MC_DATUM);
  tiny("Meta de la semana", CONTENT_X + 18, 220, C_MUTED);
  tiny(String(static_cast<int>(goalRatio(state) * 100)) + "%",
       CONTENT_X + CONTENT_W - 18, 220, C_TEXT, MR_DATUM);
  bar(CONTENT_X + 18, 234, CONTENT_W - 36, 18, goalRatio(state), C_MINT);
  tiny(String(state.summary.weekCount) + " de " +
           String(state.summary.weekGoal) + " cobros",
       MID_X, 270, C_MUTED, MC_DATUM);
}

void renderPhoneConfirm(const AppState& state) {
  text("Solicitud de cobro", MID_X, 66, F_BOLD, C_MUTED, MC_DATUM);
  fitted(uiMoney(state.amount), MID_X, 112, CONTENT_W - 30, C_GOLD);
  text(phoneText(state.phone, false), MID_X, 154, F_TITLE, C_TEXT, MC_DATUM);
  tiny("Llegara al celular por CoDi.", MID_X, 214, C_TEXT, MC_DATUM);
  tiny("Vigencia: " +
           String(max<int>(6, state.settings.validMinutes)) + " min",
       MID_X, 240, C_MUTED, MC_DATUM);
}

// Tiempo restante del cobro por telefono.
void renderCountdown(const AppState& state) {
  canvas->fillRect(CONTENT_X + 10, 244, CONTENT_W - 20, 44, C_PANEL);
  tiny(state.secondsLeft ? "Vence en " + clockText(state.secondsLeft)
                         : String("Revisando..."),
       MID_X, 255, C_TEXT, MC_DATUM);
  tiny("Se consulta sola cada pocos segundos", MID_X, 276, C_MUTED, MC_DATUM);
}

void renderPhoneWait(const AppState& state) {
  text("Solicitud enviada", MID_X, 66, F_TITLE, C_SKY, MC_DATUM);
  fitted(uiMoney(state.amount), MID_X, 108, CONTENT_W - 30, C_GOLD);
  text(phoneText(state.phone, false), MID_X, 146, F_BOLD, C_TEXT, MC_DATUM);
  tiny("Pide al cliente aprobarla", MID_X, 172, C_MUTED, MC_DATUM);
  renderCountdown(state);
  if (state.confirm == Confirm::CANCEL) {
    card(CONTENT_X + 10, 184, CONTENT_W - 20, 56, C_DARK, C_CORAL);
    tiny("Pey no permite retirarla.", MID_X, 199, C_TEXT, MC_DATUM);
    text("Toca \"Si, cancelar\"", MID_X, 222, F_BOLD, C_GOLD, MC_DATUM);
  }
}

void renderSync(const AppState& state) {
  text("Datos de Pey", MID_X, 66, F_TITLE, C_SKY, MC_DATUM);
  if (state.settings.demo) {
    tiny("MODO DEMO: sin datos reales", MID_X, 92, C_CORAL, MC_DATUM);
  }
  if (state.syncBusy) {
    tiny(qrProgress(), MID_X, 262, C_MUTED, MC_DATUM);
    return;
  }
  if (!state.syncOk) {
    text("No se pudo", MID_X, 140, F_TITLE, C_CORAL, MC_DATUM);
    tiny(state.syncError, MID_X, 172, C_TEXT, MC_DATUM);
    tiny("Toca Repetir para intentar de nuevo", MID_X, 200, C_MUTED,
         MC_DATUM);
    return;
  }
  const char* labels[] = {"Pendientes ya pagados", "Pagos nuevos",
                          "Cobros de hoy en Pey"};
  const uint32_t values[] = {state.syncSettled, state.syncAdded,
                             state.syncTodayCount};
  for (int i = 0; i < 3; ++i) {
    const int16_t y = 118 + i * 32;
    tiny(labels[i], CONTENT_X + 20, y, C_MUTED);
    tiny(String(values[i]), CONTENT_X + CONTENT_W - 20, y, C_TEXT, MR_DATUM);
    canvas->drawFastHLine(CONTENT_X + 20, y + 15, CONTENT_W - 40, C_EDGE);
  }
  card(CONTENT_X + 18, 216, CONTENT_W - 36, 56, C_DARK, C_GOLD);
  tiny("Hoy segun Pey", MID_X, 231, C_MUTED, MC_DATUM);
  text(uiMoney(state.syncTodayCents), MID_X, 255, F_TITLE, C_GOLD, MC_DATUM);
}

void emptyList(const char* title, const char* detail) {
  card(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, C_PANEL, C_EDGE);
  text(title, MID_X, 150, F_TITLE, C_TEXT, MC_DATUM);
  tiny(detail, MID_X, 184, C_MUTED, MC_DATUM);
}

void renderHistory(const AppState& state) {
  if (!recordCount()) {
    emptyList("Sin cobros todavia", "Haz el primero desde el inicio");
    return;
  }
  for (uint8_t i = 0; i < ROWS_PER_PAGE; ++i) {
    const size_t index = state.page * ROWS_PER_PAGE + i;
    if (index >= recordCount()) break;
    const Record& record = recordNewest(index);
    const int16_t y = CONTENT_Y + i * 50;
    card(CONTENT_X, y, CONTENT_W, 47, C_PANEL, C_EDGE);
    addZone(CONTENT_X, y, CONTENT_W, 47, '1' + i);
    canvas->fillRoundRect(CONTENT_X + 2, y + 8, 4, 31, 2,
                          statusColor(record.status));
    text(record.cents ? uiMoney(record.cents) : String("Libre"),
         CONTENT_X + 16, y + 15, F_BOLD, C_TEXT);
    String detail = String(payTypeName(record.type)) + "  " +
                    dateText(record.epoch);
    tiny(detail, CONTENT_X + 16, y + 34, C_MUTED);
    chip(CONTENT_X + CONTENT_W - 82, y + 15, 74, statusLabel(record.status),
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
  fitted(record->cents ? uiMoney(record->cents) : String("Monto libre"), MID_X,
         84, CONTENT_W - 30, C_GOLD);
  chip(MID_X - 55, 124, 110, payStatusName(record->status),
       statusColor(record->status), C_DARK);
  const char* labels[] = {"Tipo", "Fecha", "Telefono", "Pey", "Guardado"};
  const String values[] = {
      typeLabel(record->type),
      dateText(record->epoch),
      record->type == PayType::PHONE && record->contact[0]
          ? phoneText(record->contact, false)
          : String("-"),
      record->txId[0]    ? String("Pago confirmado")
      : record->peyId[0] ? String("Sin confirmar")
                         : String("Sin identificador"),
      record->saved ? "En microSD" : "Solo en memoria"};
  for (int i = 0; i < 5; ++i) {
    const int16_t y = 152 + i * 28;
    tiny(labels[i], CONTENT_X + 20, y, C_MUTED);
    tiny(values[i], CONTENT_X + CONTENT_W - 20, y, C_TEXT, MR_DATUM);
    canvas->drawFastHLine(CONTENT_X + 20, y + 13, CONTENT_W - 40, C_EDGE);
  }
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
    tiny("Meta semanal", CONTENT_X + 18, 182, C_MUTED);
    tiny(String(summary.weekCount) + " de " + String(summary.weekGoal),
         CONTENT_X + CONTENT_W - 18, 182, C_TEXT, MR_DATUM);
    bar(CONTENT_X + 18, 196, CONTENT_W - 36, 22, goalRatio(state), C_MINT);
    text(goalText(summary), MID_X, 246, F_BOLD,
         goalMet(summary) ? C_MINT : C_ORANGE, MC_DATUM);
    tiny("La propongo cada lunes", MID_X, 274, C_MUTED, MC_DATUM);
    return;
  }
  text("Total cobrado", MID_X, 64, F_BOLD, C_MUTED, MC_DATUM);
  fitted(uiMoney(summary.paidCents), MID_X, 104, CONTENT_W - 30, C_GOLD);
  tiny(String(summary.paidCount) + " cobros pagados", MID_X, 138, C_TEXT,
       MC_DATUM);

  const uint32_t paid = summary.qrPaid + summary.phonePaid + summary.linkPaid;
  bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18, paid ? 1 : 0, C_CORAL);
  if (paid) {
    bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18,
        static_cast<float>(summary.qrPaid + summary.phonePaid) / paid, C_SKY);
    bar(CONTENT_X + 18, 164, CONTENT_W - 36, 18,
        static_cast<float>(summary.qrPaid) / paid, C_MINT);
  }
  tiny("QR " + String(summary.qrPaid), CONTENT_X + 18, 198, C_MINT);
  tiny("Tel " + String(summary.phonePaid), MID_X, 198, C_SKY, MC_DATUM);
  tiny("Enlace " + String(summary.linkPaid), CONTENT_X + CONTENT_W - 18, 198,
       C_CORAL, MR_DATUM);

  card(CONTENT_X + 18, 218, CONTENT_W - 36, 56, C_DARK, C_GOLD);
  tiny(String(summary.pendingCount) + " pendientes", MID_X, 234, C_MUTED,
       MC_DATUM);
  text(uiMoney(summary.pendingCents), MID_X, 258, F_BOLD, C_GOLD, MC_DATUM);
}

void renderSettings(const AppState& state) {
  const char* labels[] = {"Modo demo",         "Probar gateway",
                          "Revisar microSD",   "Informacion",
                          "Borrar datos demo", "Vigencia cobros",
                          "Volumen",           "Brillo",
                          "Calibrar tactil"};
  const String values[] = {
      state.settings.demo ? "SI" : "NO",
      linkText(),
      storageReady() ? "OK" : "No hay",
      ">",
      state.confirm == Confirm::CLEAR_DEMO ? "Toca otra vez" : "",
      String(state.settings.validMinutes) + " min",
      state.settings.volume ? String(state.settings.volume) + " de " +
                                  String(AUDIO_MAX_LEVEL)
                            : String("Silencio"),
      String(state.settings.brightness) + " de " + String(BRIGHTNESS_LEVELS),
      touchCalibrated() ? "OK" : "Falta"};
  // Las filas son altas; el boton Mas pasa de pagina.
  addScrollZone(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H);
  canvas->setViewport(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, false);
  const int16_t rowW = CONTENT_W;
  for (int i = 0; i < SETTINGS_ROWS; ++i) {
    const int16_t y = CONTENT_Y - settingsScroll + i * SETTINGS_STEP;
    if (y + SETTINGS_STEP < CONTENT_Y || y > CONTENT_Y + CONTENT_H) continue;
    const bool asking = i == 4 && state.confirm == Confirm::CLEAR_DEMO;
    const int16_t h = SETTINGS_STEP - 4;
    card(CONTENT_X, y, rowW, h, C_PANEL, asking ? C_CORAL : C_EDGE);
    const int16_t middle = y + h / 2;
    canvas->fillRoundRect(CONTENT_X + 2, y + 9, 4, h - 18, 2, C_PINK);
    text(labels[i], CONTENT_X + 16, middle, F_BOLD, C_TEXT);
    tiny(values[i], CONTENT_X + rowW - 10, middle + 1,
         asking ? C_CORAL : C_GOLD, MR_DATUM);
  }
  canvas->resetViewport();
}

void renderInfo() {
  const time_t now = time(nullptr);
  const char* labels[] = {"Gateway", "Senal", "Contacto", "microSD",
                          "Hora",    "RAM",   "PSRAM"};
  const int32_t seconds = netSecondsSinceReply();
  const String values[] = {
      String(linkText()),
      seconds < 0 ? String("-")
                  : String(netRssi()) + " dBm / " + String(netSnr()) + " dB",
      seconds < 0 ? String("Nunca") : "hace " + String(seconds) + " s",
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
  const char* title = state.kind == PayType::PHONE  ? "Enviando solicitud"
                      : state.kind == PayType::LINK ? "Creando enlace"
                                                    : "Preparando tu QR";
  text(title, MID_X, 72, F_TITLE, C_TEXT, MC_DATUM);
  fitted(state.amount ? uiMoney(state.amount) : String("Monto libre"), MID_X,
         238, CONTENT_W - 30, C_GOLD);
  tiny(state.settings.demo ? "Cobro de demostracion" : qrProgress(), MID_X,
       276, C_MUTED, MC_DATUM);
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
    case Screen::REPORTS:
      renderReports(state);
      break;
    case Screen::INFO:
      renderInfo();
      break;
    case Screen::PHONE_WAIT:
      renderPhoneWait(state);
      break;
    case Screen::SYNC:
      renderSync(state);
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
  zoneCount = 0;
  collecting = true;
  if (state.screen == Screen::QR_SHOW) {
    renderQrScreen(state);
  } else {
    renderHeader(state);
    renderContent(state);
    renderPanel(state);
  }
  collecting = false;
}

bool uiScrollable(Screen screen) { return screen == Screen::SETTINGS; }

void uiScrollReset() { settingsScroll = 0; }

static bool scrollTo(const AppState& state, int target) {
  if (!uiScrollable(state.screen)) return false;
  const int16_t next =
      constrain(target, 0, static_cast<int>(settingsMaxScroll()));
  if (next == settingsScroll) return false;
  settingsScroll = next;
  renderContent(state);
  flushArea(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H);
  return true;
}

// Pasa de pagina, cinco filas cada vez; desde el final vuelve al principio.
bool uiScrollPage(const AppState& state) {
  return scrollTo(state, settingsScroll < settingsMaxScroll()
                             ? settingsScroll + 5 * SETTINGS_STEP
                             : 0);
}

// ------------------------------------------------------- Destello del toque
// Un aro suave que crece y se apaga en el punto tocado. Se dibuja directo en la
// TFT y se borra copiando de nuevo esa zona del lienzo.

namespace {

struct Flash {
  bool active = false;
  int16_t x = 0, y = 0;
  uint32_t start = 0;
  int8_t frame = -1;
};
Flash flash;
constexpr uint32_t FLASH_MS = 200;
constexpr int16_t FLASH_R = 30;

uint16_t mix565(uint16_t fg, uint16_t bg, uint8_t alpha) {
  auto channel = [&](int shift, int mask) {
    const int f = (fg >> shift) & mask, b = (bg >> shift) & mask;
    return ((f * alpha + b * (255 - alpha)) / 255) & mask;
  };
  return (channel(11, 31) << 11) | (channel(5, 63) << 5) | channel(0, 31);
}

void flashClear() {
  const int16_t x0 = max<int16_t>(0, flash.x - FLASH_R - 1);
  const int16_t y0 = max<int16_t>(0, flash.y - FLASH_R - 1);
  const int16_t x1 = min<int16_t>(SCREEN_W, flash.x + FLASH_R + 2);
  const int16_t y1 = min<int16_t>(SCREEN_H, flash.y + FLASH_R + 2);
  flushArea(x0, y0, x1 - x0, y1 - y0);
}

void flashDraw(int8_t frame) {
  const uint8_t alpha[] = {150, 110, 70, 35};
  const int16_t radius = 6 + frame * 7;
  const uint16_t color = mix565(C_TEXT, canvas->readPixel(flash.x, flash.y),
                                alpha[frame]);
  screen->drawCircle(flash.x, flash.y, radius, color);
  screen->drawCircle(flash.x, flash.y, radius - 1, color);
}

}  // namespace

void uiTouchFlash(int16_t x, int16_t y) {
  if (flash.active) flashClear();
  flash = {true, x, y, millis(), 0};
  flashDraw(0);
}

void uiTouchFlashUpdate(uint32_t now) {
  if (!flash.active) return;
  const uint32_t age = now - flash.start;
  if (age >= FLASH_MS) {
    flashClear();
    flash.active = false;
    return;
  }
  const int8_t frame = age * 4 / FLASH_MS;
  if (frame == flash.frame) return;
  flash.frame = frame;
  flashClear();
  flashDraw(frame);
}

bool uiTouchKey(int16_t x, int16_t y, char& key) {
  for (int i = zoneCount - 1; i >= 0; --i) {
    const Zone& zone = zones[i];
    if (x >= zone.x && x < zone.x + zone.w && y >= zone.y &&
        y < zone.y + zone.h) {
      if (zone.scroll) {
        const int16_t at = y - CONTENT_Y + settingsScroll;
        const int16_t row = at / SETTINGS_STEP;
        if (row >= SETTINGS_ROWS || at % SETTINGS_STEP >= SETTINGS_STEP - 4) {
          return false;  // hueco entre filas
        }
        key = '1' + row;
        return true;
      }
      key = zone.key;
      return true;
    }
  }
  return false;
}

void uiFlush() { flushArea(0, 0, SCREEN_W, SCREEN_H); }

void uiDrawContent(const AppState& state) {
  renderContent(state);
  flushArea(CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H);
}

void uiDrawEntry(const AppState& state) {
  renderEntryBox(state);
  flushArea(CONTENT_X + 8, ENTRY_BOX_Y, CONTENT_W - 16, ENTRY_BOX_H);
  // El boton principal cambia de etiqueta y de estado al teclear.
  canvas->fillRect(PANEL_X + 2, ACTION_Y - 3, PANEL_W - 4,
                   PANEL_Y + PANEL_H - ACTION_Y - 1, C_PANEL);
  renderActions(state, ACTION_X, ACTION_Y, ACTION_W, ACTION_H);
  flushArea(PANEL_X + 2, ACTION_Y - 3, PANEL_W - 4,
            PANEL_Y + PANEL_H - ACTION_Y - 1);
}

void uiDrawHeader(const AppState& state) {
  if (state.screen == Screen::QR_SHOW) return;  // el QR ocupa esa zona
  renderHeader(state);
  flushArea(0, 0, SCREEN_W, HEADER_H);
}

void uiDrawStats(const AppState& state) {
  if (state.screen != Screen::HOME) return;  // en las demas van los botones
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

  const bool syncing = state.screen == Screen::SYNC && state.syncBusy;
  if (state.screen == Screen::QR_WAIT || syncing) {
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
    if (!state.settings.demo) {
      // Avance de la transferencia por LoRa.
      const int16_t y = syncing ? 262 : 276;
      canvas->fillRect(CONTENT_X + 10, y - 10, CONTENT_W - 20, 20, C_PANEL);
      tiny(qrProgress(), MID_X, y, C_MUTED, MC_DATUM);
      flushArea(CONTENT_X + 10, y - 10, CONTENT_W - 20, 20);
    }
  } else if (state.screen == Screen::PHONE_WAIT &&
             state.confirm == Confirm::NONE) {
    static uint32_t shown = UINT32_MAX;
    if (shown == state.secondsLeft) return;
    shown = state.secondsLeft;
    renderCountdown(state);
    flushArea(CONTENT_X + 10, 244, CONTENT_W - 20, 44);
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
