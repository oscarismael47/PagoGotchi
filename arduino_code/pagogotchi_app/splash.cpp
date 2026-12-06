#include "splash.h"

#include <math.h>

#include "audio.h"
#include "blit.h"
#include "config.h"
#include "splash_art.h"
#include "theme.h"
#include "title_art.h"
#include "ui.h"

// Enviar pixeles es lo que mas tarda (la pantalla va a 20 MHz y cada pixel
// son 3 bytes): en cada cuadro solo se manda lo que cambio.

namespace {

constexpr uint32_t FRAME_MS = 66;
constexpr uint16_t FRAMES = 52;
// El nombre empieza a caer (1.06 s) apenas el pato aterriza de su segundo
// brinco (0.79 s); la radio arranca poco antes y el subtitulo cuando ya casi
// cayeron todas las letras.
constexpr uint16_t RADIO_FRAME = 10;
constexpr uint16_t TITLE_FRAME = 16;
constexpr uint16_t SUBTITLE_FRAME = 29;
constexpr uint16_t FADE_FRAMES = 6;
constexpr uint32_t HOLD_MS = 350;

constexpr int16_t DROP = 14;  // altura desde la que caen las letras
constexpr int16_t TITLE_TOP = 164, TITLE_H = 72;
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

bool capturing = false;  // vista previa: se dibuja en memoria y no se manda

void send(TFT_eSPI& tft, int16_t x, int16_t y, int16_t w, int16_t h) {
  if (!capturing) blit(tft, uiCanvas(), x, y, w, h, x, y);
}

// ------------------------------------------------------------------- Pato
// El pato es una lista de cuadros a SPLASH_FPS (splash_art.h, la genera
// scripts/mascota/exportar_inicio.py): cada cuadro dice que sprite va en cada
// capa y donde. Aqui solo se colocan; de cada cuadro se redibuja y se manda lo
// que cambio respecto a lo que ya esta en pantalla.

struct Box {
  int16_t x0, y0, x1, y1;  // x1 e y1 no incluidos
};

uint16_t duckPalette[SPLASH_PALETTE_SIZE];  // con los bytes invertidos
SplashLayer onScreen[SPLASH_SLOTS];         // lo que se ve en cada capa

void stageReset() {
  for (uint8_t i = 0; i < SPLASH_PALETTE_SIZE; ++i) {
    duckPalette[i] = __builtin_bswap16(SPLASH_PALETTE[i]);
  }
  for (SplashLayer& layer : onScreen) layer = {0, 0, SPLASH_NONE};
}

Box boxOf(const SplashLayer& layer) {
  if (layer.sprite == SPLASH_NONE) return {0, 0, 0, 0};
  const SplashSprite& sprite = SPLASH_SPRITES[layer.sprite];
  return {layer.x, layer.y, static_cast<int16_t>(layer.x + sprite.w),
          static_cast<int16_t>(layer.y + sprite.h)};
}

bool isEmpty(const Box& box) { return box.x1 <= box.x0 || box.y1 <= box.y0; }

Box join(const Box& a, const Box& b) {
  if (isEmpty(a)) return b;
  if (isEmpty(b)) return a;
  return {min(a.x0, b.x0), min(a.y0, b.y0), max(a.x1, b.x1),
          max(a.y1, b.y1)};
}

bool touches(const Box& a, const Box& b) {
  return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

Box clipped(Box box) {
  box.x0 = max<int16_t>(box.x0, 0);
  box.y0 = max<int16_t>(box.y0, 0);
  box.x1 = min<int16_t>(box.x1, SCREEN_W);
  box.y1 = min<int16_t>(box.y1, SCREEN_H);
  return box;
}

// Descomprime un sprite (pares cuantos-indice) directo en el lienzo; el
// indice 0 es el fondo y no se toca.
void drawLayer(const SplashLayer& layer) {
  uint16_t* canvas = static_cast<uint16_t*>(uiCanvas().getPointer());
  if (!canvas) return;
  const SplashSprite& sprite = SPLASH_SPRITES[layer.sprite];
  const uint8_t* run = SPLASH_DATA + sprite.offset;
  const uint8_t* end = run + sprite.length;
  int16_t x = 0, y = 0;
  for (; run < end; run += 2) {
    uint8_t count = run[0];
    const uint16_t color = duckPalette[run[1]];
    while (count) {
      const int16_t n = min<int16_t>(count, sprite.w - x);
      const int16_t row = layer.y + y;
      if (run[1] && row >= 0 && row < SCREEN_H) {
        const int16_t from = max<int16_t>(layer.x + x, 0);
        const int16_t to = min<int16_t>(layer.x + x + n, SCREEN_W);
        uint16_t* out = canvas + static_cast<int32_t>(row) * SCREEN_W;
        for (int16_t px = from; px < to; ++px) out[px] = color;
      }
      x += n;
      count -= n;
      if (x >= sprite.w) {
        x = 0;
        ++y;
      }
    }
  }
}

// Dibuja el cuadro `index` del pato. Devuelve false si no habia nada nuevo.
bool drawStage(TFT_eSPI& tft, uint16_t index) {
  const SplashLayer* layers = SPLASH_FRAMES[index];
  Box regions[SPLASH_SLOTS];
  uint8_t count = 0;
  for (uint8_t slot = 0; slot < SPLASH_SLOTS; ++slot) {
    const SplashLayer& now = layers[slot];
    const SplashLayer& before = onScreen[slot];
    if (now.sprite == before.sprite &&
        (now.sprite == SPLASH_NONE || (now.x == before.x && now.y == before.y))) {
      continue;
    }
    // Donde estaba y donde va a estar.
    const Box region = clipped(join(boxOf(before), boxOf(now)));
    if (!isEmpty(region)) regions[count++] = region;
  }
  if (!count) return false;
  // Las zonas que se tocan se mandan juntas.
  for (bool merged = true; merged;) {
    merged = false;
    for (uint8_t i = 0; i < count && !merged; ++i) {
      for (uint8_t j = i + 1; j < count && !merged; ++j) {
        if (!touches(regions[i], regions[j])) continue;
        regions[i] = join(regions[i], regions[j]);
        regions[j] = regions[--count];
        merged = true;
      }
    }
  }
  TFT_eSprite& canvas = uiCanvas();
  for (uint8_t i = 0; i < count; ++i) {
    canvas.fillRect(regions[i].x0, regions[i].y0, regions[i].x1 - regions[i].x0,
                    regions[i].y1 - regions[i].y0, C_SPLASH);
  }
  // Las capas van de atras hacia adelante; se repinta toda la que toque una
  // zona borrada.
  for (uint8_t slot = 0; slot < SPLASH_SLOTS; ++slot) {
    const SplashLayer layer = layers[slot];
    if (layer.sprite == SPLASH_NONE) continue;
    const Box box = boxOf(layer);
    for (uint8_t i = 0; i < count; ++i) {
      if (touches(box, regions[i])) {
        drawLayer(layer);
        break;
      }
    }
  }
  for (uint8_t i = 0; i < count; ++i) {
    send(tft, regions[i].x0, regions[i].y0, regions[i].x1 - regions[i].x0,
         regions[i].y1 - regions[i].y0);
  }
  for (uint8_t slot = 0; slot < SPLASH_SLOTS; ++slot) {
    onScreen[slot] = layers[slot];
  }
  return true;
}

// Un tercio de los destellos en cada cuadro.
void drawStars(TFT_eSPI& tft, uint16_t frame) {
  TFT_eSprite& canvas = uiCanvas();
  for (uint8_t i = frame % 3; i < STAR_COUNT; i += 3) {
    const int16_t x = STARS[i][0], y = STARS[i][1];
    // No se pisa al pato ni a sus efectos.
    if (x + 8 > SPLASH_AREA_X0 && x - 8 < SPLASH_AREA_X1 &&
        y + 8 > SPLASH_AREA_Y0 && y - 8 < SPLASH_AREA_Y1) {
      continue;
    }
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
  stageReset();
  // La pantalla ya esta del color de fondo: setup() la limpia antes de
  // encender la luz.
  uiCanvas().fillSprite(C_SPLASH);
  drawBar(tft, 0, 0.0f);
  drawStep(tft, stepName(0));
  drawStage(tft, 0);  // el pato ya esta de pie mientras se abre la microSD
}

void splashRun(TFT_eSPI& tft, void (*startRadio)()) {
  const uint32_t start = millis();
  bool radio = false, sound = false;
  int32_t shown = -1, stageShown = -1;
  const char* step = stepName(0);
  // Para medir si la placa alcanza los cuadros por segundo del pato.
  uint16_t drawn = 0, skipped = 0;
  uint32_t drawMs = 0, slowest = 0, radioMs = 0;
  while (shown < FRAMES - 1) {
    const uint32_t elapsed = millis() - start;
    if (!sound && elapsed >= SPLASH_SOUND_MS) {
      sound = true;
      audioPlay(Sfx::HELLO);  // "cuac, cuac": el pato salta a su ritmo
    }
    // El pato sigue el reloj: si un cuadro tarda de mas, salta al que toca.
    const uint16_t index = min<uint32_t>(elapsed * SPLASH_FPS / 1000,
                                         SPLASH_FRAME_COUNT - 1);
    bool drew = false;
    if (index != stageShown) {
      // Cuadros que el reloj dejo atras porque la placa iba tarde.
      if (stageShown >= 0) skipped += index - stageShown - 1;
      stageShown = index;
      const uint32_t before = millis();
      drew = drawStage(tft, index);
      if (drew) {
        const uint32_t took = millis() - before;
        ++drawn;
        drawMs += took;
        slowest = max(slowest, took);
      }
    }
    const uint16_t frame = min<uint32_t>(elapsed / FRAME_MS, FRAMES - 1);
    if (frame == shown) {
      if (!drew) delay(1);
      continue;
    }
    const int32_t before = shown;
    shown = frame;
    if (!radio && frame >= RADIO_FRAME) {
      radio = true;
      const uint32_t radioStart = millis();
      startRadio();
      radioMs = millis() - radioStart;
    }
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
  Serial.printf(
      "INICIO: pato %u de %u cuadros dibujados (%u saltados), %lu ms en "
      "promedio y %lu ms el mas lento; la radio tardo %lu ms\n",
      drawn, SPLASH_FRAME_COUNT, skipped,
      static_cast<unsigned long>(drawn ? drawMs / drawn : 0),
      static_cast<unsigned long>(slowest), static_cast<unsigned long>(radioMs));
  delay(HOLD_MS);
}

void splashPreview(TFT_eSPI& tft, uint32_t ms, uint8_t stride) {
  capturing = true;
  stageReset();
  uiCanvas().fillSprite(C_SPLASH);
  const uint16_t frame = min<uint32_t>(ms / FRAME_MS, FRAMES - 1);
  // Se repiten los cuadros desde el principio, igual que en el arranque (con
  // `stride` > 1 se saltan algunos, como cuando la placa no alcanza).
  const uint16_t last =
      min<uint32_t>(ms * SPLASH_FPS / 1000, SPLASH_FRAME_COUNT - 1);
  for (uint16_t i = 0; i < last; i += max<uint8_t>(stride, 1)) {
    drawStage(tft, i);
  }
  drawStage(tft, last);
  drawBar(tft, frame, min(1.0f, frame / static_cast<float>(FRAMES - 8)));
  drawStep(tft, stepName(frame));
  drawTitle(tft, -1, frame);
  drawSubtitle(tft, -1, frame);
  for (uint8_t i = 0; i < 3; ++i) drawStars(tft, frame + i);
  capturing = false;
}
