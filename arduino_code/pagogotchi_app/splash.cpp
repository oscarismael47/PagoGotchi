#include "splash.h"

#include <math.h>

#include "blit.h"
#include "config.h"
#include "pet.h"
#include "theme.h"
#include "title_art.h"
#include "ui.h"

// Enviar pixeles es lo que mas tarda: en cada cuadro solo se manda lo que
// cambio.

namespace {

constexpr uint32_t FRAME_MS = 66;
constexpr uint16_t FRAMES = 52;  // los mismos que la animacion "hola"
constexpr uint16_t RADIO_FRAME = 18;
constexpr uint16_t TITLE_FRAME = 24;
constexpr uint16_t SUBTITLE_FRAME = 37;
constexpr uint16_t FADE_FRAMES = 6;
constexpr uint32_t HOLD_MS = 500;

constexpr int16_t PET_LEFT = (SCREEN_W - PET_W) / 2;
constexpr int16_t PET_TOP = 14;
constexpr int16_t DROP = 14;  // altura desde la que caen las letras
constexpr int16_t TITLE_TOP = PET_TOP + PET_H, TITLE_H = 72;
constexpr int16_t SUBTITLE_LEFT = 90, SUBTITLE_W = 300;
constexpr int16_t SUBTITLE_TOP = 238, SUBTITLE_H = 24;
constexpr int16_t BAR_LEFT = 110, BAR_W = 260, BAR_Y = 278;
constexpr int16_t STEP_TOP = BAR_Y + 18, STEP_H = 22;
constexpr int16_t HIDDEN = -1000;  // letra que aun no empieza a caer

// Destellos a los lados, lejos de Gotchi y del nombre.
constexpr int16_t STARS[][2] = {
    {30, 28},   {72, 52},   {118, 34},  {52, 96},   {104, 118}, {22, 142},
    {134, 80},  {362, 40},  {410, 22},  {452, 66},  {386, 104}, {436, 126},
    {346, 132}, {466, 104}};
constexpr uint8_t STAR_COUNT = sizeof(STARS) / sizeof(STARS[0]);

uint16_t mix(uint16_t from, uint16_t to, float u) {
  const auto part = [u](int a, int b) {
    return static_cast<int>(a + (b - a) * u);
  };
  return static_cast<uint16_t>(
      part(from >> 11, to >> 11) << 11 |
      part((from >> 5) & 63, (to >> 5) & 63) << 5 |
      part(from & 31, to & 31));
}

void send(TFT_eSPI& tft, int16_t x, int16_t y, int16_t w, int16_t h) {
  blit(tft, uiCanvas(), x, y, w, h, x, y);
}

// Un tercio de los destellos en cada cuadro.
void drawStars(TFT_eSPI& tft, uint16_t frame) {
  TFT_eSprite& canvas = uiCanvas();
  for (uint8_t i = frame % 3; i < STAR_COUNT; i += 3) {
    const int16_t x = STARS[i][0], y = STARS[i][1];
    const float glow = 0.5f + 0.5f * sinf(frame * 0.35f + i * 1.7f);
    const int16_t r = 2 + static_cast<int16_t>(glow * 4);
    const uint16_t color = mix(rgb(40, 56, 110), rgb(190, 214, 255), glow);
    canvas.fillRect(x - 7, y - 7, 15, 15, C_SPLASH);
    canvas.drawFastHLine(x - r, y, 2 * r + 1, color);
    canvas.drawFastVLine(x, y - r, 2 * r + 1, color);
    canvas.fillRect(x - 1, y - 1, 3, 3, color);
    send(tft, x - 7, y - 7, 15, 15);
  }
}

void drawBar(TFT_eSPI& tft, uint16_t frame, float done) {
  TFT_eSprite& canvas = uiCanvas();
  constexpr int16_t LEFT = BAR_LEFT - 12, TOP = BAR_Y - 6, W = BAR_W + 24,
                    H = 24;
  canvas.fillRect(LEFT, TOP, W, H, C_SPLASH);
  canvas.fillRoundRect(BAR_LEFT, BAR_Y, BAR_W, 12, 6, rgb(30, 40, 88));
  const int16_t filled = 12 + static_cast<int16_t>((BAR_W - 12) * done);
  canvas.fillRoundRect(BAR_LEFT, BAR_Y, filled, 12, 6, C_MINT);
  // La moneda gira en la punta.
  const int16_t x = BAR_LEFT + filled - 6, y = BAR_Y + 6;
  const int16_t wide = max<int16_t>(2, 11 * fabsf(cosf(frame * 0.5f)));
  canvas.fillEllipse(x, y, wide, 11, C_GOLD_DARK);
  canvas.fillEllipse(x, y, max(1, wide - 2), 9, C_GOLD);
  if (wide > 6) canvas.drawEllipse(x, y, wide / 2, 5, C_GOLD_DARK);
  send(tft, LEFT, TOP, W, H);
}

void drawStep(TFT_eSPI& tft, const char* step) {
  TFT_eSprite& canvas = uiCanvas();
  canvas.fillRect(BAR_LEFT, STEP_TOP, BAR_W, STEP_H, C_SPLASH);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(C_MUTED, C_SPLASH);
  canvas.drawString(step, SCREEN_W / 2, BAR_Y + 28, 2);
  send(tft, BAR_LEFT, STEP_TOP, BAR_W, STEP_H);
}

// Altura de una letra en un cuadro: caen una por una y rebotan.
int16_t letterY(uint8_t number, int32_t frame) {
  const float since = frame - (TITLE_FRAME + number * 1.2f);
  if (since < 0) return HIDDEN;
  const float u = min(1.0f, since / 6.0f);
  const float fall = u < 0.6f ? 1.0f - (u / 0.6f) * (u / 0.6f)
                              : -sinf((u - 0.6f) / 0.4f * PI) * 0.14f;
  return TITLE_LETTERS[number].y - static_cast<int16_t>(fall * DROP);
}

void drawLetter(const TitleLetter& letter, int16_t y) {
  TFT_eSprite& canvas = uiCanvas();
  for (uint16_t i = 0; i < static_cast<uint16_t>(letter.w) * letter.h; ++i) {
    const uint8_t pair = letter.pixels[i / 2];
    const uint8_t color = i % 2 ? pair & 15 : pair >> 4;
    if (!color) continue;
    canvas.drawPixel(letter.x + i % letter.w, y + i / letter.w,
                     TITLE_PALETTE[color]);
  }
}

// Redibuja solo la franja de las letras que se movieron desde `before`.
void drawTitle(TFT_eSPI& tft, int32_t before, uint16_t frame) {
  int16_t left = SCREEN_W, right = 0;
  uint8_t number = 0;
  for (const TitleLetter& letter : TITLE_LETTERS) {
    if (letterY(number, frame) != letterY(number, before)) {
      left = min<int16_t>(left, letter.x);
      right = max<int16_t>(right, letter.x + letter.w);
    }
    ++number;
  }
  if (right <= left) return;
  uiCanvas().fillRect(left, TITLE_TOP, right - left, TITLE_H, C_SPLASH);
  number = 0;
  // Se repasan en orden las que tocan la franja: sus bordes se enciman.
  for (const TitleLetter& letter : TITLE_LETTERS) {
    const int16_t y = letterY(number++, frame);
    if (y != HIDDEN && letter.x < right && letter.x + letter.w > left) {
      drawLetter(letter, y);
    }
  }
  send(tft, left, TITLE_TOP, right - left, TITLE_H);
}

void drawSubtitle(TFT_eSPI& tft, int32_t before, uint16_t frame) {
  if (frame < SUBTITLE_FRAME || before >= SUBTITLE_FRAME + FADE_FRAMES) return;
  TFT_eSprite& canvas = uiCanvas();
  const float u =
      min(1.0f, (frame - SUBTITLE_FRAME) / static_cast<float>(FADE_FRAMES));
  canvas.fillRect(SUBTITLE_LEFT, SUBTITLE_TOP, SUBTITLE_W, SUBTITLE_H,
                  C_SPLASH);
  canvas.setFreeFont(&FreeSansBold12pt7b);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(mix(C_SPLASH, rgb(196, 206, 245), u));
  canvas.drawString("Tu mascota de cobros", SCREEN_W / 2,
                    SUBTITLE_TOP + SUBTITLE_H / 2);
  send(tft, SUBTITLE_LEFT, SUBTITLE_TOP, SUBTITLE_W, SUBTITLE_H);
}

const char* stepName(uint16_t frame) {
  if (frame >= FRAMES - 6) return "Listo!";
  if (frame >= TITLE_FRAME) return "Despertando a Gotchi";
  return frame >= RADIO_FRAME ? "Encendiendo la radio" : "Abriendo la microSD";
}

}  // namespace

