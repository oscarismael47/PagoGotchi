"""Escenas animadas del pato, al estilo de las del delfin de Flipper Zero.

    py scripts/mascota/pato_escenas.py

Cada escena es una actividad de PagoGotchi con el pato interactuando con su
entorno. Escribe GIFs y hojas en salida/pato/escenas/. Es un boceto.
"""
import math
import random

from PIL import Image, ImageDraw

import pato_boceto as pb
from pato_boceto import H, INK, S, TAU, W, font, frame

OUT = pb.OUT / "escenas"
LEVEL = 6


class G:
    """Dibuja en coordenadas logicas (172 x 150) sobre un lienzo al doble."""

    def __init__(self, img):
        self.d = ImageDraw.Draw(img, "RGBA")

    @staticmethod
    def _p(points):
        return [(x * 2, y * 2) for x, y in points]

    def rect(self, x0, y0, x1, y1, fill=None, line=None, w=1.2, r=0):
        box = (x0 * 2, y0 * 2, x1 * 2, y1 * 2)
        if r:
            self.d.rounded_rectangle(box, r * 2, fill=fill, outline=line,
                                     width=int(w * 2))
        else:
            self.d.rectangle(box, fill=fill, outline=line, width=int(w * 2))

    def ell(self, x0, y0, x1, y1, fill=None, line=None, w=1.2):
        self.d.ellipse((x0 * 2, y0 * 2, x1 * 2, y1 * 2), fill=fill,
                       outline=line, width=int(w * 2))

    def poly(self, pts, fill=None, line=None, w=1.2):
        self.d.polygon(self._p(pts), fill=fill)
        if line:
            self.d.line(self._p(pts + [pts[0]]), fill=line, width=int(w * 2),
                        joint="curve")

    def line(self, pts, fill, w=1.2):
        self.d.line(self._p(pts), fill=fill, width=max(1, int(w * 2)),
                    joint="curve")

    def arc(self, box, a0, a1, fill, w=1.2):
        x0, y0, x1, y1 = box
        self.d.arc((x0 * 2, y0 * 2, x1 * 2, y1 * 2), a0, a1, fill=fill,
                   width=int(w * 2))

    def text(self, x, y, s, size, fill=(255, 255, 255), anchor="la"):
        self.d.text((x * 2, y * 2), s, fill=fill, font=font(size * 2),
                    anchor=anchor)


def sky(g, top, bottom, y1):
    for y in range(0, int(y1), 2):
        t = y / y1
        c = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3))
        g.rect(0, y, W, y + 2, c)


def at(dk, x, y):
    px, py = dk.at(x, y)
    return px / S, py / S


def scene(p, bg, fg=None, f=0, level=LEVEL):
    img = Image.new("RGBA", (W * 2, H * 2), (0, 0, 0, 255))
    g = G(img)
    bg(g, f)
    dk = pb.duck(level, p)
    img.alpha_composite(dk.result(2))
    if fg:
        fg(g, f, dk)
    return img.resize((W, H), Image.LANCZOS).convert("RGB")


def bubble(g, x0, y0, x1, y1, lines, size=10, fill=(255, 255, 255, 235)):
    g.rect(x0, y0, x1, y1, fill, INK, 1.2, r=5)
    for i, text in enumerate(lines):
        g.text((x0 + x1) / 2, y0 + 3 + i * (size + 1), text, size, INK, "ma")


# ---------------------------------------------------------------- Escenas

def nadar(n=24):
    def bg(g, f):
        sky(g, (120, 200, 240), (196, 232, 250), 100)
        g.ell(130, 14, 152, 36, (255, 226, 90), None)
        for i in range(8):
            a = i / 8 * TAU + f * 0.08
            g.line([(141 + math.cos(a) * 15, 25 + math.sin(a) * 15),
                    (141 + math.cos(a) * 21, 25 + math.sin(a) * 21)],
                   (255, 226, 90), 1.4)
        g.ell(104, 78, 168, 98, (240, 208, 140), INK)
        g.line([(138, 86), (141, 66), (137, 48)], (130, 84, 44), 3)
        for a in (-2.7, -2.0, -1.2, -0.5, 0.2):
            g.line([(137, 48), (137 + math.cos(a) * 17,
                                48 + math.sin(a) * 11 + 8)], (60, 160, 80), 3)
        g.rect(0, 88, W, H, (70, 150, 210))

    def fg(g, f, dk):
        pts = [(x, 98 + 2.2 * math.sin(x / 7 + f * 0.55))
               for x in range(0, W + 6, 6)]
        g.poly(pts + [(W, H), (0, H)], (58, 134, 200, 215))
        g.line(pts, (210, 238, 255), 1.6)
        for i in range(3):
            y = 112 + i * 14
            g.line([(10 + i * 30 + 6 * math.sin(f * .4 + i), y),
                    (34 + i * 30 + 6 * math.sin(f * .4 + i), y)],
                   (150, 200, 240), 1.4)
        bubble(g, 4, 6, 80, 36, ["Me encanta", "mi vida"])
    return [scene({"kk": 1.15, "hop": -32, "dx": -2 + 2 * math.sin(f * .26),
                   "eyes": "happy", "cheeks": True,
                   "hy": 1.5 * math.sin(f * .26)}, bg, fg, f)
            for f in range(n)]


