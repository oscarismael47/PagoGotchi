"""Gotchi como robot: 10 evoluciones, un cobro y una evolucion.

Disenos propios con la idea de que cada etapa se mueve de otra forma. Miden
172 x 150 pixeles, como la mascota en la placa, y se muestran ampliados.
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).resolve().parent / "salida"  # GIF de revision
import lienzo as base
from lienzo import (CX, GOLD, GROUND, H, S, W, coin, ease, row,
                     save_gif, sparkle)

TAU = math.tau
BG = (20, 28, 62)
LINE = (38, 52, 96)
WHITE = (246, 250, 255)
SHADE = (166, 186, 224)
GLOSS = (255, 255, 255)
VISOR = (20, 18, 52)
JOINT = (58, 70, 112)
CYAN = (84, 232, 255)
CYAN_DARK = (30, 140, 200)

NAMES = ["Chip", "Rueditas", "Miron", "Oruga", "Burbuja", "Patitas",
         "Zancos", "Monorrueda", "Guardian", "Prime"]


class Canvas(base.Canvas):
    """El robot se dibuja sobre fondo transparente para poder transformarlo."""

    def __init__(self):
        self.image = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
        self.reset()

    def rect(self, x, y, w, h, r, angle=0.0, top=1.0):
        """Rectangulo redondeado; `top` estrecha el borde superior."""
        r = min(r, w / 2, h / 2)
        points = []
        corners = ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90),
                   (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270))
        ca, sa = math.cos(angle), math.sin(angle)
        for cx, cy, start in corners:
            for i in range(10):
                a = math.radians(start + i * 10)
                px, py = cx + math.cos(a) * r, cy + math.sin(a) * r
                px *= 1 + (top - 1) * (0.5 - py / h)
                points.append(self.at(x + px * ca - py * sa,
                                      y + px * sa + py * ca))
        return lambda d: d.polygon(points, fill=255)

    def poly(self, points):
        mapped = [self.at(*p) for p in points]
        return lambda d: d.polygon(mapped, fill=255)

    # -- materiales
    def shell(self, shapes, depth=7, color=WHITE, shade=SHADE):
        self.part(shapes, color, LINE, 1.3, shade, GLOSS, depth)

    def dark(self, shapes, depth=4):
        self.part(shapes, JOINT, (20, 26, 56), 1.1, (34, 40, 76),
                  (112, 128, 178), depth)

    def screen(self, x, y, w, h, r, top=1.0):
        self.part(self.rect(x, y, w, h, r, top=top), VISOR, LINE, 1.4,
                  (10, 8, 30), (62, 54, 116), min(6, h / 4))
        self.line([(x - w * 0.34, y - h * 0.12), (x - w * 0.18, y - h * 0.34)],
                  (150, 150, 220), 1.6)

    def glow(self, shape, color=CYAN, spread=2.6, strength=150):
        mask = Image.new("L", self.image.size, 0)
        shape(ImageDraw.Draw(mask))
        halo = mask.filter(ImageFilter.GaussianBlur(S * spread))
        halo = halo.point(lambda v: min(255, v * strength // 110))
        self.image.paste(color, mask=halo)

    def led(self, shape, color=CYAN, spread=2.2):
        self.glow(shape, color, spread)
        self.part(shape, color)

    def led_line(self, points, color=CYAN, width=2.6):
        self.led(self.stroke(points, width / 2), color, 1.8)

    def text(self, x, y, words, size, color=GOLD[0]):
        font = ImageFont.truetype("arialbd.ttf", size * S)
        ImageDraw.Draw(self.image).text(
            (x * S, y * S), words, font=font, fill=color, anchor="mm",
            stroke_width=2 * S, stroke_fill=(16, 18, 48))


# -------------------------------------------------------------------- Cara

def face(c, x, y, gap, size, p, color=CYAN):
    """Ojos de luz en el visor segun el animo."""
    mood = p["mood"]
    if mood == "load":  # barra de proceso
        c.part(c.rect(x, y, gap * 2 + size, 5, 2.5), (40, 36, 90))
        u = max(0.06, p.get("load", 0.5))
        full = gap * 2 + size - 2
        c.led(c.rect(x - full / 2 + full * u / 2, y, full * u, 3.4, 1.7),
              (110, 255, 160))
        return
    for s in (-1, 1):
        ex = x + s * gap + p.get("look", (0, 0))[0]
        ey = y + p.get("look", (0, 0))[1]
        if mood == "happy":
            c.led_line([(ex - size * 0.7, ey + size * 0.3),
                        (ex, ey - size * 0.95),
                        (ex + size * 0.7, ey + size * 0.3)], color,
                       max(2.0, size * 0.45))
        elif mood == "sleep" or p["blink"]:
            c.led_line([(ex - size * 0.6, ey), (ex + size * 0.6, ey)], color,
                       max(1.8, size * 0.36))
        elif mood == "money":
            u = size * 0.34
            path = [(u * 1.4, -u * 1.5), (-u * 1.2, -u * 1.5), (-u * 1.2, 0),
                    (u * 1.2, 0), (u * 1.2, u * 1.5), (-u * 1.4, u * 1.5)]
            for (ax, ay), (bx, by) in zip(path, path[1:]):
                c.led_line([(ex + ax, ey + ay), (ex + bx, ey + by)], GOLD[0],
                           1.9)
            c.led_line([(ex, ey - u * 2.5), (ex, ey + u * 2.5)], GOLD[0], 1.6)
        else:
            big = 1.35 if mood == "wow" else 1.0
            c.led(c.rect(ex, ey, size * 0.95 * big, size * 1.45 * big,
                         size * 0.48 * big), color)
            c.part(c.oval(ex + size * 0.14, ey - size * 0.32, size * 0.18,
                          size * 0.22), GLOSS)


def antenna(c, x, y, length, p, lean=0.0, color=CYAN):
    tip = (x + lean + math.sin(p["t"] * TAU - 0.8) * 3, y - length)
    c.part(c.stroke([(x, y), (x + lean * 0.3, y - length * 0.6), tip], 1.3),
           JOINT, (20, 26, 56), 0.8)
    pulse = 3.0 + max(0.0, math.sin(p["t"] * TAU * 2)) * 0.8
    c.led(c.oval(tip[0], tip[1], pulse, pulse), color, 2.8)


def wheel(c, x, y, r, angle, thin=1.0):
    c.dark(c.oval(x, y, r * thin, r), 3)
    c.shell(c.oval(x, y, r * 0.55 * thin, r * 0.55), 3)
    for i in range(3):
        a = angle + i * TAU / 3
        c.line([(x, y), (x + math.cos(a) * r * 0.46 * thin,
                         y + math.sin(a) * r * 0.46)], JOINT, 1.3)
    c.led(c.oval(x, y, r * 0.15 * thin, r * 0.15), CYAN, 1.4)


def limb(c, points, thick, joint=True):
    """Brazo o pierna: tramos blancos unidos por articulaciones oscuras."""
    for a, b in zip(points, points[1:]):
        c.shell(c.stroke([a, b], thick, thick * 0.72), 3)
    if joint:
        for x, y in points[:-1]:
            c.dark(c.oval(x, y, thick * 0.72, thick * 0.72), 2)


def claw(c, x, y, side, open_=1.0):
    c.dark(c.oval(x, y, 3.6, 3.6), 2)
    for d in (-1, 1):
        c.shell(c.stroke([(x, y), (x + side * 6, y + d * 4 * open_),
                          (x + side * 11, y + d * 1.5 * open_)], 2.4, 1.0), 2)


# --------------------------------------------------------------- Las formas

def r1(c, p):  # Chip: capsula con ruedecitas
    t = p["t"]
    by = 117 + math.sin(t * TAU) * 1.2
    antenna(c, 56, by - 10, 20, p, -5)
    for x in (62, 86, 110):
        wheel(c, x, 129, 6, p["roll"])
    c.shell(c.rect(86, by, 76, 26, 12))
    c.dark(c.rect(86, by + 11, 62, 4, 2))
    c.screen(90, by - 1, 46, 17, 8)
    face(c, 90, by - 1, 11, 6.5, p)
    c.led(c.rect(56, by + 2, 5, 3, 1.5))


def r2(c, p):  # Rueditas: torrecita sobre dos ruedas
    t = p["t"]
    b = math.sin(t * TAU) * 1.5
    c.part(c.stroke([(86, 66 + b), (86, 56 + b)], 1.4), JOINT)
    c.dark(c.curve([(72, 56 + b), (86, 51 + b), (100, 56 + b),
                    (86, 59 + b)]))
    antenna(c, 99, 66 + b, 22, p, 6)
    for s in (-1, 1):
        c.dark(c.rect(86 + s * 27, 94 + b, 10, 14, 4))
    c.shell(c.rect(86, 94 + b, 50, 58, 15))
    c.screen(86, 92 + b, 34, 38, 11)
    face(c, 86, 90 + b, 8, 8, p)
    for dy in (0, 4, 8):
        c.line([(63, 76 + b + dy), (68, 76 + b + dy)], SHADE, 1.5)
    c.dark(c.rect(86, 123 + b * 0.4, 46, 8, 4))
    for s in (-1, 1):
        wheel(c, 86 + s * 21, 125, 10, p["roll"] * s)


def r3(c, p):  # Miron: dos ojos grandes en un cuello
    t = p["t"]
    tilt = math.sin(t * TAU) * 3
    antenna(c, 62 + tilt, 62, 20, p, -6)
    c.shell(c.stroke([(86, 112), (86 - tilt, 96), (86 + tilt * 0.6, 76)], 4.5,
                     4), 3)
    for i, y in enumerate((94, 86)):
        c.dark(c.rect(86 - tilt * (1 - i * 0.7), y, 13, 4, 2))
    c.shell(c.rect(86, 111, 42, 28, 13))
    c.led(c.oval(86, 111, 5, 5))
    for s in (-1, 1):
        wheel(c, 86 + s * 27, 119, 15, p["roll"], 0.72)
        arm = (86 + s * 40, 98 + math.sin(t * TAU * 2 + s) * 4)
        limb(c, [(86 + s * 18, 106), (86 + s * 33, 108), arm], 3)
    hx, hy = 86 + tilt * 0.6, 62 + math.sin(t * TAU * 2) * 1.2
    c.shell(c.rect(hx, hy + 2, 20, 12, 5))
    for s in (-1, 1):
        ex = hx + s * 19
        c.shell(c.oval(ex, hy, 19, 18))
        c.screen(ex, hy, 28, 27, 13)
    face(c, hx, hy, 19, 11, p)


def r4(c, p):  # Oruga: cupula sobre bandas
    t = p["t"]
    b = math.sin(t * TAU * 2) * 0.9
    for s, lean in ((-1, -7), (1, 7)):
        antenna(c, 86 + s * 22, 70 + b, 26, p, lean)
    c.dark(c.rect(86, 123, 92, 24, 12), 6)
    for x in (53, 75, 97, 119):
        wheel(c, x, 123, 8, p["roll"])
    offset = (p["roll"] * 4) % 9
    for i in range(10):
        x = 46 + i * 9 + offset
        if x < 128:
            c.line([(x, 112.5), (x + 2, 114.5)], (150, 164, 210), 1.8)
            c.line([(128 - x + 44, 133.5), (128 - x + 46, 131.5)],
                   (150, 164, 210), 1.8)
    c.shell(c.rect(86, 108 + b, 66, 12, 6))
    c.shell(c.curve([(86, 50 + b), (110, 59 + b), (117, 86 + b),
                     (115, 103 + b), (86, 108 + b), (57, 103 + b),
                     (55, 86 + b), (62, 59 + b)]), 9)
    c.screen(86, 80 + b, 46, 38, 18)
    face(c, 86, 79 + b, 11, 9, p)
    for i, x in enumerate((78, 86, 94)):
        lit = int(t * 6) % 3 == i
        c.led(c.oval(x, 103.5 + b, 2.2, 2.2), CYAN if lit else CYAN_DARK,
              2.0 if lit else 0.8)


def r5(c, p):  # Burbuja: huevo flotante con brazos de resorte
    t = p["t"]
    hover = math.sin(t * TAU) * 4
    cy = 86 + hover
    for i in range(3):
        u = (t * 2 + i / 3) % 1
        c.glow(c.rect(86, 122 + u * 12, 38 * (1 - u * 0.5), 2.4, 1.2), CYAN,
               1.6, int(190 * (1 - u)))
    antenna(c, 74, cy - 32, 20, p, -6)
    antenna(c, 98, cy - 32, 20, p, 6)
    hands = p.get("hands")
    for s in (-1, 1):
        wave = math.sin(t * TAU * 2 + (0 if s < 0 else 2.2))
        hand = hands[(s + 1) // 2] if hands else (86 + s * 60,
                                                   cy - 8 + wave * 12)
        shoulder = (86 + s * 30, cy + 8)
        mid = (86 + s * 54, cy + 22 + wave * 4)
        c.dark(c.stroke([shoulder, mid, hand], 2.8), 2)
        for i in range(1, 9):
            u = i / 9
            x, y = ((1 - u) ** 2 * shoulder[k] + 2 * (1 - u) * u * mid[k]
                    + u * u * hand[k] for k in (0, 1))
            c.line([(x - 2.4, y), (x + 2.4, y)], (150, 164, 210), 1.3)
        claw(c, hand[0], hand[1], s, 0.5 + 0.5 * abs(wave))
    c.shell(c.curve([(86, cy - 36), (112, cy - 27), (120, cy + 4),
                     (108, cy + 28), (86, cy + 34), (64, cy + 28),
                     (52, cy + 4), (60, cy - 27)]), 10)
    c.screen(86, cy - 12, 50, 28, 13)
    face(c, 86, cy - 12, 12, 9, p)
    c.dark(c.oval(86, cy + 17, 13, 11))
    open_ = p.get("slot", 0)
    c.screen(86, cy + 17, 20, 16, 8)
    if open_ > 0:
        c.led(c.rect(86, cy + 17, 15, 2 + open_ * 6, 2), GOLD[0], 3.0)
    else:
        c.led(c.oval(86, cy + 17, 3.5 + math.sin(t * TAU * 2), 3.5), CYAN)


def r6(c, p):  # Patitas: cuatro patas
    t = p["t"]
    b = math.sin(t * TAU * 2) * 2
    hip = 100 + b
    c.dark(c.stroke([(108, 92 + b), (140, 100 + b), (146, 74 + b),
                     (130, 62 + b + math.sin(t * TAU) * 4)], 2.8), 2)
    c.led(c.oval(130, 62 + b + math.sin(t * TAU) * 4, 3.4, 3.4))
    for i, (foot, knee) in enumerate(((36, 46), (64, 62), (108, 110),
                                      (136, 126))):
        lift = max(0.0, math.sin(t * TAU * 2 + i * math.pi)) * 9
        side = -1 if i < 2 else 1
        start = (86 + side * (10 if i in (1, 2) else 22), hip)
        mid = (knee, 99 - lift + b)
        c.dark(c.stroke([start, mid], 3.4), 2)
        c.shell(c.poly([(mid[0] - 7, mid[1]), (mid[0] + 7, mid[1] + 1),
                        (foot + side * 2, 135 - lift),
                        (foot - side * 2, 134 - lift)]), 3)
        c.dark(c.oval(mid[0], mid[1], 5, 5), 2)
    antenna(c, 64, 58 + b, 22, p, -7)
    antenna(c, 104, 55 + b, 18, p, 5)
    c.dark(c.rect(86, 101 + b, 40, 14, 7))
    c.shell(c.rect(86, 76 + b, 66, 52, 24), 10)
    for s in (-1, 1):
        c.shell(c.oval(86 + s * 34, 78 + b, 7, 12), 3)
        c.led(c.oval(86 + s * 36, 78 + b, 2.4, 4))
    c.screen(86, 74 + b, 48, 36, 17)
    face(c, 86, 74 + b, 11, 9.5, p)
    for i in range(3):
        c.led(c.oval(78 + i * 8, 97 + b, 1.8, 1.8))


def r7(c, p):  # Zancos: caminante de rodillas invertidas
    t = p["t"]
    b = math.sin(t * TAU * 2) * 2.4
    for s in (-1, 1):
        lift = max(0.0, math.sin(t * TAU + (0 if s < 0 else math.pi))) * 8
        hip = (86 + s * 13, 97 + b)
        knee = (86 + s * 40, 104 - lift * 0.5 + b * 0.5)
        ankle = (86 + s * 25, 124 - lift)
        limb(c, [hip, knee, ankle], 6.5)
        c.shell(c.poly([(ankle[0] - 15, 135 - lift), (ankle[0] - 6,
                        122 - lift), (ankle[0] + 7, 122 - lift),
                        (ankle[0] + 16, 135 - lift)]), 4)
        c.led(c.oval(ankle[0], 129 - lift, 3, 3))
    c.dark(c.oval(86, 96 + b, 19, 15), 5)
    for s in (-1, 1):
        wave = math.sin(t * TAU * 3 + s) * 4
        limb(c, [(86 + s * 22, 94 + b), (86 + s * 46, 98 + b + wave),
                 (86 + s * 56, 86 + b + wave)], 3)
        claw(c, 86 + s * 56, 86 + b + wave, s)
    antenna(c, 52, 46 + b, 26, p, -7)
    for x in (92, 108):
        c.shell(c.rect(x, 37 + b, 11, 14, 4), 3)
        c.led(c.rect(x, 33 + b, 7, 5, 2))
    c.shell(c.rect(86, 66 + b, 92, 58, 20), 11)
    c.screen(86, 67 + b, 66, 38, 16)
    face(c, 86, 66 + b, 15, 11, p)
    for s in (-1, 1):
        c.dark(c.rect(86 + s * 41, 66 + b, 5, 20, 2.5))


def r8(c, p):  # Monorrueda
    t = p["t"]
    lean = math.sin(t * TAU) * 6
    wheel(c, 86, 119, 17, p["roll"] * 1.5, 0.8)
    top = (86 + lean, 88)
    for s in (-1, 1):
        c.shell(c.stroke([(86 + s * 9, 119), (top[0] + s * 11, top[1])], 3.4,
                         5.5), 3)
    x = 86 + lean
    wave = math.sin(t * TAU * 3) * 7
    limb(c, [(x - 28, 70), (x - 45, 86), (x - 43, 102)], 4.4)
    c.shell(c.oval(x - 43, 106, 7, 7), 3)
    limb(c, [(x + 28, 68), (x + 48, 70), (x + 54 + wave, 46)], 4.4)
    c.shell(c.oval(x + 54 + wave, 43, 7.5, 7), 3)
    for d in (-6, 0, 6):
        c.shell(c.stroke([(x + 54 + wave, 41),
                          (x + 54 + wave + d * 1.5, 30 + abs(d) * 0.5)], 2.4,
                         1.8), 2)
    antenna(c, x - 24, 36, 22, p, -9)
    c.shell(c.curve([(x, 20), (x + 25, 29), (x + 32, 55), (x + 24, 82),
                     (x, 95), (x - 24, 82), (x - 32, 55), (x - 25, 29)]), 11)
    c.screen(x, 46, 44, 40, 20)
    face(c, x, 46, 10, 10, p)
    c.dark(c.oval(x, 79, 11, 10))
    c.led(c.oval(x, 79, 5.5 + math.sin(t * TAU * 2), 5.5))
    for s in (-1, 1):
        c.dark(c.oval(x + s * 31, 49, 6, 10), 3)
        c.led(c.oval(x + s * 31, 49, 2, 4))


def r9(c, p):  # Guardian: robusto con hombreras
    t = p["t"]
    b = math.sin(t * TAU) * 1.8
    for s in (-1, 1):
        c.dark(c.stroke([(86 + s * 15, 101 + b), (86 + s * 21, 118)], 7), 3)
        c.shell(c.poly([(86 + s * 10, 112), (86 + s * 31, 112),
                        (86 + s * 36, 136), (86 + s * 8, 136)]), 5)
        c.led(c.rect(86 + s * 22, 125, 4, 9, 2))
    c.dark(c.rect(86, 99 + b, 30, 14, 6))
    for s in (-1, 1):
        swing = math.sin(t * TAU + s) * 4
        limb(c, [(86 + s * 42, 76 + b), (86 + s * 57, 90 + b + swing * 0.5),
                 (86 + s * 57, 106 + b + swing)], 6)
        c.shell(c.rect(86 + s * 58, 112 + b + swing, 19, 18, 7), 4)
    c.shell(c.poly([(54, 62 + b), (118, 62 + b), (110, 86 + b),
                    (99, 99 + b), (73, 99 + b), (62, 86 + b)]), 8)
    for s in (-1, 1):
        c.shell(c.oval(86 + s * 41, 68 + b, 18, 15, s * 0.35), 6)
        c.led(c.oval(86 + s * 44, 66 + b, 4, 4))
    c.dark(c.poly([(74, 70 + b), (98, 70 + b), (95, 86 + b), (86, 93 + b),
                   (77, 86 + b)]))
    c.led(c.poly([(86, 73 + b), (93, 79 + b), (86, 87 + b), (79, 79 + b)]))
    hy = 40 + b * 1.3
    for s in (-1, 1):
        c.shell(c.poly([(86 + s * 22, hy - 13), (86 + s * 40, hy - 36),
                        (86 + s * 31, hy - 4)]), 3)
    c.shell(c.rect(86, hy, 60, 46, 19), 9)
    c.screen(86, hy + 2, 46, 28, 12)
    face(c, 86, hy + 2, 11, 8.5, p)
    c.led(c.rect(86, hy - 18, 16, 4, 2))


def r10(c, p):  # Prime: androide esbelto
    t = p["t"]
    b = math.sin(t * TAU) * 1.4
    for s in (-1, 1):
        # Piernas largas: muslo, rodilla, espinilla y bota.
        c.dark(c.stroke([(86 + s * 8, 94 + b), (86 + s * 13, 108)], 5.5, 4.5), 3)
        c.shell(c.stroke([(86 + s * 9, 97 + b), (86 + s * 13, 108)], 6.5, 5), 3)
        c.shell(c.curve([(86 + s * 8, 111), (86 + s * 19, 110),
                         (86 + s * 20, 119), (86 + s * 17, 128),
                         (86 + s * 11, 128), (86 + s * 8, 119)]), 4)
        c.dark(c.oval(86 + s * 13.5, 110, 4.6, 4.6), 2)
        c.shell(c.curve([(86 + s * 9, 127), (86 + s * 18, 126),
                         (86 + s * 27, 133), (86 + s * 23, 136),
                         (86 + s * 10, 136)]), 4)
        c.led(c.rect(86 + s * 14.5, 120, 2.2, 8, 1.1))
    for s in (-1, 1):
        swing = math.sin(t * TAU + s * 1.5) * 2.4
        elbow = (86 + s * 33, 82 + b + swing * 0.4)
        hand = (86 + s * 35, 99 + b + swing)
        c.dark(c.stroke([(86 + s * 24, 66 + b), elbow], 4.2, 3.4), 3)
        c.shell(c.stroke([elbow, hand], 5.2, 3.6), 3)
        c.dark(c.oval(elbow[0], elbow[1], 3.8, 3.8), 2)
        c.dark(c.rect(hand[0], hand[1] + 6, 8, 10, 3.5), 3)
    c.dark(c.curve([(74, 80 + b), (98, 80 + b), (94, 88 + b), (98, 96 + b),
                    (86, 100 + b), (74, 96 + b), (78, 88 + b)]), 4)
    c.led(c.rect(86, 92 + b, 11, 2.4, 1.2))
    c.shell(c.curve([(63, 62 + b), (74, 56 + b), (98, 56 + b), (109, 62 + b),
                     (102, 78 + b), (86, 86 + b), (70, 78 + b)]), 8)
    c.dark(c.curve([(77, 61 + b), (95, 61 + b), (92, 74 + b), (86, 80 + b),
                    (80, 74 + b)]), 3)
    c.led(c.oval(86, 69 + b, 4.4 + math.sin(t * TAU * 2) * 0.7, 4.4))
    for s in (-1, 1):
        c.shell(c.oval(86 + s * 27, 64 + b, 9, 8.5), 4)
        c.led(c.oval(86 + s * 29, 63 + b, 2.4, 2.4))
    c.dark(c.rect(86, 55 + b, 11, 8, 3))
    hy = 31 + b * 1.4
    antenna(c, 111, hy - 8, 19, p, 5)
    c.shell(c.curve([(86, hy - 25), (105, hy - 20), (112, hy - 1),
                     (104, hy + 16), (86, hy + 24), (68, hy + 16),
                     (60, hy - 1), (67, hy - 20)]), 9)
    c.screen(86, hy + 1, 40, 30, 14)
    face(c, 86, hy + 1, 9.5, 8, p)
    c.line([(86, hy - 24), (86, hy - 17)], SHADE, 1.6)
    for s in (-1, 1):
        c.shell(c.rect(86 + s * 26, hy, 7, 18, 3.5), 3)
        c.led(c.rect(86 + s * 27, hy, 2, 8, 1))


ROBOTS = (r1, r2, r3, r4, r5, r6, r7, r8, r9, r10)


# ----------------------------------------------------------------- Escenas

def params(t, mood="idle", **kw):
    return {"t": t % 1, "mood": mood, "blink": False,
            "roll": t * TAU * 2, **kw}


def robot_layer(level, p, squash=0.0, hop=0.0, dx=0.0):
    c = Canvas()
    c.pose(1.0, squash, hop, dx)
    ROBOTS[level - 1](c, p)
    c.reset()
    return c


def backdrop(t, level, hop=0.0, beams=None):
    c = Canvas()
    c.image = Image.new("RGBA", (W * S, H * S), BG + (255,))
    if beams:
        draw = ImageDraw.Draw(c.image)
        for i in range(12):
            a = i / 12 * TAU + t * 1.3
            draw.polygon([(CX * S, 76 * S)] + [
                ((CX + math.cos(a + d) * 160) * S,
                 (76 + math.sin(a + d) * 160) * S) for d in (-0.1, 0.1)],
                fill=beams)
    for y, strength in ((128, 36), (137, 56), (147, 80)):  # piso de rejilla
        c.glow(c.rect(86, y, 176, 0.8, 0.4), (70, 140, 230), 0.6, strength)
    width = 90 if level in (4, 7, 9) else 72
    c.soft(CX, GROUND + 2, width / 2 * (1 - hop / 80), 5, (6, 8, 26), 230)
    return c


def finish(c, scale=2):
    small = c.image.convert("RGB").resize((W, H), Image.LANCZOS)
    return small.resize((W * scale, H * scale), Image.BICUBIC)


def compose(level, p, scale=2, beams=None, coins=(), front=None, **move):
    c = backdrop(p["t"], level, move.get("hop", 0), beams)
    c.image.alpha_composite(robot_layer(level, p, **move).image)
    for x, y, r, spin in coins:
        coin(c, x, y, r, spin)
    if front:
        front(c)
    return finish(c, scale)


def idle(level, f, total=30):
    t = f / total
    p = params(t, "sleep" if level == 1 and t < 0.55 else "idle")
    p["blink"] = 0.74 < t < 0.82
    p["look"] = (math.sin(t * TAU) * 1.6, 0)
    return compose(level, p)


def labelled(image, words, bar=38):
    out = Image.new("RGB", (image.width, image.height + bar), (8, 10, 24))
    out.paste(image, (0, 0))
    ImageDraw.Draw(out).text(
        (image.width // 2, image.height + bar // 2), words,
        fill=(244, 246, 255), font=ImageFont.truetype("arial.ttf", 22),
        anchor="mm")
    return out


# ------------------------------------------------------- Cobro (Burbuja)

def eating():
    frames, t = [], 0.0

    def add(caption, mood="idle", move=None, coins=(), front=None,
            beams=None, **kw):
        nonlocal t
        t += 1 / 24
        frames.append(labelled(compose(
            5, params(t, mood, **kw), 3, beams, coins, front,
            **(move or {})), caption, 48))

    def hover_y():
        return 86 + math.sin(((t + 1 / 24) % 1) * TAU) * 4

    for f in range(12):
        add("En espera", blink=f in (7, 8))
    for f in range(8):
        u = ease(f / 7)
        add("Detecta un cobro", "wow", coins=[(86, -12 + 34 * u, 13, f * 0.8)],
            look=(0, -3),
            front=lambda c, f=f: c.text(146, 24, "!", 22 + f % 2 * 3))
    for f in range(9):
        add("Cobro!", "money", move={"dx": (f % 2) * 2 - 1},
            coins=[(86, 21, 13, f * 0.9)], beams=(34, 48, 100, 255))
    for f in range(9):  # los brazos suben por la moneda
        u = ease(f / 8)
        y = hover_y()
        hands = ((26 + 49 * u, y - 8 + (30 - y + 8) * u),
                 (146 - 49 * u, y - 8 + (30 - y + 8) * u))
        add("La atrapa", "wow", hands=hands, look=(0, -3),
            coins=[(86, 21 + u * 9, 12, 0)])
    for f in range(10):  # la baja a la ranura del pecho
        u = ease(f / 8)
        y = hover_y()
        cy = 30 + (y + 17 - 30) * u
        spread = 11 + math.sin(u * math.pi) * 34
        add("La guarda", "idle", hands=((86 - spread, cy), (86 + spread, cy)),
            look=(0, -3 + 6 * u), slot=min(1, u * 1.4),
            coins=[(86, cy, 12 - u * 6, 0)])
    for f in range(5):
        def burst(c, f=f, y=hover_y() + 17):
            for i in range(8):
                a = i * TAU / 8
                sparkle(c, 86 + math.cos(a) * (14 + f * 11),
                        y + math.sin(a) * (10 + f * 9), 9 - f * 1.4)
        add("Clinc!", "wow", slot=1 - f / 5, front=burst,
            move={"squash": 0.12 - f * 0.025})
    for f in range(14):
        add("Registrando", "load", load=f / 13,
            front=lambda c, f=f: c.text(140, 30, "bip", 14, CYAN)
            if f % 4 < 2 else None)
    rng = random.Random(4)
    bits = [(rng.uniform(0, W), rng.uniform(-90, 0),
             rng.choice(((255, 204, 74), (255, 96, 140), (96, 232, 255),
                         (170, 130, 255), (90, 245, 170))))
            for _ in range(42)]
    for f in range(26):
        beat = math.sin(f / 6.5 * math.pi)

        def party(c, f=f):
            for x, y, color in bits:
                py = y + f * 7
                c.part(c.rect(x + math.sin(py / 9) * 4, py, 3, 6, 1,
                              py / 8), color)
            c.text(86, 137, "PAGADO!", 17, (120, 255, 170))
        y = hover_y() - abs(beat) * 12
        add("Pago confirmado", "happy", move={"hop": abs(beat) * 12,
                                              "dx": beat * 7},
            hands=((30 - beat * 8, y - 20 - beat * 16),
                   (142 - beat * 8, y - 20 + beat * 16)),
            front=party, beams=(34, 48, 100, 255))
    return frames


# ------------------------------------------- Evolucion (Burbuja a Patitas)

def tiles(layer, spread, spin, seed):
    """Separa el robot en piezas cuadradas que vuelan y giran alrededor."""
    size = 11 * S
    out = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    rng = random.Random(seed)
    for y in range(0, layer.height, size):
        for x in range(0, layer.width, size):
            piece = layer.crop((x, y, x + size, y + size))
            far, turn = rng.uniform(0.5, 1.4), rng.uniform(-0.8, 0.8)
            if not piece.getbbox():
                continue
            dx, dy = x + size / 2 - CX * S, y + size / 2 - 78 * S
            angle = math.atan2(dy, dx) + spin * (1.2 + turn)
            dist = math.hypot(dx, dy) * (1 - spread * 0.15) + spread * far * (
                44 * S)
            piece = piece.rotate(spread * turn * 220, Image.BICUBIC,
                                 expand=True)
            px = CX * S + math.cos(angle) * dist - piece.width / 2
            py = 78 * S + math.sin(angle) * dist * 0.85 - piece.height / 2
            out.alpha_composite(piece, (max(0, int(px)), max(0, int(py))))
    return out


def hologram(layer, line_y):
    """Debajo de la linea de escaneo el robot se ve como holograma."""
    alpha = layer.getchannel("A")
    ghost = Image.new("RGBA", layer.size, (60, 210, 255, 0))
    edges = alpha.filter(ImageFilter.FIND_EDGES).filter(
        ImageFilter.MaxFilter(5))
    fill = alpha.point(lambda v: v * 70 // 255)
    ghost.putalpha(Image.frombytes(
        "L", layer.size, bytes(max(a, b) for a, b in zip(
            edges.tobytes(), fill.tobytes()))))
    out = layer.copy()
    top = max(0, int(line_y * S))
    box = (0, top, layer.width, layer.height)
    out.paste(ghost.crop(box), box[:2])
    return out


def evolving(old=5, new=6):
    frames, t = [], 0.0

    def add(caption, layer, level, beams=None, front=None):
        c = backdrop(t % 1, level, 0, beams)
        c.image.alpha_composite(layer)
        if front:
            front(c)
        frames.append(labelled(finish(c, 3), caption, 48))

    def still(level, mood, **move):
        return robot_layer(level, params(t, mood), **move).image

    dim = (34, 48, 100, 255)
    violet = (60, 50, 118, 255)
    for _ in range(10):
        t += 1 / 24
        add(f"Nivel {old}", still(old, "idle"), old)
    for f in range(12):  # escaneo de abajo hacia arriba
        t += 1 / 24
        line = 142 - ease(f / 11) * 132
        add("Actualizando...", hologram(still(old, "load"), line), old, dim,
            lambda c, line=line: c.led(c.rect(86, line, 160, 1.6, 0.8)))
    base_old = hologram(still(old, "wow"), 0)
    for f in range(12):  # se desarma
        t += 1 / 24
        u = ease(f / 11)
        add("Desarmando...", tiles(base_old, u, u * 2.2, 5), old, violet)
    base_new = hologram(still(new, "wow"), 0)
    for f in range(15):  # se arma con la forma nueva
        t += 1 / 24
        u = 1 - ease(f / 14)
        add("Armando...", tiles(base_new, u, 2.2 + (1 - u) * 2, 8) if f < 14
            else base_new, new, violet)
    solid = still(new, "wow")
    for f in range(10):  # recupera color
        t += 1 / 24
        line = 10 + ease(f / 9) * 132
        mixed = solid.copy()
        box = (0, int(line * S), W * S, H * S)
        if box[1] < box[3]:
            mixed.paste(base_new.crop(box), box[:2])
        add("Armando...", mixed, new, dim,
            lambda c, line=line: c.led(c.rect(86, line, 160, 1.6, 0.8)))
    for f in range(28):
        t += 1 / 24
        beat = abs(math.sin(f / 9 * math.pi)) if f < 18 else 0.0

        def party(c, f=f):
            if f < 6:
                for i in range(14):
                    a = i * TAU / 14
                    r = 30 + f * 15
                    c.led_line([(86 + math.cos(a) * r, 76 + math.sin(a) * r),
                                (86 + math.cos(a) * (r + 14),
                                 76 + math.sin(a) * (r + 14))])
            c.text(86, 16, f"NIVEL {new}!", min(20, 9 + f * 3))
        add("Actualizado", still(new, "happy" if f < 22 else "idle",
                                 hop=beat * 12,
                                 squash=0.1 if beat < 0.25 and f < 18 else 0),
            new, violet, party)
    return frames


def main():
    HERE.mkdir(exist_ok=True)
    grid = [row([labelled(idle(n, f), f"{n}. {NAMES[n - 1]}")
                 for n in range(1, 11)], 5) for f in range(30)]
    save_gif(grid, HERE / "robot_evoluciones.gif")
    grid[4].save(HERE / "robot_evoluciones.png")
    if "--formas" in sys.argv:
        return
    meal, change = eating(), evolving()
    save_gif(meal, HERE / "robot_cobro.gif")
    save_gif(change, HERE / "robot_evoluciona.gif")
    row([meal[i] for i in (3, 17, 25, 36, 44, 50, 58, 78)], 4).save(
        HERE / "robot_cobro_pasos.png")
    row([change[i] for i in (3, 17, 29, 38, 46, 55, 62, 80)], 4).save(
        HERE / "robot_evoluciona_pasos.png")
    print("ok", len(meal), len(change))


if __name__ == "__main__":
    main()
