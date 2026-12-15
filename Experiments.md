## Experiments

> El proyecto se llamaba TamaCoDi y su mascota, Codi. El 29/11/2026 pasaron a
> llamarse **TamaKoDi** y **Tama**. El 30/11/2026 las carpetas `tamacodi_*`,
> también las de la microSD, pasaron a `tamakodi_*`. Ese mismo día el proyecto
> pasó a llamarse **PagoGotchi** y sus carpetas, a `pagogotchi_*`;
> la mascota pasó a ser **Gotchi**.

## Estado actual del desarrollo

En desarrollo. La aplicación corre en una Heltec ESP32 LoRa 32 V4 con pantalla
táctil y pide los cobros por LoRa a través de un gateway y un servidor propio,
con un repetidor opcional. Se verificó un cobro real por QR de punta a punta y se
hicieron pruebas de distancia (hasta 689 m, ver la décima prueba). Falta probar
un caso donde el repetidor sea necesario, varios equipos a la vez y el registro
de una cuenta bancaria.

## Plan de pruebas

### Primera prueba. Integración de ESP32 con pantalla TFT
Objetivo: Conectar la placa ESP32-WROOM-32 con la pantalla TFT LCD 3.5 Pulgadas ILI9488 480x320 SPI Serial 4 Hilos

Actividades:
1. Conectar la ESP32-WROOM-32 a la pantalla ILI9488 SPI de 3.5 pulgadas.
2. Mostrar una pantalla estilo app con seis accesos funcionales ilustrados a la izquierda y avatar animado a la derecha.
Resultado esperado:

Confirmar que la pantalla muestra la interfaz PagoGotchi en orientacion horizontal. La interaccion se agregara despues de elegir un metodo de entrada.

Nota de arquitectura: La ESP32-WROOM-32 se utilizará inicialmente para desarrollar la interfaz. Posteriormente, se migrará el desarrollo a la Heltec ESP32 LoRa 32 V4, integrando la comunicación LoRa y las funcionalidades restantes.

El desarrollo se dividirá en etapas para validar cada componente antes de integrar el sistema completo.

El cableado y el sketch de esta primera prueba estan en
[`arduino_code/pagogotchi_first_test`](./arduino_code/pagogotchi_first_test/README.md).

### Segunda prueba. Simulación e interacción de PagoGotchi desde computadora

**Objetivo:** Crear un simulador web local para probar las funciones de PagoGotchi, controlar las vistas de la ESP32 mediante USB serial y generar códigos QR CoDi reales desde la placa.

**Actividades:**
1. Implementar el sitio en `web_site` con las seis funciones del menú PagoGotchi.
2. Conectar la ESP32-WROOM-32 a una red Wi‑Fi de 2.4 GHz y guardar sus credenciales en un archivo local ignorado por Git.
3. Conectar desde Chrome o Edge usando Web Serial a 115200 baudios.
4. Ingresar el monto desde el teclado web; el ESP32 refleja el monto y el estado del flujo.
5. Solicitar el QR a Pey desde la placa, mostrarlo en la TFT y transmitir la matriz para actualizar el espejo del sitio.

**Resultado esperado:**

Poder navegar el simulador web, confirmar que cada comando cambia la vista de la TFT y que el sitio refleja el estado informado por la placa. El token API no se envía al navegador; la integración directa requiere configurarlo localmente en el firmware y es extraíble de la flash.

**Nota de arquitectura:** El navegador se conecta directamente al puerto serial desde un loopback local. La ESP32 solicita el QR por HTTPS a través de Wi‑Fi. El simulador `web_site` se retiró después del repositorio; su código y el protocolo quedan en el historial de Git.

### Tercera prueba. Comunicación entre dos Heltec ESP32 LoRa 32 V4

**Objetivo:** Implementar y validar un enlace de comunicación inalámbrica LoRa entre dos placas Heltec ESP32 LoRa 32 V4, permitiendo el intercambio bidireccional de información sin necesidad de una conexión directa a internet. Esta prueba busca establecer las bases para la comunicación entre el dispositivo PagoGotchi y un servidor o gateway central encargado de procesar las solicitudes de generación de códigos QR CoDi.

