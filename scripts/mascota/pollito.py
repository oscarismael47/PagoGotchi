"""Gotchi como pollito de la moneda: 10 etapas, cobro y evolucion.

Los cuadros para la placa se generan con exportar.py.
"""
import math
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

import pollito_piezas as base
from lienzo import coin, row, save_gif, sparkle
from pollito_piezas import (BILL, BILL_DARK, BILL_LIGHT, BILL_LINE, CX, GOLD, GOLDEN,
                            GROUND, H, NAMES, RED, S, SHELL, W, YELLOW,
                            bill, comb, egg, emblem, labelled,
                            shell_bottom, tail, wing)

TAU = math.tau
INK = (74, 36, 22)
BEAK = (255, 140, 34)
BEAK_DARK = (214, 90, 20)
PANEL = (22, 29, 63)
WHITE = (255, 255, 255)
base.LINE = INK

# Altura extra que necesitan las formas altas al quedar de cabeza.
DIVE_LIFT = {7: 13, 8: 6, 10: 3}
# nivel: (boca, golpe en la cabeza, panza, escala al dar el clavado)
BODY = {
    2: (90, 30, 118, 1.0), 3: (110, 44, 118, 1.0), 4: (108, 24, 116, 0.95),
    5: (82, 24, 112, 1.0), 6: (79, 20, 112, 0.95), 7: (64, 14, 96, 0.9),
    8: (76, 18, 108, 0.84), 9: (74, 20, 110, 0.78), 10: (67, 14, 106, 0.78),
}


class Canvas(base.Canvas):
    """Capa transparente, contorno grueso, sombra marcada y giro."""

    def __init__(self):
        self.image = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
        self.reset()

    def reset(self):
        super().reset()
        self.angle, self.pivot = 0.0, (CX, 100)

    def at(self, x, y):
        if self.angle:
            ca, sa = math.cos(self.angle), math.sin(self.angle)
            dx, dy = x - self.pivot[0], y - self.pivot[1]
            x = self.pivot[0] + dx * ca - dy * sa
            y = self.pivot[1] + dx * sa + dy * ca
        return super().at(x, y)

    def part(self, shapes, color, line=None, width=1.6, shade=None,
             light=None, depth=7):
        mask = Image.new("L", self.image.size, 0)
        draw = ImageDraw.Draw(mask)
        for shape in shapes if isinstance(shapes, list) else [shapes]:
            shape(draw)
        bounds = mask.getbbox()
        if not bounds:
            return
        width *= 1.45
        pad = int((depth + width * 3) * S) + 4
        region = (max(0, bounds[0] - pad), max(0, bounds[1] - pad),
                  min(mask.width, bounds[2] + pad),
                  min(mask.height, bounds[3] + pad))
        small = mask.crop(region)
        target = self.image.crop(region)
        if line:
            grown = small.filter(ImageFilter.GaussianBlur(width * S * 0.75))
            grown = grown.point(lambda v: 255 if v > 12 else 0)
            target.paste(line, mask=ImageChops.lighter(grown, small))
        target.paste(color, mask=small)
        for tone, sx, sy in ((shade, -depth * 0.4, -depth),
                             (light, depth * 0.35, depth * 0.55)):
            if not tone:
                continue
            moved = Image.new("L", small.size, 0)
            moved.paste(small, (int(sx * S), int(sy * S)))
            rim = ImageChops.darker(small, ImageChops.invert(moved))
            target.paste(tone, mask=rim)
        self.image.paste(target, region[:2])


# ------------------------------------------------------------------- Cara

def eye(c, x, y, r, mood, look, side):
    if mood in ("happy", "sleep"):
        bend = -r * 1.2 if mood == "happy" else r * 0.7
        c.line([(x - r, y + 1), (x, y + 1 + bend), (x + r, y + 1)], INK, 3.2)
        return
    if mood == "squint":
        c.line([(x - side * r * 0.9, y - r * 0.8), (x + side * r * 0.6, y)],
               INK, 3.2)
        c.line([(x + side * r * 0.6, y), (x - side * r * 0.9, y + r * 0.8)],
               INK, 3.2)
        return
    if mood == "money":
        at = c.at(x, y)
        coin(c, at[0] / S, at[1] / S, r * 1.3)
        return
    if mood == "dizzy":  # espiral
        points = [(x + math.cos(i * 0.7) * i * r / 11,
                   y + math.sin(i * 0.7) * i * r / 11) for i in range(16)]
        for a, b in zip(points, points[1:]):
            c.line([a, b], INK, 1.5)
        return
    if mood == "sad":  # mira hacia abajo, con la ceja caida
        c.line([(x - side * r * 0.9, y - r * 2.0),
                (x + side * r * 0.9, y - r * 1.25)], INK, 2.4)
        look = (look[0] * 0.5, 0.9)
    big = {"wow": 1.15, "sad": 0.88}.get(mood, 1.0)
    px, py = x + look[0] * r * 0.3, y + look[1] * r * 0.3
    c.part(c.oval(px, py, r * 0.88 * big, r * 1.08 * big), (46, 22, 20))
    c.soft(px, py + r * 0.55, r * 0.55, r * 0.35, (150, 84, 96), 150)
    c.part(c.oval(px + r * 0.28, py - r * 0.42, r * 0.34, r * 0.38), WHITE)
    c.part(c.oval(px - r * 0.34, py + r * 0.38, r * 0.17, r * 0.17), WHITE)