def calcular(n=24):
    def bg(g, f):
        g.rect(0, 0, W, H, (88, 98, 142))
        g.rect(0, 118, W, H, (122, 86, 58), INK)
        g.rect(4, 30, 78, 90, (226, 218, 192), INK, 1.6, r=4)
        g.rect(10, 36, 72, 82, (22, 34, 40), INK)
        for i in range(5):
            y = 40 + ((i * 10 - f * 1.2) % 50)
            if 38 < y < 76:
                g.text(14, y, "$" + str(1250 + i * 375), 8, (110, 240, 150))
        g.rect(30, 90, 52, 100, (200, 192, 166), INK)
        g.rect(8, 104, 82, 118, (210, 210, 220), INK, r=2)
        for i in range(10):
            g.rect(12 + i * 7, 108, 17 + i * 7, 112, (150, 150, 170))
    return [scene({"kk": 1.3, "hop": -46, "dx": 36, "look": (-0.9, 0.3),
                   "wl": 0.55 + 0.35 * math.sin(f * 1.1),
                   "hy": 1 * math.sin(f * .5)}, bg, None, f)
            for f in range(n)]


def trabajar(n=24):
    def bg(g, f):
        g.rect(0, 0, W, H, (214, 202, 172))
        g.rect(4, 16, 44, 106, (150, 106, 70), INK, 1.4)
        cols = [(214, 70, 70), (70, 130, 210), (90, 180, 100), (240, 190, 60)]
        for row in range(3):
            g.rect(6, 18 + row * 29, 42, 44 + row * 29, (120, 80, 50))
            for i in range(6):
                g.rect(8 + i * 6, 22 + row * 29, 13 + i * 6, 44 + row * 29,
                       cols[(i + row) % 4], INK, 0.8)
        g.rect(120, 16, 164, 56, (255, 255, 255), INK, 1.6)
        for i, h in enumerate((10, 18, 14, 26)):
            g.rect(127 + i * 8, 50 - h, 132 + i * 8, 50, (240, 130, 50), INK,
                   .8)
        g.rect(138, 96, 156, 118, (196, 106, 70), INK)
        for a in (-1.0, -0.3, 0.4):
            g.ell(143 + a * 14, 74 + abs(a) * 6, 151 + a * 14,
                  100 + abs(a) * 4, (70, 160, 86), INK, 1)
        g.rect(0, 112, W, H, (130, 92, 62), INK)
        g.rect(52, 118, 112, 146, (250, 250, 250), INK)

    def fg(g, f, dk):
        x = 62 + (f % 12) * 3
        g.line([(56, 126), (x, 126)], (60, 70, 110), 1.2)
        g.line([(56, 133), (86, 133)], (190, 196, 210), 1.2)
        g.line([(56, 140), (74, 140)], (190, 196, 210), 1.2)
    return [scene({"kk": 1.2, "hop": -40, "dx": 0, "look": (0, 0.9),
                   "hy": 2 + 1.5 * math.sin(f * .52),
                   "wr": 0.45 + 0.1 * math.sin(f * 1.3)}, bg, fg, f)
            for f in range(n)]


def llorar(n=24):
    rng = random.Random(3)
    drops = [(rng.randint(0, W), rng.randint(0, H), rng.randint(5, 10))
             for _ in range(26)]

    def bg(g, f):
        g.rect(0, 0, W, H, (66, 82, 122))
        for x, y, ln in drops:
            yy = (y + f * 9) % (H + 12) - 6
            xx = x - (yy * 0.25)
            g.line([(xx, yy), (xx - ln * .25, yy + ln)], (170, 200, 240), 1)
        g.rect(0, 128, W, H, (52, 70, 108))

    def fg(g, f, dk):
        for sx in (-12, 12):
            ex, ey = at(dk, 86 + sx, 46)
            for i in range(2):
                t = ((f + i * 5) % 12) / 12
                g.ell(ex - 1.6, ey + 6 + t * 26, ex + 1.6, ey + 11 + t * 26,
                      (130, 200, 255), None)
        bubble(g, 4, 98, 74, 124, ["Te extraño"], 11, (230, 234, 240, 235))
    return [scene({"kk": 1.3, "hop": -46, "dx": 22, "eyes": "worry",
                   "look": (0, 0.6), "hy": 5, "gape": 0}, bg, fg, f)
            for f in range(n)]


