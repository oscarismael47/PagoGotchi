// Mapa de pines de la prueba de audio en la Heltec WiFi LoRa 32 V4.
// TFT (en tft_setup.h): CS 38, RST 39, DC 40, MOSI 41, SCLK 42.
#pragma once

#include <stdint.h>

// Amplificador MAX98357A (I2S).
constexpr int8_t AUDIO_LRC_PIN = 33;   // J2-12
constexpr int8_t AUDIO_BCLK_PIN = 47;  // J2-13
constexpr int8_t AUDIO_DIN_PIN = 48;   // J2-14

// La microSD no se usa en esta prueba, pero comparte bus con la TFT.
constexpr int8_t SD_CS_PIN = 21;  // J2-16
constexpr int8_t BOARD_LED_PIN = 35;

// Teclado matricial 4x4 usando solo 3 columnas (sin A, B, C ni D).
// Orden de la cinta: R1 R2 R3 R4 C1 C2 C3 (C4 sin conectar).
// GPIO 15 y 16 son los contactos superiores de la placa y van soldados.
constexpr uint8_t KEYPAD_ROW_PINS[4] = {44, 43, 34, 3};
constexpr uint8_t KEYPAD_COL_PINS[3] = {4, 15, 16};
