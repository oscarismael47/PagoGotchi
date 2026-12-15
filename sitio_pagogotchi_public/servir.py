"""Servidor local del sitio público, con soporte de rangos (Range).

`python -m http.server` no responde a Range, y sin eso el navegador no deja
adelantar ni retroceder en los videos. También sirve el simulador de la red
(sitio_pagogotchi_admin/public) en /simulador/, igual que el flujo de GitHub
Pages (.github/workflows/pages.yml), para que ese enlace de la página funcione
en local. Uso:

    py sitio_pagogotchi_public/servir.py [puerto]
"""
import os
import re
import sys
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

CARPETA = os.path.dirname(os.path.abspath(__file__))
SIMULADOR = os.path.join(os.path.dirname(CARPETA), "sitio_pagogotchi_admin", "public")


class ManejadorConRangos(SimpleHTTPRequestHandler):
    def translate_path(self, path):
        ruta_url = urlsplit(path).path
        if ruta_url == "/simulador" or ruta_url.startswith("/simulador/"):
            carpeta, self.directory = self.directory, SIMULADOR  # una instancia por petición
            try:
                return super().translate_path(ruta_url[len("/simulador"):] or "/")
            finally:
                self.directory = carpeta
        return super().translate_path(path)

    def send_head(self):
        rango = self.headers.get("Range")
        ruta = self.translate_path(self.path)
        if not rango or not os.path.isfile(ruta):
            return super().send_head()
        m = re.fullmatch(r"bytes=(\d*)-(\d*)", rango.strip())
        if not m or (not m.group(1) and not m.group(2)):
            return super().send_head()
        total = os.path.getsize(ruta)
        if m.group(1):
            inicio = int(m.group(1))
            fin = int(m.group(2)) if m.group(2) else total - 1
        else:  # "-N": los últimos N bytes
            inicio = max(total - int(m.group(2)), 0)
            fin = total - 1
        fin = min(fin, total - 1)
        if inicio > fin or inicio >= total:
            self.send_error(416, "Rango no satisfacible")
            return None
        archivo = open(ruta, "rb")
        archivo.seek(inicio)
        self.send_response(206)
        self.send_header("Content-Type", self.guess_type(ruta))
        self.send_header("Content-Range", f"bytes {inicio}-{fin}/{total}")
        self.send_header("Content-Length", str(fin - inicio + 1))
        self.end_headers()
        self._restante = fin - inicio + 1
        return archivo

    def copyfile(self, origen, destino):
        restante = getattr(self, "_restante", None)
        if restante is None:
            return super().copyfile(origen, destino)
        while restante > 0:
            datos = origen.read(min(64 * 1024, restante))
            if not datos:
                break
            destino.write(datos)
            restante -= len(datos)
        self._restante = None

    def end_headers(self):
        self.send_header("Accept-Ranges", "bytes")
        super().end_headers()

    def handle(self):
        try:
            super().handle()
        except (ConnectionResetError, BrokenPipeError):
            pass  # el navegador corta la conexión al saltar en el video


if __name__ == "__main__":
    puerto = int(sys.argv[1]) if len(sys.argv) > 1 else 8000
    servidor = ThreadingHTTPServer(
        ("127.0.0.1", puerto), partial(ManejadorConRangos, directory=CARPETA))
    print(f"Sitio en http://127.0.0.1:{puerto}/")
    servidor.serve_forever()
