// Mapa de pines de TamaKodi en la Heltec WiFi LoRa 32 V4.
//
// Ocupados en la placa y que no se deben reutilizar:
//   LoRa SX1262: 8-14      Amplificador de radio: 2, 5, 7, 46
//   OLED: 17, 18, 21       Vext: 36        USB: 19, 20
//   Boton PRG: 0           Bateria: 1, 37  PSRAM: 26
//   Arranque: 45
// TFT (en tft_setup.h): CS 38, RST 39, DC 40, MOSI 41, SCLK 42.
#pragma once

#include <stdint.h>

// microSD: comparte MOSI (41) y SCLK (42) con la TFT. MISO (6) esta en
// tft_setup.h. GPIO 35 es tambien el LED de la placa: queda encendido en
// reposo y parpadea al usar la tarjeta.
constexpr int8_t SD_CS_PIN = 35;

// Para recuperar el audio (3 pines) hay que mover las columnas 2 y 3 del
// teclado de vuelta a GPIO 15 y 16; GPIO 33 sigue libre.

// Teclado matricial 4x4 usando solo 3 columnas (sin A, B, C ni D).
// Orden de la cinta: R1 R2 R3 R4 C1 C2 C3 (C4 sin conectar).
constexpr uint8_t KEYPAD_ROW_PINS[4] = {44, 43, 34, 3};
constexpr uint8_t KEYPAD_COL_PINS[3] = {4, 47, 48};
