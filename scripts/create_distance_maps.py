"""Genera un mapa satelital por cada prueba de distancia de Experiments.md.

Uso: py scripts/create_distance_maps.py
Requiere Pillow. Descarga mosaicos de Esri World Imagery.
"""

from io import BytesIO
from math import asin, atan, cos, degrees, log, pi, radians, sin, sinh, sqrt, tan
from pathlib import Path
from time import sleep
from urllib.request import Request, urlopen

from PIL import Image, ImageDraw, ImageFont

SALIDA = Path(__file__).resolve().parent.parent / "mapas"
MOSAICO = ("https://services.arcgisonline.com/ArcGIS/rest/services/"
           "World_Imagery/MapServer/tile/{z}/{y}/{x}")
ANCHO, ALTO = 1600, 1200
ZOOM_MAXIMO = 18

SERVIDOR = (21.06377120668729, -101.56156526842818)
GATEWAY = (21.06371113500193, -101.5616081837721)
PRUEBAS = [  # (repetidor, pagogotchi)
    ((21.06361602145051, -101.56236993112647), (21.06474236223449, -101.5645586136658)),
    ((21.06475738005399, -101.56453179157585), (21.067780936862825, -101.56661855019168)),
    ((21.064777403840775, -101.56071769040425), (21.066209095479167, -101.5593283061452)),
]
COLORES = {"Servidor": "#b36bff", "Gateway": "#2f9bff",
           "Repetidor": "#ffb000", "PagoGotchi": "#ff4d4d"}


def metros(a, b):
    lat1, lat2 = radians(a[0]), radians(b[0])
    h = (sin((lat2 - lat1) / 2) ** 2
         + cos(lat1) * cos(lat2) * sin(radians(b[1] - a[1]) / 2) ** 2)
    return 2 * 6371008.8 * asin(sqrt(h))


def pixel(punto, zoom):
    """Latitud y longitud a píxeles globales Web Mercator."""
    escala = 256 * 2 ** zoom
    lat = radians(punto[0])
    return ((punto[1] + 180) / 360 * escala,
            (1 - log(tan(lat) + 1 / cos(lat)) / pi) / 2 * escala)


def descargar(url, intentos=6):
    """Descarga un mosaico; el servidor a veces corta la conexión."""
    for intento in range(intentos):
        try:
            peticion = Request(url, headers={"User-Agent": "mapas-pruebas/1.0"})
            with urlopen(peticion, timeout=30) as respuesta:
                return Image.open(BytesIO(respuesta.read())).convert("RGB")
        except OSError:
            if intento == intentos - 1:
                raise
            sleep(2 * (intento + 1))