**Actividades:**
1. Configurar ambas placas Heltec ESP32 LoRa 32 V4 para utilizar el módulo de comunicación LoRa SX1262, estableciendo los mismos parámetros de comunicación: frecuencia, ancho de banda, factor de expansión (Spreading Factor), tasa de codificación (Coding Rate) y potencia de transmisión.
2. Configurar una placa como transmisor y la segunda como receptor para realizar las primeras pruebas de comunicación inalámbrica.
3. Implementar un protocolo básico de intercambio de mensajes que permita identificar el dispositivo emisor, el dispositivo receptor y el contenido de cada mensaje.
4. Desarrollar una prueba de comunicación bidireccional para permitir que ambas placas puedan enviar y recibir información, simulando la interacción entre PagoGotchi y un gateway.
5. Implementar el envío de diferentes tipos de datos, incluyendo mensajes de texto, valores numéricos y solicitudes estructuradas en formato JSON.
6. Evaluar la capacidad de transmisión de mensajes de diferentes tamaños, registrando el tiempo de envío, recepción y respuesta, así como la integridad de los datos transmitidos.
7. Realizar pruebas de alcance y estabilidad de la comunicación en diferentes condiciones y distancias, identificando posibles pérdidas de paquetes o interrupciones en el enlace.
8. Implementar mecanismos básicos de confirmación de recepción (ACK) y reintentos de transmisión para verificar que los mensajes lleguen correctamente a su destino.

**Resultado esperado:**

Establecer una comunicación inalámbrica bidireccional y estable entre dos placas Heltec ESP32 LoRa 32 V4, permitiendo enviar y recibir mensajes estructurados sin depender de una conexión Wi-Fi o acceso directo a internet.

Se espera comprobar la integridad de los datos transmitidos, medir el alcance de comunicación, identificar las limitaciones de tamaño de los mensajes y evaluar los tiempos de respuesta.

Como resultado de esta prueba, se deberá contar con una base de comunicación que permita posteriormente transmitir solicitudes de generación de códigos QR, montos de cobro y respuestas del servidor entre el dispositivo PagoGotchi y un gateway central.

**Nota de arquitectura:**

Para esta prueba se utilizarán dos placas Heltec ESP32 LoRa 32 V4, ambas equipadas con el transceptor LoRa SX1262. Una placa representará el dispositivo PagoGotchi y la otra el gateway central.

La comunicación se realizará directamente mediante LoRa, sin utilizar Wi-Fi, MQTT o internet durante esta etapa. Se buscará establecer un protocolo de comunicación propio que posteriormente pueda ampliarse para incorporar identificadores de dispositivos, tipos de solicitudes, identificadores de transacción, confirmaciones de recepción y respuestas del servidor.

El sketch inicial de intercambio de mensajes y ACK, junto con las instrucciones
de carga y prueba, está en
[`arduino_code/pagogotchi_lora_test`](./arduino_code/pagogotchi_lora_test/README.md).

### Cuarta prueba. Integración de la Heltec ESP32 LoRa 32 V4 con pantalla TFT

**Objetivo:** Conectar una placa Heltec ESP32 LoRa 32 V4 con la pantalla TFT LCD 3.5 Pulgadas ILI9488 480x320 SPI Serial 4 Hilos y validar su funcionamiento, como paso previo a migrar la interfaz de PagoGotchi y unirla con la comunicación LoRa.

**Actividades:**
1. Conectar la pantalla ILI9488 a los GPIO 38 a 42 del header J3, sin ocupar los pines del transceptor LoRa, la pantalla OLED, el amplificador de radio ni el USB.
2. Configurar `TFT_eSPI` mediante `tft_setup.h`, usando un bus SPI distinto al del SX1262.
3. Cargar un sketch de prueba que muestre un marco, barras de color rojo, verde y azul, y un contador de segundos.
4. Verificar que la imagen se vea en orientación horizontal, completa en los cuatro bordes, con los colores correctos y sin píxeles erróneos.
5. Confirmar en el Monitor Serie a 115200 baudios que la resolución configurada es 480 x 320 y que el contador avanza sin reinicios.

