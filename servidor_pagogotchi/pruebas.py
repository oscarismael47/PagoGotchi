"""Pruebas del protocolo y del servidor. No usan Pey real ni placas.

    py pruebas.py
"""

from __future__ import annotations

import json
import logging
import os
import struct
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from unittest import mock

import protocolo as p
import simulador
from base import Base
from pey import LINK, PHONE, QR, PeyError, PeyReal, PeySimulado
from servicio import Service, valid_clabe
from servidor import load_env, make_server, token_names

CLABE = "646180000000000009"  # inventada, con digito verificador correcto
VECTOR_KEY = bytes(range(16))
# Trama de referencia para comprobar el firmware (ver PROTOCOLO.md).
VECTOR = bytes.fromhex(
    "540303004433221101000000f221e8412f546e789f06eb7436"
)


class Clock:
    def __init__(self) -> None:
        self.now = 1_800_000_000.0

    def __call__(self) -> float:
        return self.now


class Inline:
    """Ejecuta al momento, o guarda la tarea para correrla despues."""

    def __init__(self) -> None:
        self.hold = False
        self.tasks = []

    def submit(self, task, *args) -> None:
        if self.hold:
            self.tasks.append((task, args))
        else:
            task(*args)


class ProtocolTests(unittest.TestCase):
    def frame(self, **changes) -> bytes:
        values = {"direction": p.UP, "device_id": 7, "counter": 1,
                  "payload": p.message(p.Msg.PING, 5)} | changes
        return p.seal(VECTOR_KEY, **values)

    def test_vector(self) -> None:
        frame = p.seal(VECTOR_KEY, p.UP, 0x11223344, 1,
                       p.message(p.Msg.PING, 0x01020304))
        self.assertEqual(frame, VECTOR)

    def test_round_trip_and_hidden_content(self) -> None:
        request = p.Request(p.Op.CREATE_PUSH, cents=150, phone="5512345678")
        frame = self.frame(payload=p.message(p.Msg.REQUEST, 9, p.pack_request(request)))
        self.assertNotIn(b"5512345678", frame)
        kind, ref, body = p.parse_message(p.open_frame(VECTOR_KEY, frame))
        self.assertEqual((kind, ref, p.unpack_request(body)),
                         (p.Msg.REQUEST, 9, request))

    def test_router_may_change_ttl_but_nothing_else(self) -> None:
        frame = bytearray(self.frame())
        frame[2] -= 1
        p.open_frame(VECTOR_KEY, bytes(frame))
        for index in (3, 4, 8, 12, len(frame) - 1):
            altered = bytearray(frame)
            altered[index] ^= 1
            with self.assertRaises(p.ProtocolError, msg=f"byte {index}"):
                p.open_frame(VECTOR_KEY, bytes(altered))

    def test_repeater_hop_keeps_the_frame_valid(self) -> None:
        # Lo que hace el repetidor (arduino_code/pagogotchi_repetidor): restar un
        # salto. Esta trama es la que produce su prueba reenvio con VECTOR.
        hopped = bytes.fromhex(
            "540302004433221101000000f221e8412f546e789f06eb7436")
        self.assertEqual(hopped[:2] + bytes([3]) + hopped[3:], VECTOR)
        kind, ref, _ = p.parse_message(p.open_frame(VECTOR_KEY, hopped))
        self.assertEqual((kind, ref), (p.Msg.PING, 0x01020304))
        # Los equipos y el servidor inician con 3 saltos, el maximo del repetidor.
        down = p.seal(VECTOR_KEY, p.DOWN, 0x11223344, 1, p.message(p.Msg.PONG, 1))
        self.assertEqual((VECTOR[2], down[2]), (3, 3))

    def test_wrong_key(self) -> None:
        with self.assertRaises(p.ProtocolError):
            p.open_frame(bytes(16), self.frame())

    def test_replay_window(self) -> None:
        window = p.ReplayWindow()
        self.assertEqual(
            [window.accept(n) for n in (10, 10, 9, 9, 200, 150, 100, 200)],
            [True, False, True, False, True, True, False, False])

    def test_largest_request_fits(self) -> None:
        request = p.Request(p.Op.REGISTER_ACCOUNT, clabe=CLABE, holder="x" * 60,
                            tax_id="x" * 13)
        self.assertLessEqual(len(p.message(1, 1, p.pack_request(request))),
                             p.MAX_PAYLOAD)

    def test_garbage_is_rejected(self) -> None:
        for body in (b"", b"\x63", b"\x01\x00", p.pack_request(
                p.Request(p.Op.SYNC)) + b"x"):
            with self.assertRaises(p.ProtocolError):
                p.unpack_request(body)

    def test_clabe(self) -> None:
        self.assertTrue(valid_clabe(CLABE))
        self.assertFalse(valid_clabe(CLABE[:-1] + "8"))