def beak(c, x, y, w, gape, tongue):
    if gape > 0.08:
        deep = gape * w * 1.7
        c.part(c.curve([(x - w, y), (x, y + 1), (x + w, y),
                        (x + w * 0.5, y + deep), (x, y + deep + 3),
                        (x - w * 0.5, y + deep)]), (150, 34, 52), INK, 1.5)
        c.part(c.oval(x, y + deep * 0.75, w * 0.5, deep * 0.28 + 1.5),
               (255, 116, 134))
        c.part(c.curve([(x - w * 0.72, y + deep * 0.9), (x, y + deep + 1),
                        (x + w * 0.72, y + deep * 0.9),
                        (x, y + deep + w * 0.62)]), BEAK, INK, 1.4, BEAK_DARK,
               None, 3)
    if tongue > 0:  # lengua de fuera
        c.part(c.curve([(x + 1, y + 2), (x + w * 0.75, y + 2),
                        (x + w * 0.85, y + 4 + tongue * w),
                        (x + w * 0.35, y + 6 + tongue * w * 1.2),
                        (x + w * 0.05, y + 3 + tongue * w * 0.6)]),
               (255, 112, 138), INK, 1.4)
    c.part(c.curve([(x - w * 1.15, y + 1), (x - w * 0.55, y - w * 0.62),
                    (x + w * 0.55, y - w * 0.62), (x + w * 1.15, y + 1),
                    (x + w * 0.3, y + w * 0.5), (x - w * 0.3, y + w * 0.5)]),
           BEAK, INK, 1.5, BEAK_DARK, (255, 206, 100), 3)
    for s in (-1, 1):
        c.part(c.oval(x + s * w * 0.28, y - w * 0.25, 0.9, 1.2), INK)


def face(c, x, y, r, p):
    """Dos ojos iguales y un pico grandote."""
    t, mood = p["t"], p["mood"]
    look = p.get("look") or (math.sin(t * TAU) * 0.5, 0)
    current = "sleep" if p["blink"] and mood == "idle" else mood
    for s in (-1, 1):
        eye(c, x + s * r * 0.42, y - r * 0.17, r * 0.23, current, look, s)
    tongue = p.get("tongue")
    if tongue is None:
        tongue = 0.8 if mood == "idle" and 0.35 < t < 0.75 else 0.0
    chew = p.get("chew", 0.0)
    puff = p.get("puff", 0.0)
    if puff:  # cachetes llenos
        for s in (-1, 1):
            c.plush(c.oval(x + s * r * 0.68 + chew * 3, y + r * 0.36,
                           r * 0.34 * puff, r * 0.28 * puff), YELLOW, 4, 1.1)
    beak(c, x + chew * r * 0.16, y + r * 0.38, r * 0.34, p.get("gape", 0),
         tongue)
    for s in (-1, 1):
        c.soft(x + s * r * 0.76 + chew * 3, y + r * 0.34,
               r * (0.19 + 0.07 * puff), r * (0.13 + 0.05 * puff),
               (255, 100, 90), 210)


def feather(c, x, y, t, tone, bounce=0.0):
    """Una sola pluma larga y rizada que rebota."""
    sway = math.sin(t * TAU * 2 - 0.7) * 6 + bounce
    c.plush(c.stroke([(x, y + 4), (x - 3, y - 10), (x + 10 + sway, y - 20),
                      (x + 14 + sway, y - 8)], 3.2, 1.3), tone, 2, 1.2)


def legs(c, top, spread, t, mood, lift=(0.0, 0.0)):
    """Patitas flacas con rodillas y pies enormes."""
    for s, up in zip((-1, 1), lift):
        wobble = math.sin(t * TAU * 2 + s) * 1.8
        toe = (CX + s * spread, GROUND - 2 - up)
        knee = (CX + s * (spread + 5) + wobble, (top + toe[1]) / 2)
        c.part(c.stroke([(CX + s * spread * 0.6, top - 3), knee], 2.2, 1.9),
               BEAK, INK, 1.1)
        c.part(c.stroke([knee, toe], 1.9, 1.9), BEAK, INK, 1.1)
        c.part(c.oval(knee[0], knee[1], 2.8, 2.8), BEAK, INK, 1.0)
        for dx in (-1, 0.15, 1):
            c.part(c.stroke([toe, (toe[0] + s * 4 + dx * 9, toe[1] + 2.5)],
                            3.0, 2.1), BEAK, INK, 1.1)


# ------------------------------------------------------------------ Etapas

