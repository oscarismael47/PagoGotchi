# TamaCoDi

TamaCoDi es un dispositivo portátil para generar códigos QR de cobro CoDi en
lugares sin conexión directa a internet. Funciona como una mascota virtual
enfocada en la gestión de cobros: **Codi**, su personaje, come monedas cuando
cobras, sube de nivel con tus ventas y pide cobros cuando tiene hambre.

> **Estado actual:** prototipo en desarrollo. TamaCoDi pide los cobros por
> **LoRa** a una segunda placa (gateway), que usa la API de Pey por Wi-Fi y
> consulta si ya se pagaron. Se probaron con cobros reales la confirmación del
> pago, el cobro por teléfono, los enlaces, la conciliación y el vencimiento.
> Faltan las pruebas de alcance.

## Qué hace hoy

| Menú | Función |
|---|---|
| Cobro QR | QR de cobro con vigencia, concepto y referencia; admite monto libre |
| Por teléfono | Envía una solicitud de cobro CoDi al celular |
| Enlace de pago | Crea un enlace de Pey y lo muestra como QR |
| Historial | Consulta cobros y su pago en Pey |
| Conciliar | Actualiza pendientes y totales con los pagos de Pey |
| Reportes | Ventas del día contra la meta, últimos 7 días y totales |
| Ajustes | Modo demo, meta, vigencia, prueba del gateway, microSD e información |

TamaCoDi confirma el pago consultando a Pey mientras el cobro está en pantalla.
También se puede marcar a mano después de revisar el banco. Cancelar un cobro no
lo anula en Pey.

## Funcionamiento objetivo (sin internet en el dispositivo)

1. El usuario ingresa en TamaCoDi el monto a cobrar.
2. TamaCoDi envía la solicitud por LoRa a un servidor (gateway) con internet.
3. El servidor pide el `qrString` al servicio de pagos mediante HTTP.
4. El servidor devuelve el `qrString` por LoRa y TamaCoDi dibuja el QR.
5. El cliente escanea el código con una aplicación bancaria compatible y paga.
6. El servidor recibe la confirmación por webhook y la envía por LoRa.
7. TamaCoDi avisa en pantalla que el pago se realizó.

Los pasos 1 a 5 funcionan. Para los pasos 6 y 7, en lugar de webhooks, el
gateway consulta a Pey cuando TamaCoDi lo pide.

## Hardware

| Componente | Uso | Estado |
|---|---|---|
| Heltec ESP32 LoRa 32 V4 | Controlador principal, con radio SX1262 y OLED | En uso |
| Segunda Heltec ESP32 LoRa 32 V4 | Gateway: LoRa a Wi-Fi | En uso |
| TFT ILI9488 de 3.5", 480 x 320, SPI | Pantalla del dispositivo; sin touch utilizable | En uso |
| Teclado matricial 4x4 | Entrada de datos; no se usa la columna A-D | En uso |
| Módulo lector microSD (3.3 V) | Registro de cobros | En uso |
| Amplificador MAX98357A | Audio | Pendiente |
| ESP32-WROOM-32 | Primeras pruebas de interfaz | Reemplazada por la Heltec |

### Conexiones

![Diagrama de conexiones de la Heltec con la TFT, la microSD y el teclado](hardware/diagrama_conexiones.png)

Conecta con la placa apagada. La microSD se alimenta solo con 3.3 V y comparte
el bus SPI con la pantalla.

## Inicio rápido

1. Instala **Arduino IDE** o **Arduino CLI**, el paquete de placas Heltec ESP32,
   la librería Heltec ESP32, `TFT_eSPI` y `ArduinoJson`. Cada placa necesita su
   [licencia de Heltec](arduino_code/tamacodi_lora_test/README.md#licencia-heltec).
2. Cablea según el diagrama, inserta una microSD en FAT32 y coloca las antenas
   LoRa en ambas placas.
3. En `tamacodi_app` y en `tamacodi_gateway`, copia `arduino_secrets.h.example`
   como `arduino_secrets.h`. Ambos llevan la misma `TAMA_LINK_KEY`; solo el
   gateway lleva el Wi-Fi y el token de Pey.
4. Carga cada placa (cambia los puertos):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM6 arduino_code/tamacodi_gateway
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM7 arduino_code/tamacodi_app
```

Para probar sin crear cobros, activa el **modo demo** en Ajustes. Con el modo
demo apagado, cada QR generado es una solicitud de cobro real. Consulta el
[README de la aplicación](arduino_code/tamacodi_app/README.md) y el
[README del gateway](arduino_code/tamacodi_gateway/README.md).

## Pruebas del proyecto

El desarrollo avanza por pruebas. El plan y los resultados de cada una están en
[Experiments.md](Experiments.md).

| Prueba | Tema | Código |
|---|---|---|
| 1 y 2 | ESP32-WROOM-32 con TFT y simulador web por USB | [tamacodi_first_test](arduino_code/tamacodi_first_test/README.md), [web_site](web_site/README.md) |
| 3 | Comunicación LoRa entre dos Heltec (faltan pruebas de alcance) | [tamacodi_lora_test](arduino_code/tamacodi_lora_test/README.md) |
| 4 | Heltec con pantalla TFT | [tamacodi_heltec_tft_test](arduino_code/tamacodi_heltec_tft_test/README.md) |
| 5 | Heltec con TFT, teclado y microSD | [tamacodi_heltec_perifericos_test](arduino_code/tamacodi_heltec_perifericos_test/README.md) |
| 6 y 7 | Aplicación TamaCoDi y QR de cobro real por Wi-Fi | [tamacodi_app](arduino_code/tamacodi_app/README.md) |
| 8 | QR de cobro por LoRa a través del gateway | [tamacodi_gateway](arduino_code/tamacodi_gateway/README.md) |
| 9 | Confirmación de pagos, cobro por teléfono, enlaces, conciliación y cuentas | [tamacodi_app](arduino_code/tamacodi_app/README.md) |

## Scripts

| Script | Uso |
|---|---|
| [create_qr.py](scripts/create_qr.py) | Genera desde la computadora un QR de cobro real con la API de Pey. Requiere Python 3.13 o posterior, `qrcode`, `requests`, Pillow y la variable de entorno `PEY_API_KEY` |
| [pey_cuentas.py](scripts/pey_cuentas.py) | Registra en Pey una cuenta bancaria (CLABE) y consulta su estado. Requiere `requests` y `PEY_API_KEY` |
| [create_wiring_diagram.py](scripts/create_wiring_diagram.py) | Regenera el diagrama de conexiones. Requiere Pillow |

```text
py scripts/create_qr.py 12.34 --output codi-qr.png
py scripts/create_wiring_diagram.py
py scripts/pey_cuentas.py estado ID_DE_LA_CUENTA
```

## Seguridad

- No subas a Git `arduino_secrets.h`, `.env` ni licencias de las placas.
- El token de Pey queda dentro del firmware del gateway y se puede extraer de su
  flash: usa
  un token limitado y rótalo.
- La aplicación acepta teclas por el puerto USB para pruebas, incluso las que
  marcan pagos. Fuera de pruebas, desactiva `SERIAL_TEST_KEYS` en
  `arduino_code/tamacodi_app/config.h`.
- LoRa: los mensajes entre TamaCoDi y el gateway van firmados, pero no
  cifrados. La prueba 3 no firma ni cifra.
