"""Copia las animaciones de Gotchi a la microSD del equipo por USB.

    py scripts/mascota/exportar.py
    uv run --with pyserial scripts/mascota/enviar.py COM7

El equipo debe estar en la pantalla de inicio y el Monitor Serie cerrado. Solo
escribe en /pagogotchi/mascota/ y omite los archivos que ya estan iguales.
"""
import sys
import time
import zlib
from pathlib import Path

import serial

SOURCE = (Path(__file__).resolve().parent / "salida" / "sd" / "pagogotchi" /
          "mascota")
CHUNK = 4096


def wait_for(port, prefix, seconds=20):
    """Devuelve la primera linea que empiece con `prefix`."""
    end = time.time() + seconds
    while time.time() < end:
        line = port.readline().decode("utf-8", "replace").strip()
        if line.startswith(prefix):
            return line
    raise SystemExit(f"El equipo no respondio ({prefix}).")


def send(port, path):
    data = path.read_bytes()
    port.write(f"F{path.name} {len(data)} {zlib.crc32(data):08x}\n".encode())
    reply = wait_for(port, "ARCHIVO")
    if reply == "ARCHIVO IGUAL":
        return 0
    if reply != "ARCHIVO ENVIA":
        raise SystemExit(f"{path.name}: {reply}")
    for start in range(0, len(data), CHUNK):
        port.write(data[start:start + CHUNK])
        reply = wait_for(port, "ARCHIVO")
        if reply != "ARCHIVO +":
            raise SystemExit(f"{path.name}: {reply}")
    reply = wait_for(port, "ARCHIVO")
    if reply != "ARCHIVO LISTO":
        raise SystemExit(f"{path.name}: {reply}")
    return len(data)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Uso: enviar.py PUERTO")
    files = sorted(SOURCE.glob("*.pgc"))
    if not files:
        raise SystemExit("No hay archivos: ejecuta antes exportar.py.")
    port = serial.Serial()
    port.port = sys.argv[1]
    port.baudrate = 115200
    port.timeout = 0.5
    port.write_timeout = 10
    port.open()
    with port:
        time.sleep(8)  # abrir el puerto puede reiniciar el equipo
        port.reset_input_buffer()
        port.write(b"?")
        state = wait_for(port, "STATE")
        if "screen=0 " not in state or "sd=1" not in state:
            raise SystemExit("Deja el equipo en el inicio y con la microSD.")
        start, total, skipped = time.time(), 0, 0
        for number, path in enumerate(files, 1):
            sent = send(port, path)
            total += sent
            skipped += not sent
            print(f"{number}/{len(files)} {path.name}: "
                  f"{'ya estaba' if not sent else f'{sent // 1024} KB'}",
                  flush=True)
        seconds = time.time() - start
        print(f"Listo: {total / 1024 / 1024:.1f} MB en {seconds:.0f} s, "
              f"{skipped} sin cambios.")


if __name__ == "__main__":
    main()
