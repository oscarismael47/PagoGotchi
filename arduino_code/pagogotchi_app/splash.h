// Pantalla de arranque: el pato salta y hace "cuac, cuac" mientras cae el
// nombre, y una barra marca los pasos del encendido.
#pragma once

#include <TFT_eSPI.h>

// Barra en cero y el pato de pie, sobre una pantalla que ya tiene el color de
// fondo; se llama antes de abrir la microSD.
void splashBegin(TFT_eSPI& tft);
// La animacion completa (unos 3.4 s) y el saludo. Llama a `startRadio` a la
// mitad. No necesita la microSD: todo esta en el programa.
void splashRun(TFT_eSPI& tft, void (*startRadio)());
// Dibuja en el lienzo, sin tocar la pantalla, como se ve el arranque a los `ms`
// ms (de 0 a unos 3400). Sirve para revisar la animacion con una captura.
void splashPreview(TFT_eSPI& tft, uint32_t ms, uint8_t stride = 1);
