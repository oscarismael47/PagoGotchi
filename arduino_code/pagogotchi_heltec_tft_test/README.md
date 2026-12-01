# Prueba de pantalla: Heltec ESP32 LoRa 32 V4 + TFT ILI9488 SPI

> Codigo de la prueba 4, util para revisar el cableado de la pantalla. La
> aplicacion actual es [`pagogotchi_app`](../pagogotchi_app/README.md).

Verifica el cableado de la TFT de 3.5 pulgadas (480 x 320) en la Heltec. Muestra
un marco, tres barras de color y un contador de segundos. No usa LoRa, Wi-Fi,
panel tactil ni la microSD.

## Cableado

Con la placa vista de frente (OLED arriba, USB abajo), todos los pines estan en
el header **J3**, el del lado del boton PRG. El pin 1 es el mas cercano al USB.

| Pin del modulo TFT | Heltec V4 | Posicion en J3 |
|---|---|---|
| VCC | 3V3 | 2 |
| GND | GND | 1 |
| CS | GPIO 38 | 11 |
| RESET | GPIO 39 | 10 |
| DC/RS | GPIO 40 | 9 |
| SDI (MOSI) | GPIO 41 | 8 |
| SCK | GPIO 42 | 7 |
| LED | 3V3 | 3 |

Deja `SDO (MISO)` y los pines de la microSD sin conectar. Conecta con la placa
apagada, no uses los pines `5V` ni `Ve` para senales, y alimenta `VCC` con 5 V
solo si el fabricante del modulo lo permite.

Los GPIO 38 a 42 son los del conector GNSS: no conectes un modulo GNSS al mismo
tiempo.

## Carga

Instala `TFT_eSPI` desde el Administrador de Librerias. La configuracion esta en
`tft_setup.h` de esta carpeta; no hace falta editar la libreria. Sustituye
`COM7` por el puerto de la placa:

```text
arduino-cli compile --upload --fqbn Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc --port COM7 "D:\python_scripts\git_repo\TamaCoDi\arduino_code\pagogotchi_heltec_tft_test"
```

Cargar este sketch reemplaza la prueba LoRa en esa placa. La licencia de Heltec
se conserva para cuando vuelvas a cargarla.

## Resultado esperado

Marco blanco completo en los cuatro bordes, las barras `ROJO`, `VERDE` y `AZUL`
con el color que indica su nombre y un contador que avanza cada segundo. El
Monitor Serie (115200) muestra `Pantalla configurada: 480 x 320`.

## Si algo falla

| Sintoma | Revisar |
|---|---|
| Sin retroiluminacion | `VCC`, `GND` y `LED` |
| Pantalla blanca | `CS`, `RESET`, `DC/RS`, `SDI (MOSI)` y `SCK` |
| Lineas o pixeles erroneos | Cables mas cortos o `SPI_FREQUENCY` en 10000000 |
| Rojo y azul intercambiados | Agrega `#define TFT_RGB_ORDER TFT_BGR` (o `TFT_RGB`) en `tft_setup.h` |
