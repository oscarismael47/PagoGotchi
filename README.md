# TamaKodi

**TamaKodi permite a un vendedor sin internet cobrar el monto exacto con CoDi y
saber en el momento que le pagaron.**

Es un dispositivo portátil que se comunica por radio LoRa con un punto que sí
tiene internet. Además funciona como una mascota virtual para gestionar cobros:
**Tama**, su personaje, come monedas cuando cobras, sube de nivel con tus ventas
y pide cobros cuando tiene hambre.

> **Estado actual:** prototipo en desarrollo. Con cobros reales se probaron el
> QR, la confirmación del pago, el cobro por teléfono, los enlaces de pago, la
> conciliación y el vencimiento. El **alcance LoRa todavía no se ha medido**: las
> pruebas se hicieron con las placas cercanas.

## Para quién es

Para vendedores **sin señal, sin datos o sin teléfono para cobrar**, cuyos
clientes sí tienen conexión y que cuentan con un punto con internet dentro del
alcance de LoRa. Por ejemplo, un puesto de mercado o un negocio en una zona
donde solo hay internet en cierto lugar.

> **Quien paga sí necesita internet.** CoDi requiere conexión en el teléfono del
> cliente para pagar ([Intercam](https://www.intercam.com.mx/wp-content/uploads/2020/02/guia_rapida_codi_v6.pdf),
> [Banamex](https://www.banamex.com/codi/)). TamaKodi quita ese requisito al
> vendedor, no al cliente: donde nadie tiene conexión, no es posible cobrar.

### Frente a un QR CoDi fijo impreso

Un QR fijo ya permite cobrar sin generar nada y casi sin costo. La diferencia de
TamaKodi está antes y después de mostrar el código:

| | QR fijo impreso | TamaKodi con gateway |
|---|---|---|
| Monto | Lo escribe el cliente y puede equivocarse | Lo fija el vendedor |
| ¿El vendedor sin internet sabe si le pagaron? | No; confía en la pantalla del cliente o revisa después | **Sí**, la confirmación llega de Pey por LoRa |
| Identificar cada venta | Difícil si hay montos iguales | Un cobro y una referencia por venta |
| Vencimiento | Normalmente no tiene | Configurable |
| Historial y totales | No | En el dispositivo |
| Cobro por teléfono y enlaces | No | Sí |
| Costo y complejidad | Casi nulos | Dos placas, pantalla y alcance LoRa |

## Cómo funciona

```text
Cliente (con internet)          Vendedor (sin internet)          Punto con internet

  App bancaria  ◀── QR ──  TamaKodi  ◀──── LoRa ────▶  Gateway  ◀── Wi-Fi ──▶  API de Pey
```

1. El vendedor escribe el monto en TamaKodi.
2. TamaKodi envía la solicitud por LoRa al gateway.
3. El gateway la pide a Pey y devuelve el QR por LoRa.
4. El cliente escanea el QR con su aplicación bancaria y paga.
5. Cada pocos segundos TamaKodi pregunta, a través del gateway, si ya se pagó.
6. Cuando Pey lo confirma, Tama celebra y el cobro queda guardado.

TamaKodi no usa Wi-Fi ni guarda el token de Pey. No hay servidor propio ni
webhooks.

## Qué hace

| Menú | Función |
|---|---|
| Cobro QR | QR de cobro con vigencia y número de referencia; admite monto libre |
| Por teléfono | Envía una solicitud de cobro CoDi al celular del cliente |
| Enlace de pago | Crea un enlace de Pey y lo muestra como QR |
| Historial | Consulta cada cobro y su pago en Pey |
| Reportes | Ventas del día, meta semanal de cobros que propone Tama, últimos 7 días y totales |
| Conciliar | Actualiza pendientes y totales con los pagos que registró Pey |
| Ajustes | Modo demo, vigencia, volumen, prueba del gateway, microSD e información |

| Sin gateway disponible | Con gateway en alcance y con internet |
|---|---|
| Ver historial y reportes | Crear QR, enlaces y cobros por teléfono |
| Marcar cobros a mano | Confirmar pagos automáticamente |
| Usar el modo demo | Conciliar |

Cancelar un cobro en TamaKodi no lo anula en Pey.

## Hardware

| Componente | Uso | Estado |
|---|---|---|
| Heltec ESP32 LoRa 32 V4 | Controlador de TamaKodi, con radio SX1262 | En uso |
| Segunda Heltec ESP32 LoRa 32 V4 | Gateway: LoRa a Wi-Fi, con estado en su OLED | En uso |
| TFT ILI9488 de 3.5", 480 x 320, SPI | Pantalla; sin touch utilizable | En uso |
| Teclado matricial 4x4 | Entrada de datos; no se usa la columna A-D | En uso |
| Módulo lector microSD (3.3 V) | Registro de cobros | En uso |
| Amplificador MAX98357A y bocina | Avisos sonoros, con volumen ajustable | En uso |
| ESP32-WROOM-32 | Primeras pruebas de interfaz | Reemplazada por la Heltec |

### Conexiones

![Diagrama de conexiones de la Heltec con la TFT, la microSD, el teclado y el amplificador de audio](hardware/diagrama_conexiones.png)

Conecta con la placa apagada. La microSD se alimenta solo con 3.3 V y comparte
el bus SPI con la pantalla. Dos columnas del teclado van soldadas a los
contactos superiores GPIO 15 y 16
([cómo hacerlo](arduino_code/tamacodi_audio_test/README.md#cableado)). El gateway
no lleva conexiones: solo antena y alimentación.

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
demo apagado, **cada cobro es real**. Consulta el
[README de la aplicación](arduino_code/tamacodi_app/README.md) y el
[README del gateway](arduino_code/tamacodi_gateway/README.md).

## Siguientes pasos

En orden de prioridad:

1. **Medir el alcance LoRa**, la principal ventaja y aún sin comprobar a
   distancia.
2. **Probar fallas:** gateway apagado o sin Wi-Fi.
3. **Atender varios TamaKodi con un gateway** para repartir su costo. Hoy
   atiende una solicitud a la vez y no se ha probado con varios.
4. Comprobante del pago (clave de rastreo y banco) y un QR fijo guardado en la
   microSD como respaldo cuando el gateway no responda.

## Sitio y simulador de la red

[`sitio_tamakodi`](sitio_tamakodi/README.md) es una **simulación** de cómo
crecería TamaKodi: un panel para registrar cuentas bancarias y enlazarlas con
cada equipo, y un mapa navegable de León con cientos de TamaKodi,
repetidores, gateways y servidores.

```powershell
py sitio_tamakodi/servidor.py
```

## Pruebas del proyecto

El desarrollo avanza por pruebas. El plan y los resultados de cada una están en
[Experiments.md](Experiments.md).

| Prueba | Tema | Código |
|---|---|---|
| 1 y 2 | ESP32-WROOM-32 con TFT y simulador web por USB | [tamacodi_first_test](arduino_code/tamacodi_first_test/README.md), [web_site](web_site/README.md) |
| 3 | Comunicación LoRa entre dos Heltec (faltan pruebas de alcance) | [tamacodi_lora_test](arduino_code/tamacodi_lora_test/README.md) |
| 4 | Heltec con pantalla TFT | [tamacodi_heltec_tft_test](arduino_code/tamacodi_heltec_tft_test/README.md) |
| 5 | Heltec con TFT, teclado y microSD | [tamacodi_heltec_perifericos_test](arduino_code/tamacodi_heltec_perifericos_test/README.md) |
| 6 y 7 | Aplicación TamaKodi y QR de cobro real por Wi-Fi | [tamacodi_app](arduino_code/tamacodi_app/README.md) |
| 8 | QR de cobro por LoRa a través del gateway | [tamacodi_gateway](arduino_code/tamacodi_gateway/README.md) |
| 9 | Confirmación de pagos, cobro por teléfono, enlaces, conciliación y cuentas | [tamacodi_app](arduino_code/tamacodi_app/README.md) |
| 10 | Servidor, cuentas y red de nodos (por ahora simulada) | [sitio_tamakodi](sitio_tamakodi/README.md) |
| 11 | Audio con el amplificador MAX98357A | [tamacodi_audio_test](arduino_code/tamacodi_audio_test/README.md), [tamacodi_app](arduino_code/tamacodi_app/README.md#sonidos) |

## Scripts

| Script | Uso |
|---|---|
| [create_qr.py](scripts/create_qr.py) | Genera desde la computadora un QR de cobro real con la API de Pey. Requiere Python 3.13 o posterior, `qrcode`, `requests`, Pillow y la variable de entorno `PEY_API_KEY` |
| [pey_cuentas.py](scripts/pey_cuentas.py) | Registra en Pey una cuenta bancaria (CLABE) y consulta su estado. Requiere `requests` y `PEY_API_KEY`. El registro aún no se ha probado |
| [create_wiring_diagram.py](scripts/create_wiring_diagram.py) | Regenera el diagrama de conexiones. Requiere Pillow |

```text
py scripts/create_qr.py 12.34 --output codi-qr.png
py scripts/create_wiring_diagram.py
py scripts/pey_cuentas.py estado ID_DE_LA_CUENTA
```

## Seguridad

- No subas a Git `arduino_secrets.h`, `.env` ni licencias de las placas.
- El token de Pey queda dentro del firmware del gateway y se puede extraer de su
  flash: usa un token limitado y rótalo.
- Los mensajes LoRa entre TamaKodi y el gateway van firmados, pero **no
  cifrados**: montos y teléfonos se pueden escuchar. La prueba 3 no firma ni
  cifra.
- Quien obtenga una de las placas puede extraer la clave compartida: cámbiala si
  se pierde un equipo.
- La aplicación acepta teclas por el puerto USB para pruebas, incluso las que
  crean cobros o los marcan pagados. Fuera de pruebas, desactiva
  `SERIAL_TEST_KEYS` en `arduino_code/tamacodi_app/config.h`.
