"""Logica del servidor: solicitudes de los equipos, cobros, pagos y avisos."""

from __future__ import annotations

import logging
import re
import struct
import threading
import time
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor

import protocolo as p
from base import Base
from pey import LINK, MIN_PUSH_SECONDS, PHONE, QR, Payment, PeyError

log = logging.getLogger("pagogotchi")

DOWNLINK_LIFE = 10.0  # despues el equipo ya no espera esa trama
CREATE_GAP = 3.0  # por equipo, para limitar las llamadas a Pey
QUERY_GAP = 1.5
REQUEST_KEEP = 86400
SYNC_ITEMS = 16
FINAL_WATCH = 60  # consultas despues de vencer
LINK_WATCH = 86400
ACCOUNT_EVERY = 600
NOTICE_DELAYS = (8, 20, 60, 300)  # luego cada 300 s
NOTICE_LIFE = 86400
NOTICE_MIN_GAP = 5.0
THROTTLED_PAUSE = 30.0
TIME_OFFSET = -6 * 3600  # centro de Mexico
TEST_CENTS = 12345
TEST_NOTICE_DELAY = 3

KIND_FOR_STATUS = {p.Op.QR_STATUS: QR, p.Op.PUSH_STATUS: PHONE,
                   p.Op.LINK_STATUS: LINK}
SYNC_CODE = {QR: "Q", PHONE: "P", LINK: "L"}


def valid_clabe(clabe: str) -> bool:
    if not re.fullmatch(r"[0-9]{18}", clabe):
        return False
    total = sum(int(d) * (3, 7, 1)[i % 3] % 10 for i, d in enumerate(clabe[:17]))
    return (10 - total % 10) % 10 == int(clabe[17])


def test_answer(op: p.Op, cents: int, now: int) -> str:
    """Respuestas con la forma de las reales, para probar la radio y la red."""
    cents = cents or TEST_CENTS
    if op == p.Op.CREATE_QR:
        content = "PagoGotchi PRUEBA LORA - NO ES UN COBRO - "
        return "QRTEST0001\n" + content.ljust(520, "X")
    if op == p.Op.CREATE_PUSH:
        return "TXTEST0001\n00000000000000000001"
    if op == p.Op.CREATE_LINK:
        return "PLTEST0001\nhttps://example.invalid/prueba"
    if op in KIND_FOR_STATUS:
        return f"PAID\nTXTEST0001,{cents},{now}"
    if op == p.Op.SYNC:
        lines = [f"Q,01TESTPAYABLE{n:013d},01TESTTRANSAC{n:013d},"
                 f"{1000 + n * 100},{now - n * 60}" for n in range(16)]
        return "\n".join([f"16,{sum(1000 + n * 100 for n in range(16))}", *lines])
    return "ACTIVE\n0000\n"


class Rejected(Exception):
    """Solicitud que no se atiende y no se guarda: puede repetirse despues."""

    def __init__(self, fail: p.Fail) -> None:
        super().__init__(fail.name)
        self.fail = fail


