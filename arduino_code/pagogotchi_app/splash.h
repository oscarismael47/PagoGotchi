// Pantalla de arranque: Gotchi cae, se come una moneda, mira caer el nombre y
// saluda, mientras una barra marca los pasos del encendido.
#pragma once

#include <TFT_eSPI.h>

// Fondo y barra en cero; se llama antes de abrir la microSD.
void splashBegin(TFT_eSPI& tft);
// La animacion completa. Llama a `startRadio` a la mitad. Sin las animaciones
// de la microSD se ven solo el nombre y la barra.
void splashRun(TFT_eSPI& tft, void (*startRadio)());
