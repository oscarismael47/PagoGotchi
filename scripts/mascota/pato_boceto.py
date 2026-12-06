"""Boceto de Gotchi como pato: 10 evoluciones y animaciones clave.

    py scripts/mascota/pato_boceto.py

Escribe en scripts/mascota/salida/pato/ hojas PNG y GIF para revisarlos. Es
solo un boceto: todavia no genera los .pgc ni toca la aplicacion. Requiere
Pillow. Se dibuja a 172 x 150 (el tamano de la placa), con 4x de suavizado.
"""
import math
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

W, H, S = 172, 150, 4
CX, GROUND = 86, 132
PANEL = (22, 29, 63)
INK = (28, 28, 36)
WHITE = (250, 250, 252)
WHITE_SHADE = (212, 218, 228)
ORANGE = (255, 166, 38)
ORANGE_DARK = (214, 92, 18)
YELLOW = (255, 214, 72)
YELLOW_SHADE = (236, 168, 36)
GOLD = (255, 204, 74)
RED = (226, 64, 74)
OUT = Path(__file__).resolve().parent / "salida" / "pato"
TAU = math.tau

# nivel: (nombre, escala, cabeza, pico, color, sombra, accesorio)
LEVELS = {
    1: ("Huevo", 1.0, 1, 1, (255, 244, 214), (232, 206, 160), ""),
    2: ("Patito recien nacido", 0.62, 1.28, 0.55, YELLOW, YELLOW_SHADE, ""),
    3: ("Patito", 0.74, 1.2, 0.7, YELLOW, YELLOW_SHADE, "rizo"),
    4: ("Patito con alas", 0.84, 1.12, 0.82, (255, 236, 150), (232, 196, 96),
        "rizo"),
    5: ("Pato joven", 0.92, 1.06, 0.92, (250, 246, 220), (214, 206, 170),
        "rizo"),
    6: ("Pato", 1.0, 1.0, 1.0, WHITE, WHITE_SHADE, "rizo"),
    7: ("Pato con bufanda", 1.0, 1.0, 1.0, WHITE, WHITE_SHADE, "bufanda"),
    8: ("Pato vendedor", 1.0, 1.0, 1.0, WHITE, WHITE_SHADE, "delantal"),
    9: ("Pato de negocios", 1.02, 1.0, 1.0, WHITE, WHITE_SHADE, "sombrero"),
    10: ("Pato dorado", 1.06, 1.0, 1.0, (255, 242, 196), (240, 206, 120),
         "corona"),
}


