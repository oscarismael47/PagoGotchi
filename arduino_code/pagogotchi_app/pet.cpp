#include "pet.h"

#include <esp_heap_caps.h>
#include <esp_random.h>
#include <math.h>

#include "blit.h"
#include "clips.h"
#include "config.h"
#include "theme.h"

namespace {

constexpr float CENTER_X = PET_W / 2.0f;
constexpr float BASE_Y = 94.0f;  // centro del cuerpo en reposo
constexpr float BODY_RX = 41.0f;
constexpr float BODY_RY = 37.0f;
constexpr uint8_t MAX_PARTICLES = 30;

// Fases de una evolucion, en ms desde que empieza.
constexpr uint32_t EAT_END = 1500;    // se come las monedas
constexpr uint32_t SHAKE_END = 2300;  // tiembla
constexpr uint32_t MORPH_END = 3700;  // alterna entre las dos siluetas
constexpr uint32_t BURST_END = 4100;  // destello
static_assert(PET_REVEAL_MS > MORPH_END && PET_REVEAL_MS < BURST_END,
              "La forma nueva debe aparecer durante el destello.");

// Tamano del cuerpo por nivel; el indice 0 no se usa y el nivel 1 es el huevo.
constexpr float FORM_RX[PET_MAX_LEVEL + 1] = {0,  29, 31, 33, 35, 36,
                                              37, 39, 39, 41, 41};
constexpr float FORM_RY[PET_MAX_LEVEL + 1] = {0,  38, 29, 31, 32, 34,
                                              39, 39, 39, 40, 40};
// El aura de la ultima forma cambia de color al seguir cobrando.
constexpr uint16_t AURA_COLORS[] = {C_GOLD, C_SKY, C_PINK, C_VIOLET, C_CORAL};
constexpr uint8_t AURA_COUNT = sizeof(AURA_COLORS) / sizeof(AURA_COLORS[0]);

enum class Particle : uint8_t {
  NONE,
  COIN,
  HEART,
  SPARK,
  ZETA,
  CONFETTI,
  DROP
};
enum class Eyes : uint8_t { OPEN, BLINK, HAPPY, SLEEP, DIZZY, STAR, WIDE };
enum class Mouth : uint8_t { SMILE, BIG, OPEN, FLAT, SAD, SMALL, WAVY };

struct Colors {
  uint16_t body, belly, outline;
};

struct Bit {
  Particle type;
  float x, y, vx, vy;
  float life;  // segundos restantes
  uint16_t color;
};

TFT_eSPI* display = nullptr;
TFT_eSprite* sprite = nullptr;
Bit bits[MAX_PARTICLES];
uint16_t backgroundColor = C_PANEL;

Activity activity = Activity::IDLE;
Reaction reaction = Reaction::NONE;
uint32_t reactionStart = 0;
bool sleeping = false;
bool hungry = false;
// Hasta leer la microSD se muestra la primera forma fuera del huevo.
uint8_t formLevel = 2;
uint8_t evolveFrom = 1;
uint8_t auraIndex = 0;
float armWidth = 13;  // las primeras formas tienen brazos delgados

uint32_t lastFrame = 0;
uint32_t nextBlink = 2500;
uint32_t nextLook = 1200;
uint32_t nextEmit = 0;
float lookX = 0, lookY = 0, targetX = 0, targetY = 0;

uint32_t reactionLength(Reaction r) {
  switch (r) {
    case Reaction::KEY:
      return 320;
    case Reaction::LOVE:
      return 1700;
    case Reaction::FEED:
      return 4200;
    case Reaction::ERROR:
      return 1600;
    case Reaction::WAKE:
      return 700;
    case Reaction::EVOLVE:
      return PET_EVOLVE_MS;
    default:
      return 0;
  }
}

float randomRange(float low, float high) {
  return low + (high - low) * (esp_random() % 1000) / 1000.0f;
}

void emit(Particle type, float x, float y, float vx, float vy, float life,
          uint16_t color) {
  for (Bit& bit : bits) {
    if (bit.type != Particle::NONE) continue;
    bit = {type, x, y, vx, vy, life, color};
    return;
  }
}

// ------------------------------------------------------------- Primitivas

void thickLine(float x1, float y1, float x2, float y2, float width,
               uint16_t color) {
  sprite->drawWideLine(x1, y1, x2, y2, width, color);
}

// Curva de sonrisa (bend > 0) o de tristeza (bend < 0).
void curve(float cx, float cy, float halfWidth, float bend, float width,
           uint16_t color) {
  float px = cx - halfWidth;
  float py = cy - bend;
  for (int i = 1; i <= 6; ++i) {
    const float u = -1.0f + i / 3.0f;
    const float x = cx + u * halfWidth;
    const float y = cy - bend * u * u;
    thickLine(px, py, x, y, width, color);
    px = x;
    py = y;
  }
}

void coin(float x, float y, int radius, float spin) {
  const int rx = max(2, static_cast<int>(radius * fabsf(cosf(spin))));
  sprite->fillEllipse(x, y, rx, radius, C_GOLD_DARK);
  sprite->fillEllipse(x, y, max(1, rx - 2), radius - 2, C_GOLD);
  if (rx > radius * 0.6f && radius >= 9) {
    sprite->setTextDatum(MC_DATUM);
    sprite->setTextColor(C_GOLD_DARK);
    sprite->drawString("$", x + 1, y + 1, 2);
  }
}

void heart(float x, float y, float size, uint16_t color) {
  sprite->fillCircle(x - size / 2, y, size / 2 + 1, color);
  sprite->fillCircle(x + size / 2, y, size / 2 + 1, color);
  sprite->fillTriangle(x - size, y + 1, x + size, y + 1, x, y + size + 2,
                       color);
}

void sparkle(float x, float y, float size, uint16_t color) {
  sprite->fillTriangle(x - size, y, x, y - size / 3, x, y + size / 3, color);
  sprite->fillTriangle(x + size, y, x, y - size / 3, x, y + size / 3, color);
  sprite->fillTriangle(x, y - size, x - size / 3, y, x + size / 3, y, color);
  sprite->fillTriangle(x, y + size, x - size / 3, y, x + size / 3, y, color);
}

// ---------------------------------------------------------------- Partes

void drawEye(float x, float y, Eyes eyes, float t) {
  switch (eyes) {
    case Eyes::OPEN:
    case Eyes::WIDE: {
      const int grow = eyes == Eyes::WIDE ? 2 : 0;
      sprite->fillEllipse(x, y, 10 + grow, 12 + grow, C_DARK);
      sprite->fillEllipse(x, y, 8 + grow, 10 + grow, C_WHITE);
      sprite->fillSmoothCircle(x + lookX, y + lookY + 1, 5, C_DARK, C_WHITE);
      sprite->fillCircle(x + lookX + 2, y + lookY - 2, 2, C_WHITE);
      break;
    }
    case Eyes::BLINK:
      thickLine(x - 8, y + 2, x + 8, y + 2, 3.5f, C_DARK);
      break;
    case Eyes::HAPPY:
      curve(x, y - 2, 8, -6, 3.5f, C_DARK);
      break;
    case Eyes::SLEEP:
      curve(x, y + 3, 8, 4, 3.0f, C_DARK);
      break;
    case Eyes::DIZZY:
      thickLine(x - 6, y - 6, x + 6, y + 6, 3.0f, C_DARK);
      thickLine(x - 6, y + 6, x + 6, y - 6, 3.0f, C_DARK);
      break;
    case Eyes::STAR:
      sparkle(x, y, 12 + sinf(t * 14) * 2, C_DARK);
      sparkle(x, y, 8 + sinf(t * 14) * 2, C_GOLD);
      break;
  }
}

void drawMouth(float x, float y, Mouth mouth, float t) {
  switch (mouth) {
    case Mouth::SMILE:
      curve(x, y + 4, 10, 5, 3.0f, C_DARK);
      break;
    case Mouth::BIG:
      // Media luna abierta con lengua.
      for (int dy = 0; dy <= 12; ++dy) {
        const float u = dy / 12.0f;
        const int half = 13 * sqrtf(1.0f - u * u);
        sprite->drawFastHLine(x - half, y + dy, half * 2 + 1, C_DARK);
      }
      sprite->fillEllipse(x, y + 8, 6, 3, C_CORAL);
      break;
    case Mouth::OPEN: {
      const int open = 4 + fabsf(sinf(t * 16)) * 7;
      sprite->fillEllipse(x, y + 5, 10, open, C_DARK);
      sprite->fillEllipse(x, y + 5 + open / 2, 5, open / 3, C_CORAL);
      break;
    }
    case Mouth::FLAT:
      thickLine(x - 7, y + 5, x + 7, y + 5, 3.0f, C_DARK);
      break;
    case Mouth::SAD:
      curve(x, y + 2, 9, -5, 3.0f, C_DARK);
      break;
    case Mouth::SMALL:
      sprite->fillSmoothCircle(x, y + 5, 4, C_DARK);
      break;
    case Mouth::WAVY:
      thickLine(x - 10, y + 6, x - 5, y + 3, 2.5f, C_DARK);
      thickLine(x - 5, y + 3, x, y + 6, 2.5f, C_DARK);
      thickLine(x, y + 6, x + 5, y + 3, 2.5f, C_DARK);
      thickLine(x + 5, y + 3, x + 10, y + 6, 2.5f, C_DARK);
      break;
  }
}

void drawArm(float shoulderX, float shoulderY, float handX, float handY,
             uint16_t body, uint16_t outline) {
  const int hand = armWidth * 0.62f;
  thickLine(shoulderX, shoulderY, handX, handY, armWidth, outline);
  thickLine(shoulderX, shoulderY, handX, handY, armWidth - 4, body);
  sprite->fillSmoothCircle(handX, handY, hand, outline);
  sprite->fillSmoothCircle(handX, handY, hand - 2, body);
}

// Antena con moneda: emite ondas mientras busca el QR.
void drawAntenna(float x, float top, float t, uint16_t outline) {
  const float sway = sleeping ? 8 : sinf(t * 2.3f) * 6;
  const float tipX = x + sway;
  const float tipY = top - (sleeping ? 10 : 19);
  thickLine(x, top + 4, x + sway * 0.3f, top - 8, 5, outline);
  thickLine(x + sway * 0.3f, top - 8, tipX, tipY, 4, outline);
  const float spin =
      sleeping ? 0 : t * (activity == Activity::SEARCH ? 9 : 2);
  coin(tipX, tipY, 10, spin);
  if (activity == Activity::SEARCH) {
    const int waves = static_cast<int>(t * 6) % 3;
    for (int i = 0; i <= waves; ++i) {
      const int r = 16 + i * 7;
      sprite->drawSmoothArc(tipX, tipY, r, r - 2, 55, 125, C_SKY,
                            backgroundColor, true);
      sprite->drawSmoothArc(tipX, tipY, r, r - 2, 235, 305, C_SKY,
                            backgroundColor, true);
    }
  }
}

// ------------------------------------------------------ Partes por nivel
//
// Cada nivel agrega algo: 2 brote, 3 orejas, 4 monio y extremidades grandes,
// 5 cola, 6 audifonos, 7 cuernos, 8 alas, 9 alas grandes y capa, 10 corona y
// aura.

void drawAura(float x, float y, float t) {
  const uint16_t color = AURA_COLORS[auraIndex];
  const float pulse = sinf(t * 3) * 3;
  sprite->drawEllipse(x, y - 4, 70 + pulse, 56 + pulse, color);
  sprite->drawEllipse(x, y - 4, 69 + pulse, 55 + pulse, color);
  sprite->drawEllipse(x, y - 4, 78 - pulse, 62 - pulse, C_EDGE);
  for (int i = 0; i < 6; ++i) {
    const float a = t * 1.4f + i * PI / 3;
    sparkle(x + cosf(a) * (74 + pulse), y - 4 + sinf(a) * 58, 6, color);
  }
}

void drawCape(float x, float y, float rx, float t) {
  const float sway = sinf(t * 2.4f) * 4;
  const float top = y - 2;
  const float leftX = x - rx - 17 + sway, rightX = x + rx + 17 + sway;
  sprite->fillTriangle(x - rx * 0.8f, top, x + rx * 0.8f, top, leftX, 134,
                       C_CORAL);
  sprite->fillTriangle(x + rx * 0.8f, top, rightX, 134, leftX, 134, C_CORAL);
  thickLine(leftX, 133, rightX, 133, 4, C_GOLD);
}

void drawWings(float x, float y, float rx, float span, float t, bool fast) {
  const float flap = sinf(t * (fast ? 14 : 4)) * 6;
  for (int s = -1; s <= 1; s += 2) {
    const float rootX = x + s * rx * 0.7f;
    const float tipX = x + s * (rx + span), tipY = y - 12 - span * 0.45f + flap;
    const float lowX = x + s * (rx + span * 0.75f), lowY = y + 6 + flap * 0.5f;
    sprite->fillTriangle(rootX, y - 18, tipX, tipY, lowX, lowY, C_WHITE);
    sprite->fillTriangle(rootX, y - 18, lowX, lowY, rootX, y + 12, C_WHITE);
    // Plumas.
    for (int i = 1; i <= 3; ++i) {
      const float u = i / 4.0f;
      sprite->fillSmoothCircle(tipX + (lowX - tipX) * u,
                               tipY + (lowY - tipY) * u, span / 8 + 1, C_WHITE);
    }
    thickLine(rootX, y - 18, tipX, tipY, 3, C_SKY);
    thickLine(rootX, y - 6, lowX - s * 4, lowY - span * 0.3f, 2, C_SKY);
  }
}

void drawTail(float x, float y, float rx, float ry, float t,
              const Colors& colors) {
  const float wag = sinf(t * (sleeping ? 1.2f : 5)) * 4;
  const float ax = x + rx * 0.6f, ay = y + ry * 0.7f;
  const float bx = x + rx + 15, by = y + ry * 0.65f + wag * 0.5f;
  const float cx = x + rx + 25, cy = y + ry * 0.1f + wag;
  thickLine(ax, ay, bx, by, 12, colors.outline);
  thickLine(bx, by, cx, cy, 10, colors.outline);
  thickLine(ax, ay, bx, by, 7, colors.body);
  thickLine(bx, by, cx, cy, 5, colors.body);
  coin(cx, cy - 2, 7, t * 3);
}

void drawEars(float x, float y, float rx, float ry, float t,
              const Colors& colors) {
  const float twitch = fmodf(t, 5.0f) < 0.3f ? 3 : 0;
  const float droop = sleeping || hungry ? 12 : 0;
  for (int s = -1; s <= 1; s += 2) {
    const float inX = x + s * rx * 0.30f, inY = y - ry * 0.85f;
    const float outX = x + s * rx * 0.96f, outY = y - ry * 0.25f;
    const float tipX = x + s * (rx * 1.12f + droop * 0.4f);
    const float tipY = y - ry * 1.28f + droop - (s > 0 ? twitch : 0);
    sprite->fillTriangle(inX - s * 3, inY - 2, outX + s * 3, outY, tipX + s * 2,
                         tipY - 3, colors.outline);
    sprite->fillTriangle(inX, inY, outX, outY, tipX, tipY, colors.body);
    sprite->fillTriangle(x + s * rx * 0.55f, y - ry * 0.80f,
                         x + s * rx * 0.88f, y - ry * 0.55f, tipX - s * 4,
                         tipY + 8, C_PINK);
  }
}

void drawHorns(float x, float y, float rx, float ry) {
  for (int s = -1; s <= 1; s += 2) {
    const float baseX = x + s * rx * 0.34f, baseY = y - ry * 0.86f;
    const float tipX = x + s * rx * 0.62f, tipY = y - ry - 17;
    sprite->fillTriangle(baseX - 8, baseY, baseX + 8, baseY, tipX, tipY - 2,
                         C_GOLD_DARK);
    sprite->fillTriangle(baseX - 5, baseY, baseX + 5, baseY, tipX, tipY + 2,
                         C_GOLD);
  }
}

// Detras del cuerpo.
void drawBackParts(uint8_t level, float x, float y, float rx, float ry,
                   float t, bool party, const Colors& colors) {
  if (level >= 10) drawAura(x, y, t);
  if (level >= 9) drawCape(x, y, rx, t);
  if (level >= 8) drawWings(x, y, rx, level >= 9 ? 38 : 23, t, party);
  if (level >= 5) drawTail(x, y, rx, ry, t, colors);
  if (level >= 3) drawEars(x, y, rx, ry, t, colors);
  if (level >= 7) drawHorns(x, y, rx, ry);
}

// Delante del cuerpo.
void drawAccessories(uint8_t level, float x, float y, float rx, float ry) {
  if (level >= 2 && level <= 5) {  // brote
    thickLine(x - 13, y - ry + 4, x - 17, y - ry - 8, 3, C_MINT_DARK);
    sprite->fillEllipse(x - 24, y - ry - 11, 8, 4, rgb(130, 230, 90));
    sprite->fillEllipse(x - 11, y - ry - 12, 7, 4, rgb(90, 200, 70));
  }
  if (level >= 4) {  // monio
    const float by = y + ry - 7;
    sprite->fillTriangle(x - 17, by - 8, x - 17, by + 8, x, by, C_CORAL);
    sprite->fillTriangle(x + 17, by - 8, x + 17, by + 8, x, by, C_CORAL);
    sprite->fillSmoothCircle(x, by, 5, C_PINK);
  }
  if (level >= 6 && level <= 9) {  // audifonos
    curve(x, y - ry - 2, rx - 2, -22, 5, C_VIOLET);
    sprite->fillSmoothRoundRect(x - rx - 5, y - 20, 13, 26, 6, C_VIOLET);
    sprite->fillSmoothRoundRect(x + rx - 7, y - 20, 13, 26, 6, C_VIOLET);
  }
  if (level >= 10) {  // corona, bajo la moneda de la antena
    const float cx = x + 3, cy = y - ry + 3;
    sprite->fillRect(cx - 14, cy - 5, 29, 9, C_GOLD);
    sprite->fillTriangle(cx - 14, cy - 5, cx - 14, cy - 18, cx - 6, cy - 5,
                         C_GOLD);
    sprite->fillTriangle(cx - 8, cy - 5, cx, cy - 19, cx + 8, cy - 5, C_GOLD);
    sprite->fillTriangle(cx + 6, cy - 5, cx + 14, cy - 18, cx + 14, cy - 5,
                         C_GOLD);
    thickLine(cx - 13, cy + 3, cx + 13, cy + 3, 2, C_GOLD_DARK);
    sprite->fillSmoothCircle(cx, cy - 1, 3, C_CORAL);
  }
}

// Mitad de arriba mas angosta que la de abajo.
void eggShape(float x, float y, float rx, float ry, uint16_t color) {
  for (int dy = -static_cast<int>(ry); dy <= static_cast<int>(ry); ++dy) {
    const float v = dy / ry;
    const float narrow = v < 0 ? 1.0f + 0.22f * v : 1.0f;
    const int half = rx * sqrtf(max(0.0f, 1.0f - v * v)) * narrow;
    sprite->drawFastHLine(x - half, y + dy, half * 2 + 1, color);
  }
}

void drawEgg(float x, float y, float rx, float ry, const Colors& colors) {
  const bool plain = colors.body == C_MINT;
  const uint16_t shell = plain ? rgb(250, 242, 220) : colors.belly;
  const uint16_t spot = plain ? C_MINT : colors.body;
  eggShape(x, y, rx + 3, ry + 3, colors.outline);
  eggShape(x, y, rx, ry, shell);
  sprite->fillEllipse(x - 15, y + 20, 7, 6, spot);
  sprite->fillEllipse(x + 17, y + 12, 5, 7, spot);
  sprite->fillEllipse(x + 4, y + 29, 5, 4, spot);
  sprite->fillEllipse(x - 20, y - 4, 3, 5, spot);
  // Grieta en la punta.
  const float top = y - ry + 11;
  thickLine(x - 15, top + 2, x - 8, top + 8, 2.5f, colors.outline);
  thickLine(x - 8, top + 8, x - 1, top, 2.5f, colors.outline);
  thickLine(x - 1, top, x + 6, top + 9, 2.5f, colors.outline);
  thickLine(x + 6, top + 9, x + 13, top + 3, 2.5f, colors.outline);
}

// Una silueta blanca: todo lo dibujado sobre el fondo se vuelve blanco.
void whiten() {
  for (int py = 0; py < PET_H; ++py) {
    for (int px = 0; px < PET_W; ++px) {
      if (sprite->readPixel(px, py) != backgroundColor) {
        sprite->drawPixel(px, py, C_WHITE);
      }
    }
  }
}

// `age` es el tiempo dentro del destello.
void drawBurst(float x, float y, uint32_t age) {
  const float p = static_cast<float>(age) / (BURST_END - MORPH_END);
  if (p < 0.5f) {
    sprite->fillSmoothCircle(x, y, 24 + p * 130, C_WHITE);
    return;
  }
  const float inner = 40 + (p - 0.5f) * 110;
  for (int i = 0; i < 12; ++i) {
    const float a = i * PI / 6;
    thickLine(x + cosf(a) * inner, y + sinf(a) * inner,
              x + cosf(a) * (inner + 22), y + sinf(a) * (inner + 22), 5,
              i % 2 ? C_GOLD : C_WHITE);
  }
}

// Brazos y objeto segun la actividad.
void drawActivity(Activity shown, float x, float y, float rx, float t,
                  uint16_t body, uint16_t outline) {
  // Los hombros quedan por debajo de las mejillas.
  const float lsx = x - rx + 8, rsx = x + rx - 8, sy = y + 17;
  const float swing = sinf(t * 2.6f) * 3;

  switch (shown) {
    case Activity::IDLE:
      drawArm(lsx, sy, x - rx - 6, y + 29 + swing, body, outline);
      drawArm(rsx, sy, x + rx + 6, y + 29 - swing, body, outline);
      break;
    case Activity::PARTY: {
      const float a = sinf(t * 13) * 8;
      drawArm(lsx, sy, x - rx - 15, y - 4 + a, body, outline);
      drawArm(rsx, sy, x + rx + 15, y - 4 - a, body, outline);
      break;
    }
    case Activity::CALC: {
      const bool typing = reaction == Reaction::KEY;
      const float cy = y + 22 + (typing ? 3 : 0);
      sprite->fillSmoothRoundRect(x - 19, cy, 38, 34, 5, C_DARK);
      sprite->fillRect(x - 14, cy + 4, 28, 8, C_SKY);
      const int active = typing ? (reactionStart / 7) % 6
                                : static_cast<int>(t * 3) % 6;
      for (int i = 0; i < 6; ++i) {
        sprite->fillRect(x - 13 + (i % 3) * 10, cy + 16 + (i / 3) * 8, 7, 5,
                         i == active ? C_GOLD : C_MUTED);
      }
      drawArm(lsx, sy, x - 22, cy + 18, body, outline);
      const float tap = fabsf(sinf(t * 8)) * 5;
      drawArm(rsx, sy, x + 23 - tap, cy + 20 - tap, body, outline);
      break;
    }
    case Activity::PHONE: {
      const float shake =
          static_cast<int>(t * 2) % 3 == 0 ? sinf(t * 40) * 2 : 0;
      drawArm(lsx, sy, x - rx - 6, y + 29 + swing, body, outline);
      sprite->fillSmoothRoundRect(x + rx - 1 + shake, y - 12, 22, 38, 5,
                                  C_DARK);
      sprite->fillRect(x + rx + 3 + shake, y - 6, 14, 24, C_SKY);
      sprite->fillCircle(x + rx + 10 + shake, y + 22, 2, C_MUTED);
      drawArm(rsx, sy, x + rx + 11 + shake, y + 28, body, outline);
      break;
    }
    case Activity::READ: {
      const float by = y + 24;
      sprite->fillSmoothRoundRect(x - 32, by, 64, 30, 4, C_VIOLET);
      sprite->fillRect(x - 28, by + 3, 27, 22, C_WHITE);
      sprite->fillRect(x + 1, by + 3, 27, 22, C_WHITE);
      for (int i = 0; i < 4; ++i) {
        sprite->drawFastHLine(x - 25, by + 7 + i * 5, 20, C_MUTED);
        sprite->drawFastHLine(x + 5, by + 7 + i * 5, 20, C_MUTED);
      }
      const float turn = fmodf(t, 2.4f) / 0.5f;  // pagina que se voltea
      if (turn < 1.0f) {
        const float edge = x + 28 - 56 * turn;
        sprite->fillTriangle(x, by + 3, x, by + 25, edge, by - 3,
                             C_MINT_LIGHT);
      }
      drawArm(lsx, sy, x - 36, by + 14, body, outline);
      drawArm(rsx, sy, x + 36, by + 14, body, outline);
      break;
    }
    case Activity::CHART: {
      sprite->fillSmoothRoundRect(2, y - 18, 40, 46, 4, C_WHITE);
      const uint16_t colors[] = {C_CORAL, C_SKY, C_MINT_DARK};
      for (int i = 0; i < 3; ++i) {
        const int h = 10 + i * 8 + sinf(t * 3 + i) * 5;
        sprite->fillRect(7 + i * 11, y + 22 - h, 8, h, colors[i]);
      }
      const float point = sinf(t * 3) * 5;
      drawArm(lsx, sy, x - rx - 6, y + 23, body, outline);
      thickLine(x - rx - 6, y + 23, 36, y + 6 + point, 3, C_GOLD);
      drawArm(rsx, sy, x + rx + 6, y + 29, body, outline);
      break;
    }
    case Activity::TOOLS: {
      drawArm(lsx, sy, x - rx - 6, y + 29 + swing, body, outline);
      const float a = sinf(t * 7) * 0.5f - 0.7f;
      const float hx = x + rx + 8, hy = y + 18;
      const float tx = hx + cosf(a) * 22, ty = hy + sinf(a) * 22;
      thickLine(hx, hy, tx, ty, 6, C_MUTED);
      sprite->fillSmoothCircle(tx, ty, 8, C_MUTED);
      sprite->fillTriangle(tx, ty, tx + cosf(a - 0.5f) * 12,
                           ty + sinf(a - 0.5f) * 12, tx + cosf(a + 0.5f) * 12,
                           ty + sinf(a + 0.5f) * 12, backgroundColor);
      drawArm(rsx, sy, hx, hy, body, outline);
      break;
    }
    case Activity::SIGN: {
      // Senala el QR que esta a su izquierda.
      const float push = fabsf(sinf(t * 4)) * 8;
      drawArm(lsx, sy, x - rx - 14 - push, y + 13, body, outline);
      sprite->fillTriangle(x - rx - 38 - push, y + 13, x - rx - 24 - push,
                           y + 3, x - rx - 24 - push, y + 23, C_GOLD);
      drawArm(rsx, sy, x + rx + 6, y + 29 - swing, body, outline);
      break;
    }
    case Activity::SEARCH: {
      drawArm(lsx, sy, x - rx - 11, y + 10 + swing * 2, body, outline);
      drawArm(rsx, sy, x + rx + 11, y + 10 - swing * 2, body, outline);
      for (int i = 0; i < 3; ++i) {
        const float a = t * 4 + i * 2.1f;
        sprite->fillSmoothCircle(x + cosf(a) * 64, y + 6 + sinf(a) * 16, 3,
                                 C_SKY);
      }
      break;
    }
  }
}

// Monedas que caen directo a la boca.
void emitFood(uint32_t now, float x, float y) {
  const float startX = randomRange(18, PET_W - 18);
  emit(Particle::COIN, startX, 4, (x - startX) * 2.2f, (y + 2) * 2.1f, 0.44f,
       C_GOLD);
  nextEmit = now + 140;
}

void emitConfetti(uint32_t now) {
  const uint16_t colors[] = {C_GOLD, C_CORAL, C_SKY, C_VIOLET, C_PINK};
  for (int i = 0; i < 3; ++i) {
    emit(Particle::CONFETTI, randomRange(6, PET_W - 6), 0,
         randomRange(-20, 20), randomRange(30, 80), 1.6f,
         colors[esp_random() % 5]);
  }
  nextEmit = now + 90;
}

void emitParticles(uint32_t now, float x, float y, uint32_t age) {
  if (now < nextEmit) return;
  const bool paid =
      reaction == Reaction::FEED || reaction == Reaction::EVOLVE;
  if (sleeping) {
    emit(Particle::ZETA, x + 34, y - 30, 9, -16, 2.4f, C_SKY);
    nextEmit = now + 800;
  } else if (reaction == Reaction::LOVE) {
    emit(Particle::HEART, x + randomRange(-45, 45), y - 10,
         randomRange(-8, 8), randomRange(-45, -25), 1.2f, C_PINK);
    nextEmit = now + 160;
  } else if (paid && age < EAT_END) {
    emitFood(now, x, y);
  } else if (reaction == Reaction::EVOLVE && age < BURST_END) {
    emit(Particle::SPARK, x + randomRange(-70, 70), y + randomRange(-55, 35),
         0, -22, 0.6f, esp_random() % 2 ? C_WHITE : C_GOLD);
    nextEmit = now + 60;
  } else if (paid) {
    emitConfetti(now);
  } else if (reaction == Reaction::ERROR) {
    emit(Particle::DROP, x + 34, y - 20, 12, 20, 0.8f, C_SKY);
    nextEmit = now + 350;
  } else if (activity == Activity::PARTY) {
    emit(Particle::SPARK, randomRange(12, PET_W - 12), randomRange(10, 100), 0,
         -6, 0.7f, C_GOLD);
    nextEmit = now + 180;
  } else {
    emit(Particle::SPARK, randomRange(10, PET_W - 10), randomRange(8, 50), 0,
         -4, 0.8f, C_EDGE);
    nextEmit = now + 1100;
  }
}

void drawParticles(float dt, float t) {
  for (Bit& bit : bits) {
    if (bit.type == Particle::NONE) continue;
    bit.life -= dt;
    bit.x += bit.vx * dt;
    bit.y += bit.vy * dt;
    if (bit.life <= 0 || bit.y > PET_H + 6) {
      bit.type = Particle::NONE;
      continue;
    }
    switch (bit.type) {
      case Particle::COIN:
        coin(bit.x, bit.y, 9, t * 12 + bit.vx);
        break;
      case Particle::HEART:
        heart(bit.x + sinf(t * 6 + bit.y * 0.1f) * 3, bit.y, 6, bit.color);
        break;
      case Particle::SPARK:
        sparkle(bit.x, bit.y, 3 + fabsf(sinf(bit.life * 8)) * 3, bit.color);
        break;
      case Particle::ZETA:
        sprite->setTextDatum(MC_DATUM);
        sprite->setTextColor(bit.color);
        sprite->drawString("Z", bit.x, bit.y, bit.life > 1.2f ? 2 : 4);
        break;
      case Particle::CONFETTI:
        sprite->fillRect(bit.x, bit.y,
                         3 + abs(static_cast<int>(t * 20 + bit.vx)) % 4, 5,
                         bit.color);
        break;
      case Particle::DROP:
        sprite->fillCircle(bit.x, bit.y, 4, bit.color);
        sprite->fillTriangle(bit.x - 4, bit.y, bit.x + 4, bit.y, bit.x,
                             bit.y - 9, bit.color);
        break;
      default:
        break;
    }
  }
}

// Animacion que se repite segun lo que este pasando.
Clip baseClip() {
  if (sleeping) return Clip::SLEEP;
  switch (activity) {
    case Activity::CALC:
      return Clip::AMOUNT;
    case Activity::PHONE:
      return Clip::PHONE;
    case Activity::READ:
      return Clip::READ;
    case Activity::CHART:
      return Clip::CHART;
    case Activity::TOOLS:
      return Clip::TOOLS;
    case Activity::SIGN:
      return Clip::SIGN;
    case Activity::SEARCH:
      return Clip::SEARCH;
    case Activity::IDLE:
      return hungry ? Clip::HUNGRY : Clip::IDLE;
    default:
      return Clip::IDLE;
  }
}

}  // namespace

