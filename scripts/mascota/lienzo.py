"""Lienzo con bordes suaves para dibujar la mascota.

Las coordenadas son pixeles de la placa; se dibuja a mayor tamano y se
reduce.
"""
import math

from PIL import Image, ImageChops, ImageDraw, ImageFilter

W, H = 172, 150


S = 4


CX, GROUND = 86, 134


FRAME_MS = 70


TAU = math.tau


BG = (24, 32, 68)


WHITE = (255, 255, 255)


GOLD = ((255, 204, 74), (232, 160, 34), (255, 240, 168), (140, 88, 18))


class Canvas:
    """Coordenadas en pixeles de la placa; `pose` mueve al personaje."""

    def __init__(self):
        self.image = Image.new("RGB", (W * S, H * S), BG)
        self.reset()

    def reset(self):
        self.k, self.squash, self.hop, self.dx = 1.0, 0.0, 0.0, 0.0

    def pose(self, k=1.0, squash=0.0, hop=0.0, dx=0.0):
        self.k, self.squash, self.hop, self.dx = k, squash, hop, dx

    def at(self, x, y):
        sx = self.k * (1 + self.squash * 0.8)
        sy = self.k * (1 - self.squash)
        return ((CX + (x - CX) * sx + self.dx) * S,
                (GROUND + (y - GROUND) * sy - self.hop) * S)

    # -- formas: devuelven una funcion que las pinta en una mascara
    def oval(self, x, y, rx, ry, angle=0.0):
        points = []
        ca, sa = math.cos(angle), math.sin(angle)
        for i in range(60):
            a = i / 60 * TAU
            px, py = math.cos(a) * rx, math.sin(a) * ry
            points.append(self.at(x + px * ca - py * sa,
                                  y + px * sa + py * ca))
        return lambda d: d.polygon(points, fill=255)

    def curve(self, points):
        """Poligono suave que pasa cerca de los puntos de control."""
        out = []
        n = len(points)
        for i in range(n):
            p0, p1, p2, p3 = (points[(i + j - 1) % n] for j in range(4))
            for step in range(10):
                t = step / 10
                out.append(tuple(
                    0.5 * (2 * p1[c] + (p2[c] - p0[c]) * t
                           + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * t * t
                           + (3 * p1[c] - p0[c] - 3 * p2[c] + p3[c]) * t ** 3)
                    for c in range(2)))
        pts = [self.at(*p) for p in out]
        return lambda d: d.polygon(pts, fill=255)

    def stroke(self, points, start, end=None):
        """Trazo grueso a lo largo de una curva de Bezier."""
        end = start if end is None else end
        dots = []
        for i in range(41):
            u = i / 40
            work = list(points)
            while len(work) > 1:
                work = [(a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u)
                        for a, b in zip(work, work[1:])]
            dots.append((work[0], start + (end - start) * u))

        def paint(d):
            for (x, y), r in dots:
                self.oval(x, y, r, r)(d)
        return paint

    def part(self, shapes, color, line=None, width=1.6, shade=None,
             light=None, depth=7):
        """Une varias formas con contorno, sombra abajo y brillo arriba."""
        mask = Image.new("L", self.image.size, 0)
        draw = ImageDraw.Draw(mask)
        for shape in shapes if isinstance(shapes, list) else [shapes]:
            shape(draw)
        bounds = mask.getbbox()
        if not bounds:
            return
        pad = int(depth * S + width * S * 2) + 4
        region = (max(0, bounds[0] - pad), max(0, bounds[1] - pad),
                  min(mask.width, bounds[2] + pad),
                  min(mask.height, bounds[3] + pad))
        small = mask.crop(region)
        target = self.image.crop(region)
        if line:
            grown = small.filter(ImageFilter.GaussianBlur(width * S * 0.7))
            grown = grown.point(lambda v: 255 if v > 22 else 0)
            target.paste(line, mask=ImageChops.lighter(grown, small))
        target.paste(color, mask=small)
        for tone, sx, sy in ((shade, -depth * 0.35, -depth),
                             (light, depth * 0.45, depth * 0.8)):
            if not tone:
                continue
            moved = Image.new("L", small.size, 0)
            moved.paste(small, (int(sx * S), int(sy * S)))
            rim = ImageChops.darker(small, ImageChops.invert(moved))
            rim = rim.filter(ImageFilter.GaussianBlur(S * 1.6))
            target.paste(tone, mask=ImageChops.darker(rim, small))
        self.image.paste(target, region[:2])

    def line(self, points, color, width=1.5):
        self.part(self.stroke(points, width / 2), color)

    def soft(self, x, y, rx, ry, color, strength=170):
        """Mancha difuminada (mejillas, sombras)."""
        mask = Image.new("L", self.image.size, 0)
        self.oval(x, y, rx, ry)(ImageDraw.Draw(mask))
        mask = mask.filter(ImageFilter.GaussianBlur(S * 1.8))
        mask = mask.point(lambda v: v * strength // 255)
        self.image.paste(color, mask=mask)

    def result(self):
        small = self.image.resize((W, H), Image.LANCZOS)
        return small.resize((W * 2, H * 2), Image.BICUBIC)


def coin(c, x, y, r=11, spin=0.0):
    saved = (c.k, c.squash, c.hop, c.dx)
    c.reset()
    rx = max(2.5, r * abs(math.cos(spin)))
    c.part(c.oval(x, y, rx, r), GOLD[0], GOLD[3], 1.2, GOLD[1], GOLD[2], 4)
    if rx > r * 0.6:
        c.part(c.oval(x, y, rx * 0.68, r * 0.68), GOLD[1])
        c.part(c.oval(x, y, rx * 0.55, r * 0.55), GOLD[0])
        u = r * 0.2
        path = [(u * 1.5, -u * 1.5), (-u * 1.2, -u * 1.5), (-u * 1.2, 0),
                (u * 1.2, 0), (u * 1.2, u * 1.5), (-u * 1.5, u * 1.5)]
        for (ax, ay), (bx, by) in zip(path, path[1:]):
            c.line([(x + ax, y + ay), (x + bx, y + by)], GOLD[3], 1.5)
        c.line([(x, y - u * 2.7), (x, y + u * 2.7)], GOLD[3], 1.3)
    c.pose(*saved)


def sparkle(c, x, y, r, color=GOLD[2]):
    saved = (c.k, c.squash, c.hop, c.dx)
    c.reset()
    pts = [(x, y - r), (x + r * 0.22, y - r * 0.22), (x + r, y),
           (x + r * 0.22, y + r * 0.22), (x, y + r),
           (x - r * 0.22, y + r * 0.22), (x - r, y),
           (x - r * 0.22, y - r * 0.22)]
    mapped = [c.at(*p) for p in pts]
    c.part(lambda d: d.polygon(mapped, fill=255), color)
    c.pose(*saved)


def ease(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3 - 2 * u)


def row(cells, cols=None):
    cols = cols or len(cells)
    cw, ch = cells[0].size
    rows = math.ceil(len(cells) / cols)
    out = Image.new("RGB", (cols * cw + (cols - 1) * 6, rows * ch),
                    (8, 10, 24))
    for i, cell in enumerate(cells):
        out.paste(cell, ((i % cols) * (cw + 6), (i // cols) * ch))
    return out


def save_gif(images, path):
    images[0].save(path, save_all=True, append_images=images[1:],
                   duration=FRAME_MS, loop=0)
