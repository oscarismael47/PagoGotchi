"""Genera splash_art.h: el pato de la pantalla de inicio y toda su animacion.

    py scripts/mascota/exportar_inicio.py           # escribe splash_art.h
    py scripts/mascota/exportar_inicio.py --vista   # ademas, GIF y hoja de revision

Las poses de "Pato blanco animaciones/poses/" se aplastan o estiran, se inclinan,
se les abre el pico (el cuac) o se les cierran los ojos (parpadeo), y quedan como
sprites con paleta comun y RLE. La animacion es una lista de cuadros a 30 por
segundo: cada uno dice que sprite va en cada capa (sombra, polvo, pato, texto,
destellos) y donde. La aplicacion solo los coloca (splash.cpp), asi que lo que
muestra la vista previa es lo que se ve en la placa. Para cambiar tiempos, alturas
o textos se edita la parte "Coreografia" y se vuelve a ejecutar.

Requiere Pillow.
"""
import argparse
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageOps

HERE = Path(__file__).resolve().parent
POSES = HERE / "Pato blanco animaciones" / "poses"
OUTPUT = HERE.parent.parent / "arduino_code" / "pagogotchi_app" / "splash_art.h"
PREVIEW = HERE / "salida" / "inicio"

# ----------------------------------------------------------------- Geometria
SCREEN_W, SCREEN_H = 480, 320
NAVY = (12, 17, 44)  # C_SPLASH
DUCK_X = SCREEN_W // 2
FEET_Y = 156  # borde inferior de las patas con el pato en el suelo
SCALE = 112 / 298  # la pose mas alta mide 112 px
SOURCE_ANCHOR = (119.5, 305)  # centro de las patas en la pose original
CANVAS = (170, 160)  # tamano de trabajo de un sprite del pato
CANVAS_ANCHOR = (85, 140)
SS = 3  # supersampling
FPS = 30
TOTAL_MS = 52 * 66  # igual que FRAMES * FRAME_MS en splash.cpp
FRAME_COUNT = math.ceil(TOTAL_MS * FPS / 1000)
PALETTE_COLORS = 64
ALPHA_MIN = 20  # menos cobertura que esto es fondo

# Capas, de atras hacia adelante.
SHADOW, DUST_L, DUST_R, DUCK, TEXT, SPARK_A, SPARK_B, SPARK_C = range(8)
SLOTS = 8

# Poses del pato (numero de archivo).
STAND, WINGS_UP, HOP, STEP = 9, 1, 3, 10

GOLD = (255, 214, 82)
ORANGE_EDGE = (214, 104, 22)
MOUTH = (122, 34, 36, 255)
INK = (30, 32, 48, 255)
FACE = (252, 252, 254, 255)


# ------------------------------------------------------- Edicion de las poses
def is_orange(p):
    r, g, b, a = p
    return a > 200 and r > 200 and 90 < g < 200 and b < 110 and r - b > 120


def is_dark(p):
    r, g, b, a = p
    return a > 200 and r < 80 and g < 80 and b < 100


def components(mask, width, height):
    seen = [[False] * width for _ in range(height)]
    found = []
    for y in range(height):
        for x in range(width):
            if not mask[y][x] or seen[y][x]:
                continue
            stack, points = [(x, y)], []
            seen[y][x] = True
            while stack:
                cx, cy = stack.pop()
                points.append((cx, cy))
                for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1),
                               (cx, cy - 1)):
                    if (0 <= nx < width and 0 <= ny < height and mask[ny][nx]
                            and not seen[ny][nx]):
                        seen[ny][nx] = True
                        stack.append((nx, ny))
            found.append(points)
    return found