class ServiceTests(unittest.TestCase):
    def setUp(self) -> None:
        logging.disable(logging.CRITICAL)
        self.folder = tempfile.TemporaryDirectory()
        self.path = Path(self.folder.name) / "prueba.sqlite3"
        self.base = Base(self.path)
        self.clock = Clock()
        self.pey = PeySimulado(pays_after=8, activates_after=5, clock=self.clock)
        self.tasks = Inline()
        self.service = Service(self.base, self.pey, self.clock, self.tasks)
        self.gateway, _ = self.base.add_gateway("uno")
        self.device = self.new_device("principal", principal=True)

    def tearDown(self) -> None:
        self.base.close()
        self.folder.cleanup()
        logging.disable(logging.NOTSET)

    def new_device(self, name: str, principal: bool = False) -> simulador.Device:
        device_id, key = self.base.add_device(name, principal)
        return simulador.Device(None, device_id, key)

    def send(self, device, kind, ref=1, body=b"", gateway=None) -> list:
        self.service.receive(gateway or self.gateway, device.frame(kind, ref, body))
        return self.replies(device, gateway)

    def replies(self, device, gateway=None) -> list:
        result = []
        for frame in self.service.take(gateway or self.gateway):
            if p.peek(frame).device_id == device.device_id:
                result.append(p.parse_message(p.open_frame(device.key, frame)))
        return result

    def ask(self, device, request: p.Request, ref: int) -> list:
        return self.send(device, p.Msg.REQUEST, ref, p.pack_request(request))

    def failure(self, replies) -> p.Fail:
        kind, _, body = replies[-1]
        self.assertEqual(kind, p.Msg.FAIL)
        return p.Fail(struct.unpack("<BH", body)[0])

    def text(self, device, request: p.Request, ref: int) -> str:
        replies = self.ask(device, request, ref)
        parts = [body for kind, _, body in replies if kind == p.Msg.PART]
        self.assertTrue(parts, replies)
        blob = parts[0][2:]
        for number in range(1, parts[0][1]):
            blob += self.send(device, p.Msg.GET_PART, ref, bytes([number]))[0][2][2:]
        return blob[4:].decode()

    def qr(self, device=None, ref=100, cents=2500) -> str:
        request = p.Request(p.Op.CREATE_QR, cents=cents, expiry=600)
        return self.text(device or self.device, request, ref).split("\n")[0]

    def advance(self, seconds: float) -> list:
        notices = []
        for _ in range(int(seconds)):
            self.clock.now += 1
            self.service.tick()
            notices += [r for r in self.replies(self.device) if r[0] == p.Msg.NOTICE]
        return notices

    def test_ping(self) -> None:
        kind, ref, body = self.send(self.device, p.Msg.PING, 42)[0]
        self.assertEqual((kind, ref), (p.Msg.PONG, 42))
        self.assertEqual(struct.unpack("<IB", body),
                         (int(self.clock.now), p.READY | p.SIMULATED))

    def test_test_requests_skip_pey_and_records(self) -> None:
        other = self.new_device("sin cuenta")
        for ref, op in enumerate(p.Op, start=1):
            cents = 0 if op == p.Op.REGISTER_ACCOUNT else 12345
            request = p.Request(op, cents=cents, test=True)
            self.assertEqual(p.unpack_request(p.pack_request(request)), request)
            if op != p.Op.REGISTER_ACCOUNT:
                self.assertTrue(self.text(other, request, ref))
        self.assertEqual(self.pey.calls, [])
        self.assertEqual(self.base.all("SELECT * FROM cobros"), [])
        sync = self.text(other, p.Request(p.Op.SYNC, test=True), 50)
        self.assertEqual(len(sync.splitlines()), 17)

    def test_test_notice(self) -> None:
        self.ask(self.device, p.Request(p.Op.ACCOUNT_STATUS, test=True), 1)
        notices = self.advance(4)
        self.assertEqual(p.unpack_notice(notices[0][2])["pey_id"], "TESTAVISO")

    def test_creation_in_parts(self) -> None:
        answer = self.text(self.device, p.Request(
            p.Op.CREATE_QR, cents=2500, expiry=600), 100)
        self.assertEqual(len(answer.split("\n")[1]), 520)

    def test_retry_does_not_create_twice(self) -> None:
        first = self.qr(ref=100)
        self.clock.now += 10
        self.assertEqual(self.qr(ref=100), first)
        self.assertEqual(self.pey.calls.count("crear QR"), 1)

    def test_same_frame_through_two_gateways(self) -> None:
        other, _ = self.base.add_gateway("dos")
        frame = self.device.frame(
            p.Msg.REQUEST, 5, p.pack_request(p.Request(p.Op.CREATE_QR, cents=1)))
        self.assertTrue(self.service.receive(self.gateway, frame, -100))
        self.assertFalse(self.service.receive(other, frame, -50))
        self.assertEqual(self.pey.calls.count("crear QR"), 1)
        # Lo siguiente sale por el que mejor lo oyo.
        self.service.take(self.gateway)
        self.service.send(self.device.device_id, p.Msg.WORKING, 5)
        self.assertEqual(len(self.service.take(other)), 1)

    def test_replay_survives_restart(self) -> None:
        frame = self.device.frame(p.Msg.PING, 1)
        self.assertTrue(self.service.receive(self.gateway, frame))
        restarted = Service(self.base, self.pey, self.clock, self.tasks)
        self.assertFalse(restarted.receive(self.gateway, frame))

    def test_disabled_device_is_ignored(self) -> None:
        self.base.set_active(self.device.device_id, False)
        self.assertEqual(self.send(self.device, p.Msg.PING), [])

    def test_restart_never_repeats_a_creation(self) -> None:
        self.tasks.hold = True
        request = p.Request(p.Op.CREATE_QR, cents=2500)
        self.assertEqual(self.ask(self.device, request, 7)[0][0], p.Msg.WORKING)
        self.service = Service(self.base, self.pey, self.clock, self.tasks)
        self.assertEqual(self.failure(self.ask(self.device, request, 7)),
                         p.Fail.UNKNOWN_RESULT)
        self.assertNotIn("crear QR", self.pey.calls)

    def test_rate_limit_is_not_remembered(self) -> None:
        self.qr(ref=1)
        request = p.Request(p.Op.CREATE_QR, cents=100)
        self.assertEqual(self.failure(self.ask(self.device, request, 2)), p.Fail.BUSY)
        self.clock.now += 4
        self.assertTrue(self.text(self.device, request, 2))

    def test_rules(self) -> None:
        other = self.new_device("sin cuenta")
        self.assertEqual(self.failure(self.ask(
            other, p.Request(p.Op.CREATE_QR, cents=100), 1)), p.Fail.NO_ACCOUNT)
        self.assertEqual(self.failure(self.ask(
            self.device, p.Request(p.Op.CREATE_PUSH, cents=100, phone="12"), 2)),
            p.Fail.BAD_REQUEST)
        pey_id = self.qr(ref=3)
        self.assertEqual(self.failure(self.ask(
            other, p.Request(p.Op.QR_STATUS, pey_id=pey_id), 4)), p.Fail.BAD_REQUEST)

    def test_account_registration(self) -> None:
        seller = self.new_device("vendedor")
        register = p.Request(p.Op.REGISTER_ACCOUNT, clabe=CLABE, holder="Ficticio")
        self.assertTrue(self.text(seller, register, 1).startswith("PENDING\n0009"))
        self.clock.now += 6
        self.assertTrue(self.text(
            seller, p.Request(p.Op.ACCOUNT_STATUS), 2).startswith("ACTIVE\n0009"))
        self.clock.now += 2
        self.assertEqual(self.failure(self.ask(seller, register, 3)),
                         p.Fail.ACCOUNT_LOCKED)
        self.assertEqual(self.failure(self.ask(
            seller, p.Request(p.Op.CREATE_LINK, cents=100), 4)), p.Fail.NO_ACCOUNT)
        self.assertNotIn(CLABE.encode(), self.path.read_bytes())

    def test_account_activation_is_announced(self) -> None:
        register = p.Request(p.Op.REGISTER_ACCOUNT, clabe=CLABE, holder="Ficticio")
        self.device = self.new_device("vendedor")
        self.text(self.device, register, 1)
        notices = self.advance(601)
        self.assertEqual(p.unpack_notice(notices[0][2])["status"], "ACTIVE")

    def test_payment_notice_until_acknowledged(self) -> None:
        pey_id = self.qr()
        notices = self.advance(60)
        self.assertGreater(len(notices), 1)  # se repite sin confirmacion
        _, notice_id, body = notices[0]
        self.assertEqual(p.unpack_notice(body)["pey_id"], pey_id)
        self.send(self.device, p.Msg.NOTICE_ACK, notice_id)
        self.assertEqual(self.advance(700), [])
        self.assertEqual(len(self.base.all("SELECT * FROM pagos")), 1)

    def test_pending_notice_is_sent_when_device_returns(self) -> None:
        self.qr()
        self.advance(700)
        self.clock.now += 6
        kinds = [r[0] for r in self.send(self.device, p.Msg.PING)]
        self.assertEqual(kinds, [p.Msg.PONG, p.Msg.NOTICE])

    def test_watching_stops_after_expiry(self) -> None:
        self.pey.pays_after = 10_000
        self.qr()
        self.advance(700)
        calls = len(self.pey.calls)
        self.advance(60)
        self.assertEqual(len(self.pey.calls), calls)

    def test_webhook_is_only_a_hint(self) -> None:
        self.pey.pays_after = 10_000
        pey_id = self.qr()
        fake = {"type": "payment", "data": {"payableId": pey_id, "status": "PAID"}}
        self.assertEqual(self.service.webhook(fake), 1)
        self.assertEqual(self.advance(2), [])
        self.assertEqual(self.base.all("SELECT * FROM pagos"), [])
        self.pey.pays_after = 0
        self.service.webhook(fake)
        self.assertEqual(len(self.advance(1)), 1)

    def test_sync_hides_other_devices(self) -> None:
        mine = self.qr()
        other = self.new_device("otro", principal=True)
        theirs = self.qr(other, ref=200)
        self.clock.now += 10
        answer = self.text(self.device, p.Request(p.Op.SYNC), 300)
        self.assertIn(mine, answer)
        self.assertNotIn(theirs, answer)
        self.assertEqual(answer.splitlines()[0], "1,2500")

    def test_throttling_pauses_queries(self) -> None:
        self.qr()

        def throttled(*_):
            self.pey.calls.append("429")
            raise PeyError(p.Fail.HTTP, 429)

        self.pey.status = throttled
        self.advance(25)
        self.assertEqual(self.pey.calls.count("429"), 1)


