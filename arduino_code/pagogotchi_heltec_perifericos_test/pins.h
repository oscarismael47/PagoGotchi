// Mapa de pines de PagoGotchi en la Heltec WiFi LoRa 32 V4.
//
// Ocupados en la placa y que no se deben reutilizar:
//   LoRa SX1262: 8-14      Amplificador de radio: 2, 5, 7, 46
//   OLED: 17, 18           Vext: 36        USB: 19, 20
//   Boton PRG: 0           Bateria: 1, 37  PSRAM: 26
//   Arranque: 45
// TFT (en tft_setup.h): CS 38, RST 39, DC 40, MOSI 41, SCLK 42.
#pragma once

#include <stdint.h>

// microSD: comparte MOSI (41) y SCLK (42) con la TFT. MISO (6) esta en
// tft_setup.h. CS usa GPIO 21, el reset de la OLED: la OLED no se puede usar
// en este equipo.
constexpr int8_t SD_CS_PIN = 21;

// LED de la placa: se deja apagado.
constexpr int8_t BOARD_LED_PIN = 35;

// Audio (en pagogotchi_audio_test): LRC 33, BCLK 47, DIN 48. Este sketch no lo
// usa.

// Teclado matricial 4x4 usando solo 3 columnas (sin A, B, C ni D).
// Orden de la cinta: R1 R2 R3 R4 C1 C2 C3 (C4 sin conectar).
// GPIO 15 y 16 son los contactos superiores de la placa y van soldados.
constexpr uint8_t KEYPAD_ROW_PINS[4] = {44, 43, 34, 3};
constexpr uint8_t KEYPAD_COL_PINS[3] = {4, 15, 16};