**Resultado esperado:**

La pantalla TFT muestra correctamente la imagen de prueba de forma estable, controlada por la Heltec ESP32 LoRa 32 V4, con un cableado que permita usar después la radio LoRa al mismo tiempo.

**Nota de arquitectura:**

Esta prueba no utiliza LoRa, Wi-Fi, panel táctil ni microSD. Los GPIO 38 a 42 corresponden al conector GNSS, por lo que no se debe conectar un módulo GNSS al mismo tiempo. Una vez validada la pantalla, se migrará a la Heltec la interfaz desarrollada con la ESP32-WROOM-32 y se integrará con la comunicación de la tercera prueba.

El cableado, el sketch y las instrucciones de carga están en
[`arduino_code/pagogotchi_heltec_tft_test`](./arduino_code/pagogotchi_heltec_tft_test/README.md).

### Quinta prueba. Integración de la Heltec ESP32 LoRa 32 V4 con pantalla TFT, teclado matricial y microSD

**Objetivo:** Conectar a una placa Heltec ESP32 LoRa 32 V4 la pantalla TFT ILI9488, un lector de memoria microSD y un teclado matricial 4x4, y validar que funcionen juntos con un cableado que deje libres los pines necesarios para la comunicación LoRa.

**Actividades:**
1. Conservar el cableado de la pantalla TFT validado en la cuarta prueba.
2. Conectar el lector microSD a 3.3 V, compartiendo con la pantalla las líneas MOSI (GPIO 41) y SCK (GPIO 42), con MISO en GPIO 6 y CS en GPIO 35.
3. Conectar el teclado matricial usando cuatro filas (GPIO 44, 43, 34 y 3) y tres columnas (GPIO 4, 47 y 48). La columna de las teclas A, B, C y D no se utiliza.
4. Cargar el sketch de periféricos y comprobar que la microSD se detecta, muestra su capacidad y permite escribir y leer un archivo.
5. Presionar las 12 teclas y confirmar que cada una aparece correctamente en la pantalla.
6. Ingresar un monto en centavos, borrarlo con `*` y guardarlo con `#` en el archivo `pagogotchi_cobros.csv` de la microSD.
7. Verificar que la pantalla se mantenga estable mientras se accede a la microSD.

**Resultado esperado:**

La Heltec muestra en la pantalla TFT las teclas y el monto capturados con el teclado matricial, y guarda los montos en la microSD sin errores en la pantalla ni en la tarjeta.

**Nota de arquitectura:**

La pantalla TFT y la microSD comparten un bus SPI y se seleccionan mediante pines CS independientes; el transceptor LoRa utiliza otro bus. Esta prueba no utiliza LoRa, Wi-Fi, audio ni panel táctil. El módulo de audio MAX98357A se dejó pendiente para la undécima prueba, que mueve las columnas del GPIO 47 y 48 al 15 y 16. Después, el CS de la microSD pasó del GPIO 35 al 21 para apagar el LED de la placa.

El cableado, el diagrama de conexiones, el sketch y las instrucciones de carga están en
[`arduino_code/pagogotchi_heltec_perifericos_test`](./arduino_code/pagogotchi_heltec_perifericos_test/README.md).

### Sexta prueba. Aplicación PagoGotchi: mascota virtual para gestionar cobros

**Objetivo:** Integrar en una Heltec ESP32 LoRa 32 V4 la pantalla TFT, el teclado matricial y la microSD en una aplicación de cobros con códigos QR, inspirada en una mascota virtual, que reemplace al simulador web de la segunda prueba.