def enojado(n=24):
    def bg(g, f):
        g.rect(0, 0, W, H, (152, 72, 62))
        for row in range(0, 12):
            y = row * 13
            g.line([(0, y), (W, y)], (112, 48, 44), 1.4)
            for x in range((row % 2) * 12, W, 24):
                g.line([(x, y), (x, y + 13)], (112, 48, 44), 1.4)

    def fg(g, f, dk):
        hx, hy = at(dk, 86, 22)
        for i in range(3):
            t = ((f + i * 5) % 15) / 15
            for sx in (-1, 1):
                r = 3 + 5 * t
                g.ell(hx + sx * (32 + t * 8) - r, hy + 14 - t * 30 - r,
                      hx + sx * (32 + t * 8) + r, hy + 14 - t * 30 + r,
                      (255, 255, 255, int(220 * (1 - t))), None)
        vx, vy = hx + 22, hy + 3
        for a, b in (((-4, -4), (4, 4)), ((-4, 4), (4, -4))):
            g.line([(vx + a[0], vy + a[1]), (vx + b[0], vy + b[1])],
                   (220, 30, 40), 2)
        if f % 6 < 3:
            g.text(14, 20, "¡PUM!", 14, (255, 220, 80))
    return [scene({"kk": 1.3, "hop": -46, "dx": -6 + (3 if f % 4 < 2 else -3),
                   "eyes": "angry", "look": (0, 0.1), "gape": 3,
                   "wr": 0.9 if f % 6 < 3 else 0.1,
                   "hy": 1}, bg, fg, f)
            for f in range(n)]


def adios(n=28):
    def bg(g, f):
        g.rect(0, 0, W, H, (224, 210, 186))
        g.rect(0, 118, W, H, (166, 134, 104), INK)
        g.rect(112, 22, 164, 118, (252, 246, 200), INK, 2)
        g.rect(112, 22, 124, 118, (170, 120, 80), INK, 1.6)
        g.rect(8, 92, 40, 118, (196, 106, 70), INK)
        g.rect(20, 66, 28, 94, (70, 160, 86), INK)
        g.rect(12, 76, 20, 88, (70, 160, 86), INK)
        g.rect(46, 100, 100, 122, (250, 250, 244), INK, 1.4)
        g.text(73, 106, "Adiós.", 12, INK, "ma")

    u = lambda f: min(1, f / (n - 4))
    return [scene({"kk": 1.0 - 0.3 * u(f), "dx": -20 + 98 * u(f),
                   "hop": 2.5 * abs(math.sin(f * .7)), "hat": True,
                   "case": True, "wl": 0.4 * math.sin(f * 0.7) + 0.5,
                   "eyes": "idle", "look": (0.5, 0)}, bg, None, f)
            for f in range(n)]


def escuchar(n=24):
    def bg(g, f):
        g.rect(0, 0, W, H, (22, 62, 74))
        g.rect(0, 130, W, H, (14, 44, 54))
        g.line([(28, 134), (28, 108)], (170, 180, 190), 3)
        g.ell(4, 78, 52, 114, (214, 220, 228), INK, 1.4)
        g.line([(28, 96), (46, 84)], (170, 180, 190), 2)
        g.ell(43, 81, 49, 87, (255, 90, 90), None)
        for i in range(3):
            r = 14 + ((f * 2 + i * 12) % 36)
            g.arc((28 - r, 98 - r, 28 + r, 98 + r), -50, 40,
                  (150, 230, 240, int(255 * (1 - r / 52))), 1.6)
        g.text(86, 4, "Esperando pago", 11, (190, 240, 250), "ma")

    def fg(g, f, dk):
        l = at(dk, 86 - 36, 40)
        r = at(dk, 86 + 36, 40)
        top = at(dk, 86, 12)
        g.arc((l[0], top[1] - 6, r[0], top[1] + 62), 180, 360, (60, 64, 80), 3)
        for c in (l, r):
            g.rect(c[0] - 5, c[1] - 9, c[0] + 5, c[1] + 9, (60, 64, 80), INK,
                   1.2, r=3)
    return [scene({"kk": 1.25, "hop": -42, "dx": 34, "look": (-0.9, 0.1),
                   "hy": 1 * math.sin(f * .5), "eyes": "idle"}, bg, fg, f)
            for f in range(n)]