class FakePey(BaseHTTPRequestHandler):
    """Contesta con las formas de la especificacion de Pey; no es Pey."""

    seen: list = []
    PAID = {"id": "TX1", "status": "PAID", "amount": 10.5, "datePaid": 1800000000}
    ANSWERS = {
        "/codi/qr": (201, {"id": "QR1", "qrString": "contenido", "qrImage": None}),
        "/codi/pn": (200, {"transactionId": "TX2", "codiId": "001"}),
        "/payment-link/create": (200, {"id": "PL1", "url": "https://x.invalid"}),
        "/transaction/codi/qr/QR1": (200, {"items": [PAID], "nextToken": None}),
        "/transaction/TX2": (200, PAID | {"id": "TX2"}),
        "/payment-link/PL1": (200, {"status": "PAID", "transactions": [
            {"transactionId": "TX3", "amount": 3, "datePaid": 1800000000}]}),
        "/transaction/api-key": (200, {"items": [
            PAID | {"payableType": "API_CODI_PN", "payableId": "TX2"}]}),
        "/bank-account": (200, {"id": "ACC1", "codiStatus": "PENDING"}),
        "/bank-account/ACC1": (200, {"codiStatus": "ACTIVE"}),
        "/transaction/LIMITE": (429, {"error": {}}),
    }

    def log_message(self, *args) -> None:
        pass

    def do_GET(self) -> None:
        length = int(self.headers.get("Content-Length", 0))
        body = json.loads(self.rfile.read(length)) if length else None
        FakePey.seen.append((self.command, self.path, dict(self.headers), body))
        status, answer = self.ANSWERS.get(self.path, (404, {}))
        data = json.dumps(answer).encode()
        self.send_response(status)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_POST = do_GET


