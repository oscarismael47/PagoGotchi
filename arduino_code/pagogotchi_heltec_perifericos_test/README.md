# Prueba de perifericos: Heltec ESP32 LoRa 32 V4

> Codigo de la prueba 5, util para revisar el cableado de la microSD y el
> teclado. La aplicacion actual es [`pagogotchi_app`](../pagogotchi_app/README.md).

Integra la TFT ILI9488, el lector microSD y un teclado matricial 4x4 (sin la
columna A, B, C, D). Los pines de LoRa quedan libres, aunque este sketch
todavia no usa la radio. El audio se prueba en
[`pagogotchi_audio_test`](../pagogotchi_audio_test/README.md).

## Presupuesto de pines

| Funcion | GPIO | Pines |
|---|---|---|
| LoRa SX1262 (interno) | 8 a 14 | 7 |
| Amplificador de radio (segun revision) | 2, 5, 7, 46 | 4 |
| OLED y Vext | 17, 18, 36 | 3 |
| LED de la placa (apagado) | 35 | 1 |
| TFT | 38 a 42 | 5 |
| microSD (ademas de MOSI y SCLK de la TFT) | 6, 21 | 2 |
| Teclado 4x3 | 3, 4, 15, 16, 34, 43, 44 | 7 |
| Audio MAX98357A | 33, 47, 48 | 3 |

GPIO 15 y 16 estan en contactos superiores sin pines: hay que soldarlos. Queda
el GPIO 5 en las placas cuyo amplificador de radio no lo usa. No uses 0 (boton
PRG), 1 y 37 (bateria), 19 y 20 (USB), 26 (PSRAM) ni 45 (configura el voltaje
al arrancar). Si faltan pines, un expansor I2C **PCF8574** para el teclado usa
2 en lugar de 7.

El mapa esta en [`pins.h`](pins.h); los de la TFT, en `tft_setup.h`.

## Cableado

![Diagrama de conexiones](../../hardware/diagrama_conexiones.png)

El diagrama se regenera con `py scripts/create_wiring_diagram.py` (requiere
Pillow).

Conecta con la placa apagada. Posiciones con la OLED arriba y el USB abajo: J3
es el header del lado de PRG y J2 el del lado de RST; el pin 1 es el mas cercano
al USB. Todas las senales estan en J2 y J3, salvo GPIO 15 y 16, que son los
contactos superiores ([como soldarlos](../pagogotchi_audio_test/README.md#1-teclado-columnas-2-y-3-a-gpio-15-y-16)).

La TFT se conecta igual que en
[`pagogotchi_heltec_tft_test`](../pagogotchi_heltec_tft_test/README.md). Deja su
`SDO (MISO)` sin conectar.

### Lector microSD (3.3 V)

| Modulo | Heltec | Posicion |
|---|---|---|
| 3v3 | `Ve` (3.3 V que activa el sketch con GPIO 36) | J2-3 |
| GND | GND | J2-1 |
| CS | GPIO 21 | J2-16 |
| MOSI | GPIO 41 (compartido con SDI de la TFT) | J3-8 |
| CLK | GPIO 42 (compartido con SCK de la TFT) | J3-7 |
| MISO | GPIO 6 | J3-17 |

No conectes este modulo a 5 V: no tiene regulador. Usa una tarjeta formateada en
FAT32 y cables cortos.

`CS` va en GPIO 21 y no en 35, porque 35 es tambien el LED de la placa y
quedaba encendido. GPIO 21 es el reset de la OLED, asi que en este equipo la
OLED no se puede usar.

### Teclado matricial 4x4

Numerando la cinta de izquierda a derecha, con las teclas de frente:

| Cinta | Senal | GPIO | Posicion |
|---|---|---|---|
| 1 | Fila 1 | 44 | J2-5 |
| 2 | Fila 2 | 43 | J2-6 |
| 3 | Fila 3 | 34 | J2-11 |
| 4 | Fila 4 | 3 | J3-14 |
| 5 | Columna 1 | 4 | J3-15 |
| 6 | Columna 2 | 15 | contacto superior |
| 7 | Columna 3 | 16 | contacto superior |
| 8 | Columna 4 (A-D) | sin conectar | |

Si las teclas no coinciden, revisa el orden de la cinta. El teclado es
opcional: la prueba funciona sin el, escribiendo las teclas en el Monitor Serie.

No conectes un modulo GNSS: la TFT y el teclado usan sus pines.

## Carga

`USB CDC On Boot` es obligatorio, porque 43 y 44 son el puerto serie fisico.

```text
arduino-cli compile --upload --fqbn Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc --port COM7 "D:\python_scripts\git_repo\TamaCoDi\arduino_code\pagogotchi_heltec_perifericos_test"
```

Librerias: `TFT_eSPI`; `SD` viene con el paquete de la placa.

## Prueba

1. Al iniciar debe mostrar `microSD: OK` con la capacidad de la tarjeta.
2. En el Monitor Serie (115200), `s` vuelve a revisar la microSD.
3. Teclea un monto en centavos. `*` lo borra y `#` lo guarda en la tarjeta; la
   linea `Estado` confirma si se guardo.

En la tarjeta se escriben `pagogotchi_test.txt` (se sobrescribe) y
`pagogotchi_cobros.csv` con `milisegundos,centavos`.
