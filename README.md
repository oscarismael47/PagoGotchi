# PagoGotchi

**PagoGotchi permite a un vendedor sin internet cobrar el monto exacto con CoDi y
saber en el momento que le pagaron.**

Es un dispositivo portátil que se comunica por radio LoRa con un punto que sí
tiene internet. Además funciona como una mascota virtual para gestionar cobros:
**Gotchi**, su personaje, come monedas cuando cobras, sube de nivel con cada cobro
y pide cobros cuando tiene hambre.

**Sitio:** <https://oscarismael47.github.io/PagoGotchi/>

> **Estado actual:** prototipo en desarrollo. Con cobros reales se probaron el
> QR, la confirmación del pago, el cobro por teléfono, los enlaces de pago, la
> conciliación y el vencimiento. Con el servidor propio se verificó un cobro QR
> con su aviso de pago, también a través del repetidor. En **pruebas de distancia**
> en zona urbana, con un repetidor, se lograron hasta **689 m en línea recta**
> entre el gateway y PagoGotchi ([resultados](Experiments.md)). No es un alcance
> garantizado.

## Para quién es

Para vendedores **sin señal, sin datos o sin teléfono para cobrar**, cuyos
clientes sí tienen conexión y que cuentan con un punto con internet dentro del
alcance de LoRa. Por ejemplo, un puesto de mercado o un negocio en una zona
donde solo hay internet en cierto lugar.

