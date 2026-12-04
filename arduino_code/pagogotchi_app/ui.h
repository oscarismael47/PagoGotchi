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
// dibujada.
bool uiTouchKey(int16_t x, int16_t y, char& key);

// Ajustes se pagina con el boton Mas. uiScrollPage avanza una pagina y desde
// el final vuelve al principio; true si se movio.
bool uiScrollable(Screen screen);
void uiScrollReset();
bool uiScrollPage(const AppState& state);

// Destello suave donde se toca; uiTouchFlashUpdate se llama seguido desde loop().
void uiTouchFlash(int16_t x, int16_t y);
void uiTouchFlashUpdate(uint32_t now);
