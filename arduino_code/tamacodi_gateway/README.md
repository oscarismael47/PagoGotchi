# Gateway TamaKodi

Segunda Heltec ESP32 LoRa 32 V4. Recibe por LoRa las solicitudes de TamaKodi,
llama a la API de Pey por Wi-Fi y devuelve la respuesta por LoRa. TamaKodi no
usa Wi-Fi ni necesita el token de Pey.

| Operacion | Endpoint de Pey |
|---|---|
| Crear QR | `POST /codi/qr` |
| Cobro por telefono | `POST /codi/pn` |
| Enlace de pago | `POST /payment-link/create` |
| Consultar un QR | `GET /transaction/codi/qr/{id}` |
| Consultar un cobro por telefono | `GET /transaction/{id}` |
| Consultar un enlace | `GET /payment-link/{id}` |
| Conciliar | `GET /transaction/api-key` |

El pago se confirma **consultando** a Pey, sin servidor ni webhooks.

## Donde colocarlo

En un punto con Wi-Fi de 2.4 GHz y alimentacion permanente, lo mas alto y
despejado posible respecto a donde se usara TamaKodi, siempre con su antena.
Solo hace falta conectarlo: no usa pantalla externa, teclado ni microSD. El
**alcance todavia no se ha medido**; las pruebas se hicieron con las placas
cercanas.

## Preparacion

1. Coloca las antenas LoRa en **ambas** placas antes de encenderlas.
2. Copia `arduino_secrets.h.example` como `arduino_secrets.h` y completa:
   Wi-Fi de 2.4 GHz, token de Pey y `TAMA_LINK_KEY`.
   Opcionales: `PEY_BANK_ACCOUNT_ID` (cuenta que recibe los cobros CoDi,
   registrada con `scripts/pey_cuentas.py`), `PEY_SUCCESS_URL` y
   `PEY_BACK_URL` (a donde regresa el cliente de un enlace de pago; por defecto
   `https://pey.mx`).
3. Usa la **misma** `TAMA_LINK_KEY` en
   `../tamacodi_app/arduino_secrets.h` (al azar, 32 caracteres o mas; con menos
   de 16 la radio no inicia). Por ejemplo:
   `py -c "import secrets; print(secrets.token_hex(24))"`
4. Cada placa necesita su
   [licencia de Heltec](../tamacodi_lora_test/README.md#licencia-heltec).

## Carga

Usa la particion **por defecto**: la libreria de Heltec guarda la licencia en la
particion `app1`, que no existe en `Huge APP`. Cambia los puertos
(`arduino-cli board list`):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM6 arduino_code/tamacodi_gateway
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM7 arduino_code/tamacodi_app
```

Librerias: Heltec ESP32 y `ArduinoJson`.

## Pantalla OLED

Estado del Wi-Fi e IP, estado de la radio, ultimo evento y, tras escuchar a
TamaKodi, RSSI, SNR y numero de solicitudes.

## Prueba sin llamar a Pey

Con ambas placas encendidas, abre el Monitor Serie de **TamaKodi** (115200) en la
pantalla de inicio y envia `T`. El gateway responde las siete operaciones con
datos simulados (el pago "llega" en la tercera consulta) y TamaKodi informa
`PRUEBA: terminada, 7 de 7 pasos correctos`. En el gateway, `?` muestra su
estado.

## Protocolo

Radio: 915 MHz, SF9, 125 kHz, 4/5, preambulo 8, 10 dBm. Definido en
`lora_link.h`, **identico** en ambas carpetas. Version 2: ambas placas deben
cargarse juntas.

Trama: `'T' 'C' version tipo id(4) parte total datos(0-200) firma(8)`.

| TamaKodi | Gateway | Significado |
|---|---|---|
| `PING` | `PONG` | Disponibilidad, hora, Wi-Fi y token |
| `REQUEST` | `WORKING` | Operacion recibida; consultando a Pey |
| `REQUEST` | `PART 0` o `FAIL` | Resultado |
| `GET_PART n` | `PART n` | Partes siguientes, de 192 bytes |

El texto de cada respuesta esta descrito junto a `enum class Op`. TamaKodi
dirige los reintentos: 3.5 s por respuesta, hasta 4 veces; mientras Pey responde
pregunta cada 8 s, con un limite de 45 s. En pruebas cercanas, una consulta
tardo menos de 1 s, un QR de 520 caracteres 4 s y la conciliacion 8 s, sin
contar lo que tarda Pey.

## Seguridad

- Cada trama va firmada con HMAC-SHA256 (8 bytes). Las que no coinciden se
  ignoran, de modo que un tercero sin la clave no puede inyectar un QR ni crear
  cobros.
- El contenido **no va cifrado**: montos, telefonos e
  identificadores se pueden escuchar.
- Repetir una solicitud con el mismo id no llama otra vez a Pey. Si un cobro
  queda sin respuesta y se vuelve a pedir igual antes de 2 minutos, TamaKodi usa
  el mismo id. Cancelar mientras se genera, en cambio, no detiene al gateway.
- Cada arranque del gateway tiene un numero propio, asi que no acepta
  solicitudes grabadas antes de reiniciar.
- El gateway deja al menos 3 s entre cobros nuevos y 1.5 s entre consultas, y no
  imprime el token. Pey puede responder `429` si se agota su limite de llamadas
  (no documentado); TamaKodi consulta entonces cada 20 s.
- Quien obtenga una de las placas puede extraer la clave de su flash. Cambia la
  clave si se pierde un equipo.

## Pendiente

En orden de prioridad:

1. Pruebas de alcance. La compilacion usa la opcion por defecto sin amplificador
   de radio (`LORA_FEM_TYPE`); elige la que corresponda a la revision de tus
   placas antes de medir.
2. Probar el comportamiento con el gateway apagado o sin Wi-Fi.
3. Atender varios TamaKodi: hoy se procesa una solicitud a la vez, se guarda la
   ultima respuesta y no se ha probado con mas de uno.
4. Probar el registro de una cuenta bancaria.
5. Webhooks y un servidor, para avisos inmediatos sin consultar.
