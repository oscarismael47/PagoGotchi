"""PagoGotchi y gateway virtuales que hablan con el servidor por HTTP.

Sirve de referencia para el firmware y para probar sin placas:

    py simulador.py               # recorrido completo, todo en esta computadora
    py simulador.py --perdida 20  # perdiendo 2 de cada 10 tramas LoRa
"""

from __future__ import annotations

import argparse
import base64
import json
import random
import struct
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

import protocolo as p
from base import Base
from pey import PeySimulado
from servicio import Service
from servidor import make_server, run_ticks

REPLY_TIMEOUT = 2.5  # el firmware necesita mas: suma el tiempo en el aire
TRIES = 6
WORKING_LIMIT = 45


class RequestFailed(Exception):
    def __init__(self, fail: p.Fail, status: int = 0) -> None:
        super().__init__(f"{fail.name} {status or ''}".strip())
        self.fail = fail


class Gateway:
    """Pasa tramas entre la radio (simulada) y el servidor, sin leerlas."""

    def __init__(self, url: str, token: str, loss: float = 0) -> None:
        self.url = url
        self.token = token
        self.loss = loss  # probabilidad de perder una trama por radio
        self.air = 0.0  # segundos que habrian ocupado el canal

    def _heard(self, frame: bytes) -> bool:
        self.air += p.airtime(len(frame))
        return random.random() >= self.loss

    def _http(self, path: str, body: dict | None = None) -> list[bytes]:
        request = urllib.request.Request(
            self.url + path,
            None if body is None else json.dumps(body).encode(),
            {"Authorization": f"Bearer {self.token}",
             "Content-Type": "application/json"},
        )
        with urllib.request.urlopen(request, timeout=35) as response:
            frames = [base64.b64decode(f) for f in json.load(response)["tramas"]]
        return [f for f in frames if self._heard(f)]

    def send(self, frame: bytes) -> list[bytes]:
        if not self._heard(frame):
            return []
        data = base64.b64encode(frame).decode()
        return self._http("/gw/subida", {"tramas": [{"datos": data, "rssi": -60}]})

    def receive(self, wait: float) -> list[bytes]:
        return self._http(f"/gw/bajada?espera={wait:.2f}")


class Device:
    def __init__(self, gateway: Gateway, device_id: int, key: bytes) -> None:
        self.gateway = gateway
        self.device_id = device_id
        self.key = key
        # El firmware debe guardar el contador; aqui basta partir del reloj.
        self.counter = int(time.time())
        self.window = p.ReplayWindow()
        self.inbox: list[tuple[p.Msg, int, bytes]] = []
        self.notices: dict[int, dict] = {}

    def frame(self, kind: p.Msg, ref: int, body: bytes = b"") -> bytes:
        self.counter += 1
        return p.seal(self.key, p.UP, self.device_id, self.counter,
                      p.message(kind, ref, body))

    def accept(self, frames: list[bytes]) -> None:
        for frame in frames:
            try:
                header = p.peek(frame)
                if header.device_id != self.device_id or header.direction != p.DOWN:
                    continue
                kind, ref, body = p.parse_message(p.open_frame(self.key, frame))
            except p.ProtocolError:
                continue
            if not self.window.accept(header.counter):
                continue
            if kind == p.Msg.NOTICE:
                self.notices[ref] = p.unpack_notice(body)
                self.accept(self.gateway.send(self.frame(p.Msg.NOTICE_ACK, ref)))
            else:
                self.inbox.append((kind, ref, body))

    def _wait(self, ref: int, wanted: tuple, seconds: float):
        end = time.monotonic() + seconds
        while True:
            for item in list(self.inbox):
                if item[1] == ref and item[0] in wanted:
                    self.inbox.remove(item)
                    return item
            left = end - time.monotonic()
            if left <= 0:
                return None
            self.accept(self.gateway.receive(min(left, 0.5)))

    def _exchange(self, kind: p.Msg, ref: int, body: bytes, expected: p.Msg,
                  part: int | None = None) -> bytes:
        """Envia y espera la respuesta; cada reintento lleva un contador nuevo."""
        for _ in range(TRIES):
            self.accept(self.gateway.send(self.frame(kind, ref, body)))
            limit = REPLY_TIMEOUT
            while True:
                found = self._wait(ref, (expected, p.Msg.WORKING, p.Msg.FAIL), limit)
                if not found:
                    break
                answer, _, data = found
                if answer == p.Msg.FAIL:
                    fail, status = struct.unpack("<BH", data)
                    raise RequestFailed(p.Fail(fail), status)
                if answer == p.Msg.WORKING:
                    limit = min(REPLY_TIMEOUT * 2, WORKING_LIMIT)
                    continue
                if part is None or data[0] == part:
                    return data
        raise RequestFailed(p.Fail.CONNECTION)

    def ping(self) -> tuple[int, bool]:
        data = self._exchange(p.Msg.PING, random.getrandbits(32), b"", p.Msg.PONG)
        now, status = struct.unpack("<IB", data)
        return now, bool(status & p.READY)

    def request(self, request: p.Request, ref: int | None = None) -> str:
        ref = random.getrandbits(32) if ref is None else ref
        first = self._exchange(p.Msg.REQUEST, ref, p.pack_request(request),
                               p.Msg.PART, 0)
        total, blob = first[1], first[2:]
        for number in range(1, total):
            blob += self._exchange(p.Msg.GET_PART, ref, bytes([number]),
                                   p.Msg.PART, number)[2:]
        return blob[4:].decode()

    def wait_notice(self, match, seconds: float) -> dict | None:
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            for notice in self.notices.values():
                if match(notice):
                    return notice
            self.accept(self.gateway.receive(0.5))
        return None


