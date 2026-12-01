"""Acceso a Pey: una version simulada y otra real con la misma interfaz.

La real solo se usa si se pide al arrancar el servidor (`--pey real`) y lee el
token de la variable de entorno PEY_API_KEY.
"""

from __future__ import annotations

import json
import re
import threading
import time
import urllib.error
import urllib.request
from dataclasses import dataclass

from protocolo import Fail

QR, PHONE, LINK = "QR", "TEL", "ENLACE"
MIN_PUSH_SECONDS = 360
ID_PATTERN = re.compile(r"[A-Za-z0-9_-]{1,47}")


class PeyError(Exception):
    def __init__(self, fail: Fail, status: int = 0) -> None:
        super().__init__(f"{fail.name} {status}")
        self.fail = fail
        self.status = status


@dataclass(frozen=True)
class Payment:
    tx_id: str
    cents: int
    paid_at: int
    pey_id: str = ""  # cobro al que pertenece
    kind: str = QR


class PeySimulado:
    """Cobros ficticios que se pagan solos; no usa la red."""

    name = "simulado"

    def __init__(self, pays_after: float = 8.0, activates_after: float = 5.0,
                 clock=time.time) -> None:
        self.pays_after = pays_after
        self.activates_after = activates_after
        self.clock = clock
        self.calls: list[str] = []
        self._charges: dict[str, dict] = {}
        self._accounts: dict[str, float] = {}
        self._number = 0
        self._lock = threading.Lock()

    def _new_id(self, prefix: str) -> str:
        self._number += 1
        return f"SIM{prefix}{int(self.clock())}{self._number:04d}"

    def _create(self, kind: str, cents: int, account: str | None) -> str:
        with self._lock:
            self.calls.append(f"crear {kind}")
            pey_id = self._new_id(kind[0])
            self._charges[pey_id] = {
                "kind": kind, "cents": cents, "account": account,
                "created": self.clock(),
            }
            return pey_id

    def create_qr(self, cents, expiry, label, num_ref, account):
        pey_id = self._create(QR, cents, account)
        content = f"PagoGotchi SIMULADO - NO ES UN COBRO REAL - {pey_id} "
        return pey_id, content.ljust(520, "X")

    def create_push(self, cents, phone, expiry, label, num_ref, account):
        return self._create(PHONE, cents, account), "00000000000000000001"

    def create_link(self, cents, label, num_ref):
        pey_id = self._create(LINK, cents, None)
        return pey_id, f"https://example.invalid/{pey_id}"

    def _payment(self, pey_id: str) -> Payment | None:
        charge = self._charges.get(pey_id)
        if not charge or self.clock() - charge["created"] < self.pays_after:
            return None
        # En un cobro por telefono, el pago usa el mismo id que el cobro.
        tx_id = pey_id if charge["kind"] == PHONE else "TX" + pey_id[3:]
        return Payment(
            tx_id, charge["cents"] or 5000,
            int(charge["created"] + self.pays_after), pey_id, charge["kind"],
        )

    def status(self, kind: str, pey_id: str) -> tuple[str, list[Payment]]:
        with self._lock:
            self.calls.append(f"consultar {kind}")
            payment = self._payment(pey_id)
        return ("PAID", [payment]) if payment else ("PENDING", [])

    def movements(self, account: str | None) -> list[Payment]:
        with self._lock:
            self.calls.append("movimientos")
            found = [
                self._payment(pey_id)
                for pey_id, charge in self._charges.items()
                if account is None or charge["account"] == account
            ]
        return sorted(filter(None, found), key=lambda p: -p.paid_at)

    def register_account(self, alias, holder, clabe, business, tax_id):
        with self._lock:
            self.calls.append("registrar cuenta")
            account = self._new_id("A")
            self._accounts[account] = self.clock()
        return account, "PENDING"

    def account_status(self, account: str) -> tuple[str, str]:
        with self._lock:
            self.calls.append("consultar cuenta")
            # Tras reiniciar, una cuenta simulada se da por registrada.
            created = self._accounts.get(account, 0)
        ready = self.clock() - created >= self.activates_after
        return ("ACTIVE" if ready else "PENDING"), ""


