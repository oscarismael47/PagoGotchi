"""Genera hardware/protoboard_ordenada.png (requiere Pillow).

Vista superior de la protoboard con los componentes donde estan en el armado
actual (USB de la Heltec a la derecha) y los cables en rutas rectas. Las
conexiones son las de create_wiring_diagram.py; las columnas son aproximadas.
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

WIDTH, HEIGHT = 2400, 1860
SCALE = 2
OUTPUT = Path(__file__).resolve().parents[1] / "hardware" / "protoboard_ordenada.png"

PITCH, X0 = 34, 140
ROW = {"j": 580, "i": 614, "h": 648, "g": 682, "f": 716,
       "e": 962, "d": 996, "c": 1030, "b": 1064, "a": 1098}
TOP_GND, TOP_VCC, BOT_GND, BOT_VCC = 372, 405, 1200, 1234

RED, BLACK, ORANGE, BROWN = "#d32f2f", "#151515", "#ef6c00", "#795548"
PINK, BLUE, GREEN, PURPLE = "#d81b60", "#1565c0", "#2e7d32", "#7b1fa2"
CYAN, OLIVE, TEAL, INDIGO = "#00acc1", "#9e9d24", "#00796b", "#3949ab"
GREY, YELLOW, WHITE, LRC = "#757575", "#fbc02d", "#f5f5f5", "#ff8a65"

image = Image.new("RGB", (WIDTH * SCALE, HEIGHT * SCALE), "#e9e4da")
draw = ImageDraw.Draw(image)


def x(col):
    return X0 + (col - 1) * PITCH


def s(*values):
    return [v * SCALE for v in values]


def font(size, bold=False):
    name = "arialbd.ttf" if bold else "arial.ttf"
    try:
        return ImageFont.truetype(f"C:/Windows/Fonts/{name}", size * SCALE)
    except OSError:
        return ImageFont.load_default(size * SCALE)


def text(px, py, value, size=18, color=BLACK, bold=False, anchor="mm"):
    draw.text(s(px, py), value, font=font(size, bold), fill=color, anchor=anchor)


def vtext(px, py, value, size=15, color="white", angle=90):
    """Texto vertical centrado en (px, py)."""
    f = font(size, True)
    width = int(draw.textlength(value, font=f)) + 8 * SCALE
    label = Image.new("RGBA", (width, (size + 8) * SCALE), (0, 0, 0, 0))
    ImageDraw.Draw(label).text((width / 2, label.height / 2), value, font=f,
                               fill=color, anchor="mm")
    label = label.rotate(angle, expand=True)
    image.paste(label, (int(px * SCALE - label.width / 2),
                        int(py * SCALE - label.height / 2)), label)


def box(x1, y1, x2, y2, fill, outline=None, radius=10, width=2):
    draw.rounded_rectangle(s(x1, y1, x2, y2), radius=radius * SCALE, fill=fill,
                           outline=outline, width=width * SCALE)


def dot(px, py, r, fill, outline=None, width=2):
    draw.ellipse(s(px - r, py - r, px + r, py + r), fill=fill, outline=outline,
                 width=width * SCALE)


def rounded(points, radius=9):
    """Polilinea con las esquinas redondeadas, como un puente de alambre."""
    path = [points[0]]
    for prev, cur, nxt in zip(points, points[1:], points[2:]):
        def toward(other):
            dx, dy = other[0] - cur[0], other[1] - cur[1]
            length = max((dx * dx + dy * dy) ** 0.5, 1e-6)
            step = min(radius, length / 2)
            return cur[0] + dx / length * step, cur[1] + dy / length * step

        a, b = toward(prev), toward(nxt)
        for i in range(9):
            t = i / 8
            path.append(tuple((1 - t) ** 2 * a[k] + 2 * (1 - t) * t * cur[k]
                              + t * t * b[k] for k in (0, 1)))
    path.append(points[-1])
    return [c * SCALE for p in path for c in p]


def wire(color, *points, width=7, ends=True):
    flat = rounded(points)
    draw.line(flat, fill="#3a3a3a", width=(width + 2) * SCALE, joint="curve")
    draw.line(flat, fill=color, width=width * SCALE, joint="curve")
    if ends:
        for px, py in (points[0], points[-1]):
            dot(px, py, 6, "#cfd8dc", color, 3)


# ---------------------------------------------------------------- Protoboard
box(x(1) - 60, 340, x(63) + 60, 1266, "#fafaf7", "#c9c6bd", 14, 3)
for y, color in ((354, BLUE), (423, RED), (1182, BLUE), (1252, RED)):
    draw.line(s(x(1), y, x(63), y), fill=color, width=3 * SCALE)
for col in range(1, 64):
    for y in list(ROW.values()):
        box(x(col) - 5, y - 5, x(col) + 5, y + 5, "#5f5f5f", radius=2)
    if col % 6:
        for y in (TOP_GND, TOP_VCC, BOT_GND, BOT_VCC):
            box(x(col) - 5, y - 5, x(col) + 5, y + 5, "#5f5f5f", radius=2)
    if col == 1 or col % 5 == 0:
        text(x(col), 552 if col < 22 else 1141, str(col), 15, "#8a877f")
for letter, y in ROW.items():
    text(x(1) - 32, y, letter, 17, "#8a877f")
    text(x(63) + 32, y, letter, 17, "#8a877f")
for y, sign in ((TOP_GND, "−"), (TOP_VCC, "+"), (BOT_GND, "−"), (BOT_VCC, "+")):
    text(x(1) - 35, y, sign, 24, "#555555", True)

# --------------------------------------------------------- TFT y cable plano
TFT = ["VCC", "GND", "CS", "RESET", "DC", "SDI", "SCK", "LED", "SDO", "T_CLK",
       "T_CS", "T_DIN", "T_DO", "T_IRQ"]
RIBBON = [YELLOW, GREEN, BLUE, PURPLE, GREY, WHITE, BLACK, BROWN, RED, ORANGE,
          YELLOW, GREEN, BLUE, PURPLE]
HDR = {name: 25 + i for i, name in enumerate(TFT)}
box(x(20), 18, x(44), 215, "#c62828", "#7f0000", 12)
box(x(23), 34, x(41), 170, "#263238", "#ffcdd2")
text(x(32), 102, 'TFT ILI9488 3.5" táctil', 30, "white", True)
for index, name in enumerate(TFT):
    col = HDR[name]
    wire(RIBBON[index], (x(col), 205), (x(col), ROW["h"]), width=5, ends=False)

# ------------------------------------------------------- Puentes de la Heltec
# Van por la zona central y entran por debajo de la placa: en cada columna, las
# filas f-h estan unidas al pin de J2 y las filas c-e al pin de J3.


def header_end(name, hole, offset=0):
    return x(HDR[name]) + offset, ROW[hole]


# Tira de la TFT -> pin de la Heltec, enchufado debajo de la placa.
for color, name, hole, offset, lane, col, side in (
        (CYAN, "T_DO", "g", -7, 735, 46, "e"),
        (TEAL, "T_CS", "f", 0, 749, 48, "e"),
        (ORANGE, "LED", "g", 0, 763, 57, "f"),
        (GREEN, "SCK", "g", -7, 777, 58, "f"),
        (PINK, "RESET", "g", 0, 819, 56, "f"),
        (BROWN, "CS", "f", 0, 833, 49, "e"),
        (RED, "VCC", "f", 0, 847, 61, "e")):
    start = header_end(name, hole, offset)
    wire(color, start, (start[0], lane), (x(col), lane), (x(col), ROW[side]))

# DC y MOSI a los contactos superiores de la Heltec.
wire(PURPLE, header_end("DC", "f"), (x(HDR["DC"]), 805), (x(43.4), 805),
     (x(43.4), 936), (x(45) - 6, 936))
wire(BLUE, header_end("SDI", "g", -7), (x(HDR["SDI"]) - 7, 791),
     (x(43.9), 791), (x(43.9), 882), (x(45) - 6, 882))

# microSD y amplificador -> fila J2, debajo de la placa.
for color, source, lane, col in ((RED, 36, 892, 60),   # 3V3 de la microSD a Ve
                                 (OLIVE, 35, 903, 47),  # CS a GPIO 21
                                 (LRC, 29, 914, 51),
                                 (INDIGO, 28, 925, 50),
                                 (GREY, 27, 936, 49)):
    wire(color, (x(source), ROW["e"]), (x(source), lane), (x(col), lane),
         (x(col), ROW["f"]))

# Bus compartido con el tactil.
wire(GREEN, (x(HDR["SCK"]), ROW["i"]), (x(HDR["SCK"]), 598),
     (x(HDR["T_CLK"]), 598), (x(HDR["T_CLK"]), ROW["i"]))
wire(BLUE, (x(HDR["SDI"]), ROW["i"]), (x(HDR["SDI"]), 562),
     (x(HDR["T_DIN"]), 562), (x(HDR["T_DIN"]), ROW["i"]))

# microSD hacia el bus de la tira.
for color, source, name, gap, offset in ((GREEN, 33, "SCK", 871, 0),
                                         (BLUE, 34, "SDI", 881, 7),
                                         (CYAN, 32, "T_DO", 860, 7)):
    end = x(HDR[name]) + offset
    wire(color, (x(source), ROW["e"]), (x(source), gap), (end, gap),
         (end, ROW["f"]))

# ------------------------------------------------------------------ Tierras


def j(col):
    return x(col), ROW["j"]


wire(BLACK, j(HDR["GND"]), (x(HDR["GND"]), TOP_GND))
wire(BLACK, j(62), (x(62), TOP_GND))
wire(BLACK, (x(63), TOP_GND), (x(63) + 22, TOP_GND + 20), (x(63) + 22, 1180),
     (x(63), BOT_GND))
for col, gap in ((24, 947), (31, 947)):
    wire(BLACK, (x(col), ROW["e"]), (x(col), gap), (x(22), gap),
         (x(22), BOT_GND))

# ------------------------------------------------- Interruptor y alimentacion
SWITCH = (7, 9, 11)
box(x(6) - 5, 1360, x(12) + 5, 1450, "#cfd8dc", "#546e7a")
box(x(8), 1450, x(10), 1520, "#212121", radius=4)
text(x(9), 1405, "Interruptor", 22, bold=True)
for col, label in zip(SWITCH, ("1", "centro", "2")):
    wire(RED, (x(col), 1360), (x(col), ROW["a"]))
    text(x(col), 1535 if label == "centro" else 1475, label, 18, bold=True)
# extremo 1 -> Vin del amplificador
wire(RED, (x(7), ROW["e"]), (x(7), 760), (x(22.55), 760), (x(22.55), 918),
     (x(23), 918), (x(23), ROW["e"]))
# centro -> (+) de la bornera de bateria
wire(RED, (x(9), ROW["e"]), (x(9), 810), (x(16), 810), (x(16), ROW["f"]))
# extremo 2 -> B+ del TP4056
wire(RED, (x(11), ROW["e"]), (x(11), 870), (x(16), 870), (x(16), ROW["e"]))
# (-) de la bateria -> B- del TP4056
wire(BLACK, (x(19), ROW["f"]), (x(19), 840), (x(18), 840), (x(18), ROW["e"]))
# cable al conector BAT de la Heltec (debajo de la placa)
wire(RED, (x(7), ROW["c"]), (x(5.5), ROW["c"]), (x(5.5), 478), (x(46), 478),
     (x(46), 640))
wire(BLACK, (x(19), ROW["g"]), (x(21), ROW["g"]), (x(21), 505), (x(45), 505),
     (x(45), 668))
text(x(12), 456, "al conector BAT (debajo de la Heltec)", 20, bold=True)

# Bornera de bateria.
box(x(15) - 5, 590, x(20) + 5, 668, "#43a047", "#1b5e20")
for col, sign in ((16, "+"), (19, "−")):
    dot(x(col), 618, 19, "#cfd8dc", "#455a64")
    text(x(col), 618, sign, 28, bold=True)
    dot(x(col), ROW["h"], 5, "#ffd54f")
text((x(15) + x(20)) / 2, 568, "Batería", 20, bold=True)

# --------------------------------------------------- Heltec (en transparencia)
layer = Image.new("RGBA", image.size, (0, 0, 0, 0))
shade = ImageDraw.Draw(layer)
shade.rounded_rectangle(s(x(45) - 24, ROW["i"] - 17, x(62) + 22, ROW["b"] + 17),
                        radius=10 * SCALE, fill=(32, 40, 45, 95),
                        outline=(0, 0, 0, 255), width=4 * SCALE)
shade.rounded_rectangle(s(x(47) + 8, 690, x(58), 988), radius=10 * SCALE,
                        outline=(40, 50, 60, 150), width=2 * SCALE)
image.paste(layer, (0, 0), layer)
draw = ImageDraw.Draw(image)
box(x(50), 654, x(58) + 10, 690, "#20282d", radius=8)
text(x(54) + 5, 672, "Heltec V4 (transparente)", 19, "white", True)
box(x(62) - 14, 795, x(63) + 22, 885, "#b0bec5", "#455a64")
text(x(62) + 22, 840, "USB-C", 15, bold=True)
for py, label in ((690, "RST"), (988, "PRG")):
    dot(x(61) + 17, py, 11, "#eceff1", "#90a4ae")
    text(x(62) + 8, py + (24 if py < 800 else -24), label, 13, bold=True)
J2 = {62: "GND", 60: "Ve", 58: "44", 57: "43", 56: "RST", 51: "33", 50: "47",
      49: "48", 47: "21"}
J3 = {62: "GND", 61: "3V3", 49: "3", 48: "4", 46: "6"}
for col in range(45, 63):
    for y in (ROW["i"], ROW["b"]):
        dot(x(col), y, 7, "#ffd54f", "#8d6e63")
for names, y in ((J2, ROW["i"] - 34), (J3, ROW["b"] + 34)):
    for col, name in names.items():
        box(x(col) - 15, y - 11, x(col) + 15, y + 11, "#20282d", radius=4)
        text(x(col), y, name, 13, "white", True)
for name, py in (("16", 882), ("15", 936)):
    dot(x(45) - 6, py, 9, "#ffd54f", "#8d6e63")
    box(x(45) + 8, py - 12, x(45) + 40, py + 12, "#20282d", radius=4)
    text(x(45) + 24, py, name, 15, "white", True)
dot(x(45) + 2, 760, 12, "#ffd54f", "#8d6e63")

# ----------------------------------------------------------------- Tira TFT
for name, col in HDR.items():
    box(x(col) - 14, ROW["h"] - 24, x(col) + 14, ROW["h"] + 24, "#1c1c1c",
        "#555555", 4)
    vtext(x(col), ROW["h"], name, 12 if len(name) > 4 else 13)

# ------------------------------------------------------------------- Modulos
PIN_Y = ROW["d"]


def pins(columns, labels, label_y=32, size=14):
    for col, label in zip(columns, labels):
        dot(x(col), PIN_Y, 9, "#ffd54f", "#8d6e63")
        vtext(x(col), PIN_Y + label_y, label, size)


# TP4056
box(x(14) - 16, PIN_Y - 18, x(21) + 8, 1300, "#1565c0", "#0d47a1")
pins((14, 16, 18, 20), ("OUT+", "B+", "B−", "OUT−"), 40)
box(x(15) + 5, 1100, x(19) + 20, 1175, "#17191c", radius=4)
text(x(17) + 12, 1137, "TP4056", 22, "white", True)
box(x(15) + 18, 1245, x(19) + 5, 1325, "#cfd8dc", "#546e7a", 22)
text(x(17) + 12, 1285, "USB-C", 18, bold=True)

# Amplificador
box(x(23) - 16, PIN_Y - 18, x(29) + 16, 1250, "#6a1b9a", "#4a148c")
pins(range(23, 30), ("Vin", "GND", "SD", "GAIN", "DIN", "BCLK", "LRC"), 36, 13)
text(x(26), 1110, "MAX98357A", 22, "white", True)
box(x(24) + 5, 1150, x(28) - 5, 1240, "#43a047", "#1b5e20")
for col, sign in ((25, "+"), (27, "−")):
    dot(x(col), 1190, 20, "#cfd8dc", "#455a64")
    text(x(col), 1190, sign, 26, bold=True)

# Lector microSD
box(x(31) - 16, PIN_Y - 18, x(36) + 16, 1222, "#1976d2", "#0d47a1")
pins(range(31, 37), ("GND", "MISO", "CLK", "MOSI", "CS", "3V3"), 36, 13)
box(x(31), 1090, x(36), 1215, "#cfd8dc", "#78909c")
text(x(33.5), 1150, "microSD", 24, bold=True)
box(x(32), 1215, x(35), 1262, "#c62828", "#7f0000", 4)

# -------------------------------------------------- Bocina, antena, capacitor
for color, col, lane, end in ((RED, 25, 1385, 1440), (BLACK, 27, 1360, 1480)):
    wire(color, (x(col), 1212), (x(col), lane), (x(30), lane + 40),
         (x(46), lane + 40), (x(50), end))
box(x(50), 1405, x(56), 1525, "#212121", "#000000", 22)
dot(x(52), 1465, 40, "#b0bec5", "#607d8b")
text(x(54.5), 1465, "Bocina", 20, "white", True)

wire("#111111", (x(45) + 2, 760), (x(44.55), 720), (x(44.55), 440),
     (x(46), 250), (x(48), 40), width=9, ends=False)
text(x(51), 60, "Antena LoRa", 20, bold=True)

box(x(55), 1300, x(61), 1362, "#1b1b2f", "#000000", 14)
text(x(58), 1331, "470 µF 25 V", 19, "white", True)
for dy in (-12, 12):
    draw.line(s(x(55), 1331 + dy, x(53), 1331 + dy), fill="#9e9e9e",
              width=4 * SCALE)
text(x(57), 1385, "capacitor: conexión por confirmar", 19, "#b71c1c", True)

# -------------------------------------------------------------------- Tabla
box(60, 1570, 2340, 1840, "#ffffff", "#bdbdbd")
text(85, 1600, "Puentes (color: de → a)", 24, bold=True, anchor="lm")
TABLE = [
    [(RED, "TFT VCC → 3V3"), (BLACK, "TFT GND → riel −"),
     (BROWN, "TFT CS → GPIO 3"), (PINK, "TFT RESET → RST"),
     (PURPLE, "TFT DC → GPIO 15"), (ORANGE, "TFT LED → GPIO 43")],
    [(BLUE, "TFT SDI → GPIO 16"), (BLUE, "SDI → T_DIN y SD MOSI"),
     (GREEN, "TFT SCK → GPIO 44"), (GREEN, "SCK → T_CLK y SD CLK"),
     (CYAN, "T_DO → GPIO 6 y SD MISO"), (TEAL, "T_CS → GPIO 4")],
    [(OLIVE, "SD CS → GPIO 21"), (RED, "SD 3V3 → Ve"),
     (BLACK, "SD y amp. GND → riel −"), (LRC, "LRC → GPIO 33"),
     (INDIGO, "BCLK → GPIO 47"), (GREY, "DIN → GPIO 48")],
    [(RED, "Interr. 1 → Vin y BAT+"), (RED, "Interr. centro → batería +"),
     (RED, "Interr. 2 → B+"), (BLACK, "Batería − → B− y BAT−")],
]
for c, column in enumerate(TABLE):
    for r, (color, label) in enumerate(column):
        px, py = 90 + c * 570, 1640 + r * 34
        draw.line(s(px, py, px + 45, py), fill=color, width=8 * SCALE)
        text(px + 60, py, label, 21, anchor="lm")

image.resize((WIDTH, HEIGHT), Image.LANCZOS).save(OUTPUT)
print(f"Imagen guardada en {OUTPUT}")