def fondo(x0, y0, zoom, cache={}):
    imagen = Image.new("RGB", (ANCHO, ALTO))
    for tx in range(int(x0 // 256), int((x0 + ANCHO) // 256) + 1):
        for ty in range(int(y0 // 256), int((y0 + ALTO) // 256) + 1):
            url = MOSAICO.format(z=zoom, x=tx, y=ty)
            if url not in cache:
                cache[url] = descargar(url)
            imagen.paste(cache[url], (round(tx * 256 - x0), round(ty * 256 - y0)))
    return imagen


def fuente(tam, negrita=False):
    return ImageFont.truetype("arialbd.ttf" if negrita else "arial.ttf", tam)


def etiqueta(dibujo, centro, texto, tam=26, borde="#ffffff"):
    f = fuente(tam, True)
    x0, y0, x1, y1 = dibujo.textbbox(centro, texto, font=f, anchor="mm")
    dibujo.rounded_rectangle((x0 - 10, y0 - 8, x1 + 10, y1 + 8), 8,
                             fill=(0, 0, 0, 190), outline=borde, width=2)
    dibujo.text(centro, texto, font=f, anchor="mm", fill="white")


def linea_punteada(dibujo, a, b):
    largo = sqrt((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2)
    for inicio in range(0, int(largo), 24):
        t0, t1 = inicio / largo, min((inicio + 12) / largo, 1)
        dibujo.line([(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
                     for t in (t0, t1)], fill="white", width=4)


def mapa(numero, repetidor, gotchi):
    puntos = {"Servidor": SERVIDOR, "Gateway": GATEWAY,
              "Repetidor": repetidor, "PagoGotchi": gotchi}
    # El mayor zoom en el que caben todos los puntos con margen para etiquetas.
    for zoom in range(ZOOM_MAXIMO, 0, -1):
        xs, ys = zip(*(pixel(p, zoom) for p in puntos.values()))
        if max(xs) - min(xs) <= ANCHO - 500 and max(ys) - min(ys) <= ALTO - 440:
            break
    x0 = (max(xs) + min(xs) - ANCHO) / 2
    y0 = (max(ys) + min(ys) - ALTO) / 2
    imagen = fondo(x0, y0, zoom)
    d = ImageDraw.Draw(imagen, "RGBA")
    p = {n: (x - x0, y - y0) for n, (x, y) in
         ((n, pixel(c, zoom)) for n, c in puntos.items())}

    linea_punteada(d, p["Gateway"], p["PagoGotchi"])
    enlaces = [("Gateway", "Repetidor"), ("Repetidor", "PagoGotchi")]
    for a, b in enlaces:
        d.line([p[a], p[b]], fill="black", width=10)
        d.line([p[a], p[b]], fill="#3dff7a", width=6)
    for a, b in enlaces:
        medio = ((p[a][0] + p[b][0]) / 2, (p[a][1] + p[b][1]) / 2)
        etiqueta(d, medio, f"{metros(puntos[a], puntos[b]):.0f} m", borde="#3dff7a")

    # El servidor y el gateway están muy juntos: sus nombres van en lados opuestos.
    desfase = {"Servidor": (95, 40), "Gateway": (-30, 55),
               "Repetidor": (0, -48), "PagoGotchi": (0, -48)}
    for nombre, (x, y) in p.items():
        d.ellipse((x - 15, y - 15, x + 15, y + 15), fill=COLORES[nombre],
                  outline="white", width=4)
        dx, dy = desfase[nombre]
        etiqueta(d, (x + dx, y + dy), nombre, borde=COLORES[nombre])

    d.rectangle((0, 0, ANCHO, 100), fill=(0, 0, 0, 200))
    d.text((24, 14), f"PagoGotchi · Prueba de distancia {numero}: correcta",
           font=fuente(34, True), fill="white")
    d.text((24, 62), "Gateway a PagoGotchi en línea recta (punteada): "
           f"{metros(GATEWAY, gotchi):.0f} m", font=fuente(24), fill="white")

    # Barra de escala de 100 m.
    por_metro = 256 * 2 ** zoom / (40075016.686 * cos(radians(GATEWAY[0])))
    largo = 100 * por_metro
    d.rectangle((20, ALTO - 80, 60 + largo, ALTO - 20), fill=(0, 0, 0, 180))
    d.line([(40, ALTO - 35), (40 + largo, ALTO - 35)], fill="white", width=6)
    d.text((40 + largo / 2, ALTO - 60), "100 m", font=fuente(22), anchor="mm", fill="white")

    credito = "Imagen: Esri, Maxar, Earthstar Geographics"
    d.rectangle((ANCHO - 470, ALTO - 36, ANCHO, ALTO), fill=(0, 0, 0, 180))
    d.text((ANCHO - 12, ALTO - 18), credito, font=fuente(20), anchor="rm", fill="white")

    ruta = SALIDA / f"prueba_distancia_{numero}.jpg"
    imagen.save(ruta, quality=90)
    print(ruta, f"(zoom {zoom})")


if __name__ == "__main__":
    SALIDA.mkdir(exist_ok=True)
    for i, (r, g) in enumerate(PRUEBAS, 1):
        mapa(i, r, g)