def chicken(c, level, p):
    t, mood = p["t"], p["mood"]
    lively = mood in ("happy", "wow", "money")
    flap = math.sin(t * TAU * (5 if lively else 2)) * (0.7 if lively else 0.2)
    flap += p.get("flap", 0)
    b = math.sin(t * TAU * 2) * 1.2
    hx, hy = p.get("hx", 0), p.get("hy", 0)
    tone = GOLDEN if level == 10 else YELLOW
    lift = p.get("lift", (0.0, 0.0))

    if level == 1:  # un huevo con patas que no ve nada
        tilt = math.sin(t * TAU) * 0.18 + math.sin(t * TAU * 4) * 0.04
        legs(c, 118, 13, t, mood)
        x = CX + math.sin(tilt) * 26
        egg(c, x, 88, 31, 37, tilt)
        gape = p.get("gape", 0)
        emblem(c, x, 103 + gape * 11, 11 - gape * 3)
        look = p.get("look") or (math.sin(t * TAU) * 0.6, 0.2)
        current = mood
        if mood == "idle" and 0.7 < t < 0.8:
            current = "sleep"
        for s in (-1, 1):
            eye(c, x + s * 9, 80, 6, current, look, s)
        if gape > 0.05:  # grieta abierta
            deep = 3 + gape * 9
            edge = [(x - 20 + i * 8, 95 + (3 if i % 2 else -2))
                    for i in range(6)]
            c.part(c.poly(edge + [(x + 15, 96 + deep), (x, 99 + deep),
                                  (x - 15, 96 + deep)]), (110, 40, 30), INK,
                   1.4)
        if p.get("puff", 0):
            for s in (-1, 1):
                c.soft(x + s * 20, 93, 7, 5, (255, 100, 90), 220)
        return
    if level == 2:  # cascaron con patas
        y = 78 + math.sin(t * TAU * 2) * 3
        legs(c, 117, 16, t, mood)
        for s in (-1, 1):
            if s not in p.get("free", ()):
                wing(c, CX + s * 25, y + 9, s, 12, flap, tone)
        c.plush(c.oval(CX, y, 30, 29), tone)
        face(c, CX, y - 2, 29, p)
        drop = p.get("shell", 0)  # baja para dejar libre la boca
        shell_bottom(c, 100 + math.sin(t * TAU * 2) * 1.5 + drop, 31)
        emblem(c, CX, 111 + drop * 0.6, 7)
        slide = math.sin(t * TAU) * 4
        c.part(c.poly([(CX - 31 + slide, y - 14), (CX - 25 + slide, y - 30),
                       (CX - 8 + slide, y - 39), (CX + 10 + slide, y - 34),
                       (CX + 17 + slide, y - 23), (CX + 8 + slide, y - 27),
                       (CX - 1 + slide, y - 18), (CX - 10 + slide, y - 25),
                       (CX - 19 + slide, y - 13), (CX - 23 + slide, y - 20)]),
               SHELL[0], INK, 1.4, SHELL[1], SHELL[2], 5)
        return
    if level in (3, 4):
        rx, ry = (34, 32) if level == 3 else (36, 34)
        y = GROUND - 15 - ry + b
        legs(c, y + ry - 2, 15, t, mood, lift)
        for s in (-1, 1):
            if s not in p.get("free", ()):
                wing(c, CX + s * (rx - 4), y + 7, s,
                     14 if level == 3 else 17, flap, tone,
                     0 if level == 3 else 3)
        if level == 3:
            feather(c, CX, y - ry, t, tone, p.get("bounce", 0))
        c.plush(c.oval(CX, y, rx, ry), tone, 11)
        face(c, CX + hx, y + hy, 33, p)
        if level == 4:  # gorro de papel, chueco
            top = y - ry + 6
            c.part(c.poly([(CX - 28, top - 3), (CX + 9, top - 28),
                           (CX + 24, top + 4)]), BILL, BILL_LINE, 1.5,
                   BILL_DARK, BILL_LIGHT, 6)
            c.part(c.rect(CX - 2, top + 1, 57, 8, 3, 0.1, 0.8), BILL_LIGHT,
                   BILL_LINE, 1.4, BILL, None, 3)
        return

    running = level == 7
    body_y, brx, bry = {5: (101, 30, 22), 6: (100, 31, 24),
                        7: (84, 26, 22), 8: (98, 36, 26),
                        9: (99, 30, 25), 10: (95, 32, 26)}[level]
    head_y, head_r = {5: (62, 29), 6: (60, 28), 7: (48, 23), 8: (57, 27),
                      9: (57, 25), 10: (50, 24)}[level]
    body_y += b
    head_y += b * 1.8
    count, radius, spread = {5: (3, 50, 0.75), 6: (5, 56, 1.15),
                             7: (4, 52, 0.85), 8: (7, 62, 1.45),
                             9: (9, 72, 1.7), 10: (11, 68, 1.85)}[level]
    tail(c, CX, body_y, count, radius, spread, t, level == 10)
    if level == 10:
        for s in (-1, 1):
            for i in range(4 if s < 0 else 3):
                c.part(c.oval(CX + s * 44, GROUND - 2 - i * 5, 13, 4.5),
                       GOLD[0], INK, 1.1, GOLD[1], GOLD[2], 2)
    if running:
        lift = tuple(max(0.0, math.sin(t * TAU * 3 + k)) * 15
                     for k in (0, math.pi))
    legs(c, body_y + bry - 2, 14, t, mood, lift)
    c.plush(c.oval(CX, body_y, brx, bry), tone, 10)
    for s in (-1, 1):
        if s not in p.get("free", ()):
            wing(c, CX + s * (brx - 5), body_y - 5, s,
                 {5: 14, 6: 15, 7: 15, 8: 15, 9: 15, 10: 17}[level], flap,
                 tone, {5: 2, 6: 2, 7: 3, 8: 2, 9: 2, 10: 3}[level])
    if level == 10:
        c.plush(c.poly([(CX - 21, 63 + b), (CX + 21, 63 + b),
                        (CX + 28, 88 + b), (CX + 15, 80 + b),
                        (CX + 10, 95 + b), (CX, 83 + b), (CX - 10, 95 + b),
                        (CX - 15, 80 + b), (CX - 28, 88 + b)]), YELLOW, 5)
    x, y = CX + hx, head_y + hy
    if hx or hy or running:
        c.plush(c.stroke([(CX, body_y - 12), (x, y + 8)], 11, 10), tone, 4)
    if level >= 6:
        comb(c, x, y - head_r - 1, {6: 3, 7: 3, 8: 5, 9: 5, 10: 5}[level], t)
    else:
        feather(c, x, y - head_r + 1, t, tone, p.get("bounce", 0))
    c.plush(c.oval(x, y, head_r, head_r - 1), tone, 9)
    if level >= 6:
        swing = math.sin(t * TAU * 2 - 1) * 4
        for s in (-1, 1):
            c.part(c.oval(x + s * 4 + swing, y + head_r * 0.86, 4.2, 8,
                          -s * 0.25), RED, INK, 1.1, (184, 38, 52),
                   (255, 130, 120), 3)
    face(c, x, y, head_r, p)
    if level == 8:
        swing = math.sin(t * TAU) * 3
        c.line([(CX - 24, body_y - 14), (CX + 22 + swing, body_y + 8)],
               (150, 86, 44), 3.6)
        bx, by = CX + 27 + swing, body_y + 13
        for dx in (-5, 5):
            c.part(c.oval(bx + dx, by - 11, 6, 6), GOLD[0], INK, 1.0, GOLD[1],
                   GOLD[2], 3)
        c.part(c.rect(bx, by, 26, 20, 8), (186, 116, 62), INK, 1.3,
               (140, 80, 40), (224, 162, 100), 6)
        c.part(c.rect(bx, by - 6, 26, 9, 4), (214, 148, 86), INK, 1.1)


