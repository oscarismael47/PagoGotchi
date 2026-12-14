# Gateway PagoGotchi

Segunda Heltec ESP32 LoRa 32 V4. Es un **puente** entre los PagoGotchi (LoRa) y el
[servidor](../../servidor_pagogotchi/README.md) (Wi-Fi). Copia las tramas sin
leerlas: no tiene las claves de los equipos ni el token de Pey.

```text
PagoGotchi ◀── LoRa ──▶ Gateway ◀── Wi-Fi ──▶ Servidor ──▶ Pey
```

## Donde colocarlo

En un punto con Wi-Fi de 2.4 GHz y alimentacion permanente, lo mas alto y
despejado posible respecto a donde se usara PagoGotchi, siempre con su antena. En pruebas en zona urbana, con un repetidor, se lograron hasta 689 m en linea
recta entre el gateway y PagoGotchi ([resultados](../../Experiments.md)); no es
un alcance garantizado.

## Preparacion

1. Coloca las antenas LoRa en **ambas** placas antes de encenderlas.
2. Copia `arduino_secrets.h.example` como `arduino_secrets.h` con tu Wi-Fi.
3. En el servidor ejecuta `py servidor.py nuevo-gateway --nombre ...`.
4. Copia `server_secrets.h.example` como `server_secrets.h` con la direccion del
   servidor y el token. Ambos archivos estan excluidos de Git.
5. Cada placa necesita su
   [licencia de Heltec](../pagogotchi_lora_test/README.md#licencia-heltec).

Para usar el servidor en tu computadora, inicialo con `--host 0.0.0.0`, pon su
direccion local (por ejemplo `http://192.168.1.50:8200`) y permite Python en el
firewall para redes privadas. Si la direccion cambia, hay que cargar el gateway
otra vez. Fuera de pruebas usa `https://`: por HTTP el token viaja legible.

## Carga

Usa la particion **por defecto**: la libreria de Heltec guarda la licencia en la
particion `app1`, que no existe en `Huge APP`. Cambia los puertos
(`arduino-cli board list`):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM6 arduino_code/pagogotchi_gateway
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM7 arduino_code/pagogotchi_app
```

Librerias: Heltec ESP32 y `ArduinoJson`.

## Pantalla OLED y puerto serie

La OLED muestra el Wi-Fi, el estado del servidor, la radio, la senal del ultimo
mensaje y cuantas tramas subieron (`^`) y bajaron (`v`). En el Monitor Serie
(115200), `?` escribe el estado y `http=` el ultimo codigo del servidor (401:
token no valido; negativo: sin conexion).

## Prueba sin llamar a Pey

Con el servidor y ambas placas encendidos, abre el Monitor Serie de **PagoGotchi**
en la pantalla de inicio y envia `T`. El servidor contesta con datos ficticios y
PagoGotchi informa `PRUEBA: terminada, 9 de 9 pasos correctos`.

Resultado con las placas cercanas y el servidor en la misma red (tres corridas,
27 de 27 pasos): consultas de alrededor de 1 s, un QR de 520 caracteres en unos
5 s, la conciliacion de 16 pagos en unos 11 s y un reintento en dos corridas.

## Funcionamiento

- Radio: 915 MHz, SF9, 125 kHz, 4/5, preambulo 8, 10 dBm. `lora_link.h/.cpp`
  son **identicos** en ambas carpetas.
- Formato y cifrado: [protocolo 3](../../servidor_pagogotchi/PROTOCOLO.md). Ambas
  placas deben cargarse juntas; no es compatible con la version 2.
- Una tarea sube lo que oye (`POST /gw/subida`) y otra espera lo que hay que
  transmitir (`GET /gw/bajada`).
- Solo sube tramas de los equipos; ignora lo que transmiten otros gateways.

## Version anterior

El gateway que llamaba a Pey directamente (protocolo 2) esta en el commit
`807690a`.

## Pendiente

1. Pruebas de alcance en mas entornos. La compilacion usa la opcion por defecto sin amplificador
   de radio (`LORA_FEM_TYPE`); elige la que corresponda a la revision de tus
   placas antes de medir.
2. Probar el comportamiento sin Wi-Fi y con varios PagoGotchi.
3. HTTPS contra un servidor publico.
