from __future__ import annotations

import argparse
import os
import secrets
from dataclasses import dataclass
from decimal import Decimal, InvalidOperation
from pathlib import Path

import qrcode
import requests

PEY_API_URL = "https://api.pey.mx/codi/qr"
MAX_QR_MATRIX_SIZE = 121


class QrProviderError(RuntimeError):
    pass


@dataclass(frozen=True)
class QrCodeResult:
    qr_string: str
    matrix: list[list[bool]]
    version: int


def amount_to_cents(value: str) -> int:
    try:
        amount = Decimal(value)
    except InvalidOperation as error:
        raise ValueError("El monto debe ser un número válido.") from error

    if not amount.is_finite():
        raise ValueError("El monto debe ser finito.")

    cents = amount * 100
    if cents != cents.to_integral_value():
        raise ValueError("El monto debe tener como máximo dos decimales.")

    amount_cents = int(cents)
    if not 1 <= amount_cents <= 99_999_999:
        raise ValueError("El monto debe estar entre 0.01 y 999999.99.")
    return amount_cents


def generate_qr(
    amount_cents: int,
    *,
    concept: str = "Cobro PagoGotchi",
    num_ref: str | None = None,
) -> QrCodeResult:
    if type(amount_cents) is not int or not 1 <= amount_cents <= 99_999_999:
        raise ValueError("El monto debe estar entre 1 y 99999999 centavos.")
    if not concept.strip():
        raise ValueError("El concepto no puede estar vacío.")

    api_key = os.environ.get("PEY_API_KEY")
    if not api_key:
        raise RuntimeError("Configura la variable de entorno PEY_API_KEY.")

    reference = num_ref or str(secrets.randbelow(10_000_000)).zfill(7)
    payload = {
        "amount": amount_cents / 100,
        "concept": concept,
        "expiration": 0,
        "numRef": reference,
    }
    response = requests.post(
        PEY_API_URL,
        json=payload,
        headers={
            "Accept": "application/json",
            "Authorization": f"Bearer {api_key}",
        },
        timeout=20,
    )
    response.raise_for_status()

    try:
        response_data = response.json()
    except ValueError as error:
        raise QrProviderError("Pey devolvió una respuesta JSON inválida.") from error

    qr_string = response_data.get("qrString") if isinstance(response_data, dict) else None
    if not isinstance(qr_string, str) or not qr_string.strip():
        raise QrProviderError("La respuesta de Pey no contiene qrString.")

    qr = qrcode.QRCode(version=None, error_correction=qrcode.constants.ERROR_CORRECT_M, border=4)
    qr.add_data(qr_string)
    qr.make(fit=True)
    matrix = qr.get_matrix()
    if len(matrix) > MAX_QR_MATRIX_SIZE:
        raise QrProviderError(
            f"El QR es demasiado grande para mostrarse en el ESP32 ({len(matrix)} módulos)."
        )

    return QrCodeResult(qr_string=qr_string, matrix=matrix, version=qr.version)


def save_qr_image(result: QrCodeResult, output_path: Path) -> None:
    qr = qrcode.QRCode(version=result.version, error_correction=qrcode.constants.ERROR_CORRECT_M, border=4)
    qr.add_data(result.qr_string)
    qr.make(fit=False)
    qr.make_image(fill_color="black", back_color="white").save(output_path)


def main() -> None:
    parser = argparse.ArgumentParser(description="Genera un QR CoDi mediante la API de Pey.")
    parser.add_argument("amount", help="Monto en pesos, por ejemplo 12.34")
    parser.add_argument("--concept", default="Cobro PagoGotchi")
    parser.add_argument("--num-ref", help="Referencia numérica opcional")
    parser.add_argument("--output", type=Path, default=Path("codi-qr.png"))
    args = parser.parse_args()

    result = generate_qr(
        amount_to_cents(args.amount),
        concept=args.concept,
        num_ref=args.num_ref,
    )
    save_qr_image(result, args.output)
    print(f"QR guardado en {args.output} (versión {result.version}).")


if __name__ == "__main__":
    main()