bool petBegin(TFT_eSPI& tft) {
  // Sin esta memoria solo se ve la mascota anterior.
  if (!clipsBegin()) Serial.println("AVISO: sin memoria para Gotchi.");
  static TFT_eSprite instance(&tft);
  display = &tft;
  sprite = &instance;
  sprite->setColorDepth(16);
  // La mascota se redibuja muchas veces por segundo: en RAM interna es mucho
  // mas rapida que en PSRAM.
  heap_caps_malloc_extmem_enable(PET_W * PET_H * 2 + 1024);
  const bool ok = sprite->createSprite(PET_W, PET_H) != nullptr;
  heap_caps_malloc_extmem_enable(4096);  // valor normal del sistema
  return ok;
}

void petSetActivity(Activity next) { activity = next; }

void petReact(Reaction next) {
  if (next == Reaction::FEED) clipsPlay(Clip::PAY);
  if (next == Reaction::LOVE) clipsPlay(Clip::LOVE);
  if (next == Reaction::ERROR) clipsPlay(Clip::ERROR);
  if (next == Reaction::UNPAID) clipsPlay(Clip::UNPAID);
  // Una evolucion solo la interrumpe un error.
  if (reaction == Reaction::EVOLVE && next != Reaction::ERROR &&
      millis() - reactionStart < PET_EVOLVE_MS) {
    return;
  }
  // Una tecla no interrumpe una reaccion importante.
  if (next == Reaction::KEY && reaction != Reaction::NONE &&
      reaction != Reaction::KEY) {
    return;
  }
  reaction = next;
  reactionStart = millis();
  nextEmit = 0;
}

