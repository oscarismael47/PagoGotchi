"""Genera las animaciones de Gotchi, el pato blanco, para la microSD.

    py scripts/mascota/exportar.py

Lee los cuadros de "Pato blanco animaciones/cuadros/" (172 x 150, 12 por
animacion) y escribe en scripts/mascota/salida/sd/pagogotchi/mascota/, con la
misma ruta que llevan en la tarjeta. Se copian con enviar.py o a mano. El pato
es el mismo en todos los niveles: solo cambia el aviso "NIVEL n" de la
animacion de subida, que se genera una vez por nivel (nivel_02 a nivel_10).
Requiere Pillow.

Formato de cada archivo .pgc (enteros little-endian):
    "PGC1", ancho, alto, colores, cuadros, ms por cuadro, marca (u16)
    paleta RGB565 [colores] (u16)
    inicio de cada cuadro y el final, desde el primer cuadro [cuadros+1] (u32)
    cuadros: indices de la paleta comprimidos con zlib
La marca de una subida de nivel es el cuadro en que aparece el pato coronado.
"""
import struct
import zlib
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 172, 150
LEVELS = 10
HERE = Path(__file__).resolve().parent
FRAMES = HERE / "Pato blanco animaciones" / "cuadros"
OUTPUT = HERE / "salida" / "sd" / "pagogotchi" / "mascota"
PANEL = (22, 29, 63)  # C_PANEL de la aplicacion
GOLD = (255, 211, 77)
# Archivo: (carpeta de cuadros, ms por cuadro, colores de la paleta).
CLIPS = {
    "reposo": ("01_reposo", 160, 96),
    "sueno": ("02_sueno", 160, 96),
    "caricia": ("04_caricia", 160, 96),
    "hambre": ("05_hambre", 160, 96),
    "cobro": ("06_cobro", 160, 96),
    "sinpago": ("07_sin_pago", 160, 96),
    "error": ("08_error", 160, 96),
    "buscando": ("10_buscando", 160, 96),
    "leyendo": ("11_leyendo", 160, 96),
    "monto": ("12_monto", 160, 96),
    "qr": ("13_codigo_qr", 160, 96),
    "reportes": ("14_reportes", 160, 96),
    "ajustes": ("15_ajustes", 160, 96),
    "telefono": ("16_telefono", 160, 96),
}
LEVEL_UP = ("09_evolucion", 160, 128)
REVEAL = 8  # cuadro en que aparece el pato coronado
BANNER = (46, 129, 126, 147)  # donde va el aviso de nivel


def load(folder):
    files = sorted((FRAMES / folder).glob("*.png"))
    if not files:
        raise SystemExit(f"Faltan los cuadros de {folder}.")
    images = []
    for path in files:
        image = Image.open(path).convert("RGB")
        if image.size != (W, H):
            raise SystemExit(f"{path.name}: debe medir {W}x{H}.")
        images.append(image)
    return images


def has_banner(image):
    """El aviso original (\"NIVEL 2\") es la unica zona dorada de la franja."""
    x0, y0, x1, y1 = BANNER
    pixels = list(image.crop((x0, y0, x1, y1)).get_flattened_data())
    return sum(1 for r, g, b in pixels
               if abs(r - GOLD[0]) < 8 and abs(g - GOLD[1]) < 8
               and abs(b - GOLD[2]) < 14) > 40


def banner_font(size):
    for name in ("arialbd.ttf", "segoeuib.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def with_level(image, level):
    """Cambia el numero del aviso: tapa el original y escribe el del nivel."""
    k = 4
    x0, y0, x1, y1 = BANNER
    plate = Image.new("RGB", ((x1 - x0) * k, (y1 - y0) * k), (10, 14, 42))
    draw = ImageDraw.Draw(plate)
    text = f"¡NIVEL {level}!"
    font = banner_font(13 * k)
    box = draw.textbbox((0, 0), text, font=font)
    x = (plate.width - (box[2] - box[0])) // 2 - box[0]
    y = (plate.height - (box[3] - box[1])) // 2 - box[1]
    draw.text((x, y), text, font=font, fill=GOLD, stroke_width=k // 2,
              stroke_fill=(10, 14, 42))
    result = image.copy()
    result.paste(plate.resize((x1 - x0, y1 - y0), Image.LANCZOS), (x0, y0))
    return result


def indexed(frames, colors, background):
    """Paleta comun a la animacion; `background` queda exacto."""
    atlas = Image.new("RGB", (W, H * len(frames)))
    for i, frame in enumerate(frames):
        atlas.paste(frame, (0, i * H))
    # MAXCOVERAGE conserva los colores poco frecuentes, como las letras.
    image = atlas.quantize(colors, Image.Quantize.MAXCOVERAGE, kmeans=4,
                           dither=Image.Dither.NONE)
    flat = image.getpalette()[:colors * 3]
    flat += [0] * (colors * 3 - len(flat))
    palette = [tuple(flat[i:i + 3]) for i in range(0, colors * 3, 3)]
    # El fondo debe coincidir exactamente con el que tiene la pantalla.
    nearest = min(range(colors), key=lambda i: sum(
        (a - b) ** 2 for a, b in zip(palette[i], background)))
    if sum((a - b) ** 2 for a, b in zip(palette[nearest], background)) < 48:
        palette[nearest] = background
    return image.tobytes(), palette


def rgb565(color):
    r, g, b = color
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def encode(frames, frame_ms, colors, mark, background):
    pixels, palette = indexed(frames, colors, background)
    data, offsets = bytearray(), [0]
    for i in range(len(frames)):
        data += zlib.compress(pixels[i * W * H:(i + 1) * W * H], 9)
        offsets.append(len(data))
    return (struct.pack("<4s6H", b"PGC1", W, H, colors, len(frames), frame_ms,
                        mark)
            + struct.pack(f"<{colors}H", *map(rgb565, palette))
            + struct.pack(f"<{len(offsets)}I", *offsets) + data)


def write(name, frames, frame_ms, colors, mark, background):
    content = encode(frames, frame_ms, colors, mark, background)
    (OUTPUT / f"{name}.pgc").write_bytes(content)
    print(f"{name}: {len(frames)} cuadros, {len(content) // 1024} KB")
    return len(content)


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for old in OUTPUT.glob("*.pgc"):  # incluye las del pollito (nNN_*.pgc)
        old.unlink()
    total = 0
    for name, (folder, frame_ms, colors) in CLIPS.items():
        total += write(name, load(folder), frame_ms, colors, 0, PANEL)
    folder, frame_ms, colors = LEVEL_UP
    base = load(folder)
    for level in range(2, LEVELS + 1):
        frames = [with_level(f, level) if has_banner(f) else f for f in base]
        total += write(f"nivel_{level:02d}", frames, frame_ms, colors,
                       REVEAL, PANEL)
    print(f"{len(list(OUTPUT.glob('*.pgc')))} archivos, "
          f"{total / 1024 / 1024:.1f} MB en {OUTPUT}")


if __name__ == "__main__":
    main()