class RealAdapterTests(unittest.TestCase):
    def setUp(self) -> None:
        FakePey.seen = []
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), FakePey)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.pey = PeyReal("clave-ficticia")
        self.pey.BASE = f"http://127.0.0.1:{self.server.server_port}"

    def tearDown(self) -> None:
        self.server.shutdown()
        self.server.server_close()

    def test_creations_send_what_pey_expects(self) -> None:
        self.assertEqual(self.pey.create_qr(100, 600, "Cobro", 7, None),
                         ("QR1", "contenido"))
        method, path, headers, body = FakePey.seen[-1]
        self.assertEqual((method, path), ("POST", "/codi/qr"))
        self.assertEqual(headers["Authorization"], "Bearer clave-ficticia")
        self.assertEqual(body, {
            "amount": 1.0, "expiration": 600, "numRef": "7", "concept": "Cobro",
            "metadata": {"origen": "PagoGotchi"}})
        self.assertEqual(self.pey.create_push(100, "5500000000", 10, "", 1, "ACC1"),
                         ("TX2", "001"))
        body = FakePey.seen[-1][3]
        self.assertEqual((body["expiration"], body["bankAccountId"]), (360, "ACC1"))
        self.assertEqual(self.pey.create_link(100, "", 1)[0], "PL1")
        self.assertIn("successUrl", FakePey.seen[-1][3])

    def test_queries(self) -> None:
        state, payments = self.pey.status(QR, "QR1")
        self.assertEqual((state, payments[0].cents, payments[0].tx_id),
                         ("PAID", 1050, "TX1"))
        self.assertEqual(self.pey.status(PHONE, "TX2")[1][0].tx_id, "TX2")
        self.assertEqual(self.pey.status(LINK, "PL1")[1][0].cents, 300)
        self.assertEqual(self.pey.movements(None)[0].kind, PHONE)
        self.assertEqual(self.pey.register_account(
            "a", "b", CLABE, False, ""), ("ACC1", "PENDING"))
        self.assertEqual(self.pey.account_status("ACC1"), ("ACTIVE", ""))

    def test_errors(self) -> None:
        with self.assertRaises(PeyError) as caught:
            self.pey.status(PHONE, "LIMITE")
        self.assertEqual((caught.exception.fail, caught.exception.status),
                         (p.Fail.HTTP, 429))
        with self.assertRaises(PeyError):
            self.pey.status(PHONE, "../otra")
        self.pey.BASE = "http://127.0.0.1:9"  # nadie escucha
        with self.assertRaises(PeyError) as caught:
            self.pey.create_qr(100, 600, "", 1, None)
        self.assertEqual(caught.exception.fail, p.Fail.UNKNOWN_RESULT)


