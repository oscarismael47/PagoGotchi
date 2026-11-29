# TamaCoDi

TamaCoDi es un dispositivo portátil para generar códigos QR de cobro CoDi en
lugares sin conexión directa a internet. Funciona como una mascota virtual
enfocada en la gestión de cobros: **Codi**, su personaje, come monedas cuando
cobras, sube de nivel con tus ventas y pide cobros cuando tiene hambre.

> **Estado actual:** prototipo en desarrollo. La aplicación ya genera códigos QR
> de cobro reales con la API de Pey usando **Wi-Fi**. La comunicación LoRa entre
> dos placas se probó por separado y todavía no está integrada en la aplicación.

## Qué hace hoy

| Menú | Función |
|---|---|
| Cobro QR | Captura el monto, solicita el QR a Pey y lo muestra en pantalla |
| Por teléfono | Registra un cobro pendiente a un número; todavía no envía la solicitud |
| Historial | Consulta cobros y marca los pendientes como pagados o cancelados |
| Clientes | Agrega números y genera cobros a su nombre |
| Reportes | Ventas del día contra la meta, últimos 7 días y totales |
| Ajustes | Modo demo, meta diaria, Wi-Fi, microSD e información |

El pago **no se verifica automáticamente**: quien cobra lo confirma en el
dispositivo después de revisar su banco.

## Funcionamiento objetivo (sin internet en el dispositivo)

1. El usuario ingresa en TamaCoDi el monto a cobrar.
2. TamaCoDi envía la solicitud por LoRa a un servidor (gateway) con internet.
3. El servidor pide el `qrString` al servicio de pagos mediante HTTP.
4. El servidor devuelve el `qrString` por LoRa y TamaCoDi dibuja el QR.
5. El cliente escanea el código con una aplicación bancaria compatible y paga.
6. El servidor recibe la confirmación por webhook y la envía por LoRa.
7. TamaCoDi avisa en pantalla que el pago se realizó.

Los pasos 2, 4, 6 y 7 están pendientes de implementar. Hoy la placa se conecta
a internet por Wi-Fi para solicitar el QR.

## Hardware

| Componente | Uso | Estado |
|---|---|---|
| Heltec ESP32 LoRa 32 V4 | Controlador principal, con radio SX1262 y OLED | En uso |
| Segunda Heltec ESP32 LoRa 32 V4 | Gateway conectado a una laptop | Probado el enlace LoRa |
| TFT ILI9488 de 3.5", 480 x 320, SPI | Pantalla del dispositivo; sin touch utilizable | En uso |
| Teclado matricial 4x4 | Entrada de datos; no se usa la columna A-D | En uso |
| Módulo lector microSD (3.3 V) | Registro de cobros y clientes | En uso |
| Amplificador MAX98357A | Audio | Pendiente |
| ESP32-WROOM-32 | Primeras pruebas de interfaz | Reemplazada por la Heltec |

### Conexiones

![Diagrama de conexiones de la Heltec con la TFT, la microSD y el teclado](hardware/diagrama_conexiones.png)

Conecta con la placa apagada. La microSD se alimenta solo con 3.3 V y comparte
el bus SPI con la pantalla.

## Inicio rápido

1. Instala **Arduino IDE** o **Arduino CLI**, el paquete de placas Heltec ESP32
   y las librerías `TFT_eSPI` y `ArduinoJson`.
2. Cablea según el diagrama e inserta una microSD formateada en FAT32.
3. Copia `arduino_code/tamacodi_app/arduino_secrets.h.example` como
   `arduino_secrets.h` y completa tu red Wi-Fi de 2.4 GHz y tu token de Pey.
4. Desde la carpeta del repositorio, compila y carga (cambia `COM7` por tu
   puerto):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=huge_app" --port COM7 arduino_code/tamacodi_app
```

Para probar sin crear cobros, activa el **modo demo** en Ajustes. Con el modo
demo apagado, cada QR generado es una solicitud de cobro real. El uso completo,
los controles y los formatos de datos están en el
[README de la aplicación](arduino_code/tamacodi_app/README.md).

## Pruebas del proyecto

El desarrollo avanza por pruebas. El plan y los resultados de cada una están en
[Experiments.md](Experiments.md).

| Prueba | Tema | Código |
|---|---|---|
| 1 y 2 | ESP32-WROOM-32 con TFT y simulador web por USB | [tamacodi_first_test](arduino_code/tamacodi_first_test/README.md), [web_site](web_site/README.md) |
| 3 | Comunicación LoRa entre dos Heltec (faltan pruebas de alcance) | [tamacodi_lora_test](arduino_code/tamacodi_lora_test/README.md) |
| 4 | Heltec con pantalla TFT | [tamacodi_heltec_tft_test](arduino_code/tamacodi_heltec_tft_test/README.md) |
| 5 | Heltec con TFT, teclado y microSD | [tamacodi_heltec_perifericos_test](arduino_code/tamacodi_heltec_perifericos_test/README.md) |
| 6 y 7 | Aplicación TamaCoDi y QR de cobro real | [tamacodi_app](arduino_code/tamacodi_app/README.md) |

La prueba LoRa requiere además la librería de Heltec y una licencia por placa.

## Scripts

| Script | Uso |
|---|---|
| [create_qr.py](scripts/create_qr.py) | Genera desde la computadora un QR de cobro real con la API de Pey. Requiere Python 3.13 o posterior, `qrcode`, `requests`, Pillow y la variable de entorno `PEY_API_KEY` |
| [create_wiring_diagram.py](scripts/create_wiring_diagram.py) | Regenera el diagrama de conexiones. Requiere Pillow |

```text
py scripts/create_qr.py 12.34 --output codi-qr.png
py scripts/create_wiring_diagram.py
```

## Seguridad

- No subas a Git `arduino_secrets.h`, `.env` ni licencias de las placas.
- El token de Pey queda dentro del firmware y se puede extraer de la flash: usa
  un token limitado y rótalo.
- La aplicación acepta teclas por el puerto USB para pruebas, incluso las que
  marcan pagos. Fuera de pruebas, desactiva `SERIAL_TEST_KEYS` en
  `arduino_code/tamacodi_app/config.h`.
- La prueba LoRa no cifra ni autentica los mensajes.
