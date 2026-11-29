// Codi, la mascota de TamaCoDi: se dibuja por completo con primitivas.
#pragma once

#include <TFT_eSPI.h>

// Lo que hace segun la pantalla.
enum class Activity : uint8_t {
  IDLE,
  CALC,
  PHONE,
  READ,
  WAVE,
  CHART,
  TOOLS,
  SIGN,
  SEARCH,
  PARTY
};

// Reacciones breves a lo que ocurre.
enum class Reaction : uint8_t { NONE, KEY, LOVE, FEED, ERROR, WAKE };

bool petBegin(TFT_eSPI& tft);
void petSetActivity(Activity activity);
void petReact(Reaction reaction);
void petSetSleeping(bool sleeping);
bool petSleeping();
void petSetHungry(bool hungry);
void petSetStage(uint8_t stage);  // 0 a 3, cambia sus accesorios
// Dibuja un cuadro sobre el color indicado. Puede copiarlo a un lienzo y/o
// directamente a la pantalla.
void petRender(uint32_t now, int16_t x, int16_t y, uint16_t background,
               TFT_eSprite* canvas, bool toScreen);
