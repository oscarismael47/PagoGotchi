"""Plumas de billete, cresta de monedas, huevo y lienzo del pollito."""
import math

from PIL import Image, ImageDraw, ImageFont

import lienzo
from lienzo import CX, GOLD, GROUND, H, S, W

lienzo.BG = (22, 29, 63)


TAU = math.tau


LINE = (132, 78, 30)


YELLOW = dict(color=(255, 222, 82), shade=(242, 172, 44),
              light=(255, 247, 172))


GOLDEN = dict(color=(255, 194, 40), shade=(214, 126, 14),
              light=(255, 236, 132))


BILL = (140, 214, 148)


BILL_DARK = (84, 168, 108)


BILL_LIGHT = (204, 246, 196)


BILL_LINE = (34, 94, 66)


RED = (238, 72, 74)


SHELL = ((255, 214, 92), (228, 156, 36), (255, 245, 176))


NAMES = ["Huevo dorado", "Cascaron", "Pollito", "Gorrito", "Pollo joven",
         "Cresta", "Corredor", "Mercader", "Abanico", "Gallo de oro"]


class Canvas(lienzo.Canvas):
    def rect(self, x, y, w, h, r, angle=0.0, wave=0.0):
        """Rectangulo redondeado y girado; `wave` lo ondula como papel."""
        r = min(r, w / 2, h / 2)
        points = []
        corners = ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90),
                   (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270))
        ca, sa = math.cos(angle), math.sin(angle)
        for cx, cy, start in corners:
            for i in range(8):
                a = math.radians(start + i * 90 / 7)
                px, py = cx + math.cos(a) * r, cy + math.sin(a) * r
                py += math.sin(px / w * 4) * wave
                points.append(self.at(x + px * ca - py * sa,
                                      y + px * sa + py * ca))
        return lambda d: d.polygon(points, fill=255)

    def poly(self, points):
        mapped = [self.at(*p) for p in points]
        return lambda d: d.polygon(mapped, fill=255)

    def zigzag(self, points, color, width):
        for a, b in zip(points, points[1:]):
            self.line([a, b], color, width)

    def plush(self, shapes, tone, depth=8, width=1.4):
        self.part(shapes, tone["color"], LINE, width, tone["shade"],
                  tone["light"], depth)

    def text(self, x, y, words, size, color=GOLD[0], angle=0.0):
        font = ImageFont.truetype("arialbd.ttf", size * S)
        layer = Image.new("RGBA", (len(words) * size * S + 30 * S,
                                   size * S + 16 * S))
        ImageDraw.Draw(layer).text(
            (layer.width // 2, layer.height // 2), words, font=font,
            fill=color, anchor="mm", stroke_width=2 * S,
            stroke_fill=(18, 18, 46))
        layer = layer.rotate(angle, Image.BICUBIC, expand=True)
        self.image.paste(layer, (int(x * S - layer.width / 2),
                                 int(y * S - layer.height / 2)), layer)


def bill(c, x, y, length, wide, angle, gold=False):
    """Pluma hecha con un billete inventado; `angle` 0 apunta a la derecha."""
    wave = 1.4
    c.part(c.rect(x, y, length, wide, wide * 0.3, angle, wave), BILL,
           GOLD[3] if gold else BILL_LINE, 1.3, BILL_DARK, BILL_LIGHT, 4)
    c.part(c.rect(x, y, length * 0.76, wide * 0.52, wide * 0.18, angle, wave),
           GOLD[2] if gold else BILL_LIGHT)
    c.part(c.rect(x, y, length * 0.68, wide * 0.34, wide * 0.12, angle, wave),
           BILL)
    c.part(c.oval(x + math.cos(angle) * length * 0.14,
                  y + math.sin(angle) * length * 0.14, wide * 0.24,
                  wide * 0.24), GOLD[0] if gold else BILL_DARK)


def tail(c, x, y, count, radius, spread, t, gold=False):
    """Abanico de billetes detras del cuerpo."""
    order = sorted(range(count), key=lambda i: -abs(i - (count - 1) / 2))
    for i in order:
        u = i / max(1, count - 1) * 2 - 1
        a = -math.pi / 2 + u * spread + math.sin(t * TAU + i * 0.7) * 0.05
        length = radius * 0.8
        d = radius - length / 2
        bill(c, x + math.cos(a) * d, y + math.sin(a) * d, length,
             min(17, radius * spread * 2.2 / max(count, 3) + 3), a, gold)


def wing(c, x, y, side, size, flap, tone, bills=0):
    """Ala: de plumon al principio y despues de billetes."""
    if bills:
        for i in reversed(range(bills)):
            a = (0.5 - i * 0.36) - flap * (0.9 - i * 0.12)
            a = a if side > 0 else math.pi - a
            length = size * (1.7 - i * 0.18)
            bill(c, x + math.cos(a) * length * 0.5,
                 y + math.sin(a) * length * 0.5 + i * 2, length, size * 0.62,
                 a)
    a = 0.7 - flap
    a = a if side > 0 else math.pi - a
    c.plush(c.oval(x + math.cos(a) * size * 0.55,
                   y + math.sin(a) * size * 0.55, size * 0.75, size * 0.45, a),
            tone, 4)


def comb(c, x, y, count, t):
    """Cresta de monedas."""
    order = sorted(range(count), key=lambda i: -abs(i - (count - 1) / 2))
    for i in order:
        u = i - (count - 1) / 2
        jig = math.sin(t * TAU * 2 + i) * 0.9
        r = 7.5 - abs(u) * 1.2
        cx, cy = x + u * 8.5, y + abs(u) * 3.6 + jig
        c.part(c.oval(cx, cy, r, r), GOLD[0], GOLD[3], 1.3, GOLD[1], GOLD[2],
               3)
        c.part(c.oval(cx, cy, r * 0.5, r * 0.5), GOLD[1])
        c.part(c.oval(cx, cy, r * 0.32, r * 0.32), GOLD[0])


def shell_bottom(c, y, half):
    teeth = [(CX - half + i * half / 3, y - (9 if i % 2 else 0))
             for i in range(7)]
    c.part(c.poly(teeth + [(CX + half, y + 8), (CX + half * 0.78, GROUND - 5),
                           (CX + half * 0.35, GROUND + 1),
                           (CX - half * 0.35, GROUND + 1),
                           (CX - half * 0.78, GROUND - 5),
                           (CX - half, y + 8)]), SHELL[0], LINE, 1.5,
           SHELL[1], SHELL[2], 8)


def emblem(c, x, y, r):
    c.part(c.oval(x, y, r, r), SHELL[1])
    c.part(c.oval(x, y, r * 0.78, r * 0.78), SHELL[2])
    u = r * 0.24
    path = [(u * 1.5, -u * 1.5), (-u * 1.2, -u * 1.5), (-u * 1.2, 0),
            (u * 1.2, 0), (u * 1.2, u * 1.5), (-u * 1.5, u * 1.5)]
    for a, b in zip(path, path[1:]):
        c.line([(x + a[0], y + a[1]), (x + b[0], y + b[1])], LINE, 1.8)
    c.line([(x, y - u * 2.6), (x, y + u * 2.6)], LINE, 1.5)


def egg(c, x, y, rx, ry, angle=0.0):
    points = []
    for i in range(60):
        a = i / 60 * TAU
        px, py = math.cos(a) * rx, math.sin(a) * ry
        if py < 0:
            px *= 1 + 0.22 * py / ry
        points.append((x + px * math.cos(angle) - py * math.sin(angle),
                       y + px * math.sin(angle) + py * math.cos(angle)))
    c.part(c.poly(points), SHELL[0], LINE, 1.6, SHELL[1], SHELL[2], 12)


def labelled(image, words, bar=38):
    out = Image.new("RGB", (image.width, image.height + bar), (8, 10, 24))
    out.paste(image, (0, 0))
    ImageDraw.Draw(out).text(
        (image.width // 2, image.height + bar // 2), words,
        fill=(244, 246, 255), font=ImageFont.truetype("arial.ttf", 22),
        anchor="mm")
    return out
