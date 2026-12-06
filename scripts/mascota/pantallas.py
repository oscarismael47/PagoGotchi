"""Animaciones de cada pantalla y estado: Gotchi usa los objetos.

Los objetos se dibujan en la pantalla y los brazos salen de los hombros del
pollito hasta el punto donde agarra cada cosa.
"""
import math

import pollito
from lienzo import CX, GOLD, GROUND, S, coin, sparkle
from pollito import INK, WHITE, ease
from pollito_piezas import SHELL, bill

TAU = math.tau
# nivel: (altura de la cara, radio de la cara, separacion y altura del hombro)
SHAPE = {
    1: (82, 22, 24, 100), 2: (76, 29, 24, 92), 3: (87, 33, 30, 96),
    4: (85, 33, 31, 94), 5: (62, 29, 24, 94), 6: (60, 28, 25, 93),
    7: (48, 23, 21, 80), 8: (57, 27, 30, 92), 9: (57, 25, 24, 93),
    10: (50, 24, 26, 89),
}
BOTH = (-1, 1)


# ------------------------------------------------------------------ Brazos

def spot(x, y, move):
    """Donde queda en la pantalla un punto del pollito con esa postura."""
    c = pollito.Canvas()
    c.pose(move.get("k", 1.0), move.get("squash", 0.0), move.get("hop", 0.0),
           move.get("dx", 0.0))
    c.angle = move.get("angle", 0.0)
    c.pivot = move.get("pivot", (CX, GROUND))
    px, py = c.at(x, y)
    return px / S, py / S


def eye_spot(level, side, move):
    y, r = SHAPE[level][:2]
    if level == 1:
        return spot(CX + side * 9, 80, move)
    return spot(CX + side * r * 0.42, y - r * 0.17, move)


def arm(c, level, start, end, side):
    tone = pollito.GOLDEN if level == 10 else pollito.YELLOW
    (ax, ay), (bx, by) = start, end
    if by < ay - 18:  # al alzar los brazos el codo sale hacia fuera
        elbow = ((ax + bx) / 2 + side * 22, (ay + by) / 2 + 4)
    else:
        elbow = ((ax + bx) / 2 + side * 5, (ay + by) / 2 + 6)
    if level >= 4:  # plumas de billete bajo el brazo
        bill(c, ax + side * 5, ay + 8, 17, 8, math.pi / 2 - side * 0.7)
    c.plush(c.stroke([start, elbow, end], 5.4, 3.8), tone, 3)
    angle = math.atan2(by - elbow[1], bx - elbow[0])
    for spread in (-0.6, 0.0, 0.6):  # puntas del ala, como dedos
        a = angle + spread
        c.plush(c.oval(bx + math.cos(a) * 3.5, by + math.sin(a) * 3.5, 4.0,
                       2.5, a), tone, 2, 1.0)


def lift(level, k, top):
    """Cuanto subir al pollito para que el pico quede arriba de `top`."""
    y, r = SHAPE[level][:2]
    chin = 97 if level == 1 else y + r * 0.69
    return max(0.0, GROUND - (GROUND - chin) * k - top)


def frame(level, t, mood="idle", move=None, free=(), draw=None, behind=None,
          color=pollito.PANEL, **face):
    """Un cuadro. `draw(c, reach)` dibuja objetos y usa reach(lado, punto)."""
    move = {"pivot": (CX, GROUND), **(move or {})}
    face.setdefault("tongue", 0)
    if level == 1 and face.get("gape", 0) > 0:
        face["puff"] = 1.0
        face["gape"] = 0
    p = pollito.params(t, mood, free=free, **face)

    def front(c):
        def reach(side, target):
            _, _, sx, sy = SHAPE[level]
            start = spot(CX + side * sx, sy, move)
            arm(c, level, start, target, side)
        if draw:
            draw(c, reach)
    image = pollito.finish(pollito.scene(level, p, front=front,
                                         behind=behind, color=color,
                                         **move), 3)
    return pollito.labelled(image, "", 48)


def mix(a, b, u):
    return (a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u)


def drop(c, x, y):
    c.part(c.curve([(x, y - 8), (x + 5, y + 1), (x, y + 5), (x - 5, y + 1)]),
           (130, 214, 255), INK, 1.1)


