"""Registra y consulta en Pey las cuentas bancarias (CLABE) que reciben cobros.

Requiere `requests` y la variable de entorno PEY_API_KEY.

    py scripts/pey_cuentas.py registrar --alias Tienda --tipo PERSON \
        --nombre "Nombre completo del titular" --clabe 000000000000000000
    py scripts/pey_cuentas.py estado ID_DE_LA_CUENTA

El registro ante Banxico puede tardar hasta 5 dias habiles. Cuando el estado sea
ACTIVE, pon el id en PEY_BANK_ACCOUNT_ID dentro del arduino_secrets.h del
gateway.
"""

from __future__ import annotations

import argparse
import os
import re
import sys

import requests

PEY_API_URL = "https://api.pey.mx/bank-account"


def clabe_check_digit(first_17: str) -> int:
    weights = (3, 7, 1)
    total = sum(int(digit) * weights[i % 3] % 10 for i, digit in enumerate(first_17))
    return (10 - total % 10) % 10


def valid_clabe(clabe: str) -> bool:
    return bool(re.fullmatch(r"[0-9]{18}", clabe)) and clabe_check_digit(
        clabe[:17]
    ) == int(clabe[17])


def headers() -> dict[str, str]:
    api_key = os.environ.get("PEY_API_KEY")
    if not api_key:
        raise SystemExit("Configura la variable de entorno PEY_API_KEY.")
    return {"Accept": "application/json", "Authorization": f"Bearer {api_key}"}


def show(response: requests.Response) -> dict:
    try:
        data = response.json()
    except ValueError:
        data = {}
    if not response.ok:
        error = data.get("error", {}) if isinstance(data, dict) else {}
        message = error.get("message") or response.text[:300]
        raise SystemExit(f"Pey respondio {response.status_code}: {message}")
    return data


def register(args: argparse.Namespace) -> None:
    clabe = args.clabe.replace(" ", "")
    if not valid_clabe(clabe):
        raise SystemExit("La CLABE debe tener 18 digitos y digito verificador valido.")
    if not 1 <= len(args.alias) <= 255 or not 1 <= len(args.nombre) <= 255:
        raise SystemExit("El alias y el nombre deben tener de 1 a 255 caracteres.")
    if args.rfc and len(args.rfc) not in (12, 13):
        raise SystemExit("El RFC tiene 12 caracteres (empresa) o 13 (persona).")

    payload = {
        "alias": args.alias,
        "name": args.nombre,
        "clabe": clabe,
        "entity": args.tipo,
    }
    if args.rfc:
        payload["taxId"] = args.rfc

    request_headers = headers()
    print("Se registrara en Pey esta cuenta:")
    print(f"  Alias:   {args.alias}")
    print(f"  Titular: {args.nombre} ({args.tipo})")
    print(f"  CLABE:   {'*' * 14}{clabe[-4:]}")
    if input("Escribe REGISTRAR para continuar: ").strip() != "REGISTRAR":
        raise SystemExit("Cancelado; no se envio nada.")

    data = show(
        requests.post(PEY_API_URL, json=payload, headers=request_headers, timeout=30)
    )
    print(f"Cuenta registrada. id={data.get('id')} estado={data.get('codiStatus')}")


def status(args: argparse.Namespace) -> None:
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.id):
        raise SystemExit("El id solo admite letras, numeros, '-' y '_'.")
    data = show(
        requests.get(f"{PEY_API_URL}/{args.id}", headers=headers(), timeout=30)
    )
    print(f"Alias:  {data.get('alias')}")
    print(f"Estado: {data.get('codiStatus')}")
    if data.get("errorMessage"):
        print(f"Motivo: {data['errorMessage']}")


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Cuentas bancarias para cobros CoDi en Pey."
    )
    commands = parser.add_subparsers(dest="command", required=True)

    new = commands.add_parser("registrar", help="Registra una CLABE")
    new.add_argument("--alias", required=True)
    new.add_argument("--nombre", required=True, help="Nombre legal del titular")
    new.add_argument("--clabe", required=True)
    new.add_argument("--tipo", required=True, choices=["PERSON", "BUSINESS"])
    new.add_argument("--rfc")
    new.set_defaults(run=register)

    query = commands.add_parser("estado", help="Consulta una cuenta registrada")
    query.add_argument("id")
    query.set_defaults(run=status)

    args = parser.parse_args()
    try:
        args.run(args)
    except requests.RequestException as error:
        sys.exit(f"No se pudo conectar con Pey: {type(error).__name__}")


if __name__ == "__main__":
    main()
