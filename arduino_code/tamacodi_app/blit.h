// Copia rapida de un sprite de 16 bits a la TFT.
#pragma once

#include <TFT_eSPI.h>

// Envia la zona (sx, sy, w, h) del sprite a la posicion (dx, dy). La zona debe
// estar dentro del sprite y de la pantalla.
void blit(TFT_eSPI& tft, TFT_eSprite& source, int16_t sx, int16_t sy,
          int16_t w, int16_t h, int16_t dx, int16_t dy);