# ---------------------------------------------------- Teclea la calculadora

def monto(level, count=32):
    keys = ((0, 0), (2, 1), (1, 0), (2, 0), (0, 1), (1, 1))
    frames = []
    for f in range(count):
        i, step = min(f // 4, 5), f % 4
        done = f >= 24
        col, line = keys[i]
        target = (92 + col * 11, 111 + line * 11)
        pressed = not done and step >= 2
        raised = 0 if pressed else 12 - step * 3
        hand = ((126, 96) if done
                else (target[0] + 4, target[1] - 1 - raised))

        def draw(c, reach, i=i, pressed=pressed, done=done, f=f, hand=hand,
                 target=target):
            c.part(c.rect(86, 116, 72, 34, 7), (74, 84, 132), INK, 1.5,
                   (50, 56, 96), (122, 134, 188), 6)
            c.part(c.rect(68, 114, 30, 18, 3), (150, 240, 220), INK, 0.9)
            shown = "$" + "125840"[:i + (1 if pressed or done else 0)]
            if not done or f % 4 < 3:
                c.text(68, 114, shown, 8, (30, 74, 70))
            for r in range(2):
                for k in range(3):
                    on = pressed and (k, r) == keys[i]
                    c.part(c.rect(92 + k * 11, 111 + r * 11 + (2 if on else 0),
                                  8, 8, 2), GOLD[0] if on else (224, 230, 250),
                           INK, 0.8)
            reach(-1, (52, 118))
            reach(1, hand)
            if pressed:
                for side in (-1, 1):
                    sparkle(c, target[0] + side * 8, target[1] - 9, 4, WHITE)
            if done:
                c.text(142, 56, "¡bip!", 14, (150, 255, 220), -10)
                sparkle(c, 140, 92 + f % 3 * 2, 6)
        hop = lift(level, 0.9, 96)
        if done:
            hop += abs(math.sin((f - 24) / 4 * math.pi)) * 7
        frames.append(frame(
            level, f / count, "happy" if done else "idle",
            {"k": 0.9, "hop": hop, "squash": 0.07 if pressed else 0.0,
             "angle": 0.05 if pressed else 0.0}, BOTH, draw,
            look=((col - 1) * 0.5 + 0.3, 0.9),
            tongue=0 if done else 0.5, gape=0.5 if done else 0,
            puff=float(done and level == 1)))
    return frames


# ------------------------------------------------------ Habla por telefono

def handset(c, x, y, angle):
    c.part(c.rect(x, y, 20, 36, 6, angle), (44, 46, 74), INK, 1.4,
           (28, 30, 52), (104, 108, 150), 5)
    c.part(c.rect(x + math.sin(angle) * 2, y - math.cos(angle) * 2, 13, 22, 3,
                  angle), (110, 214, 250))


def telefono(level, count=36):
    y_face, r = SHAPE[level][:2]
    frames = []
    for f in range(count):
        ringing = f < 10
        up = ease((f - 10) / 5)
        listening = 26 <= f < 31
        talking = f >= 15 and not listening
        move = {"dx": -10, "k": 0.92, "angle": 0.09 * up,
                "hop": abs(math.sin(f * 0.8)) * 2 if talking else 0}
        ear = spot(CX + r * 1.05 + 3, y_face + 4, move)
        low = (124 + (math.sin(f * 2.6) * 3 if ringing else 0), 110)
        place = mix(low, ear, up)
        gape = (0.7 if f % 4 < 2 else 0.15) if talking else 0

        def draw(c, reach, f=f, place=place, up=up, ringing=ringing):
            handset(c, place[0], place[1], 0.15 - 0.5 * up)
            reach(1, (place[0] + 6, place[1] + 13))
            if ringing:
                for s in (-1, 1):
                    for k in (0, 6):
                        x = place[0] + s * (15 + k)
                        c.zigzag([(x, place[1] - 17), (x + s * 4, place[1] - 9),
                                  (x, place[1] - 1)], GOLD[2], 1.8)
            elif listening:
                reach(-1, (52, 108))
                c.text(32, 40, "ajá...", 12, (170, 204, 255), 10)
            else:  # gesticula mientras habla
                a = f * 0.9
                reach(-1, (30 + math.cos(a) * 9, 88 + math.sin(a) * 12))
                if f >= 15 and f % 8 < 5:
                    big = f % 16 < 8
                    c.text(30 if big else 40, 34 if big else 52,
                           "¡pío!" if big else "pío pío", 13, WHITE,
                           12 if big else -8)
        frames.append(frame(
            level, f / count,
            "wow" if ringing else "happy" if listening else "idle", move,
            (1,) if ringing else BOTH, draw, look=(0.8, 0.5) if ringing else (-0.7, -0.1), gape=gape))
    return frames


# ----------------------------------------------------------------- Lee

def book(c, x, y):
    c.part(c.rect(x, y + 2, 62, 36, 4), (150, 84, 200), INK, 1.5,
           (112, 56, 158))
    for s in (-1, 1):
        c.part(c.rect(x + s * 14, y - 1, 27, 30, 2), WHITE, INK, 0.9)
        for i in range(4):
            c.zigzag([(x + s * 14 - 9, y - 10 + i * 6),
                      (x + s * 14 + 9, y - 10 + i * 6)], (140, 150, 196), 1.4)


def leyendo(level, count=36):
    radius = SHAPE[level][1] if level > 1 else 24
    frames = []
    for f in range(count):
        u = ease((f - 20) / 10) if 20 <= f <= 30 else 0.0
        turning = 20 <= f <= 30
        found = f > 30
        move = {"k": 0.9, "hop": lift(level, 0.9, 96),
                "squash": 0.03 * math.sin(f / count * TAU * 2),
                "angle": 0.04 * math.sin(f / count * TAU)}
        hand = (120 - 64 * u, 119 - math.sin(u * math.pi) * 24)

        def draw(c, reach, turning=turning, found=found, hand=hand,
                 move=move):
            x, y = 86, 115
            book(c, x, y)
            if turning:
                c.part(c.poly([(x, y - 16), (x, y + 14),
                               (hand[0], hand[1] + 6),
                               (hand[0], hand[1] - 8)]), (222, 230, 255), INK,
                       1.0)
            reach(-1, (x - 32, y + 5))
            reach(1, hand if turning else (x + 32, y + 5))
            # Anteojos para leer.
            size = max(6.5, radius * 0.27)
            eyes = [eye_spot(level, s_, move) for s_ in BOTH]
            for ex, ey in eyes:
                ring = [(ex + math.cos(a) * size, ey + 1 + math.sin(a) * size)
                        for a in (i / 18 * TAU for i in range(19))]
                c.zigzag(ring, (60, 40, 90), 1.7)
            c.zigzag([(eyes[0][0] + size, eyes[0][1]),
                      (eyes[1][0] - size, eyes[1][1])], (60, 40, 90), 1.7)
            if found:
                c.text(142, 52, "¡ajá!", 15, GOLD[0], -10)
        frames.append(frame(
            level, f / count, "wow" if found else "idle", move, BOTH, draw,
            look=(0.7 * math.sin(f * 0.75), 0.9),
            tongue=0.6 if turning else 0))
    return frames


# ------------------------------------------------- Trepa por las graficas

def reportes(level, count=40):
    stairs = ((34, 0), (86, 18), (117, 36), (148, 52))  # centro y altura
    small = 0.44 if level >= 8 else 0.52
    frames = []
    for f in range(count):
        grow = 12 * ease((f - 29) / 5) * (1 - ease((f - 36) / 3))
        # (cuadro inicial, final, desde, hasta) de cada salto
        jumps = ((6, 11, 0, 1), (15, 20, 1, 2), (23, 28, 2, 3), (36, 39, 3, 0))
        place, hop, squash, air = 0, 0.0, 0.0, False
        x, base = stairs[0]
        for a, b, start, end in jumps:
            if f >= a:
                u = min(1.0, (f - a + 1) / (b - a + 1))
                x = stairs[start][0] + (stairs[end][0] - stairs[start][0]) * u
                base = (stairs[start][1]
                        + (stairs[end][1] - stairs[start][1]) * u)
                air = f <= b
                hop = math.sin(u * math.pi) * 20 if air else 0.0
                if not air and f - b <= 2:
                    squash = 0.22 - (f - b - 1) * 0.1
                place = end
        top = place == 3 and not air
        height = base + (grow if place == 3 else 0.0)

        def behind(c, grow=grow):
            colors = ((255, 104, 120), (90, 200, 245), (80, 206, 130))
            for i, color in enumerate(colors):
                bx, tall = stairs[i + 1]
                tall += grow if i == 2 else 0
                c.part(c.rect(bx, GROUND - tall / 2 + 2, 27, tall + 4, 4),
                       color, INK, 1.4,
                       tuple(int(v * 0.72) for v in color))

        def draw(c, reach, top=top, f=f):
            if top and 29 <= f < 36:
                c.text(52, 30, "¡sube!", 17, (130, 255, 170), 10)
                for s in (-1, 1):
                    sparkle(c, 148 + s * 22, 34 + (f % 3) * 4, 6)
        mood = "happy" if top else "wow" if air else "idle"
        frames.append(frame(
            level, f / count, mood,
            {"dx": x - CX, "hop": height + hop, "k": small, "squash": squash},
            (), draw, behind, look=(0.9, -0.8),
            flap=math.sin(f * 2.2) * 0.8 if air or top else 0,
            gape=0.5 if top else 0.2 if air else 0))
    return frames


# ------------------------------------------------------- Aprieta tuercas

def gear(c, x, y, r, angle, color):
    points = []
    for i in range(32):
        a = angle + i * TAU / 32
        reach_ = r if (i // 2) % 2 else r * 0.76
        points.append((x + math.cos(a) * reach_, y + math.sin(a) * reach_))
    c.part(c.poly(points), color, INK, 1.4,
           tuple(int(v * 0.75) for v in color))


def ajustes(level, count=32):
    y_face, r = SHAPE[level][:2]
    bolt = (134, 112)
    frames, turn = [], 0.0
    for f in range(count):
        phase = f / 8 * TAU
        swing = math.sin(phase)
        pushing = math.cos(phase) > 0
        if pushing:
            turn += 0.16
        a = math.pi + 0.12 + swing * 0.42
        end = (bolt[0] + math.cos(a) * 34, bolt[1] + math.sin(a) * 34)
        wiping = 24 <= f < 30
        move = {"dx": -24, "k": 0.86, "angle": 0.1 - swing * 0.09,
                "squash": 0.07 if pushing else 0.0}

        def draw(c, reach, f=f, end=end, turn=turn, pushing=pushing,
                 move=move, wiping=wiping):
            gear(c, bolt[0], bolt[1], 26, turn, (178, 190, 226))
            gear(c, 155, 72, 13, -turn * 2, GOLD[0])
            c.part(c.stroke([end, bolt], 4.8), (236, 84, 70), INK, 1.4,
                   (176, 50, 46))
            c.part(c.oval(bolt[0], bolt[1], 11, 11), (206, 214, 240), INK, 1.3)
            c.part(c.poly([(bolt[0] + math.cos(turn + i * TAU / 6) * 6,
                            bolt[1] + math.sin(turn + i * TAU / 6) * 6)
                           for i in range(6)]), (96, 106, 150), INK, 1.0)
            reach(1, mix(end, bolt, 0.08))
            # Casco de obra.
            hx, hy = spot(CX, y_face - r * 0.72, move)
            wide = max(17, r * 0.74)
            dome = [(hx + math.cos(a_) * wide, hy + math.sin(a_) * wide * 0.8)
                    for a_ in (math.pi + i * math.pi / 14 for i in range(15))]
            c.part(c.poly(dome), (255, 118, 56), INK, 1.4, (206, 80, 36),
                   (255, 178, 110), 5)
            c.part(c.rect(hx, hy + 1, wide * 2.5, 6, 3), (255, 150, 80), INK,
                   1.3)
            if pushing and f % 8 in (1, 2, 3):
                for k in range(3):
                    sparkle(c, bolt[0] + 10 + k * 6, bolt[1] - 26 + k * 7,
                            5 - k, GOLD[2])
            if f % 16 < 6:
                c.text(144, 36, "¡clic!", 12, WHITE, -12)
            if wiping:  # se limpia el sudor de la frente
                fx, fy = spot(CX - r * 0.9 + (f - 24) * r * 0.1,
                              y_face - r * 0.6, move)
                reach(-1, (fx, fy))
                drop(c, 16, 54 + (f - 24) * 8)
        frames.append(frame(
            level, f / count, "squint" if pushing else "idle", move,
            BOTH if wiping else (1,), draw, look=(0.9, 0.6), tongue=0.7))
    return frames


# ------------------------------------------------ Toca el codigo QR

def qr(level, count=30):
    frames = []
    for f in range(count):
        inviting = f >= 18
        beat = abs(math.sin(f / 6 * math.pi))
        tap = 0.0 if inviting else beat
        move = {"dx": -22 - tap * 8, "k": 0.9, "angle": -0.08 - tap * 0.1,
                "hop": beat * 4 if inviting else 0}
        knock = (24 - 17 * tap, 94)

        def draw(c, reach, f=f, tap=tap, knock=knock, inviting=inviting):
            if inviting:
                reach(-1, (10, 92 + math.sin(f * 1.4) * 4))
                a = f * 1.3
                reach(1, (112 + math.sin(a) * 12, 74 - abs(math.cos(a)) * 8))
                c.text(86, 14, "¡aquí!", 17, GOLD[0])
                for k in range(3):  # lineas que apuntan al codigo
                    c.zigzag([(4, 66 + k * 20), (18, 70 + k * 16)], GOLD[2],
                             2.2)
            else:
                reach(-1, knock)
                if tap > 0.75:
                    for radius in (10, 18):
                        arc = [(knock[0] - 4 + math.cos(a_) * radius,
                                knock[1] + math.sin(a_) * radius)
                               for a_ in (-0.9 + i * 0.3 for i in range(7))]
                        c.zigzag(arc, WHITE, 2.2)
                    c.text(34, 40, "toc", 15, WHITE, 12)
        frames.append(frame(
            level, f / count, "happy" if inviting else "idle", move,
            BOTH if inviting else (-1,), draw,
            look=(0.0, 0.0) if inviting else (-1.0, 0.1),
            gape=0.5 if inviting else 0, puff=float(inviting and level == 1)))
    return frames


# -------------------------------------------------- Busca con la lupa

def buscando(level, count=40):
    frames = []
    for f in range(count):
        ground = 16 <= f < 30
        found = f >= 32
        sweep = math.sin(f / 7 * math.pi)
        move = {"dx": -8, "k": 0.92,
                "angle": 0.2 if ground else sweep * 0.1,
                "squash": 0.08 if ground else 0.0}
        eye = eye_spot(level, 1, move)
        low = (120 + sweep * 16, 112)
        u = ease((f - 15) / 4) * (1 - ease((f - 29) / 3))
        lens = mix((eye[0] + 3, eye[1] + 1), low, u)

        def draw(c, reach, f=f, lens=lens, u=u, sweep=sweep, ground=ground,
                 found=found):
            x, y = lens
            grip = (x + 21, y + 22)
            reach(1, grip)
            c.part(c.stroke([(x + 11, y + 12), grip], 4.2), (150, 90, 52),
                   INK, 1.3)
            c.part(c.oval(x, y, 19, 19), (176, 190, 226), INK, 1.5)
            c.part(c.oval(x, y, 15, 15), (190, 236, 255), INK, 1.0)
            if u < 0.3:  # el ojo se ve enorme tras la lupa
                pollito.eye(c, x, y + 1, 9.5, "idle", (sweep, 0.1), 1)
            c.zigzag([(x - 11, y - 3), (x - 6, y - 10)], WHITE, 2.4)
            for k in range(1 + (f // 3) % 3):  # ondas de radio
                radius = 8 + k * 7
                arc = [(28 + math.cos(a) * radius, 38 + math.sin(a) * radius)
                       for a in (-2.4 + i * 0.28 for i in range(7))]
                c.zigzag(arc, (110, 214, 250), 2.0)
            if ground:
                c.text(142, 62, "?", 22, WHITE, -10)
            if found:
                c.text(142, 34, "¡ya!", 17, GOLD[0], -10)
        frames.append(frame(
            level, f / count, "happy" if found else "idle", move, (1,), draw,
            look=(0.8, 0.9) if ground else (sweep, 0.0),
            tongue=0.6 if ground else 0, gape=0.4 if found else 0))
    return frames


# ------------------------------------------------------------ Con hambre

def bowl(c, x, y, angle):
    ca, sa = math.cos(angle), math.sin(angle)

    def turned(px, py):
        return x + px * ca - py * sa, y + px * sa + py * ca
    half = [turned(math.cos(a) * 21, math.sin(a) * 17 - 5)
            for a in (i * math.pi / 14 for i in range(15))]
    c.part(c.poly(half), (110, 170, 240), INK, 1.5, (70, 120, 196),
           (176, 214, 255), 5)
    rim = [turned(math.cos(a) * 21, math.sin(a) * 5 - 5)
           for a in (i / 24 * TAU for i in range(24))]
    c.part(c.poly(rim), (52, 70, 130), INK, 1.3)


def hambre(level, count=40):
    belly = pollito.BODY[level][2] if level > 1 else 106
    frames = []
    for f in range(count):
        rub = f < 14
        showing = 14 <= f < 28
        biting = f >= 28
        jump = max(0.0, math.sin((f - 29) / 7 * math.pi)) if biting else 0.0
        popped = f >= 33
        move = {"dx": 8, "k": 0.9, "squash": 0.07}
        if rub:
            move["dx"] = 4 + math.sin(f * 7) * 1.5
        if showing:
            move = {"k": 0.9, "hop": lift(level, 0.9, 94),
                    "angle": 0.05 * math.sin(f)}
        if biting:
            move = {"dx": 12 - 40 * jump, "k": 0.9, "hop": 30 * jump,
                    "angle": -0.22 * jump,
                    "squash": 0.2 if f >= 36 else 0.0}
        tip = ease((f - 16) / 5) * math.pi
        place = (86 + (math.sin(f * 3) * 4 if f >= 21 else 0), 114)

        def draw(c, reach, f=f, rub=rub, showing=showing, biting=biting,
                 popped=popped, move=move, place=place, tip=tip):
            if rub:
                low = min(118, belly)
                for s in BOTH:
                    a = f * 1.2 * s
                    reach(s, spot(CX + s * 11 + math.cos(a) * 5,
                                  low + math.sin(a) * 4, move))
                c.text(142, 104, "grrr", 15, (255, 180, 120),
                       math.sin(f * 2) * 10)
            elif showing:
                bowl(c, place[0], place[1], tip)
                reach(-1, (place[0] - 21, place[1] - 2))
                reach(1, (place[0] + 21, place[1] - 2))
                if f >= 21:  # de un plato vacio solo sale una mosca
                    u = (f - 21) / 7
                    x = place[0] + 20 + math.sin(u * 9) * 12 + u * 40
                    y = place[1] + 8 - u * 84
                    c.part(c.oval(x - 4, y - 3, 3.5, 2.2, -0.5), WHITE, INK,
                           0.8)
                    c.part(c.oval(x + 4, y - 3, 3.5, 2.2, 0.5), WHITE, INK,
                           0.8)
                    c.part(c.oval(x, y, 2.8, 3.2), (50, 44, 60))
            if biting and not popped:
                for x, y, size in ((54, 56, 3), (44, 47, 4.5)):
                    c.part(c.oval(x, y, size, size), WHITE, INK, 1.0)
                c.part(c.oval(26, 28, 21, 19), WHITE, INK, 1.4)
                coin(c, 26, 28, 12, math.sin(f) * 0.4)
            if popped and f < 37:
                for k in range(6):
                    a = k * TAU / 6
                    d = 8 + (f - 33) * 7
                    c.part(c.oval(26 + math.cos(a) * d, 28 + math.sin(a) * d,
                                  5 - (f - 33), 5 - (f - 33)), WHITE, INK, 0.8)
                c.text(44, 24, "¡puf!", 14, WHITE, 10)
        free = BOTH if rub or showing else ()
        frames.append(frame(
            level, f / count, "wow" if biting and not popped else "sad", move,
            free, draw, look=((-0.9, -0.9) if biting and not popped else
                              (0.8, 0.4) if showing else (0.0, 0.8)),
            gape=0.9 if biting and not popped else 0))
    return frames


# ------------------------------------------------------------------ Error

def cross(c, x, y, angle):
    c.part(c.oval(x, y, 22, 20), (238, 68, 82), INK, 1.5, (180, 36, 56),
           (255, 140, 148), 6)
    for turn in (0.78, -0.78):
        a = angle + turn
        c.part(c.rect(x, y, 28, 8, 3, a), WHITE, INK, 0.8)


def error(level, count=30):
    y_face, r = SHAPE[level][:2]
    crown = max(18, y_face - r - 10)
    frames = []
    for f in range(count):
        falling = f < 6
        hit = 6 <= f < 13
        holding = 13 <= f < 20
        move = {"k": 0.9, "dx": -4}
        if hit:
            move["squash"] = 0.3 * max(0.0, 1 - (f - 6) / 7)
        if holding:
            move["angle"] = math.sin(f * 1.8) * 0.12
        if f >= 20:
            move["angle"] = math.sin(f * 1.2) * 0.14
        top = spot(CX, crown, move)
        if falling:
            place = (top[0], -18 + (top[1] + 18) * (f / 5) ** 2)
        elif hit:
            place = (top[0], top[1] - math.sin((f - 6) / 6 * math.pi) * 10)
        elif holding:
            u = ease((f - 13) / 6)
            place = (top[0] + 24 * u, top[1] - 8 * math.sin(u * math.pi))
        else:
            u = (f - 20) / 9
            place = (top[0] + 24 + 74 * u, top[1] + 104 * u * u - 20 * u)
        spin = 0.0 if f < 13 else (f - 13) * 0.35

        def draw(c, reach, f=f, place=place, spin=spin, hit=hit,
                 holding=holding):
            cross(c, place[0], place[1], spin)
            if holding or hit and f > 9:
                for s in BOTH:
                    reach(s, (place[0] + s * 23, place[1] + 6))
            if hit and f < 10:
                for s in BOTH:
                    sparkle(c, place[0] + s * 30, place[1] + 10, 8, WHITE)
            if f >= 6:
                c.text(34, 26, "¡UPS!", min(18, 9 + (f - 6) * 3),
                       (255, 150, 150), 12)
            if f >= 14:
                for k, x in enumerate((30, 146)):
                    u = ((f - 14) / 10 + k * 0.5) % 1
                    drop(c, x, 56 + u * 40)
        free = BOTH if holding or hit and f > 9 else ()
        frames.append(frame(
            level, f / count, "wow" if falling else "dizzy", move, free, draw,
            look=(0.0, -1.0), tongue=0 if falling else 0.8,
            gape=0.4 if falling else 0))
    return frames


# ------------------------------------------- La moneda se le escapa

def sinpago(level, count=36):
    lean = 0.45 if level >= 8 else 1.0
    frames = []
    for f in range(count):
        reaching = f < 7
        chasing = 7 <= f < 17
        falling = 17 <= f < 23
        down = f >= 23
        coin_x = 124 if reaching else 124 + (f - 6) * 5.2
        if reaching:
            move = {"dx": -28, "k": 0.88, "angle": 0.04 * f}
            hand = mix((78, 104), (110, 119), ease(f / 6))
        elif chasing:
            u = (f - 7) / 9
            move = {"dx": -28 + 28 * u, "k": 0.88, "angle": 0.25,
                    "hop": abs(math.sin(f * 1.6)) * 7}
            hand = (min(164, coin_x - 12), 114)
        else:
            u = ease((f - 17) / 5)
            sigh = math.sin((f - 23) / 12 * math.pi) if down else 0.0
            move = {"dx": -4 * u, "k": 0.88, "angle": 0.25 + 0.4 * u,
                    "hop": math.sin(u * math.pi) * 10,
                    "squash": 0.1 * max(0.0, sigh)}
            hand = (162, 108 + 12 * u)

        def draw(c, reach, f=f, coin_x=coin_x, hand=hand, falling=falling,
                 down=down):
            if coin_x < 186:
                bounce = abs(math.sin(f * 0.9)) * 7 if f >= 7 else 0
                coin(c, coin_x, 123 - bounce, 11, f * 0.9 if f >= 7 else 0)
            reach(1, hand)
            if falling:
                c.text(40, 34, "¡plaf!", 15, GOLD[0], 14)
                pollito.dust(c, 100, f)
            if down:
                c.text(138, 36 - (f - 23) * 0.6, "snif", 14, (170, 204, 255),
                       -10)
                drop(c, 30, 62 + (f - 23) * 3.5)
        move["angle"] *= lean
        legs = ((13 * (f % 2), 13 * (1 - f % 2)) if chasing else (0.0, 0.0))
        frames.append(frame(
            level, f / count, "squint" if falling else "sad" if down
            else "wow", move, (1,), draw, look=(0.9, 0.7),
            lift=legs, gape=0.5 if chasing else 0))
    return frames


# ------------------------------------------------------ Al encender

SPLASH = (12, 17, 44)  # C_SPLASH de la aplicacion


def spotlight(c):
    """Luz suave detras de Gotchi; se apaga antes de llegar a los bordes."""
    for i in range(7):
        c.soft(CX, 90, 66 - i * 7, 54 - i * 6, (70, 92, 180), 24)
    c.soft(CX, GROUND + 2, 56, 6, (90, 120, 220), 110)


def hola(level, count=52):
    """Cae, atrapa una moneda, se la come, mira caer el nombre y saluda.

    Los cuadros van a la par de splash.cpp: el nombre cae desde el cuadro 24.
    """
    mouth = 99 if level == 1 else pollito.BODY[level][0]
    shoulder_x, shoulder_y = SHAPE[level][2:]
    frames = []
    for f in range(count):
        t = f / 24
        face, move, free, draw = {}, {}, (), None
        if f < 10:  # cae desde arriba y rebota
            if f < 6:
                u = f / 5
                move = {"hop": 150 * (1 - u * u), "squash": -0.14}
            else:
                u = (f - 6) / 3
                move = {"hop": math.sin(u * math.pi) * 12,
                        "squash": 0.32 * (1 - u)}
            mood = "wow" if f < 6 else "squint"
            face = {"look": (0.0, 1.0), "flap": math.sin(f * 2.4)}
        elif f < 17:  # salta por la moneda
            u = (f - 9) / 7
            hop = math.sin(u * math.pi * 0.85) * 28
            y = -8 + (mouth - hop + 8) * ease(u)

            def draw(c, reach, y=y, u=u):
                coin(c, CX, y, 13 - 6 * u, u * 6)
            mood, move = "wow", {"hop": hop, "squash": -0.12 * u}
            face = {"look": (0.0, -1.0), "gape": 1.1, "flap": u}
        elif f < 26:  # se la come
            chew = math.sin((f - 17) * 1.4)

            def draw(c, reach, f=f):
                if f < 23:
                    c.text(34, 40, "¡ÑAM!", 17 + (f < 20) * 5, GOLD[0], 14)
                    for s in BOTH:
                        sparkle(c, CX + s * (36 + (f - 17) * 5), 70, 8, WHITE)
            mood = "happy"
            move = {"squash": 0.2 if f < 19 else abs(chew) * 0.05,
                    "angle": chew * 0.08}
            face = {"puff": 1.0, "chew": chew}
        elif f < 37:  # mira como cae el nombre
            beat = abs(math.sin((f - 26) * 0.9))
            mood = "wow"
            move = {"hop": beat * 7, "squash": 0.1 * (1 - beat)}
            face = {"look": (-0.9 + (f - 26) / 5.5, 1.0), "gape": 0.35,
                    "flap": beat * 0.5}
        else:  # saluda
            wave = math.sin((f - 37) * 1.1)
            mood, free = "happy", (1,)
            move = {"angle": -0.06 + wave * 0.04, "hop": max(0.0, wave) * 4}
            hand = (CX + shoulder_x + 20 + wave * 9,
                    max(22, shoulder_y - 40 - abs(wave) * 5))

            def draw(c, reach, f=f, hand=hand):
                reach(1, hand)
                if f >= 39:
                    c.text(32, 32, "¡Hola!", min(17, 8 + (f - 39) * 3), WHITE,
                           12)
                for i in range(3):
                    u = ((f - 37) / 12 + i / 3) % 1
                    sparkle(c, 22 + i * 64, 110 - u * 80,
                            6 * math.sin(u * math.pi))
            face = {"gape": 0.55}
        frames.append(frame(level, t, mood, move, free, draw, spotlight,
                            SPLASH, **face))
    return frames


# Nombre del archivo y su animacion.
ANIMATIONS = {
    "monto": monto, "telefono": telefono, "leyendo": leyendo,
    "reportes": reportes, "ajustes": ajustes, "qr": qr, "buscando": buscando,
    "hambre": hambre, "error": error, "sinpago": sinpago, "hola": hola,
}