# ----------------------------------------------------------------- Escenas

def params(t, mood="idle", **kw):
    return {"t": t % 1, "mood": mood, "blink": False, **kw}


def layer(level, p, squash=0.0, hop=0.0, dx=0.0, angle=0.0, pivot=(CX, 100),
          k=1.0):
    c = Canvas()
    c.pose(k, squash, hop, dx)
    c.angle, c.pivot = angle, pivot
    chicken(c, level, p)
    c.reset()
    return c.image


def backdrop(t, color=PANEL, beams=None, strength=1.0):
    c = Canvas()
    c.image = Image.new("RGBA", (W * S, H * S), color + (255,))
    if beams:
        draw = ImageDraw.Draw(c.image)
        for i in range(12):
            a = i / 12 * TAU + t * 1.3
            draw.polygon([(CX * S, 80 * S)] + [
                ((CX + math.cos(a + d) * 170 * strength) * S,
                 (80 + math.sin(a + d) * 170 * strength) * S)
                for d in (-0.1, 0.1)], fill=beams)
    return c


def scene(level, p, coins=(), front=None, behind=None, beams=None,
          color=PANEL, **move):
    c = backdrop(p["t"], color, beams)
    shift = move.get("dx", 0)
    c.soft(CX + shift, GROUND + 3, 44 * (1 - move.get("hop", 0) / 90), 5,
           (6, 8, 28), 230)
    if behind:
        behind(c)
    c.image.alpha_composite(layer(level, p, **move))
    for x, y, r, spin in coins:
        coin(c, x, y, r, spin)
    if front:
        front(c)
    return c


def finish(c, scale):
    small = c.image.convert("RGB").resize((W, H), Image.LANCZOS)
    return small.resize((W * scale, H * scale), Image.BICUBIC)


def idle(level, f, total=36):
    t = f / total
    p = params(t, blink=0.84 < t < 0.92)
    hop = squash = dx = angle = 0.0
    if 3 <= level <= 6:
        u = max(0.0, math.sin(t * TAU * 2))
        hop = u * 5
        squash = 0.08 * max(0.0, -math.sin(t * TAU * 2))
        angle = math.sin(t * TAU) * 0.09  # se balancea como borrachito
    if level in (8, 9, 10):
        dx = math.sin(t * TAU) * 3
        p["lift"] = (max(0.0, math.sin(t * TAU * 2)) * 7, 0.0)
    c = scene(level, p, hop=hop, squash=squash, dx=dx, angle=angle,
              pivot=(CX, GROUND))
    return finish(c, 2)