**Actividades:**
1. Crear la aplicación en `arduino_code/pagogotchi_app`, con los menús Cobro QR, Cobro por teléfono, Historial, Clientes, Reportes y Ajustes controlados con el teclado.
2. Diseñar una mascota propia con animaciones por pantalla y reacciones a los cobros, niveles, energía y descanso.
3. Solicitar el QR a Pey por Wi‑Fi sin detener las animaciones y confirmar manualmente el resultado de cada cobro.
4. Guardar cobros y clientes en la microSD y mostrar totales del día, meta diaria y los últimos siete días.
5. Validar los flujos en modo demo, sin llamar a la API de Pey.
6. Probar el teclado físico, la lectura del QR desde un teléfono y un cobro real de monto pequeño.

**Resultado esperado:**

Registrar y consultar cobros desde el dispositivo, sin computadora, con una interfaz fluida y una mascota que refleje la actividad de ventas.

**Nota de arquitectura:**

Esta prueba usa Wi‑Fi para obtener el QR; la integración con LoRa queda pendiente. La aplicación no verifica pagos: el usuario los confirma después de revisar su banco. El cobro por teléfono solo registra una solicitud pendiente. El token de Pey se compila en el firmware y es extraíble de la flash.

Las instrucciones de carga y uso están en
[`arduino_code/pagogotchi_app`](./arduino_code/pagogotchi_app/README.md).

### Séptima prueba. Generación y visualización del QR de cobro real con la API de Pey

**Objetivo:** Comprobar que la aplicación PagoGotchi solicita un cobro real a la API de Pey desde la Heltec ESP32 LoRa 32 V4 y muestra en la pantalla TFT un código QR que pueda leerse correctamente con un teléfono.

**Actividades:**
1. Ampliar el código QR para que ocupe toda la altura de la pantalla, dejando el monto, la mascota y las teclas disponibles a la derecha.
2. Mostrar en la pantalla el código de error cuando Pey rechace la solicitud y registrar en el Monitor Serie el estado HTTP, la causa de los errores, el largo del `qrString` y el tamaño del QR, sin imprimir el token.
3. Ajustar la animación de la mascota para que los brazos salgan por debajo de las mejillas.
4. Desactivar el modo demo en Ajustes, verificar la conexión Wi‑Fi y generar un cobro de monto pequeño, por ejemplo $1.00.
5. Escanear el código QR con una aplicación bancaria compatible y comprobar que el monto y el concepto sean correctos.
6. Probar las opciones de dejar el cobro pendiente y cancelarlo, y revisar que queden registrados en la microSD.

**Resultado esperado:**

La pantalla TFT muestra el QR de cobro generado por Pey, la aplicación bancaria lo reconoce con el monto capturado en el teclado y el resultado del cobro queda guardado en la microSD.

**Resultado obtenido (29/11/2026):**

Se confirmó que la aplicación genera adecuadamente el código QR de cobro real
con la API de Pey. Quedan por registrar la lectura con la aplicación bancaria
(monto y concepto) y las opciones de dejar pendiente y cancelar el cobro.

**Nota de arquitectura:**

La solicitud se envía por HTTPS a través de Wi‑Fi a `POST https://api.pey.mx/codi/qr`, en una tarea independiente para no detener las animaciones. Cada ejecución en modo real crea una solicitud de cobro en Pey. La confirmación del pago sigue siendo manual y la comunicación LoRa queda pendiente.

El código y las instrucciones de uso están en
[`arduino_code/pagogotchi_app`](./arduino_code/pagogotchi_app/README.md).

### Octava prueba. QR de cobro por LoRa a través de un gateway, sin Wi‑Fi en PagoGotchi

**Objetivo:** Generar el QR de cobro sin que PagoGotchi tenga acceso a Wi‑Fi, apoyándose en una segunda Heltec ESP32 LoRa 32 V4 con internet que reciba la solicitud por LoRa, consulte la API de Pey y devuelva el QR.