> **Quien paga sí necesita internet.** CoDi requiere conexión en el teléfono del
> cliente para pagar ([Intercam](https://www.intercam.com.mx/wp-content/uploads/2020/02/guia_rapida_codi_v6.pdf),
> [Banamex](https://www.banamex.com/codi/)). PagoGotchi quita ese requisito al
> vendedor, no al cliente: donde nadie tiene conexión, no es posible cobrar.

### Frente a un QR CoDi fijo impreso

Un QR fijo ya permite cobrar sin generar nada y casi sin costo. La diferencia de
PagoGotchi está antes y después de mostrar el código:

| | QR fijo impreso | PagoGotchi con gateway |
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

  App bancaria  ◀── QR ──  PagoGotchi  ◀── LoRa ──▶  Gateway  ◀── Wi-Fi ──▶  Servidor ──▶ Pey
```

1. El vendedor escribe el monto en PagoGotchi.
2. PagoGotchi envía la solicitud por LoRa al gateway.
3. El gateway la pasa al servidor, que la pide a Pey y devuelve el QR.
4. El cliente escanea el QR con su aplicación bancaria y paga.
5. El servidor consulta a Pey y avisa a PagoGotchi cuando se paga.
6. Gotchi celebra y el cobro queda guardado.

PagoGotchi no usa Wi-Fi ni guarda el token de Pey: lo tiene el servidor, que
además avisa cuando se paga un cobro. Si el gateway queda lejos, un
[repetidor](arduino_code/pagogotchi_repetidor/README.md) sin claves reenvía las
tramas entre ambos.

## Qué hace

| Menú | Función |
|---|---|
| Cobro QR | QR de cobro con vigencia y número de referencia; admite monto libre |
| Por teléfono | Envía una solicitud de cobro CoDi al celular del cliente |
| Enlace de pago | Crea un enlace de Pey y lo muestra como QR |
| Historial | Consulta cada cobro y su pago en Pey |
| Reportes | Ventas del día, meta semanal de cobros que propone Gotchi, últimos 7 días y totales |
| Conciliar | Actualiza pendientes y totales con los pagos que registró Pey |
| Ajustes | Modo demo, vigencia, volumen, brillo, calibración del táctil, prueba del gateway, microSD e información |

| Sin gateway disponible | Con gateway en alcance y con internet |
|---|---|
| Ver historial y reportes | Crear QR, enlaces y cobros por teléfono |
| Marcar cobros a mano | Confirmar pagos automáticamente |
| Usar el modo demo | Conciliar |

Cancelar un cobro en PagoGotchi no lo anula en Pey.

## Hardware

| Componente | Uso | Estado |
|---|---|---|
| Heltec ESP32 LoRa 32 V4 | Controlador de PagoGotchi, con radio SX1262 | En uso |
| Segunda Heltec ESP32 LoRa 32 V4 | Gateway: LoRa a Wi-Fi, con estado en su OLED | En uso |
| TFT ILI9488 de 3.5" táctil (XPT2046), 480 x 320, SPI | Pantalla y entrada de datos | Por probar |
| Tercera Heltec ESP32 LoRa 32 V4 | Repetidor LoRa (opcional) | Probado a distancia; falta un caso donde se confirme que es necesario |
| Batería de 3.7 V y 1200 mAh, TP4056 e interruptor | Alimentación portátil | En uso |
| Teclado matricial 4x4 | Entrada anterior; el táctil usa uno de sus pines | Reemplazado por el táctil |
| Módulo GPS (conector GNSS de la placa) | Ubicación y hora; pines reservados, sin firmware | Pendiente |
| Módulo lector microSD (3.3 V) | Registro de cobros | En uso |
| Amplificador MAX98357A y bocina | Avisos sonoros, con volumen ajustable | En uso |
| ESP32-WROOM-32 | Primeras pruebas de interfaz | Reemplazada por la Heltec |

### Conexiones

![Diagrama de conexiones de la Heltec con la TFT táctil, la microSD, el amplificador de audio, la batería y el GPS opcional](hardware/diagrama_conexiones.png)

Conecta con la placa apagada. La microSD se alimenta solo con 3.3 V y comparte
el bus SPI con la pantalla. El táctil comparte ese bus y solo agrega T_CS en el
GPIO 4. La pantalla usa los GPIO 3, 15, 16 y 44 (los del teclado, que ya no
se conecta) para dejar libre el conector GNSS de la placa, donde se enchufa el
GPS opcional. `RESET` de la pantalla va al pin `RST` de la placa y `LED`
(brillo) al GPIO 43. El gateway y el repetidor no llevan conexiones: solo antena
y alimentación.

Con batería (3.7 V, 1200 mAh; probada con imagen y sonido, igual que por USB), el interruptor de 3 pines une
su positivo al conector de batería de la Heltec o al TP4056, nunca a los dos.
Hacia la Heltec el equipo enciende y su USB carga la batería; hacia el TP4056 se
carga por el USB del módulo. El `Vin` del amplificador va del lado de la Heltec
en el interruptor, no al pin `5V`. Revisa la polaridad con un multímetro antes de
enchufar la batería. El `VCC` de la pantalla va a `3V3`: conectado a `5V`, que
solo tiene voltaje con USB, la pantalla parpadea con batería.

## Inicio rápido

1. Instala **Arduino IDE** o **Arduino CLI**, el paquete de placas Heltec ESP32,
   la librería Heltec ESP32, `TFT_eSPI` y `ArduinoJson`. Cada placa necesita su
   [licencia de Heltec](arduino_code/pagogotchi_lora_test/README.md#licencia-heltec).
2. Cablea según el diagrama, inserta una microSD en FAT32 y coloca las antenas
   LoRa en ambas placas.
3. Inicia el [servidor](servidor_pagogotchi/README.md) y da de alta el equipo y
   el gateway. Copia sus datos en los `server_secrets.h` de `pagogotchi_app` y
   `pagogotchi_gateway`, y el Wi-Fi en el `arduino_secrets.h` del gateway. Solo el
   servidor lleva el token de Pey.
4. Carga cada placa (cambia los puertos):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM6 arduino_code/pagogotchi_gateway
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM7 arduino_code/pagogotchi_app
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM9 arduino_code/pagogotchi_repetidor
```

La tercera línea solo hace falta si usas el repetidor.

5. Copia las animaciones de Gotchi a la microSD, con PagoGotchi en la pantalla de
   inicio. Sin ellas se muestra un dibujo sencillo.

```powershell
py scripts/mascota/exportar.py
uv run --with pyserial scripts/mascota/enviar.py COM7
```

Para probar sin crear cobros, activa el **modo demo** en Ajustes. Con el modo
demo apagado, **cada cobro es real** si el servidor usa Pey real. Consulta el
[README de la aplicación](arduino_code/pagogotchi_app/README.md) y el
[README del gateway](arduino_code/pagogotchi_gateway/README.md).

## Encender el sistema

Con todo ya cargado y configurado (ver Inicio rápido), enciende en este orden:
el servidor primero, porque el gateway lo busca al arrancar.

1. **Servidor** (computadora con internet). Desde `servidor_pagogotchi/`:

   ```powershell
   py servidor.py servir --host 0.0.0.0
   py servidor.py servir --host 0.0.0.0 --pey real --variable PEY-API-KEY-DEVELOPER
   ```

   Usa la primera para probar (Pey simulado, no crea cobros) o la segunda para
   cobros reales: **cada cobro es real**. Comprueba que responde abriendo
   `http://127.0.0.1:8200/salud`: debe decir `"estado": "ok"` y el modo (`simulado`
   o `real`). Python debe estar permitido en el firewall para redes privadas.

   La dirección de la computadora debe ser la que tiene `PAGOGOTCHI_SERVER_URL`
   en `pagogotchi_gateway/server_secrets.h` (mira la tuya con `ipconfig`). Si el
   router la cambió, corrige el archivo y carga el gateway otra vez.

2. **Gateway**. Con su antena puesta, conéctalo a la corriente en un punto con
   Wi-Fi de 2.4 GHz. Su pantalla OLED debe mostrar el Wi-Fi y
   `Servidor: conectado`. Con `Servidor: sin respuesta` revisa que el servidor
   esté encendido y que la dirección sea la correcta; con `token no valido`, el
   token de `server_secrets.h`.

3. **Repetidor** (opcional). Con su antena puesta, conéctalo a la corriente. No
   necesita configuración: su OLED, siempre encendida, muestra `Radio lista`.
   Solo hace falta si el PagoGotchi no alcanza al gateway; colócalo entre los dos.

4. **PagoGotchi**. Con su antena puesta, enciéndelo y espera a que termine la
   animación de inicio.
   - En **Ajustes**, usa *Probar gateway*: si responde, el enlace funciona.
   - Con el **modo demo** (Ajustes, opción `1`) nada es real y no usa la radio. Para cobrar
     de verdad, apágalo: la etiqueta `DEMO` desaparece del encabezado. Un cobro
     solo es real con el modo demo apagado **y** el servidor en `--pey real`.
   - Desde el menú elige *Cobro QR*, escribe el monto y espera el QR.

Para apagar todo, en sentido contrario: PagoGotchi, repetidor, gateway y, al final,
el servidor con `Ctrl+C`. Deja el PagoGotchi con el modo demo encendido si no vas
a cobrar. Abrir el puerto serie de una placa (Monitor Serie de Arduino) la
reinicia: ciérralo antes de probar.

## Siguientes pasos

En orden de prioridad:

1. **Seguir midiendo el alcance LoRa** en otros entornos y comprobar un caso
   donde el repetidor sea necesario.
2. **Probar fallas:** gateway apagado o sin Wi-Fi.
3. **Atender varios PagoGotchi con un gateway** para repartir su costo. Hoy
   atiende una solicitud a la vez y no se ha probado con varios.
4. Comprobante del pago (clave de rastreo y banco) y un QR fijo guardado en la
   microSD como respaldo cuando el gateway no responda.

## Sitios web

[`sitio_pagogotchi_public`](sitio_pagogotchi_public/README.md) es la página de
presentación para el público, con un modelo 3D del equipo y un video de la
prueba, publicada en <https://oscarismael47.github.io/PagoGotchi/>. Es estática;
para verla en local:

```powershell
py sitio_pagogotchi_public/servir.py 8000
```

[`sitio_pagogotchi_admin`](sitio_pagogotchi_admin/README.md) es una
**simulación** de cómo crecería PagoGotchi: un panel para registrar cuentas
bancarias y enlazarlas con cada equipo, y un mapa navegable de León con cientos
de PagoGotchi, repetidores, gateways y servidores. Se abre en
`http://127.0.0.1:8100`:

```powershell
py sitio_pagogotchi_admin/servidor.py
```

## Servidor propio

[`servidor_pagogotchi`](servidor_pagogotchi/README.md) es el servidor para varios
PagoGotchi: guarda el token de Pey, registra la cuenta de cada equipo, crea los
cobros y avisa los pagos, con un
[protocolo cifrado](servidor_pagogotchi/PROTOCOLO.md). Las placas ya lo usan. Contra Pey
real se probó un cobro QR con su aviso; falta probar el resto de las funciones
a través de este servidor.

## Pruebas del proyecto

El desarrollo avanza por pruebas. El plan y los resultados de cada una están en
[Experiments.md](Experiments.md).

| Prueba | Tema | Código |
|---|---|---|
| 1 y 2 | ESP32-WROOM-32 con TFT, controlada por USB (el simulador web se retiró) | [pagogotchi_first_test](arduino_code/pagogotchi_first_test/README.md) |
| 3 | Comunicación LoRa entre dos Heltec (el alcance se midió después, en la prueba 10) | [pagogotchi_lora_test](arduino_code/pagogotchi_lora_test/README.md) |
| 4 | Heltec con pantalla TFT | [pagogotchi_heltec_tft_test](arduino_code/pagogotchi_heltec_tft_test/README.md) |
| 5 | Heltec con TFT, teclado y microSD | [pagogotchi_heltec_perifericos_test](arduino_code/pagogotchi_heltec_perifericos_test/README.md) |
| 6 y 7 | Aplicación PagoGotchi y QR de cobro real por Wi-Fi | [pagogotchi_app](arduino_code/pagogotchi_app/README.md) |
| 8 | QR de cobro por LoRa a través del gateway | [pagogotchi_gateway](arduino_code/pagogotchi_gateway/README.md) |
| 9 | Confirmación de pagos, cobro por teléfono, enlaces, conciliación y cuentas | [pagogotchi_app](arduino_code/pagogotchi_app/README.md) |
| 10 | Servidor, cuentas y red de nodos (la red grande, simulada) | [servidor_pagogotchi](servidor_pagogotchi/README.md), [pagogotchi_repetidor](arduino_code/pagogotchi_repetidor/README.md), [sitio_pagogotchi_admin](sitio_pagogotchi_admin/README.md) |
| 11 | Audio con el amplificador MAX98357A | [pagogotchi_audio_test](arduino_code/pagogotchi_audio_test/README.md), [pagogotchi_app](arduino_code/pagogotchi_app/README.md#sonidos) |
| 12 | Pantalla táctil y reserva para GPS | [pagogotchi_app](arduino_code/pagogotchi_app/README.md) |

## Scripts

| Script | Uso |
|---|---|
| [create_qr.py](scripts/create_qr.py) | Genera desde la computadora un QR de cobro real con la API de Pey. Requiere Python 3.13 o posterior, `qrcode`, `requests`, Pillow y la variable de entorno `PEY_API_KEY` |
| [pey_cuentas.py](scripts/pey_cuentas.py) | Registra en Pey una cuenta bancaria (CLABE) y consulta su estado. Requiere `requests` y `PEY_API_KEY`. El registro aún no se ha probado |
| [create_wiring_diagram.py](scripts/create_wiring_diagram.py) | Regenera el diagrama de conexiones. Requiere Pillow |
| [create_breadboard_image.py](scripts/create_breadboard_image.py) | Regenera la [vista de la protoboard](hardware/protoboard_ordenada.png). Requiere Pillow |
| [mascota/](scripts/mascota/) | Genera las animaciones, la pantalla de inicio y los sonidos de Gotchi, y copia las animaciones a la microSD |

```text
py scripts/create_qr.py 12.34 --output codi-qr.png
py scripts/create_wiring_diagram.py
py scripts/pey_cuentas.py estado ID_DE_LA_CUENTA
```

## Seguridad

- No subas a Git `arduino_secrets.h`, `.env` ni licencias de las placas.
- El token de Pey solo está en el servidor.
- Los mensajes entre PagoGotchi y el servidor van **cifrados** con una clave por
  equipo. La prueba 3 no cifra.
- Quien obtenga un PagoGotchi puede extraer su clave: desactívalo en el servidor.
- La aplicación acepta teclas por el puerto USB para pruebas, incluso las que
  crean cobros o los marcan pagados. Fuera de pruebas, desactiva
  `SERIAL_TEST_KEYS` en `arduino_code/pagogotchi_app/config.h`.