# ---------------------------------------------------------- Cobro (nivel 5)

def stars(c, x, y, t, r=24):
    for i in range(4):
        a = t * TAU * 2 + i * TAU / 4
        sparkle(c, x + math.cos(a) * r, y + math.sin(a) * r * 0.32, 6)


def dust(c, x, f):
    for i in range(4):
        u = (f / 5 + i / 4) % 1
        c.part(c.oval(x + (i - 1.5) * 17, GROUND - u * 12, 6 * (1 - u) + 1,
                      5 * (1 - u) + 1), (170, 182, 220))


def eating(level):
    if level == 1:
        return egg_eating()
    mouth, top, belly, small = BODY[level]
    shell = 10 if level == 2 else 0
    raised = 9 + DIVE_LIFT.get(level, 0)
    frames, t = [], 0.0

    def add(caption, p_kw=None, mood="idle", **kw):
        nonlocal t
        t += 1 / 22
        frames.append(labelled(finish(scene(
            level, params(t, mood, **(p_kw or {})), **kw), 3), caption, 48))

    for f in range(3):
        add("En la luna", {"tongue": 0.9, "look": None})
    for f in range(5):  # la moneda cae directo a la cabeza
        u = (f + 1) / 5
        add("Cuidado!", {"look": (0, -0.9), "tongue": 0}, "wow",
            coins=[(CX - 2, -12 + (top + 12) * u * u, 11, f)])
    for f in range(8):
        bounce = ease_arc(f / 7)

        def bonk(c, f=f):
            if f < 6:
                c.text(38, 28, "¡TOC!", 20 + (f < 2) * 6, WHITE, 14)
            stars(c, CX, top + 6, f / 12)
        add("Auch", {"bounce": 14 - f, "tongue": 1.0}, "dizzy",
            squash=0.3 * max(0.0, 1 - f / 4),
            angle=math.sin(f * 0.9) * 0.16, pivot=(CX, GROUND),
            coins=[(CX - 2 + 58 * f / 7, top + (124 - top) * (f / 7) ** 2
                    - bounce * 26, 11, f * 0.8)], front=bonk)
    ground = (144, 124)
    for f in range(3):
        add("Dinero!", {"pop": 1.18 + 0.1 * (f % 2), "gape": 0.5,
                        "tongue": 0}, "money", hop=9 if f < 2 else 0,
            coins=[(*ground, 11, 0)], beams=(48, 56, 108, 255))
    for f in range(5):  # clavado
        u = (f + 1) / 5
        add("Clavado!", {"flap": -u, "tongue": 0}, "squint",
            angle=u * 2.55, pivot=(CX, 92), dx=u * 10,
            k=1 + (small - 1) * u,
            hop=math.sin(u * math.pi) * 24 + u * raised,
            coins=[(*ground, 11, 0)])
    for f in range(7):  # atorado de cabeza, pataleando
        kick = math.sin(f * 2.1) * 12

        def plaf(c, f=f):
            if f < 6:
                c.text(48, 40, "¡PLAF!", 20 + (f < 2) * 3, GOLD[0], 16)
            dust(c, 138, f)
        add("Atorado", {"lift": (kick, -kick), "flap": math.sin(f * 3) * 0.7},
            "squint", angle=2.55 + math.sin(f * 1.3) * 0.12, pivot=(CX, 92),
            dx=10, hop=raised, k=small, front=plaf)
    for f in range(5):  # sale disparado
        u = (f + 1) / 5
        add("Plop!", {"flap": 1 - u, "gape": 0.3, "tongue": 0}, "wow",
            angle=2.55 + (TAU - 2.55) * ease(u), pivot=(CX, 96),
            dx=10 * (1 - u),
            hop=math.sin(u * math.pi) * 32 + raised * (1 - u),
            k=small + (1 - small) * u,
            coins=[(CX + 10 * (1 - u), 86 - math.sin(u * math.pi) * 32, 8,
                    f)] if u > 0.7 else [])
    for f in range(5):  # lanza la moneda al aire
        u = f / 4
        add("La lanza", {"look": (0, -1), "tongue": 0, "gape": 0.2 + u * 0.4,
                         "shell": shell * u},
            "wow", hop=5 if f < 2 else 0,
            coins=[(CX, mouth - 16 - math.sin(u * math.pi * 0.55)
                    * (mouth - 24), 12, f * 0.9)])
    for f in range(6):  # pico bien abierto: la moneda entra
        u = ease(f / 5)

        def inside(c, u=u, f=f):
            coin(c, CX, 14 + (mouth - 14) * u,
                 12 - 7 * max(0.0, u - 0.6) / 0.4, 0)
        add("Abre grande", {"look": (0, -1 + 2 * u), "tongue": 0,
                            "gape": 1.15, "shell": shell}, "wow",
            squash=-0.08 * (1 - u),
            front=inside)
    for f in range(4):  # cierra el pico

        def bite(c, f=f):
            c.text(40, 42, "¡ÑAM!", 18 + f * 3, GOLD[0], 14)
            for s in (-1, 1):
                sparkle(c, CX + s * (34 + f * 5), mouth - 2 - f * 3, 8 - f)
        add("Se la come", {"tongue": 0, "puff": 1.0, "gape": 0,
                           "shell": shell}, "happy",
            squash=0.22 - f * 0.05, front=bite)
    for f in range(10):  # mastica
        chew = math.sin(f * 1.25)

        def crunch(c, f=f, chew=chew):
            x = 140 if chew > 0 else 30
            c.text(x, 40 + (f % 3) * 3, "ñam", 15, GOLD[0],
                   -14 if chew > 0 else 14)
            if f % 5 < 2:
                sparkle(c, CX + chew * 34, mouth + 12, 5)
        add("Mastica", {"tongue": 0, "puff": 1.0, "chew": chew,
                        "bounce": chew * 5, "shell": shell}, "happy",
            angle=chew * 0.09,
            pivot=(CX, GROUND), squash=abs(chew) * 0.05, front=crunch)
    for f in range(7):  # la traga y se ve bajar
        u = f / 6

        def lump(c, u=u):
            if u < 0.85:
                coin(c, CX, mouth + 8 + (belly - mouth - 8) * u,
                     9 - u * 3, 0)
            else:
                for s in (-1, 1):
                    sparkle(c, CX + s * 22, belly - 6, 7)
        add("Glup", {"tongue": 0, "puff": max(0.0, 1 - u * 2),
                     "gape": 0, "shell": shell * (1 - u)},
            "squint" if u < 0.5 else "happy",
            squash=-0.13 * math.sin(u * math.pi), front=lump)
    for f in range(4):  # puja
        def strain(c, f=f):
            for s in (-1, 1):
                c.line([(CX + s * 40, 40 + f % 2 * 3),
                        (CX + s * 48, 30 + f % 2 * 3)], WHITE, 3)
            c.text(142, 28, "¡NGH!", 15, (255, 150, 150), -12)
        add("Algo viene", {"tongue": 0.5}, "squint", squash=0.2 + (f % 2) * 0.05,
            dx=(f % 2) * 4 - 2, front=strain)
    for f in range(8):  # pone un huevo de oro
        pop = min(1.0, f / 3)

        def laid(c, f=f, pop=pop):
            x = CX + 52 * pop
            y = 122 - math.sin(pop * math.pi) * 18
            egg(c, x, y, 10, 12.5, math.sin(f) * 0.2 if f < 7 else 0)
            emblem(c, x, y + 2, 5)
            if f < 8:
                c.text(36, 40, "¡PLOP!", 19, GOLD[0], 12)
            sparkle(c, x + 14, y - 14, 5 + (f % 3) * 2)
        add("Huevo de oro!", {"pop": 1.25, "look": (0.9, 0.7), "tongue": 0,
                              "gape": 0.35}, "wow",
            hop=12 if f in (2, 3, 4) else 0, dx=-12 * pop, front=laid)
    dance(add)
    return frames