**Actividades:**
1. Crear el gateway en `arduino_code/pagogotchi_gateway`, con conexión Wi‑Fi, solicitud a Pey y estado en la pantalla OLED.
2. Cambiar la aplicación PagoGotchi para pedir el cobro por LoRa, retirando de ella el Wi‑Fi y el token de Pey.
3. Definir un protocolo con mensajes firmados con una clave compartida, envío del `qrString` en partes, reintentos y sin cobros duplicados al repetir una solicitud.
4. Sincronizar la hora de PagoGotchi desde el gateway y mostrar en pantalla la señal y el avance de la transferencia.
5. Probar el enlace con una respuesta de prueba de 520 caracteres, sin llamar a Pey.
6. Generar un cobro real de monto pequeño, escanear el QR y comprobar monto y concepto.
7. Probar el comportamiento con el gateway apagado o sin Wi‑Fi, y repetir las pruebas a distintas distancias.

**Resultado esperado:**

PagoGotchi muestra un QR de cobro de Pey obtenido únicamente por LoRa, en pocos segundos, y avisa con claridad cuando el gateway no está disponible.

**Resultado obtenido (29/11/2026):**

La prueba del enlace sin llamar a Pey se completó 3 de 3 veces: 520 caracteres en 3 partes, 4.1 s cada vez, sin reintentos, con RSSI de alrededor de -47 dBm y las placas cercanas. El gateway reportó Wi‑Fi, token y hora disponibles. Después se confirmó que el flujo completo por LoRa funcionó con un cobro real. Quedan por probar las fallas del gateway y el alcance.

**Nota de arquitectura:**

Los mensajes van firmados con HMAC-SHA256, pero no cifrados. La radio usa 915 MHz, SF9 y 125 kHz. La confirmación del pago sigue siendo manual.

El protocolo y las instrucciones de carga están en
[`arduino_code/pagogotchi_gateway`](./arduino_code/pagogotchi_gateway/README.md).

### Novena prueba. Funciones de la API de Pey: confirmación de pagos, cobro por teléfono, enlaces, conciliación y cuentas

**Objetivo:** Aprovechar la API de Pey para que PagoGotchi confirme los pagos automáticamente y amplíe las formas de cobro, manteniendo la comunicación por LoRa a través del gateway.

**Actividades:**
1. Confirmación automática: consultar `GET /transaction/codi/qr/{id}` mientras el QR está en pantalla y celebrar el pago.
2. Mejorar el QR con vigencia configurable, concepto, número de referencia y monto libre.
3. Cobro por teléfono real con `POST /codi/pn` y consulta del pago con `GET /transaction/{id}`.
4. Conciliar los cobros con `GET /transaction/api-key`.
5. Crear enlaces de pago con `/payment-link`, mostrarlos como QR y consultar su estado.
6. Registrar y consultar cuentas bancarias (CLABE) desde la computadora con `scripts/pey_cuentas.py`.
7. Probar todo el protocolo por LoRa con respuestas simuladas, sin llamar a Pey.
8. Probar cada función contra Pey con montos pequeños: pago confirmado, vencimiento, cancelación, cobro por teléfono, enlace y conciliación.

**Resultado esperado:**

PagoGotchi crea cobros por QR, teléfono o enlace, avisa por sí solo cuando se pagan y mantiene su historial de acuerdo con Pey.

**Resultado obtenido (29/11/2026):**

La prueba del protocolo con respuestas simuladas completó 7 de 7 pasos: las consultas tardaron menos de 1 s, el QR de 520 caracteres 4.3 s y la conciliación de 16 pagos 8.3 s, con las placas cercanas. Las pantallas nuevas se revisaron con vistas de ejemplo y se validó la comprobación local de la CLABE. Después se confirmó que funcionaron contra Pey real la confirmación automática del pago, el cobro por teléfono, el enlace de pago, la conciliación y el vencimiento (actividad 8). Falta registrar una cuenta bancaria.

**Nota de arquitectura:**

No se usa servidor ni webhooks: el gateway consulta a Pey cuando PagoGotchi lo pide, cada 6 s mientras hay un cobro en pantalla. Pey no ofrece anular un cobro, por lo que cancelar solo cambia el registro local. El protocolo LoRa pasó a la versión 2. Después de la prueba se retiró el menú Clientes.

