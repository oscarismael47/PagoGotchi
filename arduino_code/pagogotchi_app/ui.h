// Pantallas. Se dibujan en un lienzo en PSRAM y se copian a la TFT por zonas.
#pragma once

#include <TFT_eSPI.h>

#include "app.h"

bool uiBegin(TFT_eSPI& tft);
TFT_eSprite& uiCanvas();

// Dibuja la pantalla completa en el lienzo; uiFlush() la muestra.
void uiDrawScreen(const AppState& state);
void uiFlush();

// Actualizan una zona y la muestran de inmediato.
void uiDrawContent(const AppState& state);
void uiDrawEntry(const AppState& state);  // monto o telefono que se teclea
void uiDrawHeader(const AppState& state);
void uiDrawStats(const AppState& state);
void uiSetBubble(const char* text, bool show);
void uiAnimate(const AppState& state, uint32_t now, uint32_t screenAge);

String uiMoney(uint64_t cents);

// Tacto. uiTouchKey da la tecla de lo que hay en ese punto de la pantalla
// dibujada. En las pantallas de captura el panel de la mascota se vuelve un
// teclado numerico, y la mascota no se dibuja ahi.
bool uiTouchKey(int16_t x, int16_t y, char& key);
bool uiNumpadShown(Screen screen);