def dance(add, count=13, egg_face=False):
    rng = random.Random(6)
    bits = [(rng.uniform(4, W - 4), rng.uniform(-150, 0), rng.uniform(0, 6))
            for _ in range(15)]
    for f in range(count):
        beat = math.sin(f / 5 * math.pi)

        def rain(c, f=f):
            for x, y, a in bits:
                py = y + f * 8
                bill(c, x + math.sin(py / 14 + a) * 5, py, 15, 8,
                     a + f * 0.22)
            c.text(86, 140, "¡PAGADO!", 17, (130, 255, 170))
        mouth = {"puff": 1.0} if egg_face else {"gape": 0.7}
        add("Baile", {**mouth, "flap": beat * 0.8,
                      "lift": (max(0.0, beat) * 16, max(0.0, -beat) * 16),
                      "bounce": beat * 10}, "happy", angle=beat * 0.3,
            pivot=(CX, GROUND), dx=beat * 14, hop=abs(beat) * 6, front=rain,
            beams=(48, 56, 108, 255))


def egg_eating():
    """El huevo no tiene pico: se come la moneda por la grieta."""
    frames, t = [], 0.0

    def add(caption, p_kw=None, mood="idle", **kw):
        nonlocal t
        t += 1 / 22
        frames.append(labelled(finish(scene(
            1, params(t, mood, **(p_kw or {})), **kw), 3), caption, 48))

    for f in range(4):
        add("En la luna")
    for f in range(5):
        u = (f + 1) / 5
        add("Cuidado!", {"look": (0, -1)}, "wow",
            coins=[(CX, -12 + 52 * u * u, 11, f)])
    for f in range(9):
        u = f / 8

        def bonk(c, f=f):
            if f < 6:
                c.text(40, 30, "¡TOC!", 20 + (f < 2) * 6, WHITE, 14)
            stars(c, CX, 50, f / 12)
        add("Auch", mood="dizzy", squash=0.25 * max(0.0, 1 - f / 4),
            angle=math.sin(f) * 0.2, pivot=(CX, GROUND),
            coins=[(CX + 52 * u, 40 + 84 * u * u - math.sin(u * math.pi) * 26,
                    11, f * 0.8)], front=bonk)
    for f in range(4):
        add("Dinero!", {"gape": 0.3}, "money", hop=9 if f < 2 else 0,
            coins=[(138, 124, 11, 0)], beams=(48, 56, 108, 255))
    for f in range(12):  # la moneda salta a la grieta abierta
        u = ease(f / 11)
        x = 138 + (CX - 138) * u
        y = 124 - 24 * u - math.sin(u * math.pi) * 78
        add("Abre grande", {"gape": min(1.0, f / 4),
                            "look": (1 - u, -math.sin(u * math.pi))}, "wow",
            coins=[(x, y, 11 - 4 * max(0.0, u - 0.7) / 0.3, f * 0.8)])
    for f in range(16):
        chew = math.sin(f * 1.25)

        def crunch(c, f=f, chew=chew):
            if f < 4:
                c.text(40, 40, "¡ÑAM!", 18 + f * 3, GOLD[0], 14)
            else:
                c.text(140 if chew > 0 else 32, 44, "ñam", 15, GOLD[0],
                       -14 if chew > 0 else 14)
        add("Mastica", {"gape": max(0.0, chew) * 0.45, "puff": 1.0}, "happy",
            angle=chew * 0.16, pivot=(CX, GROUND), squash=abs(chew) * 0.08,
            front=crunch)
    for f in range(8):
        u = f / 7

        def shine(c, u=u):
            for i in range(8):
                a = i * TAU / 8 + u * 2
                sparkle(c, CX + math.cos(a) * (30 + u * 26),
                        92 + math.sin(a) * (30 + u * 22), 7 - u * 5)
        add("Glup", mood="squint" if u < 0.5 else "happy",
            squash=-0.14 * math.sin(u * math.pi), front=shine)
    dance(add, 18, egg_face=True)
    return frames


