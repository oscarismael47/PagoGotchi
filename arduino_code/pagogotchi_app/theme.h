// Paleta "noche neon" en RGB565.
#pragma once

#include <stdint.h>

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) |
                               (b >> 3));
}

constexpr uint16_t C_BG = rgb(10, 14, 34);
constexpr uint16_t C_SPLASH = rgb(12, 17, 44);  // pantalla de arranque
constexpr uint16_t C_PANEL = rgb(22, 29, 63);
constexpr uint16_t C_PANEL_HI = rgb(34, 44, 92);
constexpr uint16_t C_EDGE = rgb(54, 66, 134);
constexpr uint16_t C_TEXT = rgb(244, 246, 255);
constexpr uint16_t C_MUTED = rgb(146, 158, 208);
constexpr uint16_t C_DARK = rgb(8, 10, 24);
constexpr uint16_t C_MINT = rgb(61, 242, 176);
constexpr uint16_t C_MINT_DARK = rgb(18, 140, 112);
constexpr uint16_t C_MINT_LIGHT = rgb(190, 255, 230);
constexpr uint16_t C_CORAL = rgb(255, 107, 122);
constexpr uint16_t C_GOLD = rgb(255, 200, 61);
constexpr uint16_t C_GOLD_DARK = rgb(196, 128, 20);
constexpr uint16_t C_SKY = rgb(76, 201, 240);
constexpr uint16_t C_VIOLET = rgb(157, 123, 255);
constexpr uint16_t C_PINK = rgb(255, 143, 208);
constexpr uint16_t C_ORANGE = rgb(255, 150, 66);
constexpr uint16_t C_WHITE = 0xFFFF;
constexpr uint16_t C_BLACK = 0x0000;