class EnvTests(unittest.TestCase):
    def test_env_files(self) -> None:
        with tempfile.TemporaryDirectory() as folder, mock.patch.dict(os.environ):
            first = Path(folder) / "uno.env"
            second = Path(folder) / "dos.env"
            # Con BOM, como lo guardan algunos editores de Windows.
            first.write_text("PEY-API-KEY-PRUEBA=primero\nPEY_TEST_URL=a$b\n",
                             encoding="utf-8-sig")
            second.write_text('PEY-API-KEY-PRUEBA="segundo"\n'
                              "PEY-API-KEY-OTRA=otro\nPEY_TEST_SET=archivo\n",
                              encoding="utf-8")
            os.environ["PEY_TEST_SET"] = "entorno"
            files = (first, second, Path(folder) / "no-existe.env")
            load_env(files)
            self.assertEqual(
                [os.environ[n] for n in ("PEY-API-KEY-PRUEBA", "PEY_TEST_URL",
                                         "PEY-API-KEY-OTRA", "PEY_TEST_SET")],
                ["primero", "a$b", "otro", "entorno"])
            self.assertEqual(token_names(files),
                             ["PEY-API-KEY-OTRA", "PEY-API-KEY-PRUEBA"])


class HttpTests(unittest.TestCase):
    def setUp(self) -> None:
        self.base = Base(":memory:")
        service = Service(self.base, PeySimulado(), executor=Inline())
        self.server = make_server(service, port=0)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_port}"

    def tearDown(self) -> None:
        self.server.shutdown()
        self.server.server_close()
        self.base.close()

    def status(self, path: str, body=None, token: str = "") -> int:
        request = urllib.request.Request(
            self.url + path, None if body is None else body,
            {"Authorization": f"Bearer {token}"})
        try:
            with urllib.request.urlopen(request, timeout=5) as response:
                return response.status
        except urllib.error.HTTPError as error:
            error.close()
            return error.code

    def test_access(self) -> None:
        _, token = self.base.add_gateway("uno")
        self.assertEqual(self.status("/gw/bajada"), 401)
        self.assertEqual(self.status("/gw/bajada", token="otro"), 401)
        self.assertEqual(self.status("/gw/bajada", token=token), 200)
        self.assertEqual(self.status("/gw/subida", b"{", token), 400)
        self.assertEqual(self.status("/gw/subida", b'{"tramas":[1]}', token), 400)
        body = json.dumps({}).encode()
        self.assertEqual(self.status("/pey/aviso/adivinado", body), 404)
        self.assertEqual(
            self.status(f"/pey/aviso/{self.base.webhook_secret()}", body), 200)

    def test_device_end_to_end(self) -> None:
        _, token = self.base.add_gateway("uno")
        device_id, key = self.base.add_device("uno", principal=True)
        device = simulador.Device(simulador.Gateway(self.url, token), device_id, key)
        self.assertTrue(device.ping()[1])
        answer = device.request(p.Request(p.Op.CREATE_QR, cents=500))
        self.assertEqual(len(answer.split("\n")[1]), 520)


if __name__ == "__main__":
    unittest.main()