def buscar(n=28):
    def bg(g, f):
        g.rect(0, 0, W, H, (232, 236, 246))
        for x in range(0, W, 12):
            g.line([(x, 0), (x, H)], (214, 220, 236), 1)
        for y in range(0, H, 12):
            g.line([(0, y), (W, y)], (214, 220, 236), 1)
        for i in range(5):
            x = 6 + i * 32
            g.rect(x, 100, x + 26, 138, (255, 255, 255), INK, 1)
            g.line([(x + 4, 108), (x + 22, 108)], (170, 176, 196), 1.2)
            g.line([(x + 4, 114), (x + 18, 114)], (170, 176, 196), 1.2)
            g.ell(x + 8, 120, x + 18, 130, (255, 204, 74), (140, 88, 18), 1)

    def fg(g, f, dk):
        cx = 36 + 30 * math.sin(f / n * TAU)
        cy = 112
        g.line([(cx + 12, cy + 12), (cx + 30, cy + 30)], (150, 96, 40), 4)
        g.ell(cx - 15, cy - 15, cx + 15, cy + 15, (190, 226, 255, 120),
              (240, 200, 90), 2.4)
        g.ell(cx - 7, cy - 7, cx + 7, cy + 7, (255, 204, 74), (140, 88, 18),
              1.4)
    return [scene({"kk": 1.25, "hop": -40, "dx": 36,
                   "look": (-0.9 + 0.5 * math.sin(f / n * TAU), 0.6),
                   "wl": 0.6}, bg, fg, f)
            for f in range(n)]


def soldar(n=24):
    rng = random.Random(5)

    def bg(g, f):
        g.rect(0, 0, W, H, (54, 60, 88))
        for x in range(8, W, 14):
            for y in range(8, 90, 14):
                g.ell(x - 1, y - 1, x + 1, y + 1, (90, 98, 130), None)
        g.line([(110, 24), (150, 52)], (190, 196, 210), 5)
        g.ell(104, 16, 122, 34, (190, 196, 210), INK, 1.2)
        g.rect(0, 124, W, H, (116, 84, 60), INK)
        g.rect(84, 112, 156, 132, (40, 130, 90), INK, 1.4)
        for i in range(4):
            g.rect(92 + i * 16, 117, 102 + i * 16, 127, (30, 34, 44), INK, 1)

    def fg(g, f, dk):
        g.line([(66, 108), (92, 116)], (210, 210, 220), 3)
        g.line([(92, 116), (98, 118)], (255, 160, 60), 2)
        for i in range(6):
            a = rng.random() * TAU + f
            r = 3 + (f * 2 + i * 3) % 9
            g.ell(98 + math.cos(a) * r - 1, 116 + math.sin(a) * r - 1,
                  98 + math.cos(a) * r + 1, 116 + math.sin(a) * r + 1,
                  (255, 220, 90), None)
        for sx in (-12, 12):
            cx, cy = at(dk, 86 + sx, 44)
            g.ell(cx - 9, cy - 9, cx + 9, cy + 9, (120, 200, 255, 110),
                  (240, 190, 40), 2.2)
        a, b = at(dk, 86 - 12, 44), at(dk, 86 + 12, 44)
        g.line([(a[0] + 9, a[1]), (b[0] - 9, b[1])], (240, 190, 40), 2)
    return [scene({"kk": 1.3, "hop": -46, "dx": -16, "look": (0.7, 0.8),
                   "wl": 0.5 + 0.1 * math.sin(f), "hy": 2}, bg, fg, f)
            for f in range(n)]


