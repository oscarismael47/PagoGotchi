"""Servidor del sitio PagoGotchi: panel de administracion y simulador de red.

Es una SIMULACION: no hace llamadas a Pey, no usa ningun token y los cobros
no mueven dinero. Solo usa la biblioteca estandar de Python.

    py sitio_pagogotchi_admin/servidor.py            # http://127.0.0.1:8100
"""

import argparse
import json
import re
import secrets
import sqlite3
import threading
import time
from contextlib import contextmanager
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent
PUBLIC_DIR = BASE_DIR / "public"
DEFAULT_DB = BASE_DIR / "datos" / "pagogotchi.db"

STATIC_FILES = {
    "/": ("index.html", "text/html"),
    "/estilos.css": ("estilos.css", "text/css"),
    "/sim.js": ("sim.js", "text/javascript"),
    "/mapa.js": ("mapa.js", "text/javascript"),
    "/app.js": ("app.js", "text/javascript"),
    "/respaldo.js": ("respaldo.js", "text/javascript"),
    "/calles.json": ("calles.json", "application/json"),
    # El pato blanco (Gotchi), una imagen por lo que esta haciendo el equipo.
    "/gotchi/espera.png": ("gotchi/espera.png", "image/png"),
    "/gotchi/pide.png": ("gotchi/pide.png", "image/png"),
    "/gotchi/pagado.png": ("gotchi/pagado.png", "image/png"),
    "/gotchi/falla.png": ("gotchi/falla.png", "image/png"),
}

MAX_AMOUNT_CENTS = 99_999_999
MAX_BODY_BYTES = 10_000
MAX_DEVICES = 2000
CHARGE_KINDS = ("QR", "TEL", "ENLACE")
# Pey no permite indicar la cuenta en un enlace de pago: solo puede cobrar con
# enlace la cuenta del titular del token.
PRINCIPAL_ACCOUNT = "CTA-DEMO01"
DEFAULT_POPULATION = 600
MAX_POPULATION = 1500
# Negocios de los equipos simulados (IDs PG-S..., cuentas CTA-S...).
KINDS = ("Tacos", "Fruta", "Elotes", "Jugos", "Tamales", "Nieves", "Gorditas",
         "Guacamayas", "Dulces", "Flores", "Pan", "Artesanías")
CHARGE_LIFETIME_S = 600
# Estados de cuenta que usa Pey (codiStatus).
ACCOUNT_STATES = ("PENDING", "PROCESSING", "ACTIVE", "ERROR")
ENTITIES = ("PERSON", "BUSINESS")
DEVICE_ID_PATTERN = re.compile(r"^[A-Z0-9][A-Z0-9-]{2,23}$")

SCHEMA = """
CREATE TABLE IF NOT EXISTS accounts (
  id TEXT PRIMARY KEY, alias TEXT NOT NULL, name TEXT NOT NULL,
  clabe TEXT NOT NULL UNIQUE, entity TEXT NOT NULL, tax_id TEXT NOT NULL,
  status TEXT NOT NULL, created INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS devices (
  id TEXT PRIMARY KEY, name TEXT NOT NULL,
  account_id TEXT REFERENCES accounts(id) ON DELETE SET NULL,
  created INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS charges (
  id TEXT PRIMARY KEY, request_id INTEGER NOT NULL, device_id TEXT NOT NULL,
  account_id TEXT NOT NULL, cents INTEGER NOT NULL, status TEXT NOT NULL,
  gateway_id TEXT NOT NULL, duplicates INTEGER NOT NULL DEFAULT 0,
  created INTEGER NOT NULL, expires INTEGER NOT NULL, paid INTEGER,
  kind TEXT NOT NULL DEFAULT 'QR', phone_last4 TEXT NOT NULL DEFAULT '',
  UNIQUE (device_id, request_id)
);
"""


class ApiError(Exception):
    def __init__(self, message: str, status: HTTPStatus = HTTPStatus.BAD_REQUEST):
        super().__init__(message)
        self.message = message
        self.status = status


def clabe_check_digit(first17: str) -> str:
    weights = (3, 7, 1)
    total = sum((int(d) * weights[i % 3]) % 10 for i, d in enumerate(first17))
    return str((10 - total % 10) % 10)


