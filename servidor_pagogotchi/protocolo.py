"""Protocolo LoRa version 3, cifrado de extremo a extremo (ver PROTOCOLO.md).

No usa red ni base de datos: solo arma y lee tramas.
"""

from __future__ import annotations

import hashlib
import hmac
import math
import struct
from dataclasses import dataclass
from enum import IntEnum

from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.ciphers.aead import AESCCM

MAGIC = 0x54  # 'T'
VERSION = 3
DEFAULT_TTL = 3  # saltos que podra dar cuando haya nodos router

# magia, version, ttl, banderas, id del equipo, contador
HEADER = struct.Struct("<BBBBII")
TAG_SIZE = 8
KEY_SIZE = 16
MAX_FRAME = 220
MAX_PAYLOAD = MAX_FRAME - HEADER.size - TAG_SIZE  # 200

UP = 0  # PagoGotchi -> servidor
DOWN = 1  # servidor -> PagoGotchi

MESSAGE = struct.Struct("<BI")  # tipo, referencia
RESULT_CHUNK = 192
RESULT_MAX = 1604
MAX_AMOUNT_CENTS = 99_999_999
TEST_FLAG = 0x80  # en el byte de operacion: respuesta de prueba, sin Pey
READY = 0x01  # PONG: el equipo tiene cuenta activa
SIMULATED = 0x02  # PONG: Pey es simulado, los cobros no son reales


class Msg(IntEnum):
    PING = 1
    PONG = 2
    REQUEST = 3
    WORKING = 4
    PART = 5
    GET_PART = 6
    FAIL = 7
    NOTICE = 8
    NOTICE_ACK = 9


class Op(IntEnum):
    CREATE_QR = 1
    CREATE_PUSH = 2
    CREATE_LINK = 3
    QR_STATUS = 4
    PUSH_STATUS = 5
    LINK_STATUS = 6
    SYNC = 7
    REGISTER_ACCOUNT = 8
    ACCOUNT_STATUS = 9


CREATIONS = (Op.CREATE_QR, Op.CREATE_PUSH, Op.CREATE_LINK)


class Fail(IntEnum):
    # Los numeros 2 a 9 coinciden con el firmware actual.
    BUSY = 4
    CONNECTION = 5
    HTTP = 6
    BAD_RESPONSE = 7
    TOO_LARGE = 8
    BAD_REQUEST = 9
    NO_ACCOUNT = 10  # el equipo no tiene una cuenta activa
    UNKNOWN_RESULT = 11  # no se sabe si el cobro se creo: conciliar
    ACCOUNT_LOCKED = 12  # cambiar la cuenta requiere al administrador


class Notice(IntEnum):
    PAYMENT = 1
    ACCOUNT = 2


class ProtocolError(ValueError):
    """Trama o mensaje que no cumple el formato o no se puede autenticar."""


# ------------------------------------------------------------------- Tramas


@dataclass(frozen=True)
class Header:
    ttl: int
    direction: int
    device_id: int
    counter: int


def direction_key(master: bytes, direction: int) -> bytes:
    """Cada sentido usa una clave distinta, derivada de la del equipo."""
    label = b"TK3 bajada" if direction == DOWN else b"TK3 subida"
    return hmac.new(master, label, hashlib.sha256).digest()[:KEY_SIZE]


def _nonce(direction: int, device_id: int, counter: int) -> bytes:
    return struct.pack("<BII4x", direction, device_id, counter)


def _authenticated(header: bytes) -> bytes:
    # El TTL (byte 2) queda fuera: un router lo cambia sin tener la clave.
    return header[:2] + header[3:]


def seal(
    master: bytes,
    direction: int,
    device_id: int,
    counter: int,
    payload: bytes,
    ttl: int = DEFAULT_TTL,
) -> bytes:
    """Cifra un mensaje. Un contador nunca debe usarse con dos contenidos."""
    if not 1 <= len(payload) <= MAX_PAYLOAD:
        raise ProtocolError("contenido vacio o demasiado largo")
    header = HEADER.pack(MAGIC, VERSION, ttl, direction, device_id, counter)
    cipher = AESCCM(direction_key(master, direction), tag_length=TAG_SIZE)
    return header + cipher.encrypt(
        _nonce(direction, device_id, counter), payload, _authenticated(header)
    )


def peek(frame: bytes) -> Header:
    """Lee la cabecera sin autenticarla (para elegir la clave)."""
    if not HEADER.size + TAG_SIZE < len(frame) <= MAX_FRAME:
        raise ProtocolError("longitud no valida")
    magic, version, ttl, direction, device_id, counter = HEADER.unpack_from(frame)
    if magic != MAGIC or version != VERSION or direction not in (UP, DOWN):
        raise ProtocolError("no es una trama PagoGotchi 3")
    return Header(ttl, direction, device_id, counter)


def open_frame(master: bytes, frame: bytes) -> bytes:
    header = peek(frame)
    cipher = AESCCM(direction_key(master, header.direction), tag_length=TAG_SIZE)
    try:
        return cipher.decrypt(
            _nonce(header.direction, header.device_id, header.counter),
            frame[HEADER.size :],
            _authenticated(frame[: HEADER.size]),
        )
    except InvalidTag as error:
        raise ProtocolError("firma no valida") from error


