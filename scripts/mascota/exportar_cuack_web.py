"""Genera simulador_pagogotchi/cuack.js: el cuac de Gotchi para el simulador web.

    py scripts/mascota/exportar_cuack_web.py

Toma SAMPLE_QUACK de arduino_code/pagogotchi_app/quack_samples.h (el mismo cuac
recortado, normalizado y a 22050 Hz que usa el equipo; lo genera
exportar_sonidos.py) y lo deja como PCM de 16 bits en base64. Así el simulador
y la página pública solo llevan esa versión modificada y no el mp3 original de
Pixabay, cuya licencia no permite distribuir el archivo suelto (ver .gitignore).

Después copia el archivo a sitio_pagogotchi_public/pantalla/, como el resto del
simulador. No necesita numpy ni ffmpeg ni los mp3.
"""
import base64
import re
import struct
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent.parent
ENTRADA = RAIZ / "arduino_code" / "pagogotchi_app" / "quack_samples.h"
SALIDA = RAIZ / "simulador_pagogotchi" / "cuack.js"
RATE = 22050  # el que declara quack_samples.h


def main():
    texto = ENTRADA.read_text(encoding="ascii")
    cuerpo = re.search(r"SAMPLE_QUACK\[\]\s*PROGMEM\s*=\s*\{(.*?)\};", texto, re.S)
    largo = re.search(r"SAMPLE_QUACK_LEN\s*=\s*(\d+)", texto)
    if not cuerpo or not largo:
        raise SystemExit(f"No encontre SAMPLE_QUACK en {ENTRADA}")
    muestras = [int(v) for v in re.findall(r"-?\d+", cuerpo.group(1))]
    if len(muestras) != int(largo.group(1)):
        raise SystemExit(f"SAMPLE_QUACK_LEN dice {largo.group(1)} y hay {len(muestras)} muestras")
    pcm = struct.pack(f"<{len(muestras)}h", *muestras)
    contenido = (
        f"// Cuac de Gotchi: el SAMPLE_QUACK del equipo ({len(muestras) * 1000 // RATE} ms, "
        f"PCM de 16 bits, mono, {RATE} Hz) en base64.\n"
        "// Generado por scripts/mascota/exportar_cuack_web.py: no editar.\n"
        f"window.CUACK_RATE={RATE};\n"
        f'window.CUACK_PCM="{base64.b64encode(pcm).decode("ascii")}";\n')
    SALIDA.write_text(contenido, encoding="ascii", newline="\n")
    print("Escrito", SALIDA, f"({len(muestras)} muestras, {SALIDA.stat().st_size // 1024} KB)")


if __name__ == "__main__":
    main()