def find_eyes(image):
    """Cajas (x0, y0, x1, y1) de los dos ojos: manchas oscuras y compactas."""
    width, height = image.size
    px = image.load()
    mask = [[y < 150 and is_dark(px[x, y]) for x in range(width)]
            for y in range(height)]
    eyes = []
    for points in components(mask, width, height):
        xs = [p[0] for p in points]
        ys = [p[1] for p in points]
        w, h = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
        if 120 < len(points) < 300 and 8 <= w <= 16 and 14 <= h <= 22:
            eyes.append((min(xs), min(ys), max(xs), max(ys)))
    return sorted(eyes)


def set_eyes(image, kind):
    """kind: 'blink' (rayita) o 'happy' (arcos ^ ^)."""
    out = image.copy()
    draw = ImageDraw.Draw(out)
    for x0, y0, x1, y1 in find_eyes(image):
        draw.ellipse((x0 - 3, y0 - 3, x1 + 3, y1 + 3), fill=FACE)
        cx, cy, w = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) + 6
        if kind == "blink":
            draw.rounded_rectangle((cx - w / 2, cy - 1.5, cx + w / 2, cy + 2.5),
                                   radius=2, fill=INK)
        else:
            draw.arc((cx - w / 2 - 1, cy - w / 2 + 3, cx + w / 2 + 1,
                      cy + w / 2 + 7), 200, 340, fill=INK, width=4)
    return out


def fit_curve(points, degree=2):
    """Polinomio por minimos cuadrados (sin numpy)."""
    n = degree + 1
    a = [[0.0] * n for _ in range(n)]
    b = [0.0] * n
    for x, y in points:
        powers = [(x / 100.0) ** k for k in range(n)]
        for i in range(n):
            b[i] += powers[i] * y
            for j in range(n):
                a[i][j] += powers[i] * powers[j]
    for i in range(n):
        pivot = max(range(i, n), key=lambda r: abs(a[r][i]))
        a[i], a[pivot] = a[pivot], a[i]
        b[i], b[pivot] = b[pivot], b[i]
        for r in range(i + 1, n):
            f = a[r][i] / a[i][i]
            for c in range(i, n):
                a[r][c] -= f * a[i][c]
            b[r] -= f * b[i]
    coef = [0.0] * n
    for i in range(n - 1, -1, -1):
        coef[i] = (b[i] - sum(a[i][j] * coef[j] for j in range(i + 1, n))
                   ) / a[i][i]
    return lambda x: sum(coef[k] * (x / 100.0) ** k for k in range(n))


def open_beak(image, depth):
    """Baja la mandibula `depth` px (en la pose original) y rellena la boca."""
    width, height = image.size
    src = image.copy()
    spx = src.load()
    out = image.copy()
    opx = out.load()
    columns = {}
    for x in range(width):
        ys = [y for y in range(170) if is_orange(spx[x, y])]
        if ys:
            columns[x] = (min(ys), max(ys))
    # La linea de la boca es una curva suave: se ajusta con los puntos claros.
    line = []
    for x, (top, bottom) in columns.items():
        h = bottom - top
        if h < 14:
            continue
        for y in range(top + int(h * 0.45), bottom - 2):
            if is_dark(spx[x, y]):
                line.append((x, y))
                break
    mouth = fit_curve(line)
    left, right = min(columns), max(columns)
    centre, half = (left + right) / 2, (right - left) / 2
    for x, (top, bottom) in columns.items():
        y_mouth = int(round(mouth(x)))
        if not (top < y_mouth - 2 and bottom > y_mouth + 3):
            continue
        # La boca se abre menos hacia las comisuras.
        shift = int(round(depth * max(0.0, 1 - ((x - centre) / half) ** 2)
                          ** 0.6))
        if shift < 1:
            continue
        for y in range(min(height - 1, bottom + 4), y_mouth, -1):
            if y + shift < height:
                opx[x, y + shift] = spx[x, y]
        for y in range(y_mouth + 1, min(y_mouth + shift + 1, height)):
            opx[x, y] = MOUTH
    return out