def sample_clabe(number: int) -> str:
    """CLABE ficticia: el codigo de banco 000 no existe."""
    first17 = f"000000{number:011d}"
    return first17 + clabe_check_digit(first17)


def text_field(data: dict, key: str, label: str, limit: int) -> str:
    value = data.get(key)
    if not isinstance(value, str) or not value.strip():
        raise ApiError(f"Falta {label}.")
    value = value.strip()
    if len(value) > limit:
        raise ApiError(f"{label.capitalize()} admite hasta {limit} caracteres.")
    return value


class Store:
    def __init__(self, path: Path):
        path.parent.mkdir(parents=True, exist_ok=True)
        self.path = path
        self.lock = threading.Lock()
        with self.session() as db:
            db.executescript(SCHEMA)
            # Datos guardados por una version anterior del sitio.
            columns = {r["name"] for r in db.execute("PRAGMA table_info(charges)")}
            if "kind" not in columns:
                db.execute("ALTER TABLE charges ADD COLUMN "
                           "kind TEXT NOT NULL DEFAULT 'QR'")
                db.execute("ALTER TABLE charges ADD COLUMN "
                           "phone_last4 TEXT NOT NULL DEFAULT ''")
            empty = not db.execute("SELECT 1 FROM accounts LIMIT 1").fetchone()
            if empty and not db.execute("SELECT 1 FROM devices LIMIT 1").fetchone():
                self.seed(db)
            version = db.execute("PRAGMA user_version").fetchone()[0]
        if version < 1:
            self.set_population({"devices": DEFAULT_POPULATION})
        if version < 2:
            with self.session() as db:
                # Algunos puestos del titular comparten la cuenta principal.
                db.execute(
                    "UPDATE devices SET account_id = ? WHERE id LIKE 'PG-S%' "
                    "AND CAST(SUBSTR(id, 5) AS INTEGER) % 20 = 0 "
                    "AND EXISTS (SELECT 1 FROM accounts WHERE id = ?)",
                    (PRINCIPAL_ACCOUNT, PRINCIPAL_ACCOUNT))
                db.execute("PRAGMA user_version = 2")

    @contextmanager
    def session(self):
        """Una transaccion a la vez; se confirma al salir sin errores."""
        with self.lock:
            db = sqlite3.connect(self.path)
            db.row_factory = sqlite3.Row
            db.execute("PRAGMA foreign_keys = ON")
            try:
                with db:
                    yield db
            finally:
                db.close()

    def seed(self, db: sqlite3.Connection) -> None:
        now = int(time.time())
        accounts = [
            ("CTA-DEMO01", "Tacos La Esquina", "ACTIVE", "BUSINESS"),
            ("CTA-DEMO02", "Frutería El Mango", "ACTIVE", "BUSINESS"),
            ("CTA-DEMO03", "Jugos del Parque", "ACTIVE", "PERSON"),
            ("CTA-DEMO04", "Elotes del Centro", "PENDING", "PERSON"),
        ]
        for number, (account_id, alias, status, entity) in enumerate(accounts, 1):
            db.execute(
                "INSERT INTO accounts VALUES (?,?,?,?,?,?,?,?)",
                (account_id, alias, f"Titular de ejemplo {number}",
                 sample_clabe(number), entity, "", status, now),
            )
        devices = [
            ("PG-0001", "Tacos", "CTA-DEMO01"),
            ("PG-0002", "Fruta", "CTA-DEMO02"),
            ("PG-0003", "Jugos", "CTA-DEMO03"),
            ("PG-0004", "Fruta 2", "CTA-DEMO02"),
            ("PG-0005", "Elotes", "CTA-DEMO04"),
            ("PG-0006", "Nuevo", None),
        ]
        for device_id, name, account_id in devices:
            db.execute("INSERT INTO devices VALUES (?,?,?,?)",
                       (device_id, name, account_id, now))

    # -------------------------------------------------------------- Escala

    def set_population(self, data: dict) -> dict:
        """Deja el numero pedido de equipos simulados, cada uno con su cuenta."""
        target = data.get("devices")
        if type(target) is not int or not 0 <= target <= MAX_POPULATION:
            raise ApiError(f"Elige de 0 a {MAX_POPULATION} equipos simulados.")
        now = int(time.time())
        with self.session() as db:
            others = db.execute("SELECT COUNT(*) FROM devices "
                                "WHERE id NOT LIKE 'PG-S%'").fetchone()[0]
            if others + target > MAX_DEVICES:
                raise ApiError(f"El simulador admite hasta {MAX_DEVICES} equipos.")
            for number in range(1, target + 1):
                device_id = f"PG-S{number:04d}"
                if db.execute("SELECT 1 FROM devices WHERE id = ?",
                              (device_id,)).fetchone():
                    continue
                # Uno de cada cinco comparte la cuenta del anterior.
                owner = number - 1 if number % 5 == 0 else number
                account_id = f"CTA-S{owner:04d}"
                kind = KINDS[owner % len(KINDS)]
                db.execute(
                    "INSERT OR IGNORE INTO accounts VALUES (?,?,?,?,?,?,?,?)",
                    (account_id, f"{kind} {owner}", f"Titular de ejemplo S{owner}",
                     sample_clabe(1000 + owner), "PERSON", "",
                     "PENDING" if owner % 41 == 0 else "ACTIVE", now),
                )
                if number % 20 == 0:
                    account_id = PRINCIPAL_ACCOUNT
                exists = db.execute("SELECT 1 FROM accounts WHERE id = ?",
                                    (account_id,)).fetchone()
                db.execute("INSERT INTO devices VALUES (?,?,?,?)", (
                    device_id, f"{kind} {number}",
                    None if number % 37 == 0 or not exists else account_id, now))
            db.execute("DELETE FROM devices WHERE id LIKE 'PG-S%' "
                       "AND CAST(SUBSTR(id, 5) AS INTEGER) > ?", (target,))
            db.execute(
                "DELETE FROM accounts WHERE id LIKE 'CTA-S%' "
                "AND id NOT IN (SELECT account_id FROM devices "
                "               WHERE account_id IS NOT NULL) "
                "AND id NOT IN (SELECT account_id FROM charges)")
        return {"devices": target}

    # ------------------------------------------------------------- Consultas

    def snapshot(self) -> dict:
        with self.session() as db:
            self.expire(db)
            accounts = [
                {
                    "id": r["id"], "alias": r["alias"], "name": r["name"],
                    # La CLABE completa nunca sale del servidor.
                    "clabeLast4": r["clabe"][-4:], "entity": r["entity"],
                    "status": r["status"],
                    "principal": r["id"] == PRINCIPAL_ACCOUNT,
                }
                for r in db.execute("SELECT * FROM accounts ORDER BY created, rowid")
            ]
            # Cobros pagados por equipo: de ahi sale el nivel de su Gotchi.
            paid = {
                r["device_id"]: r["n"]
                for r in db.execute(
                    "SELECT device_id, COUNT(*) n FROM charges "
                    "WHERE status = 'PAGADO' GROUP BY device_id")
            }
            devices = [
                {"id": r["id"], "name": r["name"], "accountId": r["account_id"],
                 "canLink": r["account_id"] == PRINCIPAL_ACCOUNT,
                 "paid": paid.get(r["id"], 0)}
                for r in db.execute("SELECT * FROM devices ORDER BY created, rowid")
            ]
            charges = [
                self.charge_view(r)
                for r in db.execute(
                    "SELECT * FROM charges ORDER BY created DESC, rowid DESC LIMIT 100")
            ]
            totals = {
                r["account_id"]: {"count": r["n"], "cents": r["total"]}
                for r in db.execute(
                    "SELECT account_id, COUNT(*) n, SUM(cents) total FROM charges "
                    "WHERE status = 'PAGADO' GROUP BY account_id")
            }
            population = db.execute("SELECT COUNT(*) FROM devices "
                                    "WHERE id LIKE 'PG-S%'").fetchone()[0]
        return {"accounts": accounts, "devices": devices, "charges": charges,
                "totals": totals, "population": population}

    @staticmethod
    def charge_view(row: sqlite3.Row) -> dict:
        return {
            "id": row["id"], "deviceId": row["device_id"],
            "accountId": row["account_id"], "cents": row["cents"],
            "status": row["status"], "gatewayId": row["gateway_id"],
            "duplicates": row["duplicates"], "created": row["created"],
            "kind": row["kind"], "phone": row["phone_last4"],
        }

    @staticmethod
    def expire(db: sqlite3.Connection) -> None:
        # Un enlace de pago no vence.
        db.execute("UPDATE charges SET status = 'VENCIDO' WHERE "
                   "status = 'PENDIENTE' AND kind != 'ENLACE' AND expires < ?",
                   (int(time.time()),))

    # --------------------------------------------------------------- Cuentas

    def add_account(self, data: dict) -> dict:
        alias = text_field(data, "alias", "el nombre del negocio", 255)
        name = text_field(data, "name", "el titular", 255)
        clabe = re.sub(r"\s", "", str(data.get("clabe", "")))
        if not re.fullmatch(r"[0-9]{18}", clabe):
            raise ApiError("La CLABE debe tener 18 dígitos.")
        if clabe_check_digit(clabe[:17]) != clabe[17]:
            raise ApiError("La CLABE no es válida: revisa los dígitos.")
        entity = data.get("entity")
        if entity not in ENTITIES:
            raise ApiError("Elige persona física o empresa.")
        tax_id = str(data.get("taxId") or "").strip().upper()
        if tax_id and not re.fullmatch(r"[A-Z&0-9]{12,13}", tax_id):
            raise ApiError("El RFC debe tener 12 o 13 caracteres.")
        with self.session() as db:
            if db.execute("SELECT 1 FROM accounts WHERE clabe = ?", (clabe,)).fetchone():
                raise ApiError("Esa CLABE ya está registrada.", HTTPStatus.CONFLICT)
            account_id = f"CTA-{secrets.token_hex(4).upper()}"
            db.execute(
                "INSERT INTO accounts VALUES (?,?,?,?,?,?,?,?)",
                (account_id, alias, name, clabe, entity, tax_id, "PENDING",
                 int(time.time())),
            )
        return {"id": account_id}

    def set_account_status(self, account_id: str, data: dict) -> dict:
        status = data.get("status")
        if status not in ACCOUNT_STATES:
            raise ApiError("Estado de cuenta desconocido.")
        with self.session() as db:
            changed = db.execute("UPDATE accounts SET status = ? WHERE id = ?",
                                 (status, account_id)).rowcount
        if not changed:
            raise ApiError("La cuenta no existe.", HTTPStatus.NOT_FOUND)
        return {"id": account_id, "status": status}

    def delete_account(self, account_id: str) -> dict:
        with self.session() as db:
            if db.execute("SELECT 1 FROM charges WHERE account_id = ?",
                          (account_id,)).fetchone():
                raise ApiError("La cuenta tiene cobros guardados; no se elimina.",
                               HTTPStatus.CONFLICT)
            if not db.execute("DELETE FROM accounts WHERE id = ?",
                              (account_id,)).rowcount:
                raise ApiError("La cuenta no existe.", HTTPStatus.NOT_FOUND)
        return {"id": account_id}

    # --------------------------------------------------------------- Equipos

    def add_device(self, data: dict) -> dict:
        name = text_field(data, "name", "el nombre del equipo", 20)
        device_id = str(data.get("id") or "").strip().upper()
        device_id = device_id or f"PG-{secrets.token_hex(3).upper()}"
        if not DEVICE_ID_PATTERN.fullmatch(device_id):
            raise ApiError("El ID usa de 3 a 24 letras, numeros o guiones.")
        with self.session() as db:
            if db.execute("SELECT 1 FROM devices WHERE id = ?", (device_id,)).fetchone():
                raise ApiError("Ese ID ya existe.", HTTPStatus.CONFLICT)
            if db.execute("SELECT COUNT(*) FROM devices").fetchone()[0] >= MAX_DEVICES:
                raise ApiError(f"El simulador admite hasta {MAX_DEVICES} equipos.")
            db.execute("INSERT INTO devices VALUES (?,?,NULL,?)",
                       (device_id, name, int(time.time())))
        return {"id": device_id}

    def link_device(self, device_id: str, data: dict) -> dict:
        account_id = data.get("accountId") or None
        with self.session() as db:
            if account_id and not db.execute(
                    "SELECT 1 FROM accounts WHERE id = ?", (account_id,)).fetchone():
                raise ApiError("La cuenta no existe.", HTTPStatus.NOT_FOUND)
            if not db.execute("UPDATE devices SET account_id = ? WHERE id = ?",
                              (account_id, device_id)).rowcount:
                raise ApiError("El equipo no existe.", HTTPStatus.NOT_FOUND)
        return {"id": device_id, "accountId": account_id}

    def delete_device(self, device_id: str) -> dict:
        with self.session() as db:
            if not db.execute("DELETE FROM devices WHERE id = ?",
                              (device_id,)).rowcount:
                raise ApiError("El equipo no existe.", HTTPStatus.NOT_FOUND)
        return {"id": device_id}

    # ---------------------------------------------------- Gateway y simulador

    def gateway_request(self, data: dict) -> dict:
        """Un gateway entrega la solicitud de cobro de un PagoGotchi.

        Si llega repetida (reintento u otro gateway) devuelve el mismo cobro.
        """
        device_id = str(data.get("deviceId", ""))
        gateway_id = str(data.get("gatewayId", ""))[:24]
        request_id = data.get("requestId")
        cents = data.get("cents")
        if type(request_id) is not int or not 0 <= request_id <= 0xFFFFFFFF:
            raise ApiError("requestId inválido.")
        kind = data.get("kind", "QR")
        if kind not in CHARGE_KINDS:
            raise ApiError("Tipo de cobro desconocido.")
        phone = str(data.get("phone") or "") if kind == "TEL" else ""
        with self.session() as db:
            self.expire(db)
            device = db.execute("SELECT * FROM devices WHERE id = ?",
                                (device_id,)).fetchone()
            if not device:
                return {"ok": False, "error": "EQUIPO_DESCONOCIDO"}
            previous = db.execute(
                "SELECT * FROM charges WHERE device_id = ? AND request_id = ?",
                (device_id, request_id)).fetchone()
            if previous:
                db.execute("UPDATE charges SET duplicates = duplicates + 1 "
                           "WHERE id = ?", (previous["id"],))
                updated = db.execute("SELECT * FROM charges WHERE id = ?",
                                     (previous["id"],)).fetchone()
                return {"ok": True, "duplicate": True,
                        "charge": self.charge_view(updated)}
            if type(cents) is not int or not 0 < cents <= MAX_AMOUNT_CENTS:
                return {"ok": False, "error": "MONTO_INVALIDO"}
            if not device["account_id"]:
                return {"ok": False, "error": "SIN_CUENTA"}
            account = db.execute("SELECT * FROM accounts WHERE id = ?",
                                 (device["account_id"],)).fetchone()
            if account["status"] != "ACTIVE":
                return {"ok": False, "error": "CUENTA_NO_ACTIVA"}
            if kind == "ENLACE" and account["id"] != PRINCIPAL_ACCOUNT:
                return {"ok": False, "error": "ENLACE_SOLO_PRINCIPAL"}
            if kind == "TEL" and not re.fullmatch(r"[0-9]{10}", phone):
                return {"ok": False, "error": "TELEFONO_INVALIDO"}
            charge_id = f"SIM-{secrets.token_hex(5).upper()}"
            now = int(time.time())
            db.execute(
                "INSERT INTO charges (id, request_id, device_id, account_id, "
                "cents, status, gateway_id, created, expires, kind, phone_last4) "
                "VALUES (?,?,?,?,?,'PENDIENTE',?,?,?,?,?)",
                (charge_id, request_id, device_id, account["id"], cents,
                 gateway_id, now, now + CHARGE_LIFETIME_S, kind,
                 # Del telefono solo se guardan los ultimos cuatro digitos.
                 phone[-4:]),
            )
            row = db.execute("SELECT * FROM charges WHERE id = ?",
                             (charge_id,)).fetchone()
            return {"ok": True, "duplicate": False,
                    "charge": self.charge_view(row)}

    def simulate_payment(self, data: dict) -> dict:
        """Hace las veces del webhook de pago de Pey."""
        charge_id = str(data.get("chargeId", ""))
        with self.session() as db:
            self.expire(db)
            row = db.execute("SELECT * FROM charges WHERE id = ?",
                             (charge_id,)).fetchone()
            if not row:
                raise ApiError("El cobro no existe.", HTTPStatus.NOT_FOUND)
            if row["status"] == "VENCIDO":
                raise ApiError("El cobro ya venció.", HTTPStatus.CONFLICT)
            db.execute("UPDATE charges SET status = 'PAGADO', "
                       "paid = COALESCE(paid, ?) WHERE id = ?",
                       (int(time.time()), charge_id))
        return {"id": charge_id, "status": "PAGADO"}