class ReplayWindow:
    """Acepta cada contador una sola vez, aunque lleguen en desorden."""

    SIZE = 64

    def __init__(self, highest: int = 0, mask: int = 0) -> None:
        self.highest = highest
        self.mask = mask  # bit n: ya llego el contador highest - n

    def accept(self, counter: int) -> bool:
        if counter > self.highest:
            shift = counter - self.highest
            kept = self.mask << shift if shift < self.SIZE else 0
            self.mask = (kept | 1) & ((1 << self.SIZE) - 1)
            self.highest = counter
            return True
        age = self.highest - counter
        if age >= self.SIZE or self.mask >> age & 1:
            return False
        self.mask |= 1 << age
        return True


# ----------------------------------------------------------------- Mensajes


def message(kind: Msg, ref: int, body: bytes = b"") -> bytes:
    return MESSAGE.pack(kind, ref) + body


def parse_message(payload: bytes) -> tuple[Msg, int, bytes]:
    if len(payload) < MESSAGE.size:
        raise ProtocolError("mensaje incompleto")
    kind, ref = MESSAGE.unpack_from(payload)
    try:
        return Msg(kind), ref, payload[MESSAGE.size :]
    except ValueError as error:
        raise ProtocolError("tipo desconocido") from error


def _pack_text(value: str, limit: int) -> bytes:
    data = value.encode()
    if len(data) > limit:
        raise ProtocolError("texto demasiado largo")
    return bytes([len(data)]) + data


class _Reader:
    def __init__(self, data: bytes) -> None:
        self.data = data
        self.at = 0

    def number(self, layout: str) -> int:
        size = struct.calcsize(layout)
        if self.at + size > len(self.data):
            raise ProtocolError("mensaje incompleto")
        (value,) = struct.unpack_from(layout, self.data, self.at)
        self.at += size
        return value

    def text(self, limit: int) -> str:
        length = self.number("<B")
        if length > limit or self.at + length > len(self.data):
            raise ProtocolError("texto no valido")
        value = self.data[self.at : self.at + length]
        self.at += length
        try:
            return value.decode()
        except UnicodeDecodeError as error:
            raise ProtocolError("texto no valido") from error

    def end(self) -> None:
        if self.at != len(self.data):
            raise ProtocolError("sobran datos")


@dataclass
class Request:
    op: Op
    cents: int = 0  # 0 en un QR = monto libre
    expiry: int = 0  # segundos de vigencia
    num_ref: int = 1
    phone: str = ""
    label: str = ""
    pey_id: str = ""  # para consultar un cobro
    # Registro de cuenta
    clabe: str = ""
    holder: str = ""
    business: bool = False
    tax_id: str = ""
    test: bool = False


def pack_request(request: Request) -> bytes:
    body = bytes([request.op | (TEST_FLAG if request.test else 0)])
    if request.op == Op.REGISTER_ACCOUNT:
        return (
            body
            + bytes([request.business])
            + _pack_text(request.clabe, 18)
            + _pack_text(request.holder, 60)
            + _pack_text(request.tax_id, 13)
        )
    return (
        body
        + struct.pack("<III", request.cents, request.expiry, request.num_ref)
        + _pack_text(request.phone, 10)
        + _pack_text(request.label, 40)
        + _pack_text(request.pey_id, 47)
    )


def unpack_request(body: bytes) -> Request:
    reader = _Reader(body)
    try:
        code = reader.number("<B")
        request = Request(Op(code & ~TEST_FLAG), test=bool(code & TEST_FLAG))
    except ValueError as error:
        raise ProtocolError("operacion desconocida") from error
    if request.op == Op.REGISTER_ACCOUNT:
        request.business = bool(reader.number("<B"))
        request.clabe = reader.text(18)
        request.holder = reader.text(60)
        request.tax_id = reader.text(13)
    else:
        request.cents = reader.number("<I")
        request.expiry = reader.number("<I")
        request.num_ref = reader.number("<I")
        request.phone = reader.text(10)
        request.label = reader.text(40)
        request.pey_id = reader.text(47)
    reader.end()
    return request


def pack_payment_notice(pey_id: str, tx_id: str, cents: int, paid_at: int) -> bytes:
    return (
        bytes([Notice.PAYMENT])
        + _pack_text(pey_id, 47)
        + _pack_text(tx_id, 31)
        + struct.pack("<II", cents, paid_at)
    )


def pack_account_notice(status: str) -> bytes:
    return bytes([Notice.ACCOUNT]) + _pack_text(status, 12)


def unpack_notice(body: bytes) -> dict:
    reader = _Reader(body)
    kind = reader.number("<B")
    if kind == Notice.PAYMENT:
        notice = {
            "kind": Notice.PAYMENT,
            "pey_id": reader.text(47),
            "tx_id": reader.text(31),
            "cents": reader.number("<I"),
            "paid_at": reader.number("<I"),
        }
    elif kind == Notice.ACCOUNT:
        notice = {"kind": Notice.ACCOUNT, "status": reader.text(12)}
    else:
        raise ProtocolError("aviso desconocido")
    reader.end()
    return notice


def airtime(size: int, bandwidth: int = 125_000, spreading: int = 9) -> float:
    """Segundos en el aire de una trama LoRa (CR 4/5, preambulo 8, con CRC)."""
    symbol = 2**spreading / bandwidth
    low_rate = 2 if symbol > 0.016 else 0
    blocks = math.ceil((8 * size - 4 * spreading + 44) / (4 * (spreading - low_rate)))
    return (12.25 + 8 + max(blocks * 5, 0)) * symbol