def clean(image, colors=18):
    """Quita el ruido de los colores planos (blanco, naranja): los pixeles
    opacos pasan a los pocos colores dominantes; los bordes no se tocan."""
    flat = Image.new("RGB", image.size, (255, 255, 255))
    flat.paste(image, mask=image.getchannel("A"))
    snapped = flat.quantize(colors, Image.Quantize.MEDIANCUT,
                            dither=Image.Dither.NONE).convert("RGB")
    solid = image.getchannel("A").point(lambda a: 255 if a == 255 else 0)
    out = image.copy()
    out.paste(snapped.convert("RGBA"), mask=solid)
    return out


_pose_cache = {}


def edited_pose(pose, gape, eyes):
    key = (pose, gape, eyes)
    if key not in _pose_cache:
        image = clean(Image.open(POSES / f"pato{pose}.png").convert("RGBA"))
        if gape:
            image = open_beak(image, gape)
        if eyes != "open":
            image = set_eyes(image, eyes)
        _pose_cache[key] = image
    return _pose_cache[key]


# ----------------------------------------------------------------- Sprites
class Sprite:
    """Imagen RGB sobre el fondo, mascara y desplazamiento respecto al ancla."""

    def __init__(self, rgb, mask, ox, oy):
        self.rgb, self.mask, self.ox, self.oy = rgb, mask, ox, oy
        self.w, self.h = rgb.size


def flatten(rgba, anchor):
    """Pone la imagen sobre el fondo y la recorta; devuelve un Sprite."""
    background = Image.new("RGBA", rgba.size, NAVY + (255,))
    background.alpha_composite(rgba)
    mask = rgba.getchannel("A").point(lambda a: 255 if a >= ALPHA_MIN else 0)
    box = mask.getbbox()
    if not box:
        raise ValueError("sprite vacio")
    return Sprite(background.convert("RGB").crop(box), mask.crop(box),
                  box[0] - anchor[0], box[1] - anchor[1])


def mirrored(sprite):
    """Reflejo horizontal; el ancla queda en el mismo lado del eje."""
    return Sprite(sprite.rgb.transpose(Image.Transpose.FLIP_LEFT_RIGHT),
                  sprite.mask.transpose(Image.Transpose.FLIP_LEFT_RIGHT),
                  -sprite.ox - sprite.w + 1, sprite.oy)


