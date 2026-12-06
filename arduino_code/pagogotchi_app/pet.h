// Gotchi, la mascota de PagoGotchi. Sus animaciones estan en la microSD
// (clips.h); sin ellas se dibuja con primitivas la mascota anterior.
#pragma once

#include <TFT_eSPI.h>

// Lo que hace segun la pantalla.
enum class Activity : uint8_t {
  IDLE,
  CALC,
  PHONE,
  READ,
  CHART,
  TOOLS,
  SIGN,
  SEARCH,
  PARTY
};

// Reacciones breves a lo que ocurre.
enum class Reaction : uint8_t {
  NONE,
  KEY,
  LOVE,
  FEED,
  ERROR,
  WAKE,
  EVOLVE,
  UNPAID  // un cobro vencio o se cancelo
};

constexpr uint8_t PET_MAX_LEVEL = 10;  // niveles de Gotchi; el pato es el mismo
// En la mascota anterior (pollito), desde que sube de nivel hasta que aparece
// la forma nueva.
constexpr uint32_t PET_REVEAL_MS = 3900;
constexpr uint32_t PET_EVOLVE_MS = 5800;  // duracion completa

bool petBegin(TFT_eSPI& tft);
void petSetActivity(Activity activity);
void petReact(Reaction reaction);
void petSetSleeping(bool sleeping);
bool petSleeping();
void petSetHungry(bool hungry);
// Forma segun el nivel (1 a PET_MAX_LEVEL) y color del aura de la ultima.
void petSetLevel(uint8_t level, uint8_t aura);
// Come y sube de nivel (de `fromLevel` al actual). Devuelve en
// cuantos ms aparece el pato coronado.
uint32_t petLevelUp(uint8_t fromLevel);
// Dibuja un cuadro sobre el color indicado. Puede copiarlo a un lienzo y/o
// directamente a la pantalla.
void petRender(uint32_t now, int16_t x, int16_t y, uint16_t background,
               TFT_eSprite* canvas, bool toScreen);
