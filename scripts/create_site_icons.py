"""Genera el icono de pestaña y la imagen de vista previa del sitio público.

Uso: py scripts/create_site_icons.py
Requiere Pillow. Lee `img/pato6.png` y `img/hw/frente_real.webp` de
sitio_pagogotchi_public y escribe en esa misma carpeta `img/`:
  favicon-32.png, favicon-192.png, apple-touch-icon.png  (icono de pestaña)
  vista_previa.jpg  (1200x630: lo que se ve al compartir el enlace)

La imagen de vista previa no lleva precios, nombre del proveedor de pagos ni
alcances de radio (reglas de contenido de sitio_pagogotchi_public/README.md).
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

IMG = Path(__file__).resolve().parent.parent / "sitio_pagogotchi_public" / "img"
NAVY, NAVY2, MINT, YELLOW = (13, 21, 48), (36, 58, 122), (61, 242, 180), (255, 201, 60)
BLANCO, SUAVE = (255, 255, 255), (214, 222, 250)
FUENTES = {
    "negra": ["C:/Windows/Fonts/seguibl.ttf", "C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf",
              "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"],
    "negrita": ["C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf",
                "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"],
}


def fuente(nombre, tamano):
    for ruta in FUENTES[nombre]:
        if Path(ruta).exists():
            return ImageFont.truetype(ruta, tamano)
    return ImageFont.load_default()


def esquinas_redondas(imagen, radio):
    mascara = Image.new("L", imagen.size, 0)
    ImageDraw.Draw(mascara).rounded_rectangle((0, 0, imagen.width - 1, imagen.height - 1), radio, fill=255)
    salida = imagen.convert("RGBA")
    salida.putalpha(mascara)
    return salida


def sombra(base, caja, radio, desenfoque=18, desplazamiento=(0, 14), opacidad=150):
    capa = Image.new("RGBA", base.size, (0, 0, 0, 0))
    x0, y0, x1, y1 = caja
    ImageDraw.Draw(capa).rounded_rectangle(
        (x0 + desplazamiento[0], y0 + desplazamiento[1], x1 + desplazamiento[0], y1 + desplazamiento[1]),
        radio, fill=(0, 0, 0, opacidad))
    base.alpha_composite(capa.filter(ImageFilter.GaussianBlur(desenfoque)))


def translucido(base, caja, radio, relleno):
    """Rectangulo redondeado con color translucido mezclado sobre `base` (RGBA)."""
    capa = Image.new("RGBA", base.size, (0, 0, 0, 0))
    ImageDraw.Draw(capa).rounded_rectangle(caja, radio, fill=relleno)
    base.alpha_composite(capa)


def fondo(ancho, alto):
    """Degradado radial como el de la portada: azul claro arriba a la derecha, marino al resto."""
    pequeno = Image.new("RGB", (ancho // 4, alto // 4), NAVY)
    px = pequeno.load()
    cx, cy = pequeno.width * 0.8, pequeno.height * 0.3
    maximo = (pequeno.width ** 2 + pequeno.height ** 2) ** 0.5 * 0.75
    for y in range(pequeno.height):
        for x in range(pequeno.width):
            t = min(1.0, (((x - cx) ** 2 + (y - cy) ** 2) ** 0.5) / maximo)
            px[x, y] = tuple(round(NAVY2[i] * (1 - t) + NAVY[i] * t) for i in range(3))
    return pequeno.resize((ancho, alto), Image.BICUBIC).convert("RGBA")


def pato_recortado():
    pato = Image.open(IMG / "pato6.png").convert("RGBA")
    return pato.crop(pato.getbbox())


def icono(lado, redondeado=True):
    """Cuadrado marino con la cara de Gotchi. `redondeado=False` es a sangre (apple-touch-icon:
    iOS pone negro en las esquinas transparentes y ya redondea el icono por su cuenta)."""
    k = 4  # se dibuja al cuádruple y se reduce, para bordes suaves
    grande = Image.new("RGBA", (lado * k, lado * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(grande)
    if redondeado:
        d.rounded_rectangle((0, 0, lado * k - 1, lado * k - 1), int(lado * k * 0.22), fill=NAVY)
        d.rounded_rectangle((int(lado * k * 0.04),) * 2 + (int(lado * k * 0.96) - 1,) * 2,
                            int(lado * k * 0.19), outline=MINT, width=max(2, lado * k // 40))
    else:
        d.rectangle((0, 0, lado * k - 1, lado * k - 1), fill=NAVY)
    pato = pato_recortado()
    cabeza = pato.crop((0, 0, pato.width, int(pato.height * 0.62)))  # la cabeza y el cuello
    alto = int(lado * k * 0.74)
    cabeza = cabeza.resize((round(cabeza.width * alto / cabeza.height), alto), Image.LANCZOS)
    grande.alpha_composite(cabeza, ((lado * k - cabeza.width) // 2, int(lado * k * 0.17)))
    return grande.resize((lado, lado), Image.LANCZOS)


def vista_previa():
    ancho, alto = 1200, 630
    lienzo = fondo(ancho, alto)
    d = ImageDraw.Draw(lienzo)

    # Foto real del equipo, a la derecha.
    foto = Image.open(IMG / "hw" / "frente_real.webp").convert("RGB")
    fw = 500
    foto = foto.resize((fw, round(foto.height * fw / foto.width)), Image.LANCZOS)
    fx, fy = ancho - fw - 52, 146
    sombra(lienzo, (fx, fy, fx + foto.width, fy + foto.height), 26)
    lienzo.alpha_composite(esquinas_redondas(foto, 26), (fx, fy))
    d.rounded_rectangle((fx, fy, fx + foto.width - 1, fy + foto.height - 1), 26, outline=(120, 132, 168), width=2)

    # Gotchi asomando por la esquina inferior derecha de la foto.
    pato = pato_recortado()
    ph = 236
    pato = pato.resize((round(pato.width * ph / pato.height), ph), Image.LANCZOS)
    px, py = fx + foto.width - pato.width * 0.8, fy + foto.height - ph * 0.4
    capa = Image.new("RGBA", lienzo.size, (0, 0, 0, 0))
    capa.alpha_composite(pato, (round(px), round(py)))
    sombra_pato = Image.new("RGBA", lienzo.size, (0, 0, 0, 0))
    sombra_pato.paste((0, 0, 0, 110), mask=capa.getchannel("A").filter(ImageFilter.GaussianBlur(10)))
    lienzo.alpha_composite(sombra_pato, (0, 12))
    lienzo.alpha_composite(capa)

    # Texto, a la izquierda.
    margen = 64
    etiqueta = "Proyecto mexicano en desarrollo"
    letra = fuente("negrita", 21)
    caja = d.textlength(etiqueta, font=letra) + 44
    translucido(lienzo, (margen, 56, margen + caja, 56 + 44), 22, (61, 242, 180, 40))
    d.text((margen + caja / 2, 78), etiqueta, font=letra, fill=MINT, anchor="mm")
    titulo = fuente("negra", 100)
    d.text((margen, 118), "Pago", font=titulo, fill=MINT)
    d.text((margen + d.textlength("Pago", font=titulo), 118), "Gotchi", font=titulo, fill=BLANCO)
    d.text((margen, 268), "Cobra como quieras,", font=fuente("negrita", 42), fill=BLANCO)
    d.text((margen, 322), "aunque no haya internet.", font=fuente("negrita", 42), fill=MINT)
    x = margen
    for texto, color in (("Código QR CoDi", MINT), ("Por teléfono", YELLOW), ("Enlace de pago", (76, 201, 249))):
        letra = fuente("negrita", 27)
        ancho_texto = d.textlength(texto, font=letra)
        d.rounded_rectangle((x, 478, x + ancho_texto + 40, 478 + 56), 28, outline=color, width=3)
        d.text((x + 20 + ancho_texto / 2, 506), texto, font=letra, fill=color, anchor="mm")
        x += ancho_texto + 40 + 16
    return lienzo.convert("RGB")


def main():
    for nombre, lado, redondeado in (("favicon-32.png", 32, True), ("favicon-192.png", 192, True),
                                     ("apple-touch-icon.png", 180, False)):
        icono(lado, redondeado).save(IMG / nombre, optimize=True)
        print("escrito", IMG / nombre)
    vista_previa().save(IMG / "vista_previa.jpg", quality=88, optimize=True, progressive=True)
    print("escrito", IMG / "vista_previa.jpg")


if __name__ == "__main__":
    main()