def downscale(canvas):
    return canvas.resize((canvas.width // SS, canvas.height // SS),
                         Image.LANCZOS)


def render_duck(pose, squash, rot, gape, eyes):
    """squash > 0 aplasta (mas bajo y ancho); < 0 estira. rot en grados."""
    source = edited_pose(pose, gape, eyes)
    sx = SCALE * (1 + 0.09 * squash) * SS
    sy = SCALE * (1 - 0.14 * squash) * SS
    big = source.resize((round(source.width * sx), round(source.height * sy)),
                        Image.LANCZOS)
    canvas = Image.new("RGBA", (CANVAS[0] * SS, CANVAS[1] * SS), (0, 0, 0, 0))
    ax, ay = CANVAS_ANCHOR[0] * SS, CANVAS_ANCHOR[1] * SS
    canvas.paste(big, (round(ax - SOURCE_ANCHOR[0] * sx),
                       round(ay - SOURCE_ANCHOR[1] * sy)))
    if rot:
        canvas = (canvas.convert("RGBa")
                  .rotate(rot, resample=Image.BICUBIC, center=(ax, ay))
                  .convert("RGBA"))
    return flatten(downscale(canvas), CANVAS_ANCHOR)


def font(size):
    for name in ("arialbd.ttf", "segoeuib.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def render_text(text, size, scale, tilt, fill=GOLD, edge=ORANGE_EDGE):
    """Texto de efecto de sonido, con borde, centrado en su ancla."""
    k = SS + 1
    face = font(max(4, round(size * scale * k)))
    stroke = max(1, round(1.6 * scale * k))
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    box = probe.textbbox((0, 0), text, font=face, stroke_width=stroke)
    pad = 6 * k
    canvas = Image.new("RGBA", (box[2] - box[0] + 2 * pad,
                                box[3] - box[1] + 2 * pad), (0, 0, 0, 0))
    ImageDraw.Draw(canvas).text((pad - box[0], pad - box[1]), text, font=face,
                                fill=fill + (255,), stroke_width=stroke,
                                stroke_fill=edge + (255,))
    canvas = (canvas.convert("RGBa").rotate(tilt, resample=Image.BICUBIC,
                                            expand=True).convert("RGBA"))
    small = canvas.resize((max(1, round(canvas.width / k)),
                           max(1, round(canvas.height / k))), Image.LANCZOS)
    return flatten(small, (small.width // 2, small.height // 2))


def render_sparkle(radius, color):
    k = 8
    size = (2 * radius + 3) * k
    canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    c, r, n = size / 2, radius * k, radius * k * 0.2
    ImageDraw.Draw(canvas).polygon(
        [(c, c - r), (c + n, c - n), (c + r, c), (c + n, c + n), (c, c + r),
         (c - n, c + n), (c - r, c), (c - n, c - n)], fill=color + (255,))
    small = canvas.resize((size // k, size // k), Image.LANCZOS)
    return flatten(small, (small.width // 2, small.height // 2))


def render_ticks(stage):
    """Rayitas de impacto al caer, a la derecha del pie (la izquierda es el
    reflejo). Con el tiempo se alejan, se acortan y se apagan."""
    k = 6
    w, h = 36, 26
    origin = (3 * k, (h - 3) * k)
    colors = ((190, 202, 244), (150, 164, 218), (108, 122, 180))
    canvas = Image.new("RGBA", (w * k, h * k), (0, 0, 0, 0))
    draw = ImageDraw.Draw(canvas)
    near, length = 6 + 6 * stage, 9 - 2 * stage
    for angle in (-8, -38, -68):
        c, s_ = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        draw.line((origin[0] + c * near * k, origin[1] + s_ * near * k,
                   origin[0] + c * (near + length) * k,
                   origin[1] + s_ * (near + length) * k),
                  fill=colors[stage] + (255,), width=round(2.2 * k))
    small = canvas.resize((w, h), Image.LANCZOS)
    return flatten(small, (origin[0] // k, origin[1] // k))


def render_shadow(width, height, shade):
    k = 6
    canvas = Image.new("RGBA", (width * k, height * k), (0, 0, 0, 0))
    ImageDraw.Draw(canvas).ellipse((0, 0, width * k - 1, height * k - 1),
                                   fill=shade + (255,))
    small = canvas.resize((width, height), Image.LANCZOS)
    return flatten(small, (width // 2, height // 2))


class Registry:
    """Sprites unicos, por receta."""

    def __init__(self):
        self.sprites, self.index = [], {}

    def get(self, key, make):
        if key not in self.index:
            self.index[key] = len(self.sprites)
            self.sprites.append(make())
        return self.index[key]


registry = Registry()


# ------------------------------------------------------------- Coreografia
def smooth(u):
    u = max(0.0, min(1.0, u))
    return u * u * (3 - 2 * u)


def lerp(a, b, u):
    return a + (b - a) * u


# Tiempos en segundos desde que empieza la pantalla de inicio.
SOUND_AT = 0.17  # splash.cpp inicia "cuac, cuac" aqui
LATENCY = 0.04  # lo que tarda el audio en salir por la bocina
QUACKS = (SOUND_AT + LATENCY, SOUND_AT + 0.256 + LATENCY)  # abre el pico
QUACK_LEN = (0.166, 0.154)
# (despegue, duracion en el aire, altura en px, con cuac)
JUMPS = ((0.17, 0.23, 24, True), (0.45, 0.34, 36, True),
         (2.76, 0.34, 20, False))
CROUCH = 0.17  # lo que se agacha antes del primer salto
IDLE_FROM = 1.10
BLINKS = (1.30, 2.12)  # el parpadeo dura 3 cuadros


def spring(t, since, amplitude=1.0, freq=0.34, damping=9.0):
    """Rebote amortiguado al caer: empieza aplastado y se recupera."""
    s = t - since
    return amplitude * math.exp(-damping * s) * math.cos(2 * math.pi * s / freq)


def breathing(t):
    return 0.10 * math.sin(2 * math.pi * (t - IDLE_FROM) / 1.7)


def duck_state(t):
    """Pose, deformacion, altura, pico y ojos del pato en t. Se usan pocas
    recetas distintas (cada sprite cuesta unos 5 KB): sin inclinacion, la
    deformacion en pasos de 0.3 y el pico solo abierto o cerrado, y los dos
    saltos con cuac comparten sus sprites."""
    st = dict(pose=STAND, squash=0.0, lift=0.0, gape=0, eyes="open")
    j1, j2, j3 = JUMPS
    land1, land2, land3 = (j[0] + j[1] for j in JUMPS)

    def air(jump, happy):
        u = (t - jump[0]) / jump[1]
        pose, squash = ((STAND, -0.9) if u < 0.15 else
                        (WINGS_UP, -0.6) if u < 0.45 else
                        (WINGS_UP, -0.3) if u < 0.75 else (HOP, -0.6))
        st.update(lift=4 * jump[2] * u * (1 - u), pose=pose, squash=squash,
                  gape=1 if jump[3] and u < 0.7 else 0,
                  eyes="happy" if happy and u >= 0.15 else "open")

    if t < j1[0]:                                    # agacharse
        st["squash"] = 0.9 * smooth(t / CROUCH)
    elif t < land1:                                  # primer salto
        air(j1, False)
    elif t < j2[0]:                                  # cae y se agacha otra vez
        st["squash"] = 0.9
    elif t < land2:                                  # segundo salto, mas alto
        air(j2, False)
    elif t < IDLE_FROM:                              # rebote al caer
        st["squash"] = spring(t, land2, 1.0)
    elif t < j3[0] - 0.12:                           # respira y parpadea
        st["squash"] = breathing(t)
        if any(b <= t < b + 0.1 for b in BLINKS):
            st.update(squash=0.0, eyes="blink")
    elif t < j3[0]:                                  # se agacha para festejar
        st["squash"] = 0.9 * smooth((t - (j3[0] - 0.12)) / 0.12)
    elif t < land3:                                  # salto final, contento
        air(j3, True)
    else:                                            # cae y se acomoda
        st["squash"] = spring(t, land3, 0.8)
    return st


def quantised(st):
    """Receta del sprite del pato: valores redondeados para repetir sprites."""
    q = st["squash"]
    # El aliento (aplastado de menos de 0.2) usa pasos finos; el resto, de 0.3.
    q = round(q / 0.15) * 0.15 if abs(q) < 0.2 else round(q / 0.3) * 0.3
    return st["pose"], round(q, 2), 0, 12 * st["gape"], st["eyes"]


def duck_layer(st):
    recipe = quantised(st)
    sid = registry.get(("duck",) + recipe,
                       lambda: render_duck(recipe[0], recipe[1], recipe[2],
                                           recipe[3], recipe[4]))
    sprite = registry.sprites[sid]
    return sid, DUCK_X + sprite.ox, FEET_Y - round(st["lift"]) + sprite.oy


def shadow_layer(lift):
    level = min(5, round(lift / 7))
    width, height = 72 - level * 5, 12 - level
    shade = (5 - level // 2 * 0, 8, 24)
    sid = registry.get(("shadow", level),
                       lambda: render_shadow(width, height, shade))
    return sid, DUCK_X - width // 2, FEET_Y - 3 - height // 2


def text_layer(t):
    """¡Cuac! con un salto de escala al aparecer, uno por cada sonido."""
    for number, (start, length) in enumerate(zip(QUACKS, QUACK_LEN)):
        age = t - (start - 0.02)
        life = 0.25 if number == 0 else 0.42
        if not 0 <= age < life:
            continue
        # Entra con un rebote y sale encogiendose.
        if age < 0.12:
            scale = (0.5, 0.9, 1.2, 1.1)[min(3, int(age / 0.03))]
        elif age < life - 0.08:
            scale = 1.0
        else:
            scale = (0.8, 0.5)[min(1, int((age - (life - 0.08)) / 0.04))]
        text = ("¡Cuac!", "¡CUAC!")[number]
        size = (17, 21)[number]
        tilt = (9, -9)[number]
        sid = registry.get(("text", number, scale),
                           lambda: render_text(text, size, scale, tilt))
        cx = DUCK_X + (66, -92)[number]
        cy = FEET_Y - (96, 100)[number] - round(8 * age)
        sprite = registry.sprites[sid]
        return sid, cx + sprite.ox, cy + sprite.oy
    return None


SPARKLE_SPOTS = ((-62, -96), (64, -80), (40, -122))
_LAND2 = JUMPS[1][0] + JUMPS[1][1]
SPARKLE_BURSTS = ((_LAND2 + 0.02, 0), (_LAND2 + 0.08, 1), (_LAND2 + 0.14, 2),
                  (JUMPS[2][0] + 0.14, 0), (JUMPS[2][0] + 0.20, 1),
                  (JUMPS[2][0] + 0.26, 2))
SPARKLE_LIFE = 0.36
SPARKLE_SIZES = (2, 4, 6, 8, 6, 4, 2)


def sparkle_layer(t, slot):
    index = slot - SPARK_A
    for start, spot in SPARKLE_BURSTS:
        age = t - start
        if spot != index or not 0 <= age < SPARKLE_LIFE:
            continue
        radius = SPARKLE_SIZES[int(age / SPARKLE_LIFE * len(SPARKLE_SIZES))]
        color = (GOLD, (210, 228, 255), GOLD)[index]
        sid = registry.get(("spark", radius, color),
                           lambda: render_sparkle(radius, color))
        sprite = registry.sprites[sid]
        dx, dy = SPARKLE_SPOTS[index]
        return sid, DUCK_X + dx + sprite.ox, FEET_Y + dy + sprite.oy
    return None


LANDINGS = (JUMPS[0][0] + JUMPS[0][1], JUMPS[1][0] + JUMPS[1][1],
            JUMPS[2][0] + JUMPS[2][1])


def dust_layer(t, slot):
    side = -1 if slot == DUST_L else 1
    for landing in LANDINGS[1:]:  # el primer aterrizaje es muy breve
        age = t - landing
        if not 0 <= age < 0.30:
            continue
        stage = min(2, int(age / 0.10))

        def make():
            image = render_ticks(stage)
            if side < 0:
                return mirrored(image)
            return image
        sid = registry.get(("ticks", stage, side), make)
        sprite = registry.sprites[sid]
        return sid, DUCK_X + side * 30 + sprite.ox, FEET_Y - 8 + sprite.oy
    return None


def build_frames():
    frames = []
    for k in range(FRAME_COUNT):
        t = k / FPS
        st = duck_state(t)
        layers = [None] * SLOTS
        layers[SHADOW] = shadow_layer(st["lift"])
        layers[DUST_L] = dust_layer(t, DUST_L)
        layers[DUST_R] = dust_layer(t, DUST_R)
        layers[DUCK] = duck_layer(st)
        layers[TEXT] = text_layer(t)
        for slot in (SPARK_A, SPARK_B, SPARK_C):
            layers[slot] = sparkle_layer(t, slot)
        frames.append(layers)
    return frames


# --------------------------------------------------------- Paleta y formato
def build_palette(sprites):
    """Paleta comun: el indice 0 es el fondo (transparente)."""
    pixels = []
    for sprite in sprites:
        rgb, mask = sprite.rgb.get_flattened_data(), sprite.mask.get_flattened_data()
        pixels.extend(p for p, m in zip(rgb, mask) if m)
    strip = Image.new("RGB", (len(pixels), 1))
    strip.putdata(pixels)
    quant = strip.quantize(PALETTE_COLORS - 1, Image.Quantize.MEDIANCUT,
                           dither=Image.Dither.NONE)
    flat = quant.getpalette()[:(PALETTE_COLORS - 1) * 3]
    palette = [NAVY] + [tuple(flat[i:i + 3]) for i in range(0, len(flat), 3)]
    return palette


def nearest(palette, color, cache):
    if color not in cache:
        cache[color] = min(range(1, len(palette)), key=lambda i: sum(
            (a - b) ** 2 for a, b in zip(palette[i], color)))
    return cache[color]


def index_sprite(sprite, palette, cache):
    rows = []
    rgb, mask = sprite.rgb.load(), sprite.mask.load()
    for y in range(sprite.h):
        rows.append([nearest(palette, rgb[x, y], cache) if mask[x, y] else 0
                     for x in range(sprite.w)])
    return rows


def rle(rows):
    flat = [v for row in rows for v in row]
    out, i = bytearray(), 0
    while i < len(flat):
        run = 1
        while i + run < len(flat) and flat[i + run] == flat[i] and run < 255:
            run += 1
        out += bytes((run, flat[i]))
        i += run
    return bytes(out)


def rgb565(color):
    r, g, b = color
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def decode(data, w, h):
    """Lo que hace splash.cpp: de RLE a una lista de indices."""
    flat = []
    for i in range(0, len(data), 2):
        flat.extend([data[i + 1]] * data[i])
    assert len(flat) == w * h
    return [flat[y * w:(y + 1) * w] for y in range(h)]


def write_header(frames, sprites, palette):
    cache = {}
    blobs = [rle(index_sprite(s, palette, cache)) for s in sprites]
    offsets, total = [], 0
    for blob in blobs:
        offsets.append(total)
        total += len(blob)
    xs0, ys0, xs1, ys1 = [], [], [], []
    for layers in frames:
        for layer in layers:
            if layer:
                sid, x, y = layer
                xs0.append(x)
                ys0.append(y)
                xs1.append(x + sprites[sid].w)
                ys1.append(y + sprites[sid].h)
    lines = [
        "// Generado por scripts/mascota/exportar_inicio.py: no editar.",
        "// Pato de la pantalla de inicio: sprites con paleta y RLE, y la lista",
        "// de cuadros (cada uno dice que sprite va en cada capa y donde).",
        "#pragma once", "", "#include <Arduino.h>", "",
        f"constexpr uint8_t SPLASH_SLOTS = {SLOTS};",
        "constexpr uint8_t SPLASH_NONE = 255;",
        f"constexpr uint16_t SPLASH_FPS = {FPS};",
        f"constexpr uint16_t SPLASH_FRAME_COUNT = {len(frames)};",
        f"constexpr uint16_t SPLASH_SOUND_MS = {round(SOUND_AT * 1000)};",
        f"constexpr int16_t SPLASH_AREA_X0 = {min(xs0)};",
        f"constexpr int16_t SPLASH_AREA_Y0 = {min(ys0)};",
        f"constexpr int16_t SPLASH_AREA_X1 = {max(xs1)};",
        f"constexpr int16_t SPLASH_AREA_Y1 = {max(ys1)};",
        f"constexpr uint8_t SPLASH_PALETTE_SIZE = {len(palette)};",
        "",
        "struct SplashSprite {",
        "  uint32_t offset;  // en SPLASH_DATA",
        "  uint16_t length;",
        "  uint8_t w, h;",
        "};",
        "struct SplashLayer {",
        "  int16_t x, y;  // esquina superior izquierda en la pantalla",
        "  uint8_t sprite;",
        "};",
        "",
        "// RGB565; el indice 0 es el fondo y no se dibuja.",
        "const uint16_t SPLASH_PALETTE[SPLASH_PALETTE_SIZE] PROGMEM = {"]
    for i in range(0, len(palette), 8):
        lines.append("    " + ", ".join(f"0x{rgb565(c):04X}"
                                        for c in palette[i:i + 8]) + ",")
    lines += ["};", "",
              f"const SplashSprite SPLASH_SPRITES[{len(sprites)}] PROGMEM = {{"]
    for sprite, offset, blob in zip(sprites, offsets, blobs):
        lines.append(f"    {{{offset}, {len(blob)}, {sprite.w}, {sprite.h}}},")
    lines += ["};", "",
              "// Pares (cuantos, indice) de izquierda a derecha y de arriba abajo.",
              f"const uint8_t SPLASH_DATA[{total}] PROGMEM = {{"]
    data = b"".join(blobs)
    for i in range(0, len(data), 24):
        lines.append("    " + ", ".join(str(b) for b in data[i:i + 24]) + ",")
    lines += ["};", "",
              f"const SplashLayer SPLASH_FRAMES[SPLASH_FRAME_COUNT]"
              f"[SPLASH_SLOTS] PROGMEM = {{"]
    for layers in frames:
        cells = ["{0, 0, SPLASH_NONE}" if layer is None else
                 f"{{{layer[1]}, {layer[2]}, {layer[0]}}}" for layer in layers]
        lines.append("    {" + ", ".join(cells) + "},")
    lines += ["};", ""]
    OUTPUT.write_text("\n".join(lines), encoding="ascii")
    print(f"{len(sprites)} sprites, {total / 1024:.1f} KB de datos, "
          f"{len(frames)} cuadros, {OUTPUT.stat().st_size // 1024} KB de texto")
    return blobs


# ------------------------------------------------------------ Vista previa
def paint(frame, sprites, palette, decoded):
    """Un cuadro tal como lo dibuja la placa."""
    image = Image.new("RGB", (SCREEN_W, 180), NAVY)
    px = image.load()
    for layer in frame:
        if layer is None:
            continue
        sid, x, y = layer
        rows = decoded[sid]
        for j, row in enumerate(rows):
            for i, index in enumerate(row):
                if index and 0 <= x + i < SCREEN_W and 0 <= y + j < 180:
                    px[x + i, y + j] = palette[index]
    return image


def preview(frames, sprites, palette, blobs):
    PREVIEW.mkdir(parents=True, exist_ok=True)
    decoded = [decode(blob, s.w, s.h) for blob, s in zip(blobs, sprites)]
    crop = (90, 0, 390, 170)
    images = [paint(f, sprites, palette, decoded).crop(crop) for f in frames]
    big = [i.resize((i.width * 2, i.height * 2), Image.NEAREST) for i in images]
    big[0].save(PREVIEW / "inicio.gif", save_all=True, append_images=big[1:],
                duration=1000 // FPS, loop=0)
    # Hoja: los primeros 30 cuadros y algunos del resto.
    picks = list(range(0, 30)) + [36, 45, 54, 66, 78, 84, 88, 92, 96, 102]
    picks = [p for p in picks if p < len(images)]
    cols = 6
    rows = math.ceil(len(picks) / cols)
    w, h = images[0].size
    sheet = Image.new("RGB", (cols * (w + 4), rows * (h + 4)), (60, 60, 60))
    draw = ImageDraw.Draw(sheet)
    for n, p in enumerate(picks):
        x, y = (n % cols) * (w + 4), (n // cols) * (h + 4)
        sheet.paste(images[p], (x, y))
        draw.text((x + 3, y + 3), f"{p} ({p / FPS:.2f}s)", fill=(255, 255, 0))
    sheet.save(PREVIEW / "hoja_inicio.png")
    print("Vista previa en", PREVIEW)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--vista", action="store_true",
                        help="escribe tambien el GIF y la hoja de revision")
    args = parser.parse_args()
    frames = build_frames()
    sprites = registry.sprites
    palette = build_palette(sprites)
    blobs = write_header(frames, sprites, palette)
    if args.vista:
        preview(frames, sprites, palette, blobs)


if __name__ == "__main__":
    main()
