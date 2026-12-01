"""Genera las animaciones de Gotchi para la microSD.

    py scripts/mascota/exportar.py                 # los 10 niveles
    py scripts/mascota/exportar.py --niveles 5 6   # solo algunos

Escribe en scripts/mascota/salida/sd/pagogotchi/mascota/, con la misma ruta que
llevan en la tarjeta, y deja en salida/ unas hojas de imagenes para revisarlas.
Se copian a la tarjeta con enviar.py o a mano. Requiere Pillow.

Formato de cada archivo .pgc (enteros little-endian):
    "PGC1", ancho, alto, colores, cuadros, ms por cuadro, marca (u16)
    paleta RGB565 [colores] (u16)
    inicio de cada cuadro y el final, desde el primer cuadro [cuadros+1] (u32)
    cuadros: indices de la paleta comprimidos con zlib
La marca de una evolucion es el cuadro en que aparece la forma nueva.
"""
import argparse
import struct
import zlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

from PIL import Image

W, H = 172, 150
LEVELS = 10
OFFICIAL_LEVEL = 3  # la imagen oficial: la unica con "hola"
FRAME_MS = 66
PANEL = (22, 29, 63)  # C_PANEL de la aplicacion
SPLASH = (12, 17, 44)  # C_SPLASH
HERE = Path(__file__).resolve().parent / "salida"
OUTPUT = HERE / "sd" / "pagogotchi" / "mascota"
# Animacion: nombre del archivo, ms por cuadro y colores de su paleta.
CLIPS = {
    "reposo": (FRAME_MS, 96),
    "sueno": (FRAME_MS * 3, 96),
    "caricia": (FRAME_MS, 96),
    "cobro": (FRAME_MS, 96),
    "evolucion": (FRAME_MS, 128),
    # Pantallas de la aplicacion y otros estados.
    **{name: (99, 96) for name in ("monto", "telefono", "leyendo", "reportes",
                                   "ajustes", "qr", "buscando", "hambre")},
    "error": (FRAME_MS, 96),
    "sinpago": (83, 96),
    "hola": (FRAME_MS, 128),  # al encender
}


def render(level, name):
    """Cuadros de una animacion como (imagen, rotulo), al tamano de la placa."""
    import pantallas
    import pollito

    pollito.labelled = lambda image, caption="", *args: (image, caption)
    pollito.finish = lambda c, scale=1: c.image.convert("RGB").resize(
        (W, H), Image.LANCZOS)
    if name == "reposo":
        return [(pollito.idle(level, f), "") for f in range(36)]
    if name == "sueno":
        return pollito.sleeping(level)
    if name == "caricia":
        return pollito.love(level)
    if name == "evolucion":
        return pollito.evolving(level - 1, level, intro=False)
    if name in pantallas.ANIMATIONS:
        return pantallas.ANIMATIONS[name](level)
    # En el cobro los rayos del fondo quedan quietos: ocupan menos.
    backdrop = pollito.backdrop
    pollito.backdrop = lambda t, *args, **kwargs: backdrop(0.0, *args, **kwargs)
    try:
        return pollito.eating(level)
    finally:
        pollito.backdrop = backdrop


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


def build(job):
    level, name = job
    frames = render(level, name)
    mark = next((i for i, (_, caption) in enumerate(frames)
                 if caption == "Destello"), 0)
    images = [image for image, _ in frames]
    frame_ms, colors = CLIPS[name]
    background = SPLASH if name == "hola" else PANEL
    content = encode(images, frame_ms, colors, mark, background)
    (OUTPUT / f"n{level:02d}_{name}.pgc").write_bytes(content)
    # Muestra de cuadros repartidos para la hoja de revision.
    picks = [images[round(i * (len(images) - 1) / 11)] for i in range(12)]
    return level, name, len(images), len(content), picks


def review(results, name):
    rows = sorted((r for r in results if r[1] == name), key=lambda r: r[0])
    if not rows:
        return
    sheet = Image.new("RGB", (12 * (W + 3), len(rows) * (H + 3)), (255,) * 3)
    for y, row in enumerate(rows):
        for x, image in enumerate(row[4]):
            sheet.paste(image, (x * (W + 3), y * (H + 3)))
    sheet.save(HERE / f"revision_{name}.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--niveles", type=int, nargs="+",
                        default=range(1, LEVELS + 1))
    args = parser.parse_args()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    jobs = [(level, name) for level in args.niveles for name in CLIPS
            if (name != "evolucion" or level > 1)
            and (name != "hola" or level == OFFICIAL_LEVEL)]
    with ProcessPoolExecutor() as pool:
        results = list(pool.map(build, jobs))
    total = 0
    for level, name, count, size, _ in results:
        print(f"n{level:02d}_{name}: {count} cuadros, {size // 1024} KB")
        total += size
    for name in CLIPS:
        review(results, name)
    print(f"{len(results)} archivos, {total / 1024 / 1024:.1f} MB en {OUTPUT}")


if __name__ == "__main__":
    main()
