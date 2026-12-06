"""Genera hardware/diagrama_conexiones.png (requiere Pillow).

Los pines deben coincidir con arduino_code/pagogotchi_app (config.h y
tft_setup.h). El tactil reemplaza al teclado matricial: usa el GPIO 4 como CS y
comparte SCK, MOSI y MISO con la TFT y la microSD. La franja inferior es la
alimentacion con bateria: un interruptor de 3 pines une el (+) de la bateria al
conector de la Heltec o al TP4056, nunca a los dos. La TFT usa los GPIO 3, 15,
16 y 44 para dejar libre el conector GNSS de la placa (GPIO 38 a 42), donde se
enchufa el GPS (opcional, aun sin firmware).
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

WIDTH, HEIGHT = 2600, 2540
SCALE = 2  # se dibuja al doble y se reduce para suavizar bordes
OUTPUT = Path(__file__).resolve().parents[1] / "hardware" / "diagrama_conexiones.png"

BOARD_LEFT, BOARD_RIGHT = 1100, 1500

RED = "#d32f2f"
BLACK = "#111111"
ORANGE = "#ef6c00"
BROWN = "#795548"
PINK = "#c2185b"
BLUE = "#1565c0"
GREEN = "#2e7d32"
PURPLE = "#6a1b9a"
CYAN = "#00838f"
OLIVE = "#827717"
TOUCH_COLOR = "#00897b"
LRC_COLOR, BCLK_COLOR, DIN_COLOR = "#6d4c41", "#3949ab", "#757575"

# Pin del header -> nombre impreso. El pin 1 es el mas cercano al USB.
J3 = ["GND", "3V3", "3V3", "37", "46", "45", "42", "41", "40", "39", "38",
      "1", "2", "3", "4", "5", "6", "7"]
J2 = ["GND", "5V", "Ve", "Ve", "44", "43", "RST", "0", "36", "35", "34",
      "33", "47", "48", "26", "21", "20", "19"]

image = Image.new("RGB", (WIDTH * SCALE, HEIGHT * SCALE), "white")
draw = ImageDraw.Draw(image)


def font(size, bold=False):
    name = "arialbd.ttf" if bold else "arial.ttf"
    try:
        return ImageFont.truetype(f"C:/Windows/Fonts/{name}", size * SCALE)
    except OSError:
        return ImageFont.load_default(size * SCALE)


def s(*values):
    return [v * SCALE for v in values]


def text(x, y, value, size=22, color=BLACK, bold=False, anchor="lm"):
    draw.text(s(x, y), value, font=font(size, bold), fill=color, anchor=anchor)


def box(x1, y1, x2, y2, fill, outline=None, radius=16, width=3):
    draw.rounded_rectangle(s(x1, y1, x2, y2), radius=radius * SCALE, fill=fill,
                           outline=outline, width=width * SCALE)


def dot(x, y, radius, fill, outline=None):
    draw.ellipse(s(x - radius, y - radius, x + radius, y + radius), fill=fill,
                 outline=outline, width=2 * SCALE)


def wire(color, *points):
    flat = [c * SCALE for point in points for c in point]
    # El borde blanco permite distinguir los cruces de las uniones.
    draw.line(flat, fill="white", width=13 * SCALE, joint="curve")
    draw.line(flat, fill=color, width=6 * SCALE, joint="curve")
    for x, y in (points[0], points[-1]):
        dot(x, y, 6, color)


def pin_y(number):
    return 1380 - (number - 1) * 62


# ------------------------------------------------------------------ Titulo
text(WIDTH / 2, 50, "PagoGotchi: diagrama de conexiones", 48, bold=True,
     anchor="mm")
text(WIDTH / 2, 105,
     "Heltec WiFi LoRa 32 V4 + TFT ILI9488 tactil + microSD + audio MAX98357A"
     " + bateria + GPS (opcional)",
     28, "#444444", anchor="mm")

# ------------------------------------------------------------------- Placa
box(BOARD_LEFT, 270, BOARD_RIGHT, 1470, "#263238", radius=26)
text(1300, 298, "ANT LoRa", 20, "#ffd54f", True, "mm")
dot(1300, 335, 17, "#ffd54f")
box(1235, 480, 1365, 1010, "#000000", "#607d8b")
for offset, line in enumerate(["OLED", "", "Heltec", "WiFi LoRa", "32 V4"]):
    text(1300, 660 + offset * 40, line, 23, "#90caf9", True, "mm")
box(1240, 1405, 1360, 1495, "#b0bec5", "#455a64")
text(1300, 1450, "USB-C", 22, bold=True, anchor="mm")
text(1150, 1440, "PRG", 20, "white", True, "mm")
text(1450, 1440, "RST", 20, "white", True, "mm")
text(1150, 1497, "J3", 30, bold=True, anchor="mm")
text(1450, 1497, "J2", 30, bold=True, anchor="mm")
# Contactos superiores, sin pines (ya soldados): GPIO 15 (DC) y 16 (MOSI).
TOP_PADS = {15: 1165, 16: 1220}
for gpio, x in TOP_PADS.items():
    text(x, 298, str(gpio), 19, "white", True, "mm")

used_j3 = {1: BLACK, 2: RED, 3: ORANGE, 14: BROWN, 15: TOUCH_COLOR, 17: CYAN}
used_j2 = {1: BLACK, 3: RED, 5: GREEN, 12: LRC_COLOR, 13: BCLK_COLOR,
           14: DIN_COLOR, 16: OLIVE}

for side, names, used in (("J3", J3, used_j3), ("J2", J2, used_j2)):
    left = side == "J3"
    x = BOARD_LEFT if left else BOARD_RIGHT
    for number, name in enumerate(names, start=1):
        y = pin_y(number)
        label = f"GPIO {name}" if name.isdigit() else name
        active = number in used
        text(x + (30 if left else -30), y, label, 23 if active else 19,
             "white" if active else "#78909c", active,
             "lm" if left else "rm")

# --------------------------------------------------------------------- TFT
box(80, 505, 560, 1330, "#c62828", "#7f0000")
text(100, 540, "TFT ILI9488 3.5\" tactil", 30, "white", True)
text(100, 575, "SPI 480 x 320 + XPT2046", 22, "white")
box(105, 830, 380, 1060, "#111111", "#ffcdd2")
text(242, 945, "pantalla", 24, "#eeeeee", anchor="mm")

tft_rows = [
    ("VCC", "3V3  J3-2", 13), ("GND", "GND  J3-1", 12),
    ("CS", "GPIO 3  J3-14", 11), ("RESET", "RST  J2-7", 10),
    ("DC/RS", "GPIO 15 (arriba)", 9),
    ("SDI (MOSI)", "GPIO 16 (arriba)", 8), ("SCK", "GPIO 44  J2-5", 7),
    ("LED", "GPIO 43  J2-6", 6),
]
for name, target, row in tft_rows:
    y = pin_y(row)
    text(535, y - 11, name, 22, "white", True, "rm")
    text(535, y + 14, target, 17, "#ffcdd2", anchor="rm")
text(100, 1275, "Sin conectar: SDO (MISO),", 20, "white")
text(100, 1305, "T_IRQ y pines SD_*", 20, "white")

# Tactil XPT2046: comparte el bus; solo T_CS es propio. Las alturas no caen en
# las de los pines de J3 para no encimarse con los hilos de la TFT.
touch_rows = [
    ("T_CLK", "GPIO 44 (con SCK)", 1125), ("T_DIN", "GPIO 16 (con SDI)", 1163),
    ("T_DO", "GPIO 6 (con microSD)", 1201), ("T_CS", "GPIO 4  J3-15", 1239),
]
for name, target, y in touch_rows:
    text(535, y, target, 17, "#ffcdd2", anchor="rm")
    text(535 - 190, y, name, 21, "white", True, "rm")

# CS a GPIO 3 (J3-14).
wire(BROWN, (560, pin_y(11)), (1040, pin_y(11)), (1040, pin_y(14)),
     (BOARD_LEFT, pin_y(14)))
# RESET al pin RST de la placa (J2-7): la pantalla se reinicia con el boton.
wire(PINK, (560, pin_y(10)), (640, pin_y(10)), (640, 128), (1790, 128),
     (1790, pin_y(7)), (BOARD_RIGHT, pin_y(7)))
# DC y MOSI llegan a los contactos superiores GPIO 15 y 16 pasando por arriba.
wire(PURPLE, (560, pin_y(9)), (960, pin_y(9)), (960, 246),
     (TOP_PADS[15], 246), (TOP_PADS[15], 274))
wire(BLUE, (560, pin_y(8)), (910, pin_y(8)), (910, 216),
     (TOP_PADS[16], 216), (TOP_PADS[16], 274))
# SCK rodea la placa por arriba hasta GPIO 44 (J2-5).
wire(GREEN, (560, pin_y(7)), (860, pin_y(7)), (860, 164), (1710, 164),
     (1710, pin_y(5)), (BOARD_RIGHT, pin_y(5)))
# LED (brillo por PWM) rodea la placa por arriba hasta GPIO 43 (J2-6).
wire(ORANGE, (560, pin_y(6)), (1070, pin_y(6)), (1070, 146), (1745, 146),
     (1745, pin_y(6)), (BOARD_RIGHT, pin_y(6)))
wire(BLACK, (560, pin_y(12)), (700, pin_y(12)), (700, pin_y(1)),
     (BOARD_LEFT, pin_y(1)))
wire(RED, (560, pin_y(13)), (750, pin_y(13)), (750, pin_y(2)),
     (BOARD_LEFT, pin_y(2)))

# Los tres hilos del bus se unen al hilo de la TFT ya existente (ver los
# puntos grandes junto a la microSD); T_CS va solo a GPIO 4.
wire(GREEN, (560, 1125), (860, 1125))
wire(BLUE, (560, 1163), (910, 1163))
wire(CYAN, (560, 1201), (810, 1201))
wire(TOUCH_COLOR, (560, 1239), (780, 1239), (780, pin_y(15)),
     (BOARD_LEFT, pin_y(15)))
dot(860, 1125, 13, GREEN, "white")
dot(910, 1163, 13, BLUE, "white")
dot(810, 1201, 13, CYAN, "white")

# ----------------------------------------------------------------- microSD
SD_TOP = 1660
box(1100, SD_TOP, 1530, 1850, "#1565c0", "#0d47a1")
text(1315, 1775, "Lector microSD", 30, "white", True, "mm")
text(1315, 1815, "alimentacion: solo 3.3 V", 21, "white", anchor="mm")
sd_x = {"GND": 1150, "MISO": 1215, "CLK": 1280, "MOSI": 1345, "CS": 1410,
        "3V3": 1480}
for name, x in sd_x.items():
    text(x, SD_TOP + 35, name, 20, "white", True, "mm")

wire(BLACK, (sd_x["GND"], SD_TOP), (sd_x["GND"], 1520), (1560, 1520),
     (1560, pin_y(1)), (BOARD_RIGHT, pin_y(1)))
wire(CYAN, (sd_x["MISO"], SD_TOP), (sd_x["MISO"], 1625), (810, 1625),
     (810, pin_y(17)), (BOARD_LEFT, pin_y(17)))
wire(GREEN, (sd_x["CLK"], SD_TOP), (sd_x["CLK"], 1590), (860, 1590),
     (860, pin_y(7)))
wire(BLUE, (sd_x["MOSI"], SD_TOP), (sd_x["MOSI"], 1555), (910, 1555),
     (910, pin_y(8)))
wire(OLIVE, (sd_x["CS"], SD_TOP), (sd_x["CS"], 1565), (1650, 1565),
     (1650, pin_y(16)), (BOARD_RIGHT, pin_y(16)))
wire(RED, (sd_x["3V3"], SD_TOP), (sd_x["3V3"], 1610), (1605, 1610),
     (1605, pin_y(3)), (BOARD_RIGHT, pin_y(3)))
# Uniones: TFT y microSD comparten MOSI y SCK.
dot(910, pin_y(8), 13, BLUE, "white")
dot(860, pin_y(7), 13, GREEN, "white")

# --------------------------------------------------------------------- GPS
# Opcional y sin firmware todavia: se enchufa al conector GNSS de la placa con
# su cable (GPIO 38 a 42, que la TFT ya no usa), sin cables sueltos.
GPS_LEFT = 1990
box(GPS_LEFT, 900, 2520, 1240, "#00695c", "#004d40")
text(2255, 945, "Modulo GPS (opcional)", 30, "white", True, "mm")
text(2255, 985, "se enchufa al conector GNSS", 22, "white", anchor="mm")
text(2255, 1015, "de la placa, con su cable", 22, "white", anchor="mm")
for index, line in enumerate([
        "GPIO 39 GNSS_TX, 38 GNSS_RX, 40 Wake,",
        "41 PPS, 42 RST; GPIO 34 = VGNSS_Ctrl",
        "Aun sin firmware: pines reservados"]):
    text(2255, 1075 + index * 32, line, 19, "#b2dfdb", anchor="mm")

# ------------------------------------------------------------------- Audio
# El modulo se dibuja como en hardware/MAX 98357A/image.png: bornera arriba
# (- a la izquierda, + a la derecha) y pines abajo en su orden fisico.
AMP_PINS = ["LRC", "BCLK", "DIN", "GAIN", "SD", "GND", "Vin"]
AMP_PIN_Y = 455


def amp_x(name):
    return 2020 + AMP_PINS.index(name) * 63


box(1980, 180, 2438, 480, "#6a1b9a", "#4a148c")
box(2130, 192, 2290, 262, "#2e7d32", "#1b5e20", radius=8)
for x, sign in ((2170, "−"), (2250, "+")):
    dot(x, 215, 14, "#cfd8dc", "#455a64")
    text(x, 245, sign, 26, "white", True, "mm")
text(2209, 300, "MAX98357A", 30, "white", True, "mm")
text(2209, 337, "amplificador I2S", 20, "white", anchor="mm")
text(2209, 375, "GAIN y SD: sin conectar", 18, "#e1bee7", anchor="mm")
for name in AMP_PINS:
    unused = name in ("GAIN", "SD")
    text(amp_x(name), 422, name, 19, "#ce93d8" if unused else "white",
         not unused, "mm")
    dot(amp_x(name), AMP_PIN_Y, 11, "#ffd54f", "#8d6e63")

# (senal, color, pin de J2, canal vertical, altura del tramo horizontal)
audio_wires = [
    ("DIN", DIN_COLOR, 14, 1530, 520), ("BCLK", BCLK_COLOR, 13, 1555, 550),
    ("LRC", LRC_COLOR, 12, 1580, 580),
    ("GND", BLACK, 1, 1675, 640),
]
for name, color, header_pin, channel, y in audio_wires:
    # GND comparte el pin J2-1 con la microSD.
    start = 1560 if name == "GND" else BOARD_RIGHT
    wire(color, (start, pin_y(header_pin)), (channel, pin_y(header_pin)),
         (channel, y), (amp_x(name), y), (amp_x(name), AMP_PIN_Y))
dot(1560, pin_y(1), 13, BLACK, "white")

# Bocina: solo entre los bornes - y + del modulo.
wire(BLACK, (2170, 215), (2170, 135), (2468, 135), (2468, 250), (2495, 250))
wire(RED, (2250, 215), (2250, 160), (2450, 160), (2450, 320), (2495, 320))
box(2495, 230, 2525, 340, "#455a64", radius=6)
draw.polygon(s(2525, 255, 2580, 210, 2580, 360, 2525, 315), fill="#78909c")
text(2520, 390, "Bocina", 20, anchor="mm")
text(2520, 418, "4-8 ohm", 20, anchor="mm")

# ------------------------------------------------------------------- Notas
box(60, 1500, 740, 1870, "#fff8e1", "#ffb300")
text(85, 1540, "Antes de encender", 30, bold=True)
notes = [
    "Conecta y revisa todo con la placa apagada.",
    "Bocina solo a + y - ; ninguno va a GND.",
    "Antena LoRa puesta antes de transmitir.",
    "microSD a 3.3 V, nunca a 5 V. Tarjeta FAT32.",
    "GPIO 16 y 44 llevan varios cables (TFT, microSD",
    "y tactil); el punto grande es union.",
    "Un cruce sin punto grande no es conexion.",
    "GPS: conector GNSS de la placa (38-42), libre.",
]
for index, line in enumerate(notes):
    text(85, 1590 + index * 35, line, 23)

box(1750, 1500, 2540, 1870, "#eceff1", "#78909c")
text(1775, 1540, "Pines de la Heltec", 30, bold=True)
budget = [
    "J3: lado del boton PRG.  J2: lado del boton RST.",
    "El pin 1 de cada header es el mas cercano al USB.",
    "LoRa (interno): GPIO 8 a 14",
    "Amplificador de radio: GPIO 2, 5, 7, 46",
    "OLED: 17, 18. Vext: 36 (activa Ve)",
    "Tactil: solo T_CS en GPIO 4; reemplaza al teclado",
    "TFT: GPIO 3, 15, 16, 44, LED 43 (RESET a RST)",
    "Audio: GPIO 33, 47 y 48. Vin a la bateria (abajo)",
    "CS de microSD en GPIO 21; LED (35) apagado.",
]
for index, line in enumerate(budget):
    text(1775, 1585 + index * 31, line, 23)

# ---------------------------------------------------------------- Bateria
# El interruptor es un selector: el (+) de la bateria va a la Heltec o al
# TP4056, asi los dos cargadores nunca quedan unidos a la bateria a la vez.
draw.line(s(60, 1895, 2540, 1895), fill="#b0bec5", width=3 * SCALE)
text(60, 1960, "Alimentacion con bateria", 36, bold=True)

box(120, 2060, 560, 2300, "#263238", radius=20)
text(140, 2095, "Heltec: conector BAT", 28, "white", True)
text(140, 2225, "SH1.25 de 2 pines", 20, "#90caf9")
text(140, 2255, "(no es el del panel solar)", 20, "#90caf9")
text(535, 2150, "+", 32, "white", True, "rm")
text(535, 2270, "−", 32, "white", True, "rm")

box(1050, 2000, 1550, 2110, "#cfd8dc", "#455a64")
text(1300, 2028, "Interruptor de 3 pines", 26, bold=True, anchor="mm")
for x, label in ((1130, "extremo 1"), (1300, "centro"), (1470, "extremo 2")):
    text(x, 2080, label, 20, anchor="mm")

box(1100, 2210, 1500, 2340, "#b0bec5", "#546e7a")
text(1300, 2232, "+", 28, bold=True, anchor="mm")
text(1300, 2268, "Bateria LiPo 3.7 V", 26, bold=True, anchor="mm")
text(1300, 2298, "1200 mAh", 22, anchor="mm")
text(1300, 2323, "−", 28, bold=True, anchor="mm")

box(1900, 2060, 2480, 2300, "#1565c0", "#0d47a1")
text(2190, 2095, "TP4056 USB-C", 30, "white", True, "mm")
text(1925, 2150, "B+", 26, "white", True)
text(1925, 2270, "B−", 26, "white", True)
text(2455, 2180, "OUT+ y OUT−:", 22, "white", anchor="rm")
text(2455, 2210, "sin conectar", 22, "white", anchor="rm")

wire(RED, (1300, 2210), (1300, 2110))
wire(RED, (560, 2150), (1130, 2150), (1130, 2110))
wire(RED, (1900, 2150), (1470, 2150), (1470, 2110))
wire(BLACK, (1300, 2340), (1300, 2380), (720, 2380), (720, 2270), (560, 2270))
wire(BLACK, (1300, 2380), (1750, 2380), (1750, 2270), (1900, 2270))
dot(1300, 2380, 13, BLACK, "white")

# Vin del amplificador: del lado de la Heltec en el interruptor, porque el pin
# 5V solo tiene voltaje con USB.
wire(RED, (amp_x("Vin"), AMP_PIN_Y), (amp_x("Vin"), 610), (2565, 610),
     (2565, 1950), (900, 1950), (900, 2150))
dot(900, 2150, 13, RED, "white")
text(1700, 1930, "Vin del MAX98357A", 22, RED, True, "mm")

battery_notes = [
    ("Interruptor hacia la Heltec: equipo encendido; con su USB carga la bateria.",
     "Revisa la polaridad con multimetro antes de enchufar la bateria."),
    ("Interruptor hacia el TP4056: equipo apagado; carga por el USB del TP4056.",
     "Corta y aisla los cables de la bateria uno a la vez."),
    ("El USB de la Heltec funciona en las dos posiciones.",
     "Interruptor de 1 A o mas."),
]
for index, (left_note, right_note) in enumerate(battery_notes):
    text(60, 2425 + index * 36, left_note, 23)
    text(1560, 2425 + index * 36, right_note, 23)

OUTPUT.parent.mkdir(exist_ok=True)
image.resize((WIDTH, HEIGHT), Image.LANCZOS).save(OUTPUT)
print(f"Diagrama guardado en {OUTPUT}")