void petSetSleeping(bool value) {
  if (sleeping == value) return;
  sleeping = value;
  nextEmit = 0;
}

bool petSleeping() { return sleeping; }

void petSetHungry(bool value) { hungry = value; }

void petSetLevel(uint8_t level, uint8_t aura) {
  formLevel = constrain(level, 1, PET_MAX_LEVEL);
  auraIndex = aura % AURA_COUNT;
  clipsSetLevel(formLevel);
}

uint32_t petEvolve(uint8_t fromLevel) {
  evolveFrom = constrain(fromLevel, 1, PET_MAX_LEVEL);
  sleeping = false;
  reaction = Reaction::EVOLVE;
  reactionStart = millis();
  nextEmit = 0;
  const uint32_t reveal = clipsEvolve(evolveFrom);
  return reveal ? reveal : PET_REVEAL_MS;
}

bool petDrawIntro(uint16_t frame, int16_t x, int16_t y) {
  if (!sprite || !clipsDrawFrame(*sprite, PET_OFFICIAL_LEVEL, Clip::HELLO,
                                 frame)) {
    return false;
  }
  blit(*display, *sprite, 0, 0, PET_W, PET_H, x, y);
  return true;
}

void petRender(uint32_t now, int16_t screenX, int16_t screenY,
               uint16_t background, TFT_eSprite* canvas, bool toScreen) {
  if (!sprite) return;
  // Las animaciones estan dibujadas sobre el color del panel.
  if (background == C_PANEL && clipsDraw(*sprite, now, baseClip())) {
    if (canvas) sprite->pushToSprite(canvas, screenX, screenY);
    if (toScreen) {
      blit(*display, *sprite, 0, 0, PET_W, PET_H, screenX, screenY);
    }
    return;
  }
  backgroundColor = background;
  const float dt = min<uint32_t>(now - lastFrame, 200) / 1000.0f;
  lastFrame = now;
  const float t = now / 1000.0f;

  const uint32_t age = now - reactionStart;
  if (reaction != Reaction::NONE && age >= reactionLength(reaction)) {
    reaction = Reaction::NONE;
  }

  // Momento de la evolucion.
  const bool evolving = reaction == Reaction::EVOLVE;
  const bool eating = (reaction == Reaction::FEED || evolving) && age < EAT_END;
  const bool shaking = evolving && age >= EAT_END && age < SHAKE_END;
  const bool morphing = evolving && age >= SHAKE_END && age < MORPH_END;
  const bool bursting = evolving && age >= MORPH_END && age < BURST_END;
  uint8_t level = formLevel;
  if (evolving && age < PET_REVEAL_MS) level = evolveFrom;
  if (morphing) {
    // Alterna cada vez mas rapido entre la forma vieja y la nueva.
    const float u =
        static_cast<float>(age - SHAKE_END) / (MORPH_END - SHAKE_END);
    level = static_cast<int>(u * u * 12) % 2 ? formLevel : evolveFrom;
  }
  const bool egg = level == 1;
  armWidth = level >= 4 ? 13 : 11;

  // Movimiento: respiracion, rebotes, saltos y sacudidas.
  float squash =
      sinf(t * (sleeping ? 1.5f : 3.2f)) * (sleeping ? 0.05f : 0.03f);
  float jump = 0;
  float shake = 0;
  const bool party =
      (reaction == Reaction::FEED && age >= EAT_END) ||
      (evolving && age >= BURST_END) ||
      (reaction == Reaction::NONE && activity == Activity::PARTY && !sleeping);
  if (reaction == Reaction::KEY) {
    squash += sinf(age / 320.0f * PI * 2) * 0.12f;
  } else if (party) {
    const float phase = fabsf(sinf(t * 6.5f));
    jump = phase * (egg ? 8 : 18);
    squash = phase < 0.3f ? 0.14f : -0.06f;
  } else if (shaking || morphing) {
    shake = sinf(t * 50) *
            (1.0f + 3.0f * (age - EAT_END) / (MORPH_END - EAT_END));
  } else if (evolving) {
    // Comiendo o dentro del destello: quieto.
  } else if (reaction == Reaction::LOVE) {
    shake = sinf(t * 10) * 4;
    jump = fabsf(sinf(t * 5)) * 6;
  } else if (reaction == Reaction::ERROR) {
    shake = sinf(t * 45) * 5 * (1.0f - min<uint32_t>(age, 1600) / 1600.0f);
  } else if (reaction == Reaction::WAKE) {
    jump = sinf(min<uint32_t>(age, 700) / 700.0f * PI) * 16;
    squash = -0.08f;
  } else if (!sleeping && egg) {
    // El huevo se tambalea de vez en cuando.
    if (fmodf(t, 4.0f) < 0.8f) shake = sinf(t * 16) * 4;
  } else if (!sleeping && activity == Activity::IDLE) {
    // De vez en cuando da un salto.
    const float cycle = fmodf(t, 9.0f);
    if (cycle < 0.55f) {
      jump = sinf(cycle / 0.55f * PI) * (hungry ? 5 : 15);
    } else if (cycle < 0.75f) {
      squash = 0.12f;
    }
  }
  if (egg) squash *= 0.35f;

  const float k = FORM_RX[level] / BODY_RX;  // separacion de la cara
  const float rx = FORM_RX[level] * (1 + squash);
  const float ry = FORM_RY[level] * (1 - squash) * (sleeping ? 0.92f : 1.0f);
  const float x = CENTER_X + shake;
  const float y = BASE_Y + (BODY_RY - ry) - jump;  // la base no se mueve

  // La mirada cambia sola; al teclear mira hacia el contenido.
  if (now >= nextLook) {
    targetX = randomRange(-3, 3);
    targetY = randomRange(-2, 2);
    nextLook = now + 700 + esp_random() % 2200;
  }
  if (reaction == Reaction::KEY || activity == Activity::SIGN) targetX = -3;
  if (activity == Activity::CALC || activity == Activity::READ) targetY = 3;
  lookX += (targetX - lookX) * 0.35f;
  lookY += (targetY - lookY) * 0.35f;

  Colors colors = {C_MINT, C_MINT_LIGHT, C_MINT_DARK};
  if (reaction == Reaction::ERROR) {
    colors = {rgb(255, 150, 160), rgb(255, 215, 218), rgb(170, 60, 80)};
  } else if (sleeping) {
    colors = {rgb(110, 190, 220), rgb(190, 230, 245), rgb(50, 100, 140)};
  } else if (hungry && reaction == Reaction::NONE) {
    colors = {rgb(150, 205, 185), rgb(215, 235, 225), rgb(80, 125, 115)};
  }

  Eyes eyes = Eyes::OPEN;
  Mouth mouth = Mouth::SMILE;
  if (sleeping) {
    eyes = Eyes::SLEEP;
    mouth = Mouth::SMALL;
  } else if (eating) {
    eyes = Eyes::WIDE;
    mouth = Mouth::OPEN;
  } else if (shaking || morphing) {
    eyes = Eyes::BLINK;
    mouth = Mouth::FLAT;
  } else if (reaction == Reaction::FEED || evolving) {
    eyes = Eyes::STAR;
    mouth = Mouth::BIG;
  } else if (reaction == Reaction::LOVE) {
    eyes = Eyes::HAPPY;
    mouth = Mouth::BIG;
  } else if (reaction == Reaction::ERROR) {
    eyes = Eyes::DIZZY;
    mouth = Mouth::WAVY;
  } else if (reaction == Reaction::WAKE) {
    eyes = Eyes::WIDE;
    mouth = Mouth::SMALL;
  } else if (activity == Activity::PARTY) {
    eyes = Eyes::HAPPY;
    mouth = Mouth::BIG;
  } else if (activity == Activity::SEARCH) {
    eyes = Eyes::WIDE;
    mouth = Mouth::SMALL;
  } else if (hungry && activity == Activity::IDLE) {
    mouth = Mouth::SAD;
  } else if (activity == Activity::TOOLS) {
    mouth = Mouth::FLAT;
  }
  if (now >= nextBlink) {
    if (eyes == Eyes::OPEN) eyes = Eyes::BLINK;
    if (now >= nextBlink + 140) nextBlink = now + 1800 + esp_random() % 3200;
  }

  sprite->fillSprite(background);

  // Piso y sombra, que se encoge al saltar. La silueta no los lleva.
  if (!morphing) {
    sprite->fillEllipse(CENTER_X, 138, 62, 7, C_PANEL_HI);
    const int shadow = static_cast<int>(rx * (1.0f - jump / 55.0f));
    sprite->fillEllipse(x, 138, shadow, 5, C_DARK);
  }

  const float faceY = egg ? y - 4 : y - 9;
  if (egg) {
    if (activity == Activity::SEARCH) {
      drawAntenna(x, y - ry, t, colors.outline);
    }
    drawEgg(x, y, rx, ry, colors);
  } else {
    drawBackParts(level, x, y, rx, ry, t, party, colors);

    // Patas.
    const float footW = level >= 4 ? 14 : 11, footH = level >= 4 ? 8 : 6;
    const float feetY = min(134.0f, y + ry - 1);
    const float step = party ? sinf(t * 13) * 5 : 0;
    for (int side = -1; side <= 1; side += 2) {
      const float footX = x + side * 19 * k + side * step;
      sprite->fillEllipse(footX, feetY, footW, footH, colors.outline);
      sprite->fillEllipse(footX, feetY - 1, footW - 3, footH - 3, colors.body);
    }

    // Con corona la moneda va mas arriba, salvo al saltar para no salirse.
    const float lift = level >= 10 ? max(0.0f, 7.0f - jump) : 0.0f;
    drawAntenna(x + 6, y - ry - lift, t, colors.outline);

    // Cuerpo con volumen.
    sprite->fillEllipse(x, y, rx + 3, ry + 3, colors.outline);
    sprite->fillEllipse(x, y, rx, ry, colors.body);
    sprite->fillEllipse(x, y + ry * 0.42f, rx * 0.66f, ry * 0.46f,
                        colors.belly);
    sprite->fillEllipse(x - rx * 0.52f, y - ry * 0.56f, 8, 5, colors.belly);
    sprite->fillCircle(x - rx * 0.68f, y - ry * 0.32f, 2, colors.belly);
  }

  // Cara.
  if (!morphing) {
    const float eyeGap = egg ? 12 : 16 * max(k, 0.85f);
    drawEye(x - eyeGap, faceY, eyes, t);
    drawEye(x + eyeGap, faceY, eyes, t);
    if (!(hungry && reaction == Reaction::NONE)) {
      sprite->fillEllipse(x - 29 * k, faceY + 14, 6 * k, 4, C_PINK);
      sprite->fillEllipse(x + 29 * k, faceY + 14, 6 * k, 4, C_PINK);
    }
    drawMouth(x, faceY + 12, mouth, t);
  }

  if (!egg) {
    drawAccessories(level, x, y, rx, ry);
    Activity shown = activity;
    if (reaction == Reaction::FEED || reaction == Reaction::LOVE) {
      shown = Activity::PARTY;
    }
    if (evolving) {
      shown = eating || party ? Activity::PARTY : Activity::IDLE;
    }
    if (sleeping) shown = Activity::IDLE;
    // Brazos y objetos van a la misma altura en todas las formas.
    drawActivity(shown, x, BASE_Y - jump, rx, t, colors.body, colors.outline);
  }

  if (morphing) whiten();
  if (bursting) drawBurst(x, y, age - MORPH_END);

  // Con hambre piensa en monedas.
  if (hungry && !sleeping && reaction == Reaction::NONE &&
      activity == Activity::IDLE) {
    sprite->fillCircle(x - 44, y - 28, 3, C_WHITE);
    sprite->fillCircle(x - 54, y - 38, 4, C_WHITE);
    sprite->fillSmoothCircle(x - 64, y - 54, 15, C_WHITE);
    coin(x - 64, y - 54, 10, t * 3);
  }

  emitParticles(now, x, y, age);
  drawParticles(dt, t);

  if (canvas) sprite->pushToSprite(canvas, screenX, screenY);
  if (toScreen) {
    blit(*display, *sprite, 0, 0, PET_W, PET_H, screenX, screenY);
  }
}
