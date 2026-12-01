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

constexpr uint8_t PET_MAX_LEVEL = 10;  // una forma distinta por nivel
// La imagen oficial de Gotchi: la que se ve al encender.
constexpr uint8_t PET_OFFICIAL_LEVEL = 3;
// En la mascota anterior, desde que empieza una evolucion hasta que aparece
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
// Come, brilla y pasa de la forma de `fromLevel` a la actual. Devuelve en
// cuantos ms aparece la forma nueva.
uint32_t petEvolve(uint8_t fromLevel);
// Cuadro de la animacion de arranque, con la forma oficial y directo a la
// pantalla. Devuelve false si falta.
bool petDrawIntro(uint16_t frame, int16_t x, int16_t y);
// Dibuja un cuadro sobre el color indicado. Puede copiarlo a un lienzo y/o
// directamente a la pantalla.
void petRender(uint32_t now, int16_t x, int16_t y, uint16_t background,
               TFT_eSprite* canvas, bool toScreen);