class PeyReal:
    """Llamadas a https://api.pey.mx. Cada cobro creado es real."""

    name = "real"
    BASE = "https://api.pey.mx"

    def __init__(self, api_key: str, success_url: str = "https://pey.mx",
                 back_url: str = "https://pey.mx") -> None:
        if not api_key:
            raise ValueError("falta PEY_API_KEY")
        self._api_key = api_key
        self.success_url = success_url
        self.back_url = back_url

    def _call(self, path: str, body: dict | None = None):
        headers = {"Accept": "application/json",
                   "User-Agent": "PagoGotchi/3",
                   "Authorization": f"Bearer {self._api_key}"}
        data = None
        if body is not None:
            headers["Content-Type"] = "application/json"
            data = json.dumps(body).encode()
        request = urllib.request.Request(self.BASE + path, data, headers)
        try:
            with urllib.request.urlopen(request, timeout=20) as response:
                return json.load(response)
        except urllib.error.HTTPError as error:
            error.close()
            raise PeyError(Fail.HTTP, error.code) from None
        except json.JSONDecodeError:
            raise PeyError(Fail.BAD_RESPONSE) from None
        except OSError:
            # Al crear, puede que Pey haya recibido la solicitud.
            fail = Fail.UNKNOWN_RESULT if body is not None else Fail.CONNECTION
            raise PeyError(fail) from None

    @staticmethod
    def _pick(data, *fields) -> list[str]:
        values = [data.get(f) if isinstance(data, dict) else None for f in fields]
        if not all(isinstance(v, str) and v for v in values):
            raise PeyError(Fail.BAD_RESPONSE)
        return values

    @staticmethod
    def _path_id(value: str) -> str:
        if not ID_PATTERN.fullmatch(value):
            raise PeyError(Fail.BAD_REQUEST)
        return value

    @staticmethod
    def _common(body: dict, label: str, num_ref: int, account: str | None) -> dict:
        body["numRef"] = str(num_ref % 10_000_000)
        body["metadata"] = {"origen": "PagoGotchi"}
        if label:
            body["concept"] = label
        if account:
            body["bankAccountId"] = account
        return body

    def create_qr(self, cents, expiry, label, num_ref, account):
        body = {"amount": cents / 100, "expiration": expiry}
        data = self._call("/codi/qr", self._common(body, label, num_ref, account))
        return tuple(self._pick(data, "id", "qrString"))

    def create_push(self, cents, phone, expiry, label, num_ref, account):
        body = {"amount": cents / 100, "phoneNumber": phone,
                "expiration": max(expiry, MIN_PUSH_SECONDS)}
        data = self._call("/codi/pn", self._common(body, label, num_ref, account))
        return tuple(self._pick(data, "transactionId", "codiId"))

    def create_link(self, cents, label, num_ref):
        body = {"amount": cents / 100, "successUrl": self.success_url,
                "backUrl": self.back_url, "clientReferenceId": str(num_ref),
                "metadata": {"origen": "PagoGotchi"}}
        if label:
            body["metadata"]["concepto"] = label
        data = self._call("/payment-link/create", body)
        return tuple(self._pick(data, "id", "url"))

    @staticmethod
    def _parse(item: dict, id_field: str = "id", pey_id: str = "",
               kind: str = QR) -> Payment:
        try:
            return Payment(str(item[id_field]), round(item["amount"] * 100),
                           int(item.get("datePaid") or 0), pey_id, kind)
        except (KeyError, TypeError, ValueError):
            raise PeyError(Fail.BAD_RESPONSE) from None

    def status(self, kind: str, pey_id: str) -> tuple[str, list[Payment]]:
        safe = self._path_id(pey_id)
        path = {QR: f"/transaction/codi/qr/{safe}", PHONE: f"/transaction/{safe}",
                LINK: f"/payment-link/{safe}"}[kind]
        data = self._call(path)
        if not isinstance(data, dict):
            raise PeyError(Fail.BAD_RESPONSE)
        if kind == QR:
            items = data.get("items")
            if not isinstance(items, list):
                raise PeyError(Fail.BAD_RESPONSE)
            paid = [self._parse(i, pey_id=pey_id) for i in items
                    if i.get("status") == "PAID"]
            return ("PAID" if paid else "PENDING"), paid
        state = data.get("status")
        if not state:
            raise PeyError(Fail.BAD_RESPONSE)
        if state != "PAID":
            return ("PROCESSING" if state == "PROCESSING" else "PENDING"), []
        if kind == PHONE:
            return "PAID", [self._parse({"id": pey_id, **data}, pey_id=pey_id,
                                        kind=kind)]
        return "PAID", [self._parse(i, "transactionId", pey_id, kind)
                        for i in data.get("transactions", [])]

    def movements(self, account: str | None) -> list[Payment]:
        path = ("/transaction/api-key" if account is None
                else f"/transaction/bank-account/{self._path_id(account)}")
        data = self._call(path)
        items = data.get("items") if isinstance(data, dict) else None
        if not isinstance(items, list):
            raise PeyError(Fail.BAD_RESPONSE)
        kinds = {"API_CODI_PN": PHONE, "PAYMENT_LINK": LINK}
        return [
            self._parse(i, pey_id=str(i.get("payableId") or ""),
                        kind=kinds.get(i.get("payableType"), QR))
            for i in items if i.get("status") == "PAID"
        ]

    def register_account(self, alias, holder, clabe, business, tax_id):
        body = {"alias": alias, "name": holder, "clabe": clabe,
                "entity": "BUSINESS" if business else "PERSON"}
        if tax_id:
            body["taxId"] = tax_id
        data = self._call("/bank-account", body)
        return tuple(self._pick(data, "id", "codiStatus"))

    def account_status(self, account: str) -> tuple[str, str]:
        data = self._call(f"/bank-account/{self._path_id(account)}")
        (state,) = self._pick(data, "codiStatus")
        return state, str(data.get("errorMessage") or "")
