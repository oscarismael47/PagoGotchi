"""Genera quack_samples.h: los cuacs de referencia para la aplicacion.

    uv run --with numpy scripts/mascota/exportar_sonidos.py

Recorta los cuacs de "Pato blanco animaciones/cuack.mp3" y "cuack_error.mp3"
(se decodifican con ffmpeg), los normaliza y los deja como PCM de 16 bits a
22050 Hz en arduino_code/pagogotchi_app/quack_samples.h. audio.cpp los toca
a distintas velocidades para hacer todos los sonidos del sistema.
"""
import subprocess
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
SOURCES = HERE / "Pato blanco animaciones"
OUTPUT = (HERE.parent.parent / "arduino_code" / "pagogotchi_app" /
          "quack_samples.h")
RATE = 22050
# Nombre: (archivo, inicio s, fin s). Los tiempos salen del analisis de cada
# mp3: "cuack" es un solo cuac; "cuack_error" tiene siete avisos y se usan dos.
CLIPS = {
    "QUACK": ("cuack.mp3", 0.285, 0.490),
    "ERROR": ("cuack_error.mp3", 3.170, 3.740),  # dos cuacs seguidos
    "WHINE": ("cuack_error.mp3", 10.050, 10.540),  # cuac largo y triste
}
PEAK = 0.92
FADE_MS = 4


def decode(name):
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(SOURCES / name), "-ac", "1",
         "-ar", str(RATE), "-f", "s16le", "-"],
        check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768


def clip(audio, start, end):
    part = audio[int(start * RATE):int(end * RATE)].copy()
    part -= part.mean()
    # Quita el silencio de los extremos.
    loud = np.flatnonzero(np.abs(part) > 0.02 * np.abs(part).max())
    part = part[loud[0]:loud[-1] + 1]
    part *= PEAK / np.abs(part).max()
    fade = RATE * FADE_MS // 1000
    part[:fade] *= np.linspace(0, 1, fade)
    part[-fade:] *= np.linspace(1, 0, fade)
    return np.round(part * 32767).astype(np.int16)


def main():
    cache = {}
    lines = ["// Generado por scripts/mascota/exportar_sonidos.py: no editar.",
             "// Cuacs de referencia: PCM de 16 bits, mono, 22050 Hz.",
             "#pragma once", "", "#include <Arduino.h>", ""]
    for name, (file, start, end) in CLIPS.items():
        if file not in cache:
            cache[file] = decode(file)
        data = clip(cache[file], start, end)
        lines.append(f"constexpr uint32_t SAMPLE_{name}_LEN = {len(data)};"
                     f"  // {len(data) * 1000 // RATE} ms")
        lines.append(f"const int16_t SAMPLE_{name}[] PROGMEM = {{")
        for i in range(0, len(data), 12):
            lines.append("    " + ", ".join(str(v) for v in data[i:i + 12]) +
                         ",")
        lines.append("};")
        lines.append("")
        print(name, len(data) * 1000 // RATE, "ms")
    OUTPUT.write_text("\n".join(lines), encoding="ascii")
    print("Escrito", OUTPUT, OUTPUT.stat().st_size // 1024, "KB")


if __name__ == "__main__":
    main()
