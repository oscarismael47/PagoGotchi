"""Base de datos SQLite del servidor y alta de equipos y gateways.

Guarda la clave de cada equipo: protege el archivo. De las cuentas bancarias
solo conserva el id de Pey, el estado y los ultimos cuatro digitos.
"""

from __future__ import annotations

import hashlib
import secrets
import sqlite3
import threading
from pathlib import Path

SCHEMA = """
CREATE TABLE IF NOT EXISTS equipos (
    id INTEGER PRIMARY KEY,
    nombre TEXT NOT NULL,
    clave BLOB NOT NULL,
    activo INTEGER NOT NULL DEFAULT 1,
    principal INTEGER NOT NULL DEFAULT 0,  -- cobra en la cuenta del token
    cuenta TEXT,                           -- id de la cuenta en Pey
    cuenta_estado TEXT NOT NULL DEFAULT 'NONE',
    cuenta_digitos TEXT NOT NULL DEFAULT '',
    cuenta_motivo TEXT NOT NULL DEFAULT '',
    cuenta_revisar REAL NOT NULL DEFAULT 0,
    subida_mayor INTEGER NOT NULL DEFAULT 0,   -- ventana contra repeticiones
    subida_ventana TEXT NOT NULL DEFAULT '0',
    bajada INTEGER NOT NULL DEFAULT 0,         -- ultimo contador enviado
    gateway INTEGER,                           -- por donde responderle
    visto REAL
);
CREATE TABLE IF NOT EXISTS gateways (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    nombre TEXT NOT NULL,
    token TEXT NOT NULL UNIQUE,  -- solo su hash
    visto REAL
);
CREATE TABLE IF NOT EXISTS solicitudes (
    equipo INTEGER NOT NULL,
    ref INTEGER NOT NULL,
    op INTEGER NOT NULL,
    estado TEXT NOT NULL,  -- PROCESANDO, LISTA o FALLO
    resultado BLOB,
    fallo INTEGER NOT NULL DEFAULT 0,
    http INTEGER NOT NULL DEFAULT 0,
    creada REAL NOT NULL,
    PRIMARY KEY (equipo, ref)
);
CREATE TABLE IF NOT EXISTS cobros (
    pey_id TEXT PRIMARY KEY,
    equipo INTEGER NOT NULL,
    tipo TEXT NOT NULL,
    centavos INTEGER NOT NULL,
    creado REAL NOT NULL,
    revisar REAL NOT NULL,   -- siguiente consulta a Pey
    vigilar_hasta REAL NOT NULL
);
CREATE TABLE IF NOT EXISTS pagos (
    tx_id TEXT PRIMARY KEY,
    pey_id TEXT NOT NULL,
    equipo INTEGER NOT NULL,
    centavos INTEGER NOT NULL,
    pagado INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS avisos (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    equipo INTEGER NOT NULL,
    cuerpo BLOB NOT NULL,
    creado REAL NOT NULL,
    intentos INTEGER NOT NULL DEFAULT 0,
    enviado REAL NOT NULL DEFAULT 0,
    siguiente REAL NOT NULL,
    confirmado INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS ajustes (nombre TEXT PRIMARY KEY, valor TEXT NOT NULL);
"""


def token_hash(token: str) -> str:
    return hashlib.sha256(token.encode()).hexdigest()


class Base:
    """Una conexion compartida; quien la usa desde varios hilos toma `lock`."""

    def __init__(self, path: str | Path) -> None:
        if str(path) != ":memory:":
            Path(path).parent.mkdir(parents=True, exist_ok=True)
        self.lock = threading.RLock()
        self.db = sqlite3.connect(path, check_same_thread=False,
                                  isolation_level=None)
        self.db.row_factory = sqlite3.Row
        self.db.executescript(SCHEMA)

    def run(self, sql: str, *values) -> sqlite3.Cursor:
        with self.lock:
            return self.db.execute(sql, values)

    def one(self, sql: str, *values) -> sqlite3.Row | None:
        with self.lock:
            return self.db.execute(sql, values).fetchone()

    def all(self, sql: str, *values) -> list[sqlite3.Row]:
        with self.lock:
            return self.db.execute(sql, values).fetchall()

    def close(self) -> None:
        with self.lock:
            self.db.close()

    # -------------------------------------------------------- Administracion

    def add_device(self, name: str, principal: bool = False) -> tuple[int, bytes]:
        key = secrets.token_bytes(16)
        with self.lock:
            while True:
                device_id = secrets.randbelow(0xFFFFFFFE) + 1
                if not self.one("SELECT 1 FROM equipos WHERE id=?", device_id):
                    break
            self.run(
                "INSERT INTO equipos (id, nombre, clave, principal, cuenta_estado)"
                " VALUES (?,?,?,?,?)",
                device_id, name, key, int(principal),
                "PRINCIPAL" if principal else "NONE",
            )
        return device_id, key

    def add_gateway(self, name: str) -> tuple[int, str]:
        token = secrets.token_urlsafe(24)
        cursor = self.run("INSERT INTO gateways (nombre, token) VALUES (?,?)",
                          name, token_hash(token))
        return cursor.lastrowid, token

    def gateway_for(self, token: str) -> int | None:
        row = self.one("SELECT id FROM gateways WHERE token=?", token_hash(token))
        return row["id"] if row else None

    def set_active(self, device_id: int, active: bool) -> bool:
        return self.run("UPDATE equipos SET activo=? WHERE id=?",
                        int(active), device_id).rowcount == 1

    def remove_account(self, device_id: int) -> bool:
        """Permite que el equipo registre otra cuenta."""
        return self.run(
            "UPDATE equipos SET cuenta=NULL, cuenta_estado='NONE',"
            " cuenta_digitos='', cuenta_motivo='' WHERE id=? AND principal=0",
            device_id,
        ).rowcount == 1

    def webhook_secret(self) -> str:
        with self.lock:
            self.run("INSERT OR IGNORE INTO ajustes VALUES ('aviso', ?)",
                     secrets.token_urlsafe(24))
            return self.one("SELECT valor FROM ajustes WHERE nombre='aviso'")[0]