def love(level):
    """Caricia: brinca contento entre corazones."""
    frames = []
    for f in range(22):
        t = f / 22
        beat = abs(math.sin(t * TAU))

        def hearts(c, f=f):
            for x, delay in ((30, 0.0), (142, 0.35), (50, 0.65), (122, 0.85)):
                u = (f / 22 + delay) % 1
                heart(c, x + math.sin(f / 3 + delay * 6) * 4, 96 - u * 82,
                      4 + 4 * math.sin(u * math.pi))
        p = params(t, "happy", tongue=0.7 if f > 10 else 0,
                   gape=0 if level == 1 else 0.35, puff=float(level == 1),
                   flap=beat * 0.6, bounce=beat * 8)
        frames.append(labelled(finish(scene(
            level, p, hop=beat * 11, squash=0.12 if beat < 0.3 else -0.04,
            angle=math.sin(t * TAU * 2) * 0.1, pivot=(CX, GROUND),
            front=hearts), 3), "Caricia", 48))
    return frames


def heart(c, x, y, r):
    points = [(x + r * 0.07 * 16 * math.sin(a) ** 3,
               y - r * 0.07 * (13 * math.cos(a) - 5 * math.cos(2 * a)
                               - 2 * math.cos(3 * a) - math.cos(4 * a)))
              for a in (i / 40 * TAU for i in range(40))]
    c.part(c.poly(points), (255, 108, 138), (120, 26, 62), 1.0)


def sleeping(level, count=10):
    frames = []
    for f in range(count):
        t = f / count

        def letters(c, t=t):
            for i in range(2):
                u = (t + i * 0.5) % 1
                c.text(134 + u * 18, 46 - u * 30, "Z", int(9 + u * 8),
                       (170, 204, 255))
        p = params(t, "sleep", tongue=0, bounce=6)
        frames.append(labelled(finish(scene(
            level, p, squash=0.06 + 0.04 * math.sin(t * TAU),
            front=letters), 3), "Dormido", 48))
    return frames


def ease(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3 - 2 * u)


def ease_arc(u):
    return math.sin(min(1.0, u) * math.pi)


# ------------------------------------------------------ Evolucion con luz

def silhouette(image, whiteness, halo=0.0):
    """Aclara al personaje hasta dejar su silueta blanca, con resplandor."""
    alpha = image.getchannel("A")
    white = Image.new("RGBA", image.size, (255, 255, 255, 255))
    out = Image.blend(image, white, whiteness)
    out.putalpha(alpha)
    if halo <= 0:
        return out
    glow = Image.new("RGBA", image.size, (150, 214, 255, 0))
    soft = alpha.filter(ImageFilter.GaussianBlur(S * 5))
    glow.putalpha(soft.point(lambda v: min(255, int(v * 1.7 * halo))))
    glow.alpha_composite(out)
    return glow