def demo(loss: float) -> None:
    with tempfile.TemporaryDirectory() as folder:
        base = Base(Path(folder) / "demo.sqlite3")
        pey = PeySimulado(pays_after=4, activates_after=2)
        service = Service(base, pey)
        server = make_server(service, port=0)
        stop = threading.Event()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        threading.Thread(target=run_ticks, args=(service, stop), daemon=True).start()
        try:
            _, token = base.add_gateway("virtual")
            device_id, key = base.add_device("Puesto virtual")
            gateway = Gateway(f"http://127.0.0.1:{server.server_port}", token, loss)
            device = Device(gateway, device_id, key)
            tour(device)
            print(f"Tiempo en el aire (SF9, 125 kHz): {gateway.air:.1f} s")
        finally:
            stop.set()
            server.shutdown()
            server.server_close()
            base.close()


def tour(device: Device) -> None:
    def step(text: str) -> None:
        print(f"[{time.strftime('%H:%M:%S')}] {text}")

    _, ready = device.ping()
    step(f"Ping: servidor disponible; cuenta lista: {'si' if ready else 'no'}")
    try:
        device.request(p.Request(p.Op.CREATE_QR, cents=2500, expiry=600))
    except RequestFailed as error:
        step(f"Cobro sin cuenta: rechazado ({error.fail.name})")
    time.sleep(1.6)

    # CLABE inventada con digito verificador correcto.
    answer = device.request(p.Request(
        p.Op.REGISTER_ACCOUNT, clabe="646180000000000009", holder="Titular Ficticio"))
    step(f"Registro de cuenta: {answer.split()[0]}")
    time.sleep(2.2)
    answer = device.request(p.Request(p.Op.ACCOUNT_STATUS))
    step(f"Estado de la cuenta: {answer.split()[0]}")

    for op, extra in ((p.Op.CREATE_QR, {}),
                      (p.Op.CREATE_PUSH, {"phone": "5500000000"})):
        time.sleep(3.1)
        answer = device.request(p.Request(op, cents=2500, expiry=600, **extra))
        pey_id, content = answer.split("\n", 1)
        step(f"{op.name}: creado {pey_id} ({len(content)} caracteres)")
        notice = device.wait_notice(lambda n: n.get("pey_id") == pey_id, 20)
        if not notice:
            raise SystemExit("No llego el aviso de pago.")
        step(f"Aviso de pago recibido: ${notice['cents'] / 100:.2f}")

    time.sleep(1.6)
    answer = device.request(p.Request(p.Op.SYNC))
    count, cents = answer.splitlines()[0].split(",")
    step(f"Conciliar: {count} cobros hoy, ${int(cents) / 100:.2f}")


def main() -> None:
    parser = argparse.ArgumentParser(description="PagoGotchi virtual.")
    parser.add_argument("--perdida", type=float, default=0,
                        help="porcentaje de tramas LoRa perdidas")
    args = parser.parse_args()
    demo(min(max(args.perdida, 0), 60) / 100)


if __name__ == "__main__":
    main()