El uso está en
[`arduino_code/pagogotchi_app`](./arduino_code/pagogotchi_app/README.md) y el protocolo en
[`arduino_code/pagogotchi_gateway`](./arduino_code/pagogotchi_gateway/README.md).


### Décima prueba. Servidor, cuentas bancarias por PagoGotchi y red de nodos Heltec

**Objetivo:** Permitir que cada PagoGotchi registre en Pey la cuenta bancaria donde recibirá sus pagos, con el token de Pey guardado en un servidor propio, y preparar una red de nodos Heltec para que varios equipos usen los gateways cercanos.

**Arquitectura objetivo:** varios PagoGotchi → nodos repetidores → gateways propios → servidor → API de Pey. Pey avisa los pagos al servidor mediante webhooks.

**Actividades:**
1. Crear un servidor que guarde el token de Pey, relacione cada equipo con su cuenta bancaria y haga todas las llamadas a la API. El gateway solo comunica LoRa con el servidor.
2. Registrar desde PagoGotchi la cuenta bancaria (CLABE, titular y tipo) con `POST /bank-account` y mostrar su estado hasta que esté activa.
3. Cobrar por QR y por teléfono indicando la cuenta del equipo, y conciliar solo sus movimientos con `GET /transaction/bank-account/{id}`.
4. Cifrar la comunicación entre cada PagoGotchi y el servidor con una clave por equipo.
5. Recibir los webhooks de pago en el servidor y avisar a PagoGotchi sin consultas periódicas.
6. Medir el alcance real entre dos placas.
7. Agregar direcciones, límite de saltos y un nodo repetidor.
8. Atender varios PagoGotchi y varios gateways sin crear cobros duplicados.

**Resultado esperado:**

Cada PagoGotchi recibe los pagos en su propia cuenta y recibe el aviso de pago a través de la red, sin guardar el token de Pey en ninguna placa.

**Nota de arquitectura:**

Los gateways pertenecen al responsable del proyecto. Con las dos placas Heltec actuales se pueden realizar las actividades 1 a 6; el repetidor y las pruebas con varios equipos necesitan más placas. Con la tercera placa ya hay un repetidor escrito ([`pagogotchi_repetidor`](arduino_code/pagogotchi_repetidor/README.md), actividad 7): sus reglas de reenvío están probadas en la computadora y la subida y la bajada se verificaron en el aire con las tres placas juntas (6/12/2026); falta una prueba donde el repetidor sea necesario. El registro de una cuenta puede tardar hasta 5 días hábiles. El enlace de pago de Pey no permite indicar la cuenta que recibe. Antes de registrar cuentas de terceros hay que confirmar con Pey que sus condiciones lo permiten.

**Continuación: sitio de administración y simulador de la red**

Primer avance de esta prueba, en [`sitio_pagogotchi_admin`](sitio_pagogotchi_admin/README.md).
Todo es simulado: no llama a Pey ni usa las placas.

- Un servidor propio guarda cuentas, equipos y cobros.
- El administrador registra cuentas bancarias, cada una con un ID, y las enlaza
  con un PagoGotchi, que se identifica con su ID de equipo.
- Un mapa navegable de León, Guanajuato (22 × 17 km, calles de OpenStreetMap)
  muestra de 100 a 1500 PagoGotchi, 55 repetidores, 27 gateways y 6 servidores de
  zona. Los equipos aparecen solo mientras cobran y cada tipo de nodo se puede
  ocultar. Cada nodo se puede
  consultar y cada antena se puede apagar.

- Se simulan los tres cobros (QR, por teléfono y enlace de pago) y sus pagos,
  automáticos. El enlace solo cobra a la cuenta principal, porque
  Pey no permite indicar la cuenta que lo recibe.

Resultados del modelo (20 minutos simulados, promedio de tres corridas, con las
tramas del protocolo 3; alcance supuesto de 1.5 km hacia un PagoGotchi y 3 km entre
antenas, un cobro por equipo cada 7 minutos, 8 canales):

| Equipos y radio | Cobros entregados | Tiempo medio de entrega |
|---|---|---|
| 600, 500 kHz | 97 % | 10 s |
| 1000, 500 kHz | 95 % | 12 s |
| 1500, 500 kHz | 91 % | 14 s |
| 600, 125 kHz | 81 % | 20 s |