def grow(image, factor):
    """Escala la silueta desde los pies."""
    size = (max(1, round(image.width * factor)),
            max(1, round(image.height * factor)))
    scaled = image.resize(size, Image.BILINEAR)
    out = Image.new("RGBA", image.size, (0, 0, 0, 0))
    at = (round(CX * S - CX * S * factor),
          round(GROUND * S - GROUND * S * factor))
    out.paste(scaled, at)
    return out


def mix(a, b, u):
    return tuple(round(x + (y - x) * u) for x, y in zip(a, b))


def motes(c, t, amount, inward=False):
    rng = random.Random(12)
    for _ in range(int(26 * amount)):
        a, d, speed = rng.uniform(0, TAU), rng.uniform(0, 1), rng.uniform(1, 2)
        u = (d + t * speed) % 1
        if inward:
            u = 1 - u
        r = 18 + u * 76
        sparkle(c, CX + math.cos(a) * r, 80 + math.sin(a) * r * 0.8,
                1.5 + 3 * (1 - u), (220, 240, 255))


def evolving(old, new, intro=True):
    frames, t = [], 0.0
    night = (6, 8, 22)
    ray = (40, 62, 128, 255)

    def tick(step=1 / 24):
        nonlocal t
        t += step
        return t

    def add(caption, image, dark=1.0, beams=False, front=None, shake=0.0,
            strength=1.0):
        c = backdrop(t, mix(PANEL, night, dark), ray if beams else None,
                     strength)
        moved = Image.new("RGBA", image.size, (0, 0, 0, 0))
        moved.paste(image, (round(shake * S), 0))
        c.image.alpha_composite(moved)
        if front:
            front(c)
        frames.append(labelled(finish(c, 3), caption, 48))

    for _ in range(9 if intro else 0):
        add(f"Nivel {old}", layer(old, params(tick())), 0)
    for f in range(9):
        add("Que pasa?", layer(old, params(tick(), "wow", pop=1.2, tongue=0)),
            f / 9, shake=((f % 2) * 2 - 1) * f * 0.35,
            front=lambda c: c.text(144, 34, "?", 24))
    still_old = layer(old, params(0.1, "wow", pop=1.2, tongue=0))
    still_new = layer(new, params(0.1, "wow", pop=1.2, tongue=0))
    for f in range(14):  # se ilumina
        tick()
        u = ease(f / 13)
        add("Se ilumina", silhouette(still_old, u, u),
            front=lambda c, u=u: motes(c, t, u))
    for _ in range(6):
        tick()
        add("Silueta", silhouette(still_old, 1, 1),
            front=lambda c: motes(c, t, 1))
    phase = 0.0
    for f in range(34):  # alterna las siluetas cada vez mas rapido
        tick()
        u = f / 33
        phase += 0.07 + u * u * 0.43
        showing_new = int(phase * 2) % 2 == 1
        pulse = abs(math.sin(phase * TAU))
        image = silhouette(still_new if showing_new else still_old, 1, 1)
        add("Cambiando...", grow(image, 0.82 + 0.18 * pulse), beams=True,
            strength=0.35 + u * 0.65,
            front=lambda c, u=u: motes(c, t, 1, True))
    solid = silhouette(still_new, 1, 1)
    for f in range(7):
        tick()
        add("Silueta nueva", grow(solid, 1.0 + math.sin(f / 6 * math.pi) * 0.1),
            beams=True, front=lambda c: motes(c, t, 1))
    for f in range(5):  # destello
        tick()

        def flash(c, f=f):
            veil = Image.new("RGBA", c.image.size,
                             (255, 255, 255, int(255 * (1 - f / 6))))
            c.image.alpha_composite(veil)
        add("Destello", solid, beams=True, front=flash)
    colored = layer(new, params(0.1, "happy", gape=0.6, tongue=0))
    for f in range(9):  # aparecen los colores
        tick()
        u = 1 - ease(f / 8)

        def rings(c, f=f):
            for k in range(2):
                r = 22 + f * 11 + k * 18
                for i in range(18):
                    a = i * TAU / 18 + k * 0.17
                    sparkle(c, CX + math.cos(a) * r,
                            80 + math.sin(a) * r * 0.85, 5 - f * 0.4,
                            GOLD[2])
        add("Ya esta!", silhouette(colored, u, u), 1 - f / 14, True, rings)
    for f in range(28):  # presume
        tick()
        beat = abs(math.sin(f / 8 * math.pi)) if f < 20 else 0.0
        mood = "happy" if f < 17 else "idle"
        image = layer(new, params(t, mood, gape=0.6 if f < 17 else 0,
                                  tongue=0 if f < 17 else 0.9,
                                  bounce=beat * 9),
                      hop=beat * 13, squash=0.14 if beat < 0.25 and f < 20
                      else 0)

        def title(c, f=f):
            c.text(86, 142, f"¡NIVEL {new}!", min(18, 7 + f * 3))
            for i in range(4):
                u = (f / 12 + i / 4) % 1
                sparkle(c, 18 + i * 46, 40 + (i % 2) * 24,
                        7 * math.sin(u * math.pi))
        add("Presume", image, max(0.0, 0.4 - f / 30), True, title)
    return frames