# Rutas con identificador: (metodo, patron, nombre del metodo de Store).
ROUTES = [
    ("POST", r"/api/cuentas", "add_account"),
    ("POST", r"/api/cuentas/([\w-]+)/estado", "set_account_status"),
    ("DELETE", r"/api/cuentas/([\w-]+)", "delete_account"),
    ("POST", r"/api/equipos", "add_device"),
    ("POST", r"/api/equipos/([\w-]+)/cuenta", "link_device"),
    ("DELETE", r"/api/equipos/([\w-]+)", "delete_device"),
    ("POST", r"/api/gateway/solicitud", "gateway_request"),
    ("POST", r"/api/sim/pago", "simulate_payment"),
    ("POST", r"/api/demo/poblacion", "set_population"),
]


class Handler(BaseHTTPRequestHandler):
    store: Store

    def log_message(self, *args):  # la consola solo muestra errores
        pass

    def reply(self, status: HTTPStatus, body: bytes, content_type: str) -> None:
        try:
            self.send_response(status)
            if content_type.startswith(("text/", "application/json")):
                content_type += "; charset=utf-8"
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.end_headers()
            self.wfile.write(body)
        except ConnectionError:
            pass  # se cerro o recargo la pagina antes de recibir la respuesta

    def reply_json(self, data: dict, status: HTTPStatus = HTTPStatus.OK) -> None:
        self.reply(status, json.dumps(data).encode(), "application/json")

    def allowed_host(self) -> bool:
        # Evita que otra pagina web alcance el panel con un dominio propio.
        port = self.server.server_address[1]
        return self.headers.get("Host") in (f"127.0.0.1:{port}", f"localhost:{port}")

    def do_GET(self):
        if not self.allowed_host():
            return self.reply_json({"error": "Dirección no permitida."},
                                   HTTPStatus.FORBIDDEN)
        path = self.path.split("?", 1)[0]
        if path == "/api/estado":
            return self.reply_json(self.store.snapshot())
        if path in STATIC_FILES:
            name, content_type = STATIC_FILES[path]
            return self.reply(HTTPStatus.OK, (PUBLIC_DIR / name).read_bytes(),
                              content_type)
        self.reply_json({"error": "No encontrado."}, HTTPStatus.NOT_FOUND)

    def do_POST(self):
        self.change("POST")

    def do_DELETE(self):
        self.change("DELETE")

    def change(self, method: str) -> None:
        try:
            if not self.allowed_host():
                raise ApiError("Dirección no permitida.", HTTPStatus.FORBIDDEN)
            # Un formulario de otro sitio no puede enviar este tipo de contenido.
            if self.headers.get_content_type() != "application/json":
                raise ApiError("Se esperaba JSON.", HTTPStatus.UNSUPPORTED_MEDIA_TYPE)
            for route_method, pattern, name in ROUTES:
                match = re.fullmatch(pattern, self.path)
                if route_method != method or not match:
                    continue
                arguments = list(match.groups())
                if method == "POST":
                    arguments.append(self.read_json())
                return self.reply_json(getattr(self.store, name)(*arguments))
            raise ApiError("No encontrado.", HTTPStatus.NOT_FOUND)
        except ApiError as error:
            self.reply_json({"error": error.message}, error.status)

    def read_json(self) -> dict:
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 <= length <= MAX_BODY_BYTES:
                raise ApiError("Solicitud demasiado grande.")
            data = json.loads(self.rfile.read(length) or b"{}")
        except (ValueError, UnicodeDecodeError):
            raise ApiError("JSON inválido.") from None
        if not isinstance(data, dict):
            raise ApiError("JSON inválido.")
        return data


def create_server(port: int, db_path: Path) -> ThreadingHTTPServer:
    handler = type("PagoGotchiHandler", (Handler,), {"store": Store(db_path)})
    return ThreadingHTTPServer(("127.0.0.1", port), handler)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", type=int, default=8100)
    parser.add_argument("--db", type=Path, default=DEFAULT_DB,
                        help="archivo de datos (se crea con ejemplos)")
    args = parser.parse_args()
    server = create_server(args.port, args.db)
    print(f"Sitio PagoGotchi en http://127.0.0.1:{args.port} (simulacion)")
    print("Ctrl+C para detenerlo.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
