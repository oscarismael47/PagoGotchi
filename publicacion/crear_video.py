"""Crea publicacion/como_funciona_pagogotchi_narrado.mp4 (Pillow, edge-tts y ffmpeg).

Ejecutar desde la raiz del repositorio: uv run --with pillow --with edge-tts publicacion/crear_video.py
"""
import array
import asyncio
import math
import subprocess
import sys
import tempfile
import time
import wave
from pathlib import Path

import aiohttp
import edge_tts
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageSequence

ROOT = Path(__file__).resolve().parents[1]
SHOTS = ROOT / "publicacion/capturas"
PHOTOS = ROOT / "hardware/PagoGotchi"
GIFS = ROOT / "scripts/mascota/Pato blanco animaciones/gif"
OUT = ROOT / "publicacion/como_funciona_pagogotchi_narrado.mp4"
W, H, FPS = 1280, 720, 30
BG, PANEL = (9, 14, 36), (22, 33, 66)
WHITE, GREEN, GOLD, GRAY = (255, 255, 255), (56, 232, 176), (255, 201, 56), (168, 178, 214)


def font(size, bold=True):
    return ImageFont.truetype(f"C:/Windows/Fonts/{'segoeuib' if bold else 'segoeui'}.ttf", size)


def canvas():
    return Image.new("RGB", (W, H), BG)