def pc(n=24):
    def bg(g, f):
        sky(g, (140, 190, 236), (196, 224, 246), H)
        g.rect(92, 102, 170, 120, (200, 204, 216), INK, 1.5, r=3)
        g.rect(100, 46, 164, 104, (60, 70, 96), INK, 1.8, r=4)
        g.rect(105, 51, 159, 99, (250, 224, 232), INK, 1)
        blink = f % 12 in (0, 1)
        for sx in (118, 146):
            if blink:
                g.line([(sx - 5, 72), (sx + 5, 72)], INK, 1.6)
            else:
                g.ell(sx - 6, 62, sx + 6, 80, (255, 255, 255), INK, 1.4)
                g.ell(sx - 3, 68, sx + 3, 77, INK, None)
        g.ell(108, 80, 118, 86, (255, 130, 150, 190), None)
        g.ell(148, 80, 158, 86, (255, 130, 150, 190), None)
        g.line([(128, 84), (132, 88), (136, 84)], INK, 1.4)
        g.text(86, 6, "Conectar a la PC", 11, (30, 50, 90), "ma")

    def fg(g, f, dk):
        a = at(dk, 86 - 38, 100)
        g.line([a, (a[0] - 10, a[1] + 16), (60, 138), (94, 130), (96, 112)],
               (60, 66, 80), 2)
        g.rect(92, 108, 100, 116, (200, 204, 216), INK, 1.2)
        l = at(dk, 86 - 13, 44)
        r = at(dk, 86 + 13, 44)
        g.rect(l[0] - 11, l[1] - 6, l[0] + 3, l[1] + 7, (24, 24, 32), None,
               r=4)
        g.rect(r[0] - 3, r[1] - 6, r[0] + 11, r[1] + 7, (24, 24, 32), None,
               r=4)
        g.line([(l[0] + 2, l[1] - 2), (r[0] - 2, r[1] - 2)], (24, 24, 32), 2)
        g.line([(l[0] - 7, l[1] - 3), (l[0] - 3, l[1] - 3)],
               (255, 255, 255, 150), 1.4)
    return [scene({"kk": 1.2, "hop": -36, "dx": -24, "look": (0.8, 0),
                   "eyes": "idle", "cheeks": True,
                   "wl": 0.3 + 0.1 * math.sin(f * .5)}, bg, fg, f)
            for f in range(n)]


def pagado(n=24):
    def bg(g, f):
        sky(g, (50, 34, 100), (96, 54, 130), H)
        for i in range(14):
            a = i / 14 * TAU + f * 0.07
            g.poly([(86, 62), (86 + math.cos(a - .07) * 120,
                               62 + math.sin(a - .07) * 120),
                    (86 + math.cos(a + .07) * 120,
                     62 + math.sin(a + .07) * 120)],
                   (255, 214, 90, 40 if i % 2 else 22))
        rng = random.Random(7)
        for i in range(24):
            x = rng.randint(0, W)
            y = (rng.randint(0, H) + f * (3 + i % 4)) % H
            col = [(255, 120, 140), (120, 220, 255), (255, 220, 90),
                   (140, 240, 150)][i % 4]
            g.rect(x, y, x + 3, y + 5, col)

    def fg(g, f, dk):
        cx, cy = 86, 20 + 3 * math.sin(f * .5)
        spin = f * 0.5
        rx = max(4, 17 * abs(math.cos(spin)))
        g.ell(86 - rx, cy - 17, 86 + rx, cy + 17, (255, 204, 74),
              (140, 88, 18), 2)
        if rx > 10:
            g.text(86, cy, "$", 18, (140, 88, 18), "mm")
        g.rect(46, 128, 126, 146, (70, 190, 110), INK, 1.4, r=9)
        g.text(86, 137, "¡Pagado!", 13, (255, 255, 255), "mm")
    return [scene({"kk": 0.92, "hop": 3 * abs(math.sin(f * .4)) + 6,
                   "eyes": "happy", "cheeks": True, "gape": 5,
                   "wl": 0.95, "wr": 0.95}, bg, fg, f)
            for f in range(n)]


SCENES = [("nadar", "Nadando", "meta cumplida / inicio contento", nadar),
          ("calcular", "Calculando", "pantallas de monto", calcular),
          ("trabajar", "Trabajando", "historial y reportes", trabajar),
          ("llorar", "Llorando", "hambre / sin cobros", llorar),
          ("enojado", "Enojado", "error o cobro rechazado", enojado),
          ("adios", "Adios", "mucho tiempo sin cobrar", adios),
          ("escuchar", "Escuchando", "esperando el pago por LoRa", escuchar),
          ("buscar", "Buscando", "conciliar con Pey", buscar),
          ("soldar", "Soldando", "ajustes", soldar),
          ("pc", "Conectar a la PC", "copiar animaciones por USB", pc),
          ("pagado", "Pagado", "pago confirmado", pagado)]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    rows = {}
    for key, title, use, fn in SCENES:
        frames = fn()
        pb.save_gif(frames, OUT / f"{key}.gif")
        rows[key] = (title, use, frames)
    for name, keys in (("hoja_escenas_1.png", [s[0] for s in SCENES[:6]]),
                       ("hoja_escenas_2.png", [s[0] for s in SCENES[6:]])):
        images, labels = [], []
        for key in keys:
            title, use, frames = rows[key]
            for i in range(4):
                images.append(frames[int(i * (len(frames) - 1) / 3)])
                labels.append(f"{title}: {use}" if i == 0 else "")
        pb.sheet(images, labels, 4, 1, "Escenas del pato").save(OUT / name)
    print("Listo:", OUT)


if __name__ == "__main__":
    main()