def font(size):
    for name in ("arial.ttf", "segoeui.ttf", "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def smooth(points, closed=True, steps=8):
    out, n = [], len(points)
    rng = range(n) if closed else range(n - 1)
    for i in rng:
        get = (lambda j: points[j % n]) if closed else (
            lambda j: points[min(max(j, 0), n - 1)])
        p0, p1, p2, p3 = get(i - 1), get(i), get(i + 1), get(i + 2)
        for s in range(steps):
            t = s / steps
            out.append(tuple(
                0.5 * (2 * p1[c] + (p2[c] - p0[c]) * t
                       + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * t * t
                       + (3 * p1[c] - p0[c] - 3 * p2[c] + p3[c]) * t ** 3)
                for c in range(2)))
    return out


class Duck:
    """Capa transparente; `pose` mueve y gira todo el cuerpo."""

    def __init__(self, k=1.0):
        self.img = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
        self.k, self.squash, self.hop, self.dx = k, 0.0, 0.0, 0.0
        self.angle = 0.0

    def pose(self, squash=0.0, hop=0.0, dx=0.0, angle=0.0):
        self.squash, self.hop, self.dx, self.angle = squash, hop, dx, angle

    def at(self, x, y):
        ca, sa = math.cos(self.angle), math.sin(self.angle)
        rx, ry = x - CX, y - GROUND
        x, y = CX + rx * ca - ry * sa, GROUND + rx * sa + ry * ca
        sx = self.k * (1 + self.squash * 0.7)
        sy = self.k * (1 - self.squash)
        return ((CX + (x - CX) * sx + self.dx) * S,
                (GROUND + (y - GROUND) * sy - self.hop) * S)

    def oval(self, x, y, rx, ry, ang=0.0):
        ca, sa = math.cos(ang), math.sin(ang)
        pts = []
        for i in range(48):
            a = i / 48 * TAU
            px, py = math.cos(a) * rx, math.sin(a) * ry
            pts.append(self.at(x + px * ca - py * sa, y + px * sa + py * ca))
        return pts

    def shape(self, points):
        return [self.at(*p) for p in points]

    def part(self, pts, color, line=INK, w=1.5, shade=None, depth=3.0,
             vol=False, tex=None):
        mask = Image.new("L", self.img.size, 0)
        ImageDraw.Draw(mask).polygon(pts, fill=255)
        box = mask.getbbox()
        if not box:
            return
        r = max(1, int(w * S * self.k * 0.6))
        pad = r * 2 + int(max(depth, 9) * S) + 6
        box = (max(0, box[0] - pad), max(0, box[1] - pad),
               min(mask.width, box[2] + pad), min(mask.height, box[3] + pad))
        m = mask.crop(box)
        tile = self.img.crop(box)
        if line:
            grown = m.filter(ImageFilter.MaxFilter(2 * r + 1))
            tile.paste(line, mask=grown)
        tile.paste(color, mask=m)
        if vol:  # volumen: sombra abajo a la derecha, luz arriba a la izquierda
            dark = tuple(int(c * f) for c, f in zip(color, (0.78, 0.76, 0.86)))
            lite = tuple(int(c + (255 - c) * 0.65) for c in color)
            for tone, sx, sy, alpha, blur in ((dark, -5, -10, 0.9, 2.6),
                                              (lite, 4, 6, 0.75, 1.6)):
                moved = ImageChops.offset(m, int(sx * S * self.k),
                                          int(sy * S * self.k))
                band = ImageChops.subtract(m, moved).filter(
                    ImageFilter.GaussianBlur(S * blur * self.k))
                band = ImageChops.darker(band, m).point(
                    lambda v, a=alpha: int(v * a))
                tile.paste(tone, mask=band)
        if shade:
            moved = ImageChops.offset(m, int(-depth * S * 0.5),
                                      int(-depth * S))
            band = ImageChops.subtract(m, moved).filter(
                ImageFilter.GaussianBlur(S * 0.9))
            tile.paste(shade, mask=ImageChops.darker(band, m))
        if tex:  # escamas de pluma que siguen al pato
            sp = max(6, int(tex[1] * S * self.k))
            ox = int(self.at(0, 0)[0] - box[0]) % sp
            oy = int(self.at(0, 0)[1] - box[1]) % sp
            pat = Image.new("L", m.size, 0)
            dr = ImageDraw.Draw(pat)
            for row, y in enumerate(range(-sp + oy, m.height + sp, sp)):
                for x in range(-sp + ox + (row % 2) * sp // 2,
                               m.width + sp, sp):
                    dr.arc((x - sp // 2, y - sp // 2, x + sp // 2,
                            y + sp // 2), 15, 165, fill=255,
                           width=max(1, S // 2))
            pat = ImageChops.multiply(pat, m).point(lambda v: int(v * .55))
            tile.paste(tex[0], mask=pat)
        self.img.paste(tile, box[:2])

    def stroke(self, points, color=INK, w=1.4, smooth_it=True):
        pts = smooth(points, False) if smooth_it else points
        mapped = [self.at(*p) for p in pts]
        mask = Image.new("L", self.img.size, 0)
        d = ImageDraw.Draw(mask)
        width = max(1, int(w * S * self.k))
        d.line(mapped, fill=255, width=width, joint="curve")
        for p in (mapped[0], mapped[-1]):
            d.ellipse((p[0] - width / 2, p[1] - width / 2,
                       p[0] + width / 2, p[1] + width / 2), fill=255)
        self.img.paste(color, mask=mask)

    def dot(self, x, y, r, color):
        self.part(self.oval(x, y, r, r), color, None)

    def result(self, scale=1):
        return self.img.resize((W * scale, H * scale), Image.LANCZOS)


# ------------------------------------------------------------------ Piezas
# Pato de frente con volumen, textura de pluma y detalles.

LINE = (28, 28, 36)
BILL = (255, 170, 34)
BILL_LIGHT = (255, 214, 96)
BILL_DARK = (226, 106, 14)
FOOT = (255, 168, 44)


def rot(points, angle, pivot):
    ca, sa = math.cos(angle), math.sin(angle)
    return [(pivot[0] + (x - pivot[0]) * ca - (y - pivot[1]) * sa,
             pivot[1] + (x - pivot[0]) * sa + (y - pivot[1]) * ca)
            for x, y in points]


def scaled(points, cx, cy, s):
    return [(cx + (x - cx) * s, cy + (y - cy) * s) for x, y in points]


def feather_tone(color, k=0.88):
    return tuple(int(c * k) for c in color)


def eye(d, x, y, r, mood, look, side):
    lx, ly = look
    if mood in ("happy", "sleep", "blink"):
        sign = {"happy": -1, "sleep": 1, "blink": 1}[mood]
        d.stroke([(x - r * 1.1, y - sign * 0.1 * r), (x, y + sign * r * 0.7),
                  (x + r * 1.1, y - sign * 0.1 * r)], LINE, 2.0)
        return
    if mood == "x":
        for a, b in (((-1, -1), (1, 1)), ((-1, 1), (1, -1))):
            d.stroke([(x + a[0] * r, y + a[1] * r),
                      (x + b[0] * r, y + b[1] * r)], LINE, 2.0, False)
        return
    px, py = x + lx * r * 0.45, y + ly * r * 0.45
    if mood == "wide":
        d.part(d.oval(x, y, r * 1.5, r * 1.6), (255, 255, 255), LINE, 1.6,
               vol=True)
    ry = r * (0.55 if mood == "sleepy" else 1.1)
    shift = (r * 1.1 - ry) * 0.6
    d.part(d.oval(px, py + shift, r * 0.95, ry), (110, 62, 34), LINE, 1.2)
    d.part(d.oval(px, py + shift, r * 0.66, ry * 0.7), (16, 12, 20), None)
    d.part(d.oval(px - r * 0.3, py - r * 0.4 + shift, r * 0.3, r * 0.34),
           (255, 255, 255), None)
    d.dot(px + r * 0.32, py + r * 0.4 + shift, r * 0.14, (255, 255, 255))
    if mood == "sleepy":
        d.stroke([(x - r, y - r * 0.2), (x + r, y - r * 0.2)], LINE, 1.6,
                 False)
    else:  # parpado superior
        d.stroke([(x - r * 1.0, y - r * 0.5), (x, y - r * 1.25),
                  (x + r * 1.0, y - r * 0.5)], LINE, 1.0)
    if mood == "worry":
        inner, outer = x - side * r * 1.1, x + side * r * 1.1
        d.stroke([(outer, y - r * 1.6), (inner, y - r * 2.4)], LINE, 1.6,
                 False)
    if mood == "angry":
        inner, outer = x - side * r * 1.1, x + side * r * 1.2
        d.stroke([(outer, y - r * 2.4), (inner, y - r * 1.3)], LINE, 2.2,
                 False)


def bill(d, x, y, size, gape):
    """Pico con borde claro, narinas y la punta mas dura (la "uña")."""
    s = size
    lower = [(x - 11 * s, y + 5 * s + gape), (x, y + 8 * s + gape * 1.3),
             (x + 11 * s, y + 5 * s + gape), (x + 8 * s, y + 11 * s + gape),
             (x, y + 12.5 * s + gape * 1.3), (x - 8 * s, y + 11 * s + gape)]
    if gape > 1.5:
        d.part(d.shape(smooth([(x - 13 * s, y + 3 * s),
                               (x + 13 * s, y + 3 * s),
                               (x + 9 * s, y + 7 * s + gape),
                               (x - 9 * s, y + 7 * s + gape)])),
               (140, 36, 50), None)
        d.part(d.oval(x, y + 7 * s + gape * .85, 6 * s, 2.4 * s),
               (255, 128, 138), None, vol=True)
    d.part(d.shape(smooth(lower)), BILL, LINE, 1.5, vol=True)
    upper = [(x - 20 * s, y - 1 * s), (x - 12 * s, y - 6 * s),
             (x, y - 8 * s), (x + 12 * s, y - 6 * s), (x + 20 * s, y - 1 * s),
             (x + 17 * s, y + 5 * s), (x, y + 6 * s), (x - 17 * s, y + 5 * s)]
    d.part(d.shape(smooth(upper)), BILL, LINE, 1.7, vol=True)
    d.part(d.oval(x, y - 2.6 * s, 11 * s, 2.6 * s), BILL_LIGHT, None)
    d.part(d.oval(x, y + 3.2 * s, 7 * s, 1.6 * s), BILL_DARK, None)  # nail
    for sx in (-1, 1):
        d.part(d.oval(x + sx * 4 * s, y - 4.5 * s, 1.2 * s, 0.7 * s, sx * .5),
               (150, 64, 12), None)
    d.stroke([(x - 17 * s, y + 4.5 * s), (x, y + 6.2 * s),
              (x + 17 * s, y + 4.5 * s)], LINE, 1.0)


def foot(d, x, y, side):
    """side -1: pie izquierdo (dedos hacia la izquierda), 1: derecho."""
    d.part(d.shape([(x - 3.5, y - 12), (x + 3.5, y - 12), (x + 3.5, y - 1),
                    (x - 3.5, y - 1)]), FOOT, LINE, 1.3, vol=True)
    base = [(5, -3), (-6, -2), (-17, 3), (-14, 6.5), (-8, 5), (-6, 9),
            (0, 8), (6, 4)]
    web = [(x - side * dx, y + dy) for dx, dy in base]
    d.part(d.shape(smooth(web, True, 4)), FOOT, LINE, 1.5, vol=True)
    for dx, dy in ((-15, 5.5), (-8, 8), (-1, 7)):
        d.stroke([(x - side * 3, y - 2), (x - side * dx, y + dy - 1)],
                 (196, 104, 16), 0.9, False)


def body(d, tone, shade):
    pear = [(70, 74), (60, 84), (53, 100), (55, 116), (66, 125), (86, 128),
            (106, 125), (117, 116), (119, 100), (112, 84), (102, 74),
            (86, 70)]
    d.part(d.shape(smooth(pear)), tone, LINE, 1.9, vol=True,
           tex=(feather_tone(tone, 0.80), 6))
    # plumon claro en el vientre
    d.part(d.oval(86, 106, 20, 16), feather_tone(tone, 1.0), None, vol=True)


def ruff(d, tone):
    """Plumas sueltas en el pecho, donde se junta con el cuello."""
    for i in range(5):
        x = 72 + i * 7.5
        y = 77 + 1.5 * math.sin(i * 1.9)
        d.part(d.shape(smooth([(x - 4, y - 2), (x, y - 4), (x + 4, y - 2),
                               (x + 1, y + 4), (x - 1, y + 4)])),
               tone, feather_tone(tone, 0.82), 0.7, vol=True)


def wing(d, flap, tone, shade, side, edge=None):
    """Ala plegada contra el costado, con las puntas de las plumas abajo."""
    pivot = (86 + side * 26, 86)
    pts = [(86 + side * 24, 84), (86 + side * 32, 90), (86 + side * 36, 102),
           (86 + side * 36, 114), (86 + side * 33, 122), (86 + side * 31, 116),
           (86 + side * 29, 124), (86 + side * 26, 117), (86 + side * 24, 121),
           (86 + side * 22, 110), (86 + side * 22, 98)]
    pts = rot(pts, side * flap, pivot)
    d.part(d.shape(smooth(pts, True, 3)), tone, LINE, 1.7, vol=True,
           tex=(feather_tone(tone, 0.78), 5))
    for a, b in (((28, 94), (33, 118)), ((26, 98), (28, 119)),
                 ((31, 97), (35, 110))):
        d.stroke(rot([(86 + side * a[0], a[1]), (86 + side * b[0], b[1])],
                     side * flap, pivot), feather_tone(tone, 0.55), 0.9,
                 False)
    if edge:
        d.part(d.oval(86 + side * 36, 123, 3, 3), edge, None)


def head(d, hx, hy, hs, tone, shade):
    shape = [(55, 52), (56, 36), (68, 22), (86, 17), (104, 22), (116, 36),
             (117, 52), (108, 63), (86, 69), (64, 63)]
    pts = scaled(shape, 86, 69, hs)
    pts = [(x - 86 + hx, y - 44 + hy) for x, y in pts]
    top = min(y for _, y in pts)
    tuft = [(hx - 9, top + 7), (hx - 14, top - 3), (hx - 6, top + 1),
            (hx - 3, top - 8), (hx + 3, top), (hx + 9, top - 6),
            (hx + 8, top + 7)]
    d.part(d.shape(tuft), tone, LINE, 1.5, vol=True)
    d.part(d.shape(smooth(pts)), tone, LINE, 1.9, vol=True,
           tex=(feather_tone(tone, 0.86), 4.5))
    return top


# --------------------------------------------------------------- Accesorios

def scarf(d, hx, hy, hs):
    y = hy + 24 * hs
    d.part(d.shape(smooth([(hx + 8, y + 2), (hx + 22, y + 8),
                           (hx + 22, y + 26), (hx + 12, y + 24),
                           (hx + 10, y + 12)])), (196, 44, 56), LINE, 1.4,
           vol=True)
    d.part(d.oval(hx, y, 22, 6.5), RED, LINE, 1.5, vol=True)


def apron(d):
    d.part(d.shape(smooth([(70, 96), (102, 96), (108, 118), (86, 125),
                           (64, 118)])), (70, 150, 220), LINE, 1.5, vol=True)
    d.part(d.oval(86, 108, 8, 8), GOLD, LINE, 1.2, vol=True)
    d.stroke([(82, 108), (90, 108)], (150, 96, 20), 1.0, False)
    d.stroke([(86, 103), (86, 113)], (150, 96, 20), 1.0, False)


def top_hat(d, hx, top):
    d.part(d.oval(hx, top + 5, 24, 5.5), (40, 42, 58), LINE, 1.5, vol=True)
    d.part(d.shape(smooth([(hx - 14, top + 4), (hx + 14, top + 4),
                           (hx + 13, top - 20), (hx - 13, top - 20)])),
           (40, 42, 58), LINE, 1.6, vol=True)
    d.part(d.shape([(hx - 14, top - 3), (hx + 14, top - 3), (hx + 14, top - 9),
                    (hx - 14, top - 9)]), GOLD, None, vol=True)


def crown(d, hx, top):
    pts = [(hx - 14, top + 6), (hx - 16, top - 13), (hx - 7, top - 5),
           (hx, top - 17), (hx + 7, top - 5), (hx + 16, top - 13),
           (hx + 14, top + 6)]
    d.part(d.shape(pts), GOLD, LINE, 1.5, vol=True)
    for px, py in ((hx - 16, top - 13), (hx, top - 17), (hx + 16, top - 13)):
        d.part(d.oval(px, py, 2.6, 2.6), RED, LINE, 0.8, vol=True)


def cape(d):
    d.part(d.shape(smooth([(60, 76), (112, 76), (132, 126), (40, 126)])),
           (190, 40, 72), LINE, 1.6, vol=True)


def sleep_cap(d, hx, top):
    d.part(d.shape(smooth([(hx - 26, top + 14), (hx - 10, top - 14),
                           (hx + 12, top - 16), (hx + 34, top + 4),
                           (hx + 22, top + 12), (hx, top + 8)])),
           (96, 190, 140), LINE, 1.5, vol=True)
    d.part(d.oval(hx + 34, top + 6, 4.5, 4.5), WHITE, LINE, 1.0, vol=True)


def egg(d, tone, shade, crack, peek):
    pts = []
    for i in range(60):
        a = i / 60 * TAU
        r = 1 + 0.1 * math.sin(a)  # mas puntiagudo arriba
        pts.append((86 + math.cos(a) * 29 * (1 - 0.08 * math.sin(a)),
                    94 + math.sin(a) * 36 * r))
    d.part(d.shape(pts), tone, LINE, 1.9, shade=shade, depth=6)
    for x, y in ((74, 100), (98, 108), (86, 118), (100, 90), (72, 84)):
        d.dot(x, y, 1.8, (240, 190, 140))
    if crack:
        z = [(62, 76), (72, 70), (79, 80), (88, 69), (96, 79), (104, 70),
             (112, 78)]
        if peek:
            d.part(d.shape(z + [(106, 62), (86, 58), (66, 62)]),
                   (255, 255, 240), LINE, 1.4)
            d.part(d.shape(smooth([(78, 62), (92, 58), (98, 64), (90, 67)])),
                   BILL, LINE, 1.1)
        d.stroke(z, LINE, 1.5, False)


# ------------------------------------------------------------------- Pato

def duck(level, p=None):
    """Capa RGBA del pato del nivel dado con la pose `p`."""
    p = p or {}
    name, k, hs, bs, tone, shade, extra = LEVELS[level]
    d = Duck(k * 0.9 * p.get("kk", 1))
    d.pose(p.get("squash", 0), p.get("hop", 0), p.get("dx", 0),
           p.get("angle", 0))
    if level == 1:
        egg(d, tone, shade, p.get("crack", True), p.get("peek", False))
        return d
    hs = 1 + (hs - 1) * 0.7
    hx, hy = 86 + p.get("hx", 0), 44 + p.get("hy", 0) + (hs - 1) * 14
    if extra == "corona":
        cape(d)
    foot(d, 70, 128, -1)
    foot(d, 102, 128, 1)
    body(d, tone, shade)
    if extra == "delantal":
        apron(d)
    if p.get("bulge") is not None:
        t = p["bulge"]
        d.part(d.oval(86, 72 + t * 42, 8, 7), tone, LINE, 1.1, shade=shade,
               depth=2)
    flap = p.get("flap", 0)
    wtone = tone if level > 3 else shade
    gold = GOLD if level == 10 else None
    wing(d, p.get("wl", flap), wtone, shade, -1, gold)
    wing(d, p.get("wr", flap), wtone, shade, 1, gold)
    if p.get("case"):
        d.part(d.shape([(116, 104), (146, 104), (146, 126), (116, 126)]),
               (150, 96, 56), LINE, 1.6, shade=(110, 66, 36))
        d.stroke([(125, 104), (125, 98), (137, 98), (137, 104)], LINE, 1.6,
                 False)
        d.part(d.shape([(129, 112), (133, 112), (133, 116), (129, 116)]),
               GOLD, None)
    ruff(d, tone)
    top = head(d, hx, hy, hs, tone, shade)
    if extra in ("bufanda", "delantal", "sombrero", "corona"):
        scarf(d, hx, hy, hs)
    mood = p.get("eyes", "idle")
    look = p.get("look", (0.0, 0.1))
    er = 4.9 * hs ** .5
    ey = hy - 1 * hs
    eye(d, hx - 12 * hs, ey, er, mood, look, -1)
    eye(d, hx + 12 * hs, ey, er, mood, look, 1)
    bill(d, hx, hy + 9 * hs, bs ** .5 * 0.9 * hs ** .5, p.get("gape", 0))
    if p.get("cheeks"):
        for sx in (-1, 1):
            d.part(d.oval(hx + sx * 25 * hs, hy + 7 * hs, 5, 3),
                   (255, 150, 150), None)
    if extra == "sombrero" or p.get("hat"):
        top_hat(d, hx, top)
    if extra == "corona":
        crown(d, hx, top)
    if p.get("cap"):
        sleep_cap(d, hx, top)
    return d


# ------------------------------------------------------------- Composicion

def backdrop(level=3, glow=0.0, aura=False):
    img = Image.new("RGBA", (W, H), PANEL + (255,))
    shadow = Image.new("L", (W * 2, H * 2), 0)
    ImageDraw.Draw(shadow).ellipse((60, 262, 284, 284), fill=110)
    shadow = shadow.filter(ImageFilter.GaussianBlur(5)).resize((W, H))
    k = LEVELS[level][1]
    sh = shadow.resize((int(W * (0.6 + 0.4 * k)), H))
    img.paste((8, 10, 28, 255), ((W - sh.width) // 2, 0), sh)
    if aura or glow:
        halo = Image.new("L", (W, H), 0)
        ImageDraw.Draw(halo).ellipse((20, 14, 152, 140), fill=int(
            90 if aura else 255 * glow))
        halo = halo.filter(ImageFilter.GaussianBlur(14))
        img.paste((255, 214, 90, 255), mask=halo)
    return img


def frame(level, p=None, extra=None, aura=None, glow=0.0):
    bg = backdrop(level, glow, aura if aura is not None else level == 10)
    layer = duck(level, p).result()
    bg.alpha_composite(layer)
    if extra:
        extra(bg)
    return bg.convert("RGB")


def coin_sprite(img, x, y, r=8, spin=0.0):
    d = ImageDraw.Draw(img)
    rx = max(2, r * abs(math.cos(spin)))
    d.ellipse((x - rx, y - r, x + rx, y + r), fill=GOLD, outline=(140, 88, 18))
    if rx > r * .6:
        d.ellipse((x - rx * .6, y - r * .6, x + rx * .6, y + r * .6),
                  outline=(232, 160, 34))
        d.line((x, y - r * .45, x, y + r * .45), fill=(140, 88, 18))


def sparkle(img, x, y, r, color=(255, 240, 168)):
    d = ImageDraw.Draw(img)
    d.polygon([(x, y - r), (x + r * .25, y - r * .25), (x + r, y),
               (x + r * .25, y + r * .25), (x, y + r),
               (x - r * .25, y + r * .25), (x - r, y),
               (x - r * .25, y - r * .25)], fill=color)


def heart(img, x, y, r, color=(255, 110, 150)):
    d = ImageDraw.Draw(img)
    d.ellipse((x - r, y - r, x, y), fill=color)
    d.ellipse((x, y - r, x + r, y), fill=color)
    d.polygon([(x - r, y - r * .35), (x + r, y - r * .35), (x, y + r)],
              fill=color)


def zee(img, x, y, size):
    ImageDraw.Draw(img).text((x, y), "Z", fill=(210, 220, 255),
                             font=font(size))


def ease(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3 - 2 * u)


# ------------------------------------------------------------ Animaciones

def idle(level, n=24):
    out = []
    for f in range(n):
        u = f / n
        blink = f in (17, 18)
        p = {"squash": 0.012 * math.sin(TAU * u),
             "hy": -0.8 * math.sin(TAU * u),
             "hx": 1.4 * math.sin(TAU * u + 1),
             "wag": math.sin(TAU * 2 * u),
             "flap": 0.04 * math.sin(TAU * u),
             "eyes": "blink" if blink else "idle"}
        if level == 1:
            p = {"dx": 0, "angle": 0.05 * math.sin(TAU * u * 2)
                 if f > 14 else 0, "crack": True, "peek": f % 12 > 8}
        out.append(frame(level, p))
    return out


def eating(level, n=30):
    out = []
    for f in range(n):
        p = {"eyes": "idle"}
        coin = None
        if f < 10:
            t = ease(f / 9)
            coin = (86, -4 + t * 54)
            p.update(eyes="wide", look=(-0.2, -0.9), hy=-2 * t, gape=7 * t)
        elif f < 13:
            p.update(eyes="wide", look=(-0.2, 0.2), gape=7 - (f - 9) * 2.4,
                     squash=0.04)
        elif f < 23:
            t = (f - 13) / 9
            p.update(eyes="sleepy" if f % 6 else "blink", look=(0, 0.3),
                     bulge=min(1, t), hy=-3 * math.sin(min(1, t) * math.pi),
                     squash=0.03 * math.sin(t * math.pi))
        else:
            t = (f - 23) / 6
            p.update(eyes="happy", cheeks=True, hop=5 * abs(math.sin(t * 3)),
                     squash=-0.02 * math.sin(t * 6), flap=0.5 * math.sin(t * 9))

        def extra(img, f=f, coin=coin):
            if coin:
                coin_sprite(img, coin[0], coin[1], 8, f * 0.9)
            if f >= 23:
                for i, (sx, sy) in enumerate(((34, 34), (140, 30), (148, 80))):
                    r = 4 + 2 * math.sin((f + i * 2) * 0.9)
                    sparkle(img, sx, sy, r)
        out.append(frame(level, p, extra))
    return out


def petted(level, n=20):
    out = []
    for f in range(n):
        u = f / n
        p = {"eyes": "happy", "cheeks": True,
             "squash": 0.05 * abs(math.sin(TAU * u * 2)),
             "angle": 0.04 * math.sin(TAU * u * 2),
             "wag": 2 * math.sin(TAU * u * 4), "flap": 0.3 * math.sin(TAU * u * 4)}

        def extra(img, f=f):
            for i in range(3):
                t = ((f + i * 6) % 18) / 18
                heart(img, 62 + i * 24, 26 - t * 22, 4 + i % 2 * 2,
                      (255, 110 + i * 20, 150))
        out.append(frame(level, p, extra))
    return out


def sleeping(level, n=20):
    out = []
    for f in range(n):
        u = f / n
        p = {"eyes": "sleep", "hy": 8, "hx": 0, "cap": True,
             "squash": 0.03 * math.sin(TAU * u), "angle": 0.02}

        def extra(img, f=f):
            for i in range(3):
                t = ((f + i * 7) % 20) / 20
                zee(img, 122 + i * 10 + t * 14, 44 - t * 30 - i * 5, 11 + i * 4)
        out.append(frame(level, p, extra))
    return out


def hungry(level, n=20):
    out = []
    for f in range(n):
        u = f / n
        p = {"eyes": "worry", "look": (-0.2, 0.5), "hy": 3,
             "dx": 0.8 * math.sin(TAU * u * 6) if f % 10 < 4 else 0,
             "squash": -0.02, "gape": 2 + 2 * math.sin(TAU * u * 2)}

        def extra(img, f=f):
            d = ImageDraw.Draw(img)
            d.ellipse((120, 6, 168, 36), fill=(240, 244, 255),
                      outline=INK)
            d.ellipse((116, 34, 124, 42), fill=(240, 244, 255), outline=INK)
            d.ellipse((111, 43, 115, 47), fill=(240, 244, 255), outline=INK)
            coin_sprite(img, 144, 21, 9, 0)
            d.line((137, 14, 151, 28), fill=RED, width=2)
            d.line((151, 14, 137, 28), fill=RED, width=2)
        out.append(frame(level, p, extra))
    return out


def wrong(level, n=18):
    out = []
    for f in range(n):
        shake = math.sin(f * 1.8) * (1 - f / n) * 5
        p = {"eyes": "x" if f > 3 else "wide", "dx": shake, "hy": 2,
             "gape": 3}

        def extra(img, f=f):
            t = min(1, f / 12)
            ImageDraw.Draw(img).ellipse(
                (120, 28 + t * 14, 125, 37 + t * 14), fill=(120, 200, 255))
        out.append(frame(level, p, extra))
    return out


def silhouette(img, white, scale=1.0):
    alpha = img.getchannel("A")
    solid = Image.new("RGBA", img.size, (255, 255, 255, 0))
    solid.putalpha(alpha)
    mixed = Image.blend(img, solid, white)
    mixed.putalpha(alpha)
    if scale != 1:
        w, h = int(W * scale), int(H * scale)
        big = mixed.resize((w, h), Image.LANCZOS)
        canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        canvas.alpha_composite(
            big, (W // 2 - w // 2, int(GROUND - (GROUND * scale))))
        return canvas
    return mixed


def evolving(a, b, n=34):
    old, new = duck(a).result(), duck(b).result()
    out = []
    for f in range(n):
        bg = backdrop(b, glow=0.0)
        if f < 12:  # se ilumina
            t = ease(f / 11)
            img = silhouette(old, t, 1 + 0.03 * math.sin(f * 1.5))
            glow = 0.15 + 0.35 * t
        elif f < 20:  # silueta pulsando, rayos
            img = silhouette(old if f < 16 else new, 1.0,
                             1.0 + 0.06 * math.sin(f * 2.4))
            glow = 0.6
        else:  # aparece la forma nueva
            t = ease((f - 20) / 12)
            img = silhouette(new, 1 - t, 1.12 - 0.12 * t)
            glow = 0.6 * (1 - t)
        halo = Image.new("L", (W, H), 0)
        ImageDraw.Draw(halo).ellipse((22, 12, 150, 140), fill=int(255 * glow))
        halo = halo.filter(ImageFilter.GaussianBlur(12))
        bg.paste((255, 226, 120, 255), mask=halo)
        if 12 <= f < 24:
            d = ImageDraw.Draw(bg)
            for i in range(12):
                ang = i / 12 * TAU + f * 0.12
                r0, r1 = 52, 52 + 22 * math.sin((f - 12) / 11 * math.pi)
                d.line((86 + math.cos(ang) * r0, 78 + math.sin(ang) * r0 * .8,
                        86 + math.cos(ang) * r1, 78 + math.sin(ang) * r1 * .8),
                       fill=(255, 240, 180), width=2)
        bg.alpha_composite(img)
        out_img = bg.convert("RGB")
        if f >= 24:
            for i, (sx, sy) in enumerate(((36, 40), (140, 50), (120, 20),
                                          (50, 90))):
                sparkle(out_img, sx, sy, 3 + 3 * abs(math.sin((f + i * 3) * .5)))
        out.append(out_img)
    return out


def shifted(fn, dx):
    def draw(img):
        tmp = Image.new("RGBA", img.size, (0, 0, 0, 0))
        fn(tmp)
        img.paste(tmp, (dx, 0), tmp)
    return draw


def props(level):
    """Poses fijas con el objeto de cada pantalla (calculadora, lupa...)."""
    def calc(img):
        d = ImageDraw.Draw(img)
        d.rounded_rectangle((30, 84, 62, 122), 4, fill=(60, 70, 110),
                            outline=INK)
        d.rectangle((34, 88, 58, 97), fill=(150, 230, 190))
        for r in range(3):
            for c in range(3):
                d.rectangle((34 + c * 9, 101 + r * 6, 39 + c * 9, 104 + r * 6),
                            fill=(210, 216, 240))

    def lupa(img):
        d = ImageDraw.Draw(img)
        d.line((26, 118, 40, 102), fill=(150, 96, 40), width=4)
        d.ellipse((28, 76, 56, 104), fill=(190, 230, 255, 120) and (40, 70, 120),
                  outline=(240, 200, 90), width=3)
        d.arc((33, 81, 47, 95), 200, 280, fill=(255, 255, 255), width=2)

    def phone(img):
        d = ImageDraw.Draw(img)
        d.rounded_rectangle((34, 80, 58, 122), 4, fill=(30, 36, 60),
                            outline=(90, 200, 255), width=2)
        d.rectangle((38, 86, 54, 112), fill=(90, 200, 255))
        sparkle(img, 46, 99, 5, (255, 255, 255))

    def chart(img):
        d = ImageDraw.Draw(img)
        d.rounded_rectangle((24, 80, 62, 122), 4, fill=(244, 244, 250),
                            outline=INK)
        for i, h in enumerate((10, 18, 14, 26)):
            d.rectangle((29 + i * 8, 116 - h, 34 + i * 8, 116),
                        fill=(255, 150, 60))
    sets = [("Monto", calc), ("Buscando", lupa), ("Telefono", phone),
            ("Reportes", chart)]
    out = []
    for name, fn in sets:
        p = {"eyes": "idle", "look": (-0.2, 0.7), "hy": 2, "flap": -0.35}
        out.append((name, frame(level, p, shifted(fn, -16))))
    return out


# ------------------------------------------------------------------ Hojas

def sheet(images, labels, cols, scale=2, title=None):
    cw, ch = W * scale, H * scale
    pad, top = 8, 22
    rows = math.ceil(len(images) / cols)
    head = 34 if title else 0
    out = Image.new("RGB", (cols * (cw + pad) + pad,
                            head + rows * (ch + top + pad) + pad), (10, 12, 28))
    d = ImageDraw.Draw(out)
    if title:
        d.text((pad, 6), title, fill=(255, 255, 255), font=font(20))
    for i, (img, label) in enumerate(zip(images, labels)):
        x = pad + (i % cols) * (cw + pad)
        y = head + pad + (i // cols) * (ch + top + pad)
        d.text((x + 2, y), label, fill=(190, 200, 235), font=font(13))
        out.paste(img.resize((cw, ch), Image.LANCZOS), (x, y + top))
    return out


def save_gif(images, path, ms=66, scale=3):
    big = [i.resize((W * scale, H * scale), Image.LANCZOS) for i in images]
    big[0].save(path, save_all=True, append_images=big[1:], duration=ms,
                loop=0)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    charges = [0, 1, 3, 6, 10, 15, 21, 28, 36, 45]
    stages = [frame(lv) for lv in LEVELS]
    labels = [f"Nv {lv}  {LEVELS[lv][0]}  ({charges[lv - 1]} cobro"
              f"{'' if charges[lv - 1] == 1 else 's'})"
              for lv in LEVELS]
    sheet(stages, labels, 5, 2, "Evolucion del pato (10 niveles)").save(
        OUT / "evoluciones.png")

    clips = {"reposo": idle(6), "comer": eating(6), "caricia": petted(6),
             "sueno": sleeping(6), "hambre": hungry(6), "error": wrong(6),
             "evolucion": evolving(5, 6)}
    for name, frames in clips.items():
        save_gif(frames, OUT / f"{name}.gif")
        picks = [frames[int(i * (len(frames) - 1) / 5)] for i in range(6)]
        sheet(picks, [f"{name} {int(i * (len(frames) - 1) / 5)}"
                      for i in range(6)], 6, 2).save(OUT / f"hoja_{name}.png")
    save_gif(evolving(1, 2), OUT / "evolucion_huevo.gif")
    save_gif(idle(1), OUT / "reposo_huevo.gif")
    pr = props(6)
    sheet([i for _, i in pr], [n for n, _ in pr], 4, 2).save(
        OUT / "hoja_pantallas.png")
    # Una sola hoja con todo lo importante para revisar de un vistazo.
    rows = [("Reposo", clips["reposo"]), ("Comer moneda", clips["comer"]),
            ("Caricia", clips["caricia"]), ("Dormir", clips["sueno"]),
            ("Hambre", clips["hambre"]), ("Evolucion", clips["evolucion"])]
    images, names = [], []
    for name, frames in rows:
        for i in range(5):
            images.append(frames[int(i * (len(frames) - 1) / 4)])
            names.append(name if i == 0 else "")
    sheet(images, names, 5, 1, "Animaciones (nivel 6)").save(
        OUT / "animaciones.png")
    print("Listo:", OUT)


if __name__ == "__main__":
    main()