def text(img, y, value, size=40, color=WHITE, x=W // 2, bold=True):
    ImageDraw.Draw(img).multiline_text((x, y), value, font=font(size, bold), fill=color,
                                       anchor="ma", align="center", spacing=10)


def gif(name):
    frames = []
    for f in ImageSequence.Iterator(Image.open(GIFS / name)):
        frames.append((f.convert("RGBA"), f.info.get("duration", 100) / 1000))
    return frames


def at(frames, t):
    t %= sum(d for _, d in frames)
    for frame, d in frames:
        if t < d:
            return frame
        t -= d
    return frames[-1][0]


# Cada escena es (duracion, funcion que dibuja el cuadro en el segundo t).

def still(seconds, img):
    return seconds, lambda t: img


def duck_scene(seconds, name, title, subtitle, footer=""):
    frames = gif(name)

    def draw(t):
        img = canvas()
        text(img, 60, title, 76, GREEN)
        text(img, 170, subtitle, 36)
        duck = at(frames, t)
        img.paste(duck, ((W - duck.width) // 2, 300), duck)
        text(img, 640, footer, 28, GRAY, bold=False)
        return img

    return seconds, draw


def screen_scene(seconds, shot, step, title, body):
    img = canvas()
    screen = Image.open(SHOTS / f"{shot}.png").convert("RGB").resize((768, 512), Image.LANCZOS)
    ImageDraw.Draw(img).rounded_rectangle((36, 80, 844, 640), 28, fill=(86, 92, 104))
    img.paste(screen, (56, 104))
    text(img, 170, step, 28, GOLD, x=1062)
    text(img, 225, title, 44, GREEN, x=1062)
    text(img, 370, body, 27, WHITE, x=1062, bold=False)
    return still(seconds, img)


def photo_scene(seconds, name, title, body):
    img = canvas()
    photo = ImageOps.exif_transpose(Image.open(PHOTOS / name)).convert("RGB")
    photo = ImageOps.fit(photo, (840, 630))
    img.paste(photo, (40, 45))
    text(img, 230, title, 44, GREEN, x=1080)
    text(img, 380, body, 27, x=1080, bold=False)
    return still(seconds, img)


def network_scene(seconds):
    nodes = [("PagoGotchi", "sin internet"), ("Gateway", "con Wi-Fi"),
             ("Servidor", "guarda el token"), ("Pey", "cobro CoDi")]
    xs = [170, 483, 797, 1110]
    links = ["radio LoRa", "Wi-Fi", "internet"]

    def draw(t):
        img = canvas()
        d = ImageDraw.Draw(img)
        text(img, 70, "El cobro viaja por radio", 52, GREEN)
        for i, label in enumerate(links):
            a, b = xs[i] + 120, xs[i + 1] - 120
            d.line((a, 360, b, 360), fill=GRAY, width=4)
            text(img, 250, label, 24, GRAY, x=(a + b) // 2, bold=False)
        for x, (name, note) in zip(xs, nodes):
            d.rounded_rectangle((x - 120, 300, x + 120, 420), 20, fill=PANEL)
            text(img, 315, name, 32, x=x)
            text(img, 365, note, 22, GRAY, x=x, bold=False)
        # La moneda va de ida (pide el cobro) y de regreso (trae el QR).
        phase = (t / 3.5) % 2
        back = phase > 1
        x = xs[0] + (xs[-1] - xs[0]) * (2 - phase if back else phase)
        d.ellipse((x - 18, 442, x + 18, 478), fill=GOLD)
        text(img, 500, "...y regresa el QR" if back else "Pide un cobro...", 34, GOLD)
        text(img, 610, "Si el gateway queda lejos, un repetidor reenvía los mensajes cifrados.",
             26, GRAY, bold=False)
        return img

    return seconds, draw


def footage_scene(start, seconds):
    """Tramo de la prueba real, girado para ver la pantalla derecha."""
    w, h = 864, 480
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-ss", str(start), "-t", str(seconds), "-i",
         str(PHOTOS / "prueba1.mp4"), "-vf", f"transpose=1,scale={w}:{h},fps={FPS}",
         "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
        check=True, capture_output=True).stdout
    size = w * h * 3
    count = len(raw) // size

    def draw(t):
        i = min(int(t * FPS), count - 1)
        img = canvas()
        text(img, 40, "En el equipo real", 48, GREEN)
        img.paste(Image.frombytes("RGB", (w, h), raw[i * size:(i + 1) * size]), (208, 130))
        return img

    return count / FPS, draw


scenes = [
    duck_scene(5, "03_hola.gif", "PagoGotchi", "Cobra con CoDi aunque no tengas internet",
               "Con Gotchi, tu mascota de cobros"),
    photo_scene(5, "WhatsApp Image 2026-12-06 at 4.39.35 PM.jpeg", "Un equipo\nportátil",
                "Pantalla táctil,\nbatería, bocina\ny radio LoRa"),
    network_scene(9),
    screen_scene(4, "01_inicio", "PASO 1", "Elige cómo\ncobrar", "QR, por teléfono\no enlace de pago"),
    screen_scene(2.5, "02_qr_monto_vacio", "PASO 2", "Escribe\nel monto", "Tú lo fijas,\nno el cliente"),
    screen_scene(3, "03_qr_monto", "PASO 2", "Escribe\nel monto", "Toca\nGenerar QR"),
    screen_scene(6, "ejemplo_3_qr_cobro", "PASO 3", "El cliente\nescanea", "Paga desde su banco.\nSu teléfono sí\nnecesita internet"),
    screen_scene(5, "ejemplo_6_pago_exitoso", "PASO 4", "¡Cobrado!", "La confirmación\nllega por radio"),
    duck_scene(4.5, "06_cobro.gif", "Gotchi come monedas", "Sube de nivel con tus cobros"),
    footage_scene(16, 23),
    screen_scene(4, "07_telefono_confirmar", "TAMBIÉN", "Cobro por\nteléfono", "La solicitud llega\nal celular del cliente"),
    screen_scene(4, "09_historial", "TAMBIÉN", "Historial", "Cada cobro\ny su estado"),
    screen_scene(4, "13_reportes_3", "TAMBIÉN", "Reportes", "Totales y\ncobros pendientes"),
    screen_scene(4, "ejemplo_8_sincronizar", "TAMBIÉN", "Conciliar", "Compara con los\npagos de Pey"),
    duck_scene(6, "01_reposo.gif", "PagoGotchi", "Ya hace cobros reales",
               "oscarismael47.github.io/PagoGotchi"),
]

# ---------------------------------------------------------------- Sonido
# Los mismos cuacs del equipo (quack_samples.h), tocados a distintas
# velocidades como en audio.cpp, mas notas de campana.
RATE = 22050


def samples(name):
    source = (ROOT / "arduino_code/pagogotchi_app/quack_samples.h").read_text()
    body = source.split(f"SAMPLE_{name}[] PROGMEM = {{")[1].split("};")[0]
    return [int(v) / 32768 for v in body.split(",") if v.strip()]


VOICES = {name: samples(name) for name in ("QUACK", "ERROR", "WHINE")}


def quack(first, last, name="QUACK"):
    """Velocidad en porcentaje, del inicio al final del cuac."""
    data, out, pos = VOICES[name], [], 0.0
    while pos < len(data) - 1:
        i = int(pos)
        out.append(data[i] + (data[i + 1] - data[i]) * (pos - i))
        pos += (first + (last - first) * pos / len(data)) / 100
    return out


def bell(hz, ms):
    count = RATE * ms // 1000
    return [0.35 * min(1, i / 60) * (1 - i / count) ** 2 * math.sin(math.tau * hz * i / RATE)
            for i in range(count)]


def rest(ms):
    return [0.0] * (RATE * ms // 1000)


SOUNDS = {
    "hola": [quack(100, 100), rest(90), quack(108, 108)],
    "tecla": [quack(190, 170)],
    "pregunta": [quack(100, 100), rest(60), quack(95, 150)],
    "enviado": [quack(85, 170), rest(40), bell(1976, 200)],
    "qr": [bell(1047, 90), bell(1319, 90), bell(1568, 90), bell(2093, 220), rest(30),
           quack(120, 110)],
    "pagado": [bell(1976, 80), bell(2637, 340), rest(40), quack(112, 112), rest(50),
               quack(125, 140)],
    "carino": [quack(115, 125), rest(50), quack(125, 140), rest(40), bell(2349, 220)],
}

# (escena, segundo dentro de la escena, sonido)
CUES = [
    (0, 0.6, "hola"), (1, 0.4, "tecla"), (2, 0.4, "enviado"), (2, 4.0, "tecla"),
    (3, 0.3, "tecla"), (4, 0.3, "tecla"), (5, 0.3, "tecla"), (6, 0.3, "qr"),
    (7, 0.3, "pagado"), (8, 0.6, "carino"),
    # Prueba real: al ritmo de los toques y las pantallas del video.
    (9, 1.5, "tecla"), (9, 2.5, "tecla"), (9, 3.5, "tecla"), (9, 4.4, "tecla"),
    (9, 5.5, "tecla"), (9, 7.8, "qr"), (9, 17.5, "pagado"),
    (10, 0.3, "enviado"), (11, 0.3, "tecla"), (12, 0.3, "tecla"), (13, 0.3, "pregunta"),
    (14, 0.8, "hola"),
]


# ------------------------------------------------------------- Narracion
# Una frase por escena, con una voz neuronal de Microsoft (edge-tts). El texto
# del guion se envia a su servicio en linea.
VOICE = "es-MX-DaliaNeural"
VOICE_DELAY = 0.8  # despues del cuac de entrada
NARRATION = [
    "Conoce PagoGotchi: cobra con CoDi, aunque no tengas internet.",
    "Es un equipo portátil, con pantalla táctil, batería, bocina y radio LoRa.",
    "El cobro viaja por radio hasta un punto con internet, que lo pide a Pey y regresa el código QR.",
    "Primero, elige cómo cobrar.",
    "Luego, escribe el monto.",
    "Y toca generar QR.",
    "El cliente escanea el código y paga desde su banco. Su teléfono sí necesita internet.",
    "Cuando llega la confirmación, ¡listo, cobrado!",
    "Gotchi, tu pato, come monedas y sube de nivel con tus cobros.",
    "Así se ve en el equipo real. Se escribe el monto, se genera el código, "
    "y se espera el pago.",
    "También puedes cobrar con el número de teléfono del cliente.",
    "Revisar el historial de cada cobro.",
    "Ver tus totales y pendientes.",
    "Y conciliar con los pagos registrados en Pey.",
    "PagoGotchi ya hace cobros reales. Es un prototipo en desarrollo: conócelo en su sitio web.",
]


def synthesize(value, path, attempts=8):
    for attempt in range(attempts):
        try:
            asyncio.run(edge_tts.Communicate(value, VOICE).save(str(path)))
            return
        except (OSError, aiohttp.ClientError, asyncio.TimeoutError):
            if attempt == attempts - 1:
                raise
            time.sleep(3)


def speak(texts):
    """Devuelve las muestras de cada frase."""
    with tempfile.TemporaryDirectory() as folder:
        result = []
        for i, value in enumerate(texts):
            mp3 = Path(folder) / f"{i}.mp3"
            synthesize(value, mp3)
            raw = subprocess.run(
                ["ffmpeg", "-v", "error", "-i", str(mp3), "-ac", "1", "-ar", str(RATE),
                 "-f", "s16le", "-"], check=True, capture_output=True).stdout
            result.append([v / 32768 for v in array.array("h", raw)])
        return result


speech = speak(NARRATION)
assert len(speech) == len(scenes)
# Las escenas se alargan si la frase no cabe.
scenes = [(max(seconds, VOICE_DELAY + len(voice) / RATE + 0.5), draw)
          for (seconds, draw), voice in zip(scenes, speech)]


# ---------------------------------------------------------------- Musica
# Pista de fondo: publicacion/musica3.wav, o la que se pase como argumento.
MUSIC = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "publicacion/musica3.wav"
if len(sys.argv) > 1:
    OUT = OUT.with_name(f"{OUT.stem}_{MUSIC.stem}.mp4")
MUSIC_RMS = 0.02  # unos -34 dB, muy por debajo de la voz


def music(length):
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(MUSIC), "-af", "silenceremove=start_periods=1:start_threshold=-45dB,areverse,"
         "silenceremove=start_periods=1:start_threshold=-45dB,areverse",
         "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"], check=True, capture_output=True).stdout
    data = array.array("h", raw)
    track = [v / 32768 for v in data]
    cross = 2 * RATE
    while len(track) < length:  # se repite fundiendo el final con el principio
        for i in range(cross):
            k = i / cross
            track[-cross + i] = track[-cross + i] * (1 - k) + data[i] / 32768 * k
        track += [v / 32768 for v in data[cross:]]
    track = track[:length]
    gain = MUSIC_RMS / math.sqrt(sum(v * v for v in track) / length)
    fade_in, fade_out = RATE, 3 * RATE
    return [v * gain * min(1, i / fade_in, (length - i) / fade_out) for i, v in enumerate(track)]


def soundtrack(path):
    lengths = [round(seconds * FPS) / FPS for seconds, _ in scenes]
    track = [0.0] * round(sum(lengths) * RATE)
    for scene, offset, name in CUES:
        start = round((sum(lengths[:scene]) + offset) * RATE)
        for i, value in enumerate(v for part in SOUNDS[name] for v in part):
            if start + i < len(track):
                track[start + i] += value * 0.4  # que no tape la voz
    for scene, voice in enumerate(speech):
        start = round((sum(lengths[:scene]) + VOICE_DELAY) * RATE)
        for i, value in enumerate(voice):
            if start + i < len(track):
                track[start + i] += value
    track = [a + b for a, b in zip(track, music(len(track)))]
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(array.array(
            "h", (round(max(-1, min(1, v * 0.9)) * 32767) for v in track)).tobytes())


wav = Path(tempfile.gettempdir()) / "pagogotchi_cuacs.wav"
soundtrack(wav)

ffmpeg = subprocess.Popen(
    ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
     "-r", str(FPS), "-i", "-", "-i", str(wav), "-c:a", "aac", "-b:a", "128k", "-c:v", "libx264", "-crf", "20", "-pix_fmt", "yuv420p",
     "-movflags", "+faststart", str(OUT)], stdin=subprocess.PIPE)
black = canvas()
for seconds, draw in scenes:
    count = round(seconds * FPS)
    for i in range(count):
        img = draw(i / FPS)
        fade = min(1, (i + 1) / 9, (count - i) / 9)
        ffmpeg.stdin.write((img if fade == 1 else Image.blend(black, img, fade)).tobytes())
ffmpeg.stdin.close()
if ffmpeg.wait():
    raise SystemExit("ffmpeg falló")
wav.unlink()
print(OUT)
