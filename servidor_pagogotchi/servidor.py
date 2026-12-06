"""Servidor PagoGotchi: API para gateways, avisos de Pey y administracion.

    py servidor.py nuevo-equipo --nombre "Puesto 1" --principal
    py servidor.py nuevo-gateway --nombre "Mercado"
    py servidor.py servir

Por defecto Pey es simulado y solo escucha en esta computadora. Con Pey real,
las variables se leen del entorno o de un archivo .env.
"""

from __future__ import annotations

import argparse
import base64
import binascii
import json
import logging
import os
import secrets
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from dotenv import dotenv_values, load_dotenv

from base import Base
from pey import PeyReal, PeySimulado
from servicio import Service

HERE = Path(__file__).resolve().parent
DEFAULT_DB = HERE / "datos" / "pagogotchi.sqlite3"
# Si una variable esta en varios sitios gana el entorno y luego el primero.
ENV_FILES = (HERE / ".env", HERE.parent / ".env")
MAX_BODY = 64 * 1024
MAX_FRAMES = 16
MAX_WAIT = 25.0

log = logging.getLogger("pagogotchi")


class Handler(BaseHTTPRequestHandler):
    server_version = "PagoGotchi"
    protocol_version = "HTTP/1.1"  # el gateway reutiliza la conexion
    timeout = 90
    service: Service  # lo asigna make_server

    def log_message(self, *args) -> None:
        # No se registran rutas: incluyen el secreto de los avisos.
        pass

    def _reply(self, status: int, data: dict) -> None:
        body = json.dumps(data).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        if status != 200:
            # Puede quedar un cuerpo sin leer en la conexion.
            self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)

    def _gateway(self) -> int | None:
        scheme, _, token = self.headers.get("Authorization", "").partition(" ")
        gateway = self.service.base.gateway_for(token) if scheme == "Bearer" else None
        if gateway is None:
            self._reply(401, {"error": "gateway no autorizado"})
        else:
            self.service.base.run("UPDATE gateways SET visto=? WHERE id=?",
                                  time.time(), gateway)
        return gateway

    def _json(self):
        try:
            length = int(self.headers.get("Content-Length", ""))
            if not 0 < length <= MAX_BODY:
                raise ValueError
            return json.loads(self.rfile.read(length))
        except (ValueError, RecursionError):
            self._reply(400, {"error": "cuerpo no valido"})
            return None

    @staticmethod
    def _frames(frames: list[bytes]) -> dict:
        return {"tramas": [base64.b64encode(f).decode() for f in frames]}

    def do_GET(self) -> None:
        url = urlsplit(self.path)
        if url.path == "/salud":
            self._reply(200, {"estado": "ok", "pey": self.service.pey.name})
        elif url.path == "/gw/bajada":
            gateway = self._gateway()
            if gateway is None:
                return
            try:
                wait = float(parse_qs(url.query).get("espera", ["0"])[0])
            except ValueError:
                wait = 0
            wait = max(0.0, min(wait, MAX_WAIT))
            self._reply(200, self._frames(self.service.take(gateway, wait)))
        else:
            self._reply(404, {"error": "no existe"})

    def do_POST(self) -> None:
        path = urlsplit(self.path).path
        if path == "/gw/subida":
            gateway = self._gateway()
            if gateway is None or (data := self._json()) is None:
                return
            try:
                heard = [(base64.b64decode(item["datos"], validate=True),
                          int(item.get("rssi", 0)))
                         for item in data["tramas"][:MAX_FRAMES]]
            except (KeyError, TypeError, ValueError, OverflowError, binascii.Error):
                self._reply(400, {"error": "tramas no validas"})
                return
            for frame, rssi in heard:
                self.service.receive(gateway, frame, rssi)
            self._reply(200, self._frames(self.service.take(gateway)))
        elif path.startswith("/pey/aviso/"):
            secret = path.removeprefix("/pey/aviso/").encode()
            if not secrets.compare_digest(
                    secret, self.service.base.webhook_secret().encode()):
                self._reply(404, {"error": "no existe"})
                return
            if (data := self._json()) is None:
                return
            self.service.webhook(data)
            self._reply(200, {"estado": "recibido"})
        else:
            self._reply(404, {"error": "no existe"})


def make_server(service: Service, host: str = "127.0.0.1",
                port: int = 8200) -> ThreadingHTTPServer:
    handler = type("BoundHandler", (Handler,), {"service": service})
    server = ThreadingHTTPServer((host, port), handler)
    server.daemon_threads = True
    return server


def run_ticks(service: Service, stop: threading.Event) -> None:
    while not stop.wait(1):
        try:
            service.tick()
        except Exception:
            log.exception("fallo la tarea periodica")


def load_env(files=ENV_FILES) -> None:
    """Carga los .env sin reemplazar lo que ya esta en el entorno."""
    for path in files:
        load_dotenv(path, override=False, interpolate=False, encoding="utf-8-sig")


