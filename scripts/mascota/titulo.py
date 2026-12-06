"""Genera las letras de "PagoGotchi" para la pantalla de arranque.

    py scripts/mascota/titulo.py

Escribe arduino_code/pagogotchi_app/title_art.h. Cada letra lleva 4 bits por
pixel sobre una paleta comun; el 0 es transparente. Requiere Pillow y la fuente
Arial Black de Windows.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUTPUT = (Path(__file__).resolve().parents[2] / "arduino_code" /
          "pagogotchi_app" / "title_art.h")
WORD = "PagoGotchi"
BACKGROUND = (12, 17, 44)  # C_SPLASH de la aplicacion
MINT, GOLD = (61, 242, 176), (255, 204, 74)
INK, SHADOW = (74, 36, 22), (4, 6, 20)
CENTER_X, CENTER_Y = 240, 205
SCALE = 4


def letters():
    """Cada letra como (x, y, imagen, mascara) en su sitio de la pantalla."""
    font = ImageFont.truetype("ariblk.ttf", 50 * SCALE)
    ruler = ImageDraw.Draw(Image.new("L", (1, 1)))
    x = CENTER_X * SCALE - ruler.textlength(WORD, font=font) / 2
    for i, letter in enumerate(WORD):
        layer = Image.new("RGBA", (480 * SCALE, 100 * SCALE))
        draw = ImageDraw.Draw(layer)
        middle = 50 * SCALE
        draw.text((x + 3 * SCALE, middle + 4 * SCALE), letter, font=font,
                  fill=SHADOW, anchor="lm", stroke_width=3 * SCALE,
                  stroke_fill=SHADOW)
        draw.text((x, middle), letter, font=font,
                  fill=MINT if i < 4 else GOLD, anchor="lm",
                  stroke_width=3 * SCALE, stroke_fill=INK)
        x += draw.textlength(letter, font=font)
        small = layer.resize((480, 100), Image.LANCZOS)
        mask = small.getchannel("A").point(lambda a: 255 if a > 110 else 0)
        box = mask.getbbox()
        flat = Image.new("RGB", small.size, BACKGROUND)
        flat.paste(small, mask=small)
        yield box[0], CENTER_Y - 50 + box[1], flat.crop(box), mask.crop(box)


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def main():
    parts = list(letters())
    atlas = Image.new("RGB", (sum(p[2].width for p in parts),
                              max(p[2].height for p in parts)), INK)
    left = 0
    for _, _, image, _ in parts:
        atlas.paste(image, (left, 0))
        left += image.width
    common = atlas.quantize(15, Image.Quantize.MAXCOVERAGE, kmeans=4,
                            dither=Image.Dither.NONE)
    flat = common.getpalette()[:45]
    palette = [0] + [rgb565(*flat[i:i + 3]) for i in range(0, len(flat), 3)]
    palette += [0] * (16 - len(palette))

    text = ["// Generado por scripts/mascota/titulo.py. No editar a mano.",
            "#pragma once", "", "#include <stdint.h>", "",
            "struct TitleLetter {",
            "  int16_t x, y;  // esquina en reposo",
            "  uint8_t w, h;",
            "  const uint8_t* pixels;  // 4 bits por pixel, primero el alto",
            "};", "",
            "static const uint16_t TITLE_PALETTE[16] = {",
            "    " + ", ".join(f"0x{c:04X}" for c in palette) + "};", ""]
    rows = []
    for number, (x, y, image, mask) in enumerate(parts):
        indexed = image.quantize(palette=common, dither=Image.Dither.NONE)
        values = [indexed.getpixel((i, j)) + 1 if mask.getpixel((i, j)) else 0
                  for j in range(image.height) for i in range(image.width)]
        values += [0] * (len(values) % 2)
        packed = [values[i] << 4 | values[i + 1]
                  for i in range(0, len(values), 2)]
        text.append(f"static const uint8_t TITLE_{number}[{len(packed)}] = {{")
        text += ["    " + ", ".join(map(str, packed[i:i + 16])) + ","
                 for i in range(0, len(packed), 16)]
        text.append("};")
        rows.append(f"    {{{x}, {y}, {image.width}, {image.height}, "
                    f"TITLE_{number}}},")
    text += ["", f"static const TitleLetter TITLE_LETTERS[{len(rows)}] = {{",
             *rows, "};", ""]
    OUTPUT.write_bytes("\n".join(text).encode("ascii"))
    print("escrito", OUTPUT, [(p[2].width, p[2].height) for p in parts])


if __name__ == "__main__":
    main()
