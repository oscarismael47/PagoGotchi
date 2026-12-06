"""Descarga las calles principales de Leon, Gto. para el simulador.

Los datos son de OpenStreetMap (licencia ODbL). Solo hace falta ejecutarlo si
se cambia la zona del mapa; el resultado queda en public/calles.json.

    py sitio_pagogotchi_admin/descargar_calles.py

Si Python no logra conectarse, descarga la respuesta de Overpass por otro
medio y usala con --archivo respuesta.json. La consulta se muestra con
--consulta.
"""

import argparse
import json
import math
import urllib.parse
import urllib.request
from pathlib import Path

# Centro y tamano en metros de la zona: casi toda la ciudad de Leon.
CENTER_LAT, CENTER_LON = 21.125, -101.675
WIDTH_M, HEIGHT_M = 22000, 17000
EARTH_RADIUS = 6378137
ROADS = "motorway|trunk|primary|secondary|tertiary"
OUTPUT = Path(__file__).resolve().parent / "public" / "calles.json"
SERVICE = "https://overpass-api.de/api/interpreter"


def mercator(lat: float, lon: float) -> tuple[float, float]:
    return (EARTH_RADIUS * math.radians(lon),
            EARTH_RADIUS * math.log(math.tan(math.pi / 4 + math.radians(lat) / 2)))


# Misma proyeccion que mapa.js, para que las calles coincidan con el fondo.
SCALE = math.cos(math.radians(CENTER_LAT))
CENTER_X, CENTER_Y = mercator(CENTER_LAT, CENTER_LON)


def to_world(lat: float, lon: float) -> tuple[int, int]:
    x, y = mercator(lat, lon)
    return (round((x - CENTER_X) * SCALE + WIDTH_M / 2),
            round((CENTER_Y - y) * SCALE + HEIGHT_M / 2))


def overpass_query() -> str:
    # Pide un margen y despues recorta a la zona exacta.
    d_lat = HEIGHT_M / 2 / 110700 * 1.05
    d_lon = WIDTH_M / 2 / (111320 * SCALE) * 1.05
    box = (f"{CENTER_LAT - d_lat:.5f},{CENTER_LON - d_lon:.5f},"
           f"{CENTER_LAT + d_lat:.5f},{CENTER_LON + d_lon:.5f}")
    query = (f'[out:json][timeout:90];way["highway"~"^({ROADS})(_link)?$"]({box});'
             "out body;>;out skel qt;")
    return query


def download() -> dict:
    request = urllib.request.Request(
        SERVICE, data=urllib.parse.urlencode({"data": overpass_query()}).encode(),
        headers={"User-Agent": "map-data-download/1.0"})
    with urllib.request.urlopen(request, timeout=120) as response:
        return json.load(response)


def build(data: dict) -> dict:
    points = {e["id"]: to_world(e["lat"], e["lon"])
              for e in data["elements"] if e["type"] == "node"}
    inside = {key for key, (x, y) in points.items()
              if 60 <= x <= WIDTH_M - 60 and 60 <= y <= HEIGHT_M - 60}
    neighbors: dict[int, set[int]] = {}
    for element in data["elements"]:
        if element["type"] != "way":
            continue
        for a, b in zip(element["nodes"], element["nodes"][1:]):
            if a in inside and b in inside and a != b:
                neighbors.setdefault(a, set()).add(b)
                neighbors.setdefault(b, set()).add(a)

    # Conserva la red de calles conectada mas grande.
    pending = set(neighbors)
    largest: set[int] = set()
    while pending:
        group = {pending.pop()}
        stack = list(group)
        while stack:
            for other in neighbors[stack.pop()]:
                if other not in group:
                    group.add(other)
                    stack.append(other)
        pending -= group
        if len(group) > len(largest):
            largest = group

    order = sorted(largest)
    index = {key: i for i, key in enumerate(order)}
    return {
        "fuente": "© colaboradores de OpenStreetMap (ODbL)",
        "centro": [CENTER_LAT, CENTER_LON],
        "tamano": [WIDTH_M, HEIGHT_M],
        "nodos": [points[key] for key in order],
        "tramos": [[index[a], index[b]] for a in order
                   for b in sorted(neighbors[a]) if a < b],
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--archivo", type=Path,
                        help="respuesta de Overpass ya descargada")
    parser.add_argument("--consulta", action="store_true",
                        help="solo muestra la consulta")
    args = parser.parse_args()
    if args.consulta:
        print(overpass_query())
        return
    data = (json.loads(args.archivo.read_text(encoding="utf-8"))
            if args.archivo else download())
    result = build(data)
    OUTPUT.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")),
                      encoding="utf-8", newline="\n")
    print(f"{len(result['nodos'])} puntos y {len(result['tramos'])} tramos "
          f"en {OUTPUT.name} ({OUTPUT.stat().st_size // 1024} KB)")


if __name__ == "__main__":
    main()