def token_names(files=ENV_FILES) -> list[str]:
    """Nombres (nunca valores) de las variables de los .env que parecen tokens."""
    names = {name for path in files if path.is_file()
             for name in dotenv_values(path, encoding="utf-8-sig")}
    return sorted(n for n in names if "PEY" in n.upper() and "KEY" in n.upper())


def serve(args, base: Base) -> None:
    if args.pey == "real":
        load_env()
        key = os.environ.get(args.variable, "").strip()
        if not key:
            # No se repite lo escrito: alguien podria poner ahi el token.
            found = ", ".join(token_names()) or "ninguna"
            sys.exit("No se encontro el token de Pey. Indica con --variable el "
                     f"nombre de la variable. En .env hay: {found}")
        pey = PeyReal(key, os.environ.get("PEY_SUCCESS_URL", "https://pey.mx"),
                      os.environ.get("PEY_BACK_URL", "https://pey.mx"))
        print("ATENCION: Pey REAL. Cada cobro y cada cuenta registrada son reales.")
        print(f"Token tomado de la variable {args.variable}")
    else:
        pey = PeySimulado()
        print("Pey simulado: no se crea ningun cobro real.")
    service = Service(base, pey)
    server = make_server(service, args.host, args.port)
    stop = threading.Event()
    threading.Thread(target=run_ticks, args=(service, stop), daemon=True).start()
    print(f"Escuchando en http://{args.host}:{args.port}  (Ctrl+C para salir)")
    if args.host not in ("127.0.0.1", "localhost"):
        print("Fuera de esta computadora usa HTTPS (un proxy delante): "
              "por HTTP el token del gateway viaja legible.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        stop.set()
        server.server_close()


def main() -> None:
    parser = argparse.ArgumentParser(description="Servidor PagoGotchi.")
    parser.add_argument("--base", type=Path, default=DEFAULT_DB)
    commands = parser.add_subparsers(dest="command", required=True)
    run = commands.add_parser("servir", help="Inicia el servidor")
    run.add_argument("--host", default="127.0.0.1")
    run.add_argument("--port", type=int, default=8200)
    run.add_argument("--pey", choices=["simulado", "real"], default="simulado")
    run.add_argument("--variable", default="PEY_API_KEY",
                     help="nombre de la variable con el token de Pey (no el token)")
    device = commands.add_parser("nuevo-equipo", help="Da de alta un PagoGotchi")
    device.add_argument("--nombre", required=True)
    device.add_argument("--principal", action="store_true",
                        help="cobra en la cuenta del titular del token de Pey")
    gateway = commands.add_parser("nuevo-gateway", help="Da de alta un gateway")
    gateway.add_argument("--nombre", required=True)
    commands.add_parser("lista", help="Muestra equipos y gateways")
    for name, text in (("activar", "Vuelve a atender un equipo"),
                       ("desactivar", "Deja de atender un equipo"),
                       ("quitar-cuenta", "Permite registrar otra cuenta")):
        command = commands.add_parser(name, help=text)
        command.add_argument("equipo", help="ID en hexadecimal")
    commands.add_parser("url-aviso", help="Ruta secreta para los avisos de Pey")
    args = parser.parse_args()

    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(message)s")
    base = Base(args.base)
    if args.command == "servir":
        serve(args, base)
    elif args.command == "nuevo-equipo":
        device_id, key = base.add_device(args.nombre, args.principal)
        print("Copia en arduino_secrets.h del PagoGotchi (no se mostrara de nuevo):")
        print(f"#define PAGOGOTCHI_DEVICE_ID 0x{device_id:08X}")
        print(f'#define PAGOGOTCHI_DEVICE_KEY "{key.hex()}"')
    elif args.command == "nuevo-gateway":
        _, token = base.add_gateway(args.nombre)
        print("Token del gateway (no se mostrara de nuevo):")
        print(token)
    elif args.command == "lista":
        print("Equipos:")
        for row in base.all("SELECT * FROM equipos ORDER BY nombre"):
            state = "activo" if row["activo"] else "inactivo"
            digits = f" ****{row['cuenta_digitos']}" if row["cuenta_digitos"] else ""
            print(f"  {row['id']:08X}  {row['nombre']}  {state}  "
                  f"cuenta {row['cuenta_estado']}{digits}")
        print("Gateways:")
        for row in base.all("SELECT * FROM gateways ORDER BY id"):
            seen = (time.strftime("%d/%m %H:%M", time.localtime(row["visto"]))
                    if row["visto"] else "nunca")
            print(f"  {row['id']}  {row['nombre']}  visto: {seen}")
    elif args.command == "url-aviso":
        print(f"/pey/aviso/{base.webhook_secret()}")
    else:
        try:
            device_id = int(args.equipo, 16)
        except ValueError:
            sys.exit("El ID del equipo va en hexadecimal.")
        if args.command == "quitar-cuenta":
            done = base.remove_account(device_id)
        else:
            done = base.set_active(device_id, args.command == "activar")
        print("Listo." if done else "No se encontro un equipo que admita ese cambio.")


if __name__ == "__main__":
    main()