void splashBegin(TFT_eSPI& tft) {
  uiCanvas().fillSprite(C_SPLASH);
  send(tft, 0, 0, SCREEN_W, SCREEN_H);
  drawBar(tft, 0, 0.0f);
  drawStep(tft, stepName(0));
}

void splashRun(TFT_eSPI& tft, void (*startRadio)()) {
  const uint32_t start = millis();
  bool radio = false;
  int32_t shown = -1;
  const char* step = stepName(0);
  while (shown < FRAMES - 1) {
    const uint16_t frame = min<uint32_t>((millis() - start) / FRAME_MS,
                                         FRAMES - 1);
    if (frame == shown) {
      delay(2);
      continue;
    }
    const int32_t before = shown;
    shown = frame;
    if (!radio && frame >= RADIO_FRAME) {
      radio = true;
      startRadio();
    }

    petDrawIntro(frame, PET_LEFT, PET_TOP);
    drawTitle(tft, before, frame);
    drawSubtitle(tft, before, frame);
    drawStars(tft, frame);
    drawBar(tft, frame, min(1.0f, frame / static_cast<float>(FRAMES - 8)));
    if (stepName(frame) != step) {
      step = stepName(frame);
      drawStep(tft, step);
    }
  }
  if (!radio) startRadio();
  delay(HOLD_MS);
}