El límite principal son los gateways, que no escuchan mientras transmiten. Estas
cifras dependen del modelo y falta compararlas con mediciones reales; se repiten con
`sitio_pagogotchi_admin/modelo.js`. Las fuentes sobre alcance están en el
[README del sitio](sitio_pagogotchi_admin/README.md#alcance-de-lora).

**Por revisar:** el firmware usa un solo canal de 125 kHz y la norma mexicana
IFT-008-2015 para 902–928 MHz pide salto de frecuencia o un ancho mínimo de
500 kHz para equipos de espectro disperso.

Pendiente: el registro real en Pey y los webhooks. Conectar las placas con el
servidor y dar una clave a cada equipo se hizo en la continuación siguiente.

**Continuación: servidor y protocolo 3**

En [`servidor_pagogotchi`](servidor_pagogotchi/README.md), sin nodos router:

- Protocolo con una clave por equipo y contenido cifrado entre PagoGotchi y el
  servidor; ya incluye los campos para agregar routers.
- Servidor con alta de equipos y gateways, registro de cuentas, cobros,
  conciliación por equipo, consulta de pagos, avisos con confirmación y
  recepción de webhooks.
- Probado en la computadora con Pey simulado y un equipo virtual, incluso
  perdiendo el 20 % de las tramas.

**Resultado en las placas (30/11/2026):** se cargó el firmware nuevo en PagoGotchi
y en el gateway, con el servidor simulado en una computadora de la misma red. El
cifrado de la placa coincidió con el del servidor y la prueba del enlace
completó 27 de 27 pasos en tres corridas (consultas de cerca de 1 s, QR en 5 s,
conciliación en 11 s, aviso confirmado), con dos reintentos recuperados. El
enlace siguió funcionando tras reiniciar el servidor y ambas placas.

**Cobro real a través del servidor (30/11/2026):** con el servidor usando Pey
real se creó desde PagoGotchi un QR de $0.01 y se pagó. El servidor detectó el pago
unos 3 s después y PagoGotchi confirmó el aviso en el segundo envío.

Ya se probaron también contra Pey real el cobro por teléfono, el enlace de pago y
la conciliación. Pendiente: probar contra Pey real el registro de cuenta,
registrar la cuenta desde el equipo y publicar el servidor con HTTPS.

**Pruebas de distancia con repetidor:** tres recorridos con el enlace PagoGotchi ↔
repetidor ↔ gateway, los tres con resultado correcto. Las distancias son en línea
recta, calculadas a partir de las coordenadas GPS de cada punto.

| Prueba | Gateway a repetidor | Repetidor a PagoGotchi | Gateway a PagoGotchi | Resultado |
|---|---|---|---|---|
| 1 | 80 m | 259 m | 327 m | Correcto |
| 2 | 325 m | 400 m | 689 m | Correcto |
| 3 | 150 m | 215 m | 365 m | Correcto |

Coordenadas (latitud, longitud). El servidor (21.063771, -101.561565) y el
gateway (21.063711, -101.561608) no se movieron; estaban a 8 m entre sí.

| Prueba | Repetidor | PagoGotchi |
|---|---|---|
| 1 | 21.063616, -101.562370 | 21.064742, -101.564559 |
| 2 | 21.064757, -101.564532 | 21.067781, -101.566619 |
| 3 | 21.064777, -101.560718 | 21.066209, -101.559328 |

Falta comprobar en los mismos puntos, con el repetidor apagado, si el enlace
directo falla y el repetidor es necesario.

### Undécima prueba. Audio con el amplificador MAX98357A

**Objetivo:** Dar sonido a PagoGotchi con el amplificador I2S MAX98357A y una bocina, sin perder la pantalla, la microSD, el teclado ni la radio LoRa.

**Actividades:**
1. Soldar los contactos superiores GPIO 15 y 16 y mover a ellos las columnas 2 y 3 del teclado (antes en GPIO 47 y 48).
2. Conectar el amplificador: LRC en GPIO 33, BCLK en GPIO 47, DIN en GPIO 48, Vin en 5V y GND. La bocina va solo a los bornes del módulo. El CS de la microSD va en GPIO 21 para dejar apagado el LED de la placa.
3. Cargar `pagogotchi_audio_test`, comprobar las 12 teclas y escuchar los sonidos.
4. Subir el volumen al máximo y confirmar que la placa no se reinicia.
5. Integrar los sonidos en la aplicación, con ajuste de volumen y silencio.
6. Comprobar que el audio no corte las animaciones ni empeore el enlace LoRa, y definir la alimentación del amplificador con batería.

**Resultado esperado:**

PagoGotchi avisa con sonidos las teclas, el QR listo, el pago confirmado, los errores y los estados de Gotchi.

**Resultado obtenido (30/11/2026):** el sketch de prueba y la aplicación con sonidos se cargaron en la placa; ambos inician el audio y responden por el puerto serie. En la aplicación se recorrieron los 18 sonidos a volumen 1. Con el audio iniciado, la prueba del enlace LoRa sin llamar a Pey completó 7 de 7 pasos, con las placas cercanas y RSSI de alrededor de -48 dBm. Después se cambiaron los tonos de onda cuadrada por una voz más suave para Gotchi, generada por código, y se confirmó que el LED de la placa quedó apagado. Un recorrido en modo demo por todas las funciones se completó y se dio por correcto. Quedan por probar las 12 teclas físicas, el volumen máximo de forma sostenida, el alcance LoRa y la alimentación con batería.

El cableado y las instrucciones están en
[`arduino_code/pagogotchi_audio_test`](./arduino_code/pagogotchi_audio_test/README.md).

### Duodécima prueba. Pantalla táctil y reserva para GPS

**Objetivo:** Reemplazar el teclado por una TFT ILI9488 con panel táctil XPT2046 y reservar los pines del módulo GPS sin perder la microSD, el audio ni la radio LoRa.

**Actividades:**
1. Conectar T_CLK, T_DIN y T_DO a los mismos GPIO 42, 41 y 6 que la TFT y la microSD, y T_CS al GPIO 4 (antes una columna del teclado). T_IRQ queda sin conectar.
2. Calibrar el táctil tocando cuatro cruces y guardar el resultado en la memoria de la placa.
3. Usar el táctil con todas las pantallas: tarjetas, filas, botones bajo el avatar, acariciar a Gotchi y un teclado numérico en pantalla para montos y teléfonos.
4. Comprobar que leer el táctil no interrumpa la lectura de las animaciones en la microSD.
5. Mover la pantalla a los GPIO 3 (CS), 15 (DC), 16 (MOSI) y 44 (SCK), con RESET al pin RST de la placa, para liberar el conector GNSS de la placa (GPIO 38 a 42) y dejarlo reservado para el GPS; actualizar el diagrama de conexiones.

**Resultado esperado:**

Todo el flujo de cobro se maneja con el dedo. El GPS queda documentado en el diagrama para conectarlo después.

**Resultado obtenido (01/12/2026):** el código compila (51 % del programa, 13 % de memoria dinámica) y el diagrama quedó actualizado. Todavía no se probó en la placa: falta recablear la pantalla a los pines nuevos, y después la calibración, la precisión de los toques, el teclado en pantalla y la convivencia con la microSD. El GPS no tiene firmware.

**Avance (05/12/2026):** la pantalla se giró 180 grados. También se probó firmware para el módulo GPS: llegaban frases NMEA válidas a 9600 baudios, pero con 0 a 3 satélites a la vista, sin obtener posición y con el aviso `ANTENNA OPEN`; no se confirmó una prueba a cielo abierto. La funcionalidad GPS se retiró. Falta comprobar el táctil con la pantalla girada.

**Avance (09/12/2026):** el video de un cobro real muestra el equipo manejado con
el táctil (menú y teclado en pantalla). No hay registro de medidas de precisión.
