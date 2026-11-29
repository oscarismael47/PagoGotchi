// En el ILI9488 por SPI, pushSprite() de TFT_eSPI hace una transferencia por
// pixel. Aqui se convierte cada linea a RGB666 y se envia completa, varias
// veces mas rapido.
#include "blit.h"

#include <SPI.h>

#include "config.h"

void blit(TFT_eSPI& tft, TFT_eSprite& source, int16_t sx, int16_t sy,
          int16_t w, int16_t h, int16_t dx, int16_t dy) {
  const uint16_t* pixels = static_cast<uint16_t*>(source.getPointer());
  if (!pixels || w <= 0 || w > SCREEN_W || h <= 0) return;

  static uint8_t line[SCREEN_W * 3];
  SPIClass& spi = TFT_eSPI::getSPIinstance();
  const int stride = source.width();

  tft.startWrite();
  tft.setAddrWindow(dx, dy, w, h);
  for (int row = 0; row < h; ++row) {
    const uint16_t* in = pixels + (sy + row) * stride + sx;
    uint8_t* out = line;
    for (int column = 0; column < w; ++column) {
      // El sprite guarda los dos bytes de cada color invertidos.
      const uint16_t color = __builtin_bswap16(in[column]);
      *out++ = (color >> 8) & 0xF8;
      *out++ = (color >> 3) & 0xFC;
      *out++ = (color << 3) & 0xF8;
    }
    spi.writeBytes(line, w * 3);
  }
  tft.endWrite();
}