class Service:
    def __init__(self, base: Base, pey, clock=time.time, executor=None) -> None:
        self.base = base
        self.pey = pey
        self.clock = clock
        # Las llamadas a Pey no detienen la recepcion de otras tramas.
        self.executor = executor or ThreadPoolExecutor(max_workers=4)
        self.ready = threading.Condition(base.lock)
        self.outbox: dict[int, list[tuple[float, bytes]]] = defaultdict(list)
        self._routes: dict[int, tuple[int, int]] = {}  # equipo: contador, rssi
        self._last_call: dict[tuple[int, bool], float] = {}
        self._pause_until = 0.0
        # Si se reinicio durante una llamada, no se sabe si Pey la proceso.
        base.run(
            "UPDATE solicitudes SET estado='FALLO', fallo=? WHERE estado='PROCESANDO'",
            int(p.Fail.UNKNOWN_RESULT),
        )

    # ----------------------------------------------------------- Tramas

    def receive(self, gateway: int, frame: bytes, rssi: int = 0) -> bool:
        """Procesa una trama oida por un gateway. False si se ignoro."""
        with self.base.lock:
            try:
                header = p.peek(frame)
                device = self.base.one("SELECT * FROM equipos WHERE id=?",
                                       header.device_id)
                if header.direction != p.UP or not device or not device["activo"]:
                    return False
                payload = p.open_frame(device["clave"], frame)
                kind, ref, body = p.parse_message(payload)
            except p.ProtocolError:
                return False

            window = p.ReplayWindow(device["subida_mayor"],
                                    int(device["subida_ventana"]))
            if not window.accept(header.counter):
                # La misma trama por otro gateway: se responde por el mejor.
                best = self._routes.get(header.device_id)
                if best and best[0] == header.counter and rssi > best[1]:
                    self._routes[header.device_id] = (header.counter, rssi)
                    self.base.run("UPDATE equipos SET gateway=? WHERE id=?",
                                  gateway, header.device_id)
                return False
            self._routes[header.device_id] = (header.counter, rssi)
            self.base.run(
                "UPDATE equipos SET subida_mayor=?, subida_ventana=?, gateway=?,"
                " visto=? WHERE id=?",
                window.highest, str(window.mask), gateway, self.clock(),
                header.device_id,
            )
        self._dispatch(header.device_id, kind, ref, body)
        return True

    def send(self, device_id: int, kind: p.Msg, ref: int, body: bytes = b"") -> None:
        with self.base.lock:
            device = self.base.one("SELECT * FROM equipos WHERE id=?", device_id)
            if not device or not device["activo"] or device["gateway"] is None:
                return
            # El reloj como minimo evita repetir contadores si se restaura la base.
            counter = max(device["bajada"] + 1, int(self.clock()))
            self.base.run("UPDATE equipos SET bajada=? WHERE id=?", counter, device_id)
            frame = p.seal(device["clave"], p.DOWN, device_id, counter,
                           p.message(kind, ref, body))
            now = self.clock()
            queue = self.outbox[device["gateway"]]
            # Un gateway desconectado no debe acumular tramas vencidas.
            queue[:] = [x for x in queue if now - x[0] <= DOWNLINK_LIFE]
            queue.append((now, frame))
            self.ready.notify_all()

    def take(self, gateway: int, wait: float = 0) -> list[bytes]:
        """Tramas por transmitir en un gateway; espera hasta `wait` segundos."""
        with self.ready:
            if wait and not self.outbox.get(gateway):
                self.ready.wait_for(lambda: self.outbox.get(gateway), wait)
            now = self.clock()
            return [frame for at, frame in self.outbox.pop(gateway, [])
                    if now - at <= DOWNLINK_LIFE]

    def _dispatch(self, device_id: int, kind: p.Msg, ref: int, body: bytes) -> None:
        if kind == p.Msg.NOTICE_ACK:
            self.base.run("UPDATE avisos SET confirmado=1 WHERE id=? AND equipo=?",
                          ref, device_id)
            return
        if kind == p.Msg.PING:
            self._pong(device_id, ref)
            # Esta libre y escuchando: se aprovecha para entregar sus avisos.
            # Durante una solicitud no, para no pisar la respuesta.
            self._send_notices(device_id, listening=True)
        elif kind == p.Msg.REQUEST:
            self._request(device_id, ref, body)
        elif kind == p.Msg.GET_PART:
            self._answer(device_id, ref, body[0] if len(body) == 1 else 255)

    def _pong(self, device_id: int, ref: int) -> None:
        device = self.base.one("SELECT cuenta_estado FROM equipos WHERE id=?",
                               device_id)
        status = 0
        if device["cuenta_estado"] in ("ACTIVE", "PRINCIPAL"):
            status |= p.READY
        if self.pey.name == "simulado":
            status |= p.SIMULATED
        self.send(device_id, p.Msg.PONG, ref,
                  struct.pack("<IB", int(self.clock()), status))

    def _fail(self, device_id: int, ref: int, fail: p.Fail, status: int = 0) -> None:
        self.send(device_id, p.Msg.FAIL, ref, struct.pack("<BH", fail, status))

    # ----------------------------------------------------------- Solicitudes

    def _request(self, device_id: int, ref: int, body: bytes) -> None:
        with self.base.lock:
            if self.base.one("SELECT 1 FROM solicitudes WHERE equipo=? AND ref=?",
                             device_id, ref):
                # Reintento: se repite la respuesta sin volver a llamar a Pey.
                self._answer(device_id, ref, 0)
                return
            try:
                request = p.unpack_request(body)
                if request.test:
                    self._test(device_id, ref, request)
                    return
                device = self.base.one("SELECT * FROM equipos WHERE id=?", device_id)
                self._check(device, request)
            except p.ProtocolError:
                self._fail(device_id, ref, p.Fail.BAD_REQUEST)
                return
            except Rejected as error:
                self._fail(device_id, ref, error.fail)
                return
            self.base.run(
                "INSERT INTO solicitudes (equipo, ref, op, estado, creada)"
                " VALUES (?,?,?,'PROCESANDO',?)",
                device_id, ref, int(request.op), self.clock(),
            )
            self.send(device_id, p.Msg.WORKING, ref)
        self.executor.submit(self._work, device_id, ref, request)

    def _test(self, device_id: int, ref: int, request: p.Request) -> None:
        """No llama a Pey ni registra cobros; vale tambien con Pey real."""
        now = int(self.clock())
        text = test_answer(request.op, request.cents, now)
        self.base.run(
            "INSERT INTO solicitudes (equipo, ref, op, estado, resultado, creada)"
            " VALUES (?,?,?,'LISTA',?,?)", device_id, ref, int(request.op),
            struct.pack("<I", now) + text.encode(), self.clock())
        self._answer(device_id, ref, 0)
        if request.op == p.Op.ACCOUNT_STATUS:
            # Ultimo paso de la prueba: comprueba la entrega de avisos.
            self._notice(device_id, p.pack_payment_notice(
                "TESTAVISO", f"TXAVISO{ref:08X}", TEST_CENTS, now),
                TEST_NOTICE_DELAY)

    def _check(self, device, request: p.Request) -> None:
        """Reglas que se revisan antes de llamar a Pey."""
        op = request.op
        if request.cents > p.MAX_AMOUNT_CENTS:
            raise Rejected(p.Fail.BAD_REQUEST)
        if op in p.CREATIONS:
            if device["cuenta_estado"] not in ("ACTIVE", "PRINCIPAL"):
                raise Rejected(p.Fail.NO_ACCOUNT)
            if op != p.Op.CREATE_QR and not request.cents:
                raise Rejected(p.Fail.BAD_REQUEST)
            if op == p.Op.CREATE_PUSH and not re.fullmatch(r"[0-9]{10}", request.phone):
                raise Rejected(p.Fail.BAD_REQUEST)
            # Pey no permite indicar la cuenta que recibe un enlace.
            if op == p.Op.CREATE_LINK and not device["principal"]:
                raise Rejected(p.Fail.NO_ACCOUNT)
        elif op in KIND_FOR_STATUS:
            charge = self.base.one("SELECT * FROM cobros WHERE pey_id=?",
                                   request.pey_id)
            # Cada equipo consulta solo sus cobros.
            if (not charge or charge["equipo"] != device["id"]
                    or charge["tipo"] != KIND_FOR_STATUS[op]):
                raise Rejected(p.Fail.BAD_REQUEST)
        elif op == p.Op.SYNC:
            if not device["principal"] and not device["cuenta"]:
                raise Rejected(p.Fail.NO_ACCOUNT)
        elif op == p.Op.REGISTER_ACCOUNT:
            # Un equipo robado no puede desviar los pagos a otra cuenta.
            if device["cuenta_estado"] not in ("NONE", "ERROR"):
                raise Rejected(p.Fail.ACCOUNT_LOCKED)
            if (not valid_clabe(request.clabe) or not request.holder.strip()
                    or len(request.tax_id) not in (0, 12, 13)):
                raise Rejected(p.Fail.BAD_REQUEST)
            busy = self.base.one(
                "SELECT 1 FROM solicitudes WHERE equipo=? AND op=? AND"
                " estado='PROCESANDO'", device["id"], int(op))
            if busy:
                raise Rejected(p.Fail.BUSY)

        key = (device["id"], op in p.CREATIONS)
        gap = CREATE_GAP if key[1] else QUERY_GAP
        if self.clock() - self._last_call.get(key, 0) < gap:
            raise Rejected(p.Fail.BUSY)
        self._last_call[key] = self.clock()

    def _work(self, device_id: int, ref: int, request: p.Request) -> None:
        try:
            device = self.base.one("SELECT * FROM equipos WHERE id=?", device_id)
            text = self._run(device, request)
            blob = struct.pack("<I", int(self.clock())) + text.encode()
            if len(blob) > p.RESULT_MAX:
                raise PeyError(p.Fail.TOO_LARGE)
            self.base.run(
                "UPDATE solicitudes SET estado='LISTA', resultado=?"
                " WHERE equipo=? AND ref=?", blob, device_id, ref)
        except PeyError as error:
            self._failed(device_id, ref, error.fail, error.status)
        except Exception:
            # Sin detalles de la solicitud: puede llevar datos personales.
            log.exception("fallo al atender la operacion %s", request.op.name)
            unknown = request.op in p.CREATIONS
            self._failed(device_id, ref,
                         p.Fail.UNKNOWN_RESULT if unknown else p.Fail.BAD_RESPONSE)
        self._answer(device_id, ref, 0)

    def _failed(self, device_id: int, ref: int, fail: p.Fail, status: int = 0) -> None:
        log.warning("solicitud rechazada: %s %s", fail.name, status or "")
        self.base.run(
            "UPDATE solicitudes SET estado='FALLO', fallo=?, http=?"
            " WHERE equipo=? AND ref=?", int(fail), status, device_id, ref)

    def _answer(self, device_id: int, ref: int, part: int) -> None:
        row = self.base.one("SELECT * FROM solicitudes WHERE equipo=? AND ref=?",
                            device_id, ref)
        if not row:
            self._fail(device_id, ref, p.Fail.BAD_REQUEST)
        elif row["estado"] == "PROCESANDO":
            self.send(device_id, p.Msg.WORKING, ref)
        elif row["estado"] == "FALLO":
            self._fail(device_id, ref, p.Fail(row["fallo"]), row["http"])
        else:
            blob = row["resultado"]
            total = -(-len(blob) // p.RESULT_CHUNK)
            if part >= total:
                self._fail(device_id, ref, p.Fail.BAD_REQUEST)
                return
            chunk = blob[part * p.RESULT_CHUNK : (part + 1) * p.RESULT_CHUNK]
            self.send(device_id, p.Msg.PART, ref, bytes([part, total]) + chunk)

    def _run(self, device, request: p.Request) -> str:
        op = request.op
        if op in p.CREATIONS:
            return self._create(device, request)
        if op in KIND_FOR_STATUS:
            state, payments = self.pey.status(KIND_FOR_STATUS[op], request.pey_id)
            for payment in payments:
                # El aviso espera a que el equipo reciba esta respuesta.
                self._record(device["id"], request.pey_id, payment, delay=15)
            lines = [state] + [f"{x.tx_id},{x.cents},{x.paid_at}" for x in payments]
            return self._fit(lines)
        if op == p.Op.SYNC:
            return self._sync(device)
        if op == p.Op.REGISTER_ACCOUNT:
            return self._register(device, request)
        return self._account(device["id"])

    @staticmethod
    def _fit(lines: list[str]) -> str:
        while len("\n".join(lines).encode()) > p.RESULT_MAX - 4:
            lines.pop()
        return "\n".join(lines)

    def _create(self, device, request: p.Request) -> str:
        account = None if device["principal"] else device["cuenta"]
        expiry = request.expiry or 600
        if request.op == p.Op.CREATE_QR:
            kind = QR
            pey_id, content = self.pey.create_qr(
                request.cents, expiry, request.label, request.num_ref, account)
        elif request.op == p.Op.CREATE_PUSH:
            kind = PHONE
            expiry = max(expiry, MIN_PUSH_SECONDS)
            pey_id, content = self.pey.create_push(
                request.cents, request.phone, expiry, request.label,
                request.num_ref, account)
        else:
            kind = LINK
            pey_id, content = self.pey.create_link(
                request.cents, request.label, request.num_ref)
        if len(pey_id.encode()) > 47:
            raise PeyError(p.Fail.BAD_RESPONSE)
        now = self.clock()
        until = now + (LINK_WATCH if kind == LINK else expiry + FINAL_WATCH)
        self.base.run(
            "INSERT OR REPLACE INTO cobros VALUES (?,?,?,?,?,?,?)",
            pey_id, device["id"], kind, request.cents, now, now + 6, until)
        return f"{pey_id}\n{content}"

    def _sync(self, device) -> str:
        account = None if device["principal"] else device["cuenta"]
        now = int(self.clock())
        today = (now + TIME_OFFSET) // 86400
        mine = []
        for payment in self.pey.movements(account):
            charge = self.base.one("SELECT equipo FROM cobros WHERE pey_id=?",
                                   payment.pey_id)
            if charge and charge["equipo"] != device["id"]:
                continue  # es de otro equipo con la misma cuenta
            mine.append(payment)
            if charge:
                # El equipo lo recibe en esta lista: no necesita aviso.
                self._record(device["id"], payment.pey_id, payment, notify=False)
        paid_today = [x for x in mine if (x.paid_at + TIME_OFFSET) // 86400 == today]
        lines = [f"{len(paid_today)},{sum(x.cents for x in paid_today)}"]
        lines += [f"{SYNC_CODE[x.kind]},{x.pey_id},{x.tx_id},{x.cents},{x.paid_at}"
                  for x in mine[:SYNC_ITEMS]]
        return self._fit(lines)

    def _register(self, device, request: p.Request) -> str:
        holder = request.holder.strip()
        account, state = self.pey.register_account(
            f"PagoGotchi {device['id']:08X}", holder, request.clabe,
            request.business, request.tax_id)
        digits = request.clabe[-4:]
        self.base.run(
            "UPDATE equipos SET cuenta=?, cuenta_estado=?, cuenta_digitos=?,"
            " cuenta_motivo='', cuenta_revisar=? WHERE id=?",
            account, state, digits, self.clock() + ACCOUNT_EVERY, device["id"])
        return f"{state}\n{digits}\n"

    def _account(self, device_id: int) -> str:
        device = self.base.one("SELECT * FROM equipos WHERE id=?", device_id)
        if device["cuenta"]:
            self._refresh_account(device, notify=False)
            device = self.base.one("SELECT * FROM equipos WHERE id=?", device_id)
        return (f"{device['cuenta_estado']}\n{device['cuenta_digitos']}\n"
                f"{device['cuenta_motivo'][:120]}")

    def _refresh_account(self, device, notify: bool) -> None:
        state, reason = self.pey.account_status(device["cuenta"])
        self.base.run(
            "UPDATE equipos SET cuenta_estado=?, cuenta_motivo=?, cuenta_revisar=?"
            " WHERE id=? AND cuenta=?",
            state, reason.replace("\n", " "), self.clock() + ACCOUNT_EVERY,
            device["id"], device["cuenta"])
        if notify and state != device["cuenta_estado"]:
            self._notice(device["id"], p.pack_account_notice(state))

    # ----------------------------------------------------------- Pagos

    def _record(self, device_id: int, pey_id: str, payment: Payment,
                delay: float = 0, notify: bool = True) -> bool:
        """Registra un pago una sola vez y prepara el aviso al equipo."""
        with self.base.lock:
            new = self.base.run(
                "INSERT OR IGNORE INTO pagos VALUES (?,?,?,?,?)",
                payment.tx_id, pey_id, device_id, payment.cents, payment.paid_at,
            ).rowcount == 1
            if new and notify:
                try:
                    body = p.pack_payment_notice(pey_id, payment.tx_id,
                                                 payment.cents, payment.paid_at)
                except p.ProtocolError:
                    log.warning("pago con identificador demasiado largo")
                else:
                    self._notice(device_id, body, delay)
            return new

    def _notice(self, device_id: int, body: bytes, delay: float = 0) -> None:
        now = self.clock()
        self.base.run(
            "INSERT INTO avisos (equipo, cuerpo, creado, siguiente) VALUES (?,?,?,?)",
            device_id, body, now, now + delay)
        if not delay:
            self._send_notices(device_id)

    def _send_notices(self, device_id: int | None = None,
                      listening: bool = False) -> None:
        now = self.clock()
        with self.base.lock:
            rows = self.base.all(
                "SELECT * FROM avisos WHERE confirmado=0 AND creado>?"
                " AND (? IS NULL OR equipo=?) ORDER BY id",
                now - NOTICE_LIFE, device_id, device_id)
            sent = set()
            for row in rows:
                due = row["siguiente"] <= now
                if listening and row["intentos"]:
                    due = due or now - row["enviado"] >= NOTICE_MIN_GAP
                # Uno por equipo a la vez: la radio es compartida.
                if not due or row["equipo"] in sent:
                    continue
                sent.add(row["equipo"])
                delay = NOTICE_DELAYS[min(row["intentos"], len(NOTICE_DELAYS) - 1)]
                self.base.run(
                    "UPDATE avisos SET intentos=intentos+1, enviado=?, siguiente=?"
                    " WHERE id=?", now, now + delay, row["id"])
                self.send(row["equipo"], p.Msg.NOTICE, row["id"], row["cuerpo"])

    def webhook(self, payload) -> int:
        """Un aviso de Pey solo adelanta la consulta: nunca se cree sin verificar."""
        found: set[str] = set()
        pending = [payload]
        while pending and len(found) < 200:
            item = pending.pop()
            if isinstance(item, dict):
                pending.extend(item.values())
            elif isinstance(item, list):
                pending.extend(item)
            elif isinstance(item, str) and len(item) <= 64:
                found.add(item)
        now = self.clock()
        matches = 0
        for value in found:
            matches += self.base.run(
                "UPDATE cobros SET revisar=? WHERE pey_id=? AND vigilar_hasta>?",
                now, value, now).rowcount
            matches += self.base.run(
                "UPDATE equipos SET cuenta_revisar=0 WHERE cuenta=?", value).rowcount
        return matches

    def tick(self) -> None:
        """Llamar cada segundo: a lo mas una consulta a Pey y los avisos."""
        now = self.clock()
        self._send_notices()
        self.base.run("DELETE FROM solicitudes WHERE creada<?", now - REQUEST_KEEP)
        if now < self._pause_until:
            return
        charge = self.base.one(
            "SELECT * FROM cobros WHERE revisar<=? AND vigilar_hasta>=?"
            " ORDER BY revisar LIMIT 1", now, now)
        try:
            if charge:
                self._watch(charge, now)
                return
            device = self.base.one(
                "SELECT * FROM equipos WHERE cuenta IS NOT NULL AND activo=1 AND"
                " cuenta_estado IN ('PENDING','PROCESSING') AND cuenta_revisar<=?"
                " LIMIT 1", now)
            if device:
                self.base.run("UPDATE equipos SET cuenta_revisar=? WHERE id=?",
                              now + ACCOUNT_EVERY, device["id"])
                self._refresh_account(device, notify=True)
        except PeyError as error:
            log.warning("consulta fallida: %s %s", error.fail.name, error.status or "")
            if error.status == 429:
                self._pause_until = now + THROTTLED_PAUSE

    def _watch(self, charge, now: float) -> None:
        age = now - charge["creado"]
        if charge["tipo"] == LINK:
            every = 6 if age < 600 else 60
        else:
            every = 6 if age < 120 else 20
        self.base.run("UPDATE cobros SET revisar=? WHERE pey_id=?",
                      now + every, charge["pey_id"])
        _, payments = self.pey.status(charge["tipo"], charge["pey_id"])
        for payment in payments:
            self._record(charge["equipo"], charge["pey_id"], payment)
        # Un QR admite varios pagos; los demas terminan con el primero.
        if payments and charge["tipo"] != QR:
            self.base.run("UPDATE cobros SET vigilar_hasta=0 WHERE pey_id=?",
                          charge["pey_id"])
