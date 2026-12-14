# PagoGotchi: tu mascota de cobros

Aplicacion para la Heltec ESP32 LoRa 32 V4 con TFT ILI9488 tactil (o teclado
matricial) y microSD. Gotchi, la mascota, acompana cada pantalla: come monedas al cobrar, sube
de nivel, se duerme y pide cobros cuando tiene hambre. No usa Wi-Fi: pide el QR
por LoRa a traves de una segunda Heltec, el
[gateway](../pagogotchi_gateway/README.md), que lo comunica con el
[servidor](../../servidor_pagogotchi/README.md).

El objetivo es que un vendedor sin internet cobre el monto exacto y sepa en el
momento que le pagaron. **Quien paga si necesita internet** en su telefono.

## Que necesita conexion

| Sin gateway o servidor | Con ambos disponibles |
|---|---|
| Ver historial y reportes | Crear QR, enlaces y cobros por telefono |
| Marcar cobros a mano | Recibir el aviso de pago |
| Usar el modo demo | Conciliar |

Cuando el servidor usa Pey simulado aparece la etiqueta `SIMUL`: **esos cobros
no son reales**, pero se guardan en el historial real si el modo demo esta
apagado. En pruebas en zona urbana, con un repetidor, se lograron hasta 689 m en linea
recta entre el gateway y PagoGotchi ([resultados](../../Experiments.md)); no es
un alcance garantizado.

## Preparacion

1. Cablea segun [el diagrama](../../hardware/diagrama_conexiones.png) y coloca
   la antena LoRa. La TFT usa los GPIO 3 (CS), 15 (DC), 16 (MOSI) y 44 (SCK), con RESET
   al pin RST de la placa (J2-7, se reinicia con el boton) y el pin LED al GPIO 43 (brillo por PWM; el modulo lo maneja con
   su transistor `Q1`): asi quedan libres los GPIO 38 a 42 del conector GNSS de la placa
   (GPS, `HAS_GPS`, aun sin firmware). El tactil comparte SCK, MOSI y MISO y
   solo agrega `T_CS` en el GPIO 4; deja `T_IRQ` sin conectar. Ya no hay teclado
   (`HAS_KEYPAD` debe ser `false`: sus pines son de la TFT). El amplificador
   MAX98357A se conecta como indica
   [`pagogotchi_audio_test`](../pagogotchi_audio_test/README.md), que sirve para
   revisar el cableado.
2. Da de alta el equipo en el
   [servidor](../../servidor_pagogotchi/README.md#usarlo) y copia las dos lineas que
   imprime en `server_secrets.h` (hay un `.example`). El archivo esta excluido de
   Git y su clave es unica para este equipo.
3. Instala la libreria Heltec ESP32 y `TFT_eSPI`, y activa la
   [licencia de Heltec](../pagogotchi_lora_test/README.md#licencia-heltec) de la
   placa. Inserta una microSD en FAT32.
4. Inicia el servidor y prepara el [gateway](../pagogotchi_gateway/README.md).
5. Compila y carga (cambia `COM7`):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM7 arduino_code/pagogotchi_app
```

`USB CDC On Boot` (el GPIO 44 ya no es del puerto serie UART) y `PSRAM` (para la pantalla) son
obligatorios. Usa la particion por defecto: en `Huge APP` no existe el lugar
donde la libreria de Heltec guarda la licencia.

## Bateria

El encabezado muestra una pila con el porcentaje estimado por el voltaje, en
pasos de 5; en rojo desde 15 %, y Gotchi avisa una vez. Es aproximado: baja un
poco con el consumo y la curva no se ha calibrado con esta bateria. Con una
computadora en el USB dice `USB`, porque el voltaje es el de carga. Un cargador
de pared no se detecta, asi que ahi el porcentaje sale alto, y con el
interruptor hacia el TP4056 no hay bateria que medir. `?` por serie informa
`bat=` y `usb=`.

## Tactil

La pantalla va girada (`SCREEN_ROTATION` 3). Una calibracion tactil hecha con la
orientacion anterior se invierte sola.

Se toca todo: una tarjeta del inicio abre ese menu (Ajustes es el engrane arriba
a la derecha), una fila del historial o de ajustes la abre y tocar a Gotchi lo
acaricia. Bajo el avatar aparecen los botones de cada pantalla (Inicio, Volver,
Cancelar, Generar QR...); en el inicio ahi se ven Energia y Nivel. En las
pantallas de monto y telefono el teclado de digitos es grande y ocupa el
contenido, y Gotchi sigue visible con sus botones. Cada toque deja un destello suave en el punto pulsado. Ajustes tiene
los botones Mas (cinco filas por vez; desde el final vuelve al principio) e
Inicio; no hay arrastre ni barra. El tactil se lee con una rutina propia y rapida (`readPoint` en
`touch.cpp`), porque `getTouch` de la libreria tarda unos 30 ms y descarta
toques dudosos. La primera vez pide tocar cuatro cruces; si en 10 s no hay toques lo omite
y no vuelve a preguntar. Se repite en Ajustes 8 (**Calibrar tactil**) o con `C`
por serie. `X<x>,<y>` por serie simula un toque y `?` informa `tactil=` y `z=`.
Sin tactil ni teclado, `HAS_TOUCH` en `false` quita el teclado en pantalla.

## Teclado

(Solo con `HAS_KEYPAD`.) `#` confirma, `*` borra o regresa y mantener `*` vuelve al inicio (excepto con
un cobro en curso). Las pantallas ya no muestran teclas: los botones tactiles ejecutan la misma accion.

| Menu | Que hace |
|---|---|
| 1 Cobro QR | Monto en centavos y `#`. Con `$0.00`, `#` dos veces crea un QR de **monto libre** (lo escribe quien paga) |
| 2 Por telefono | Numero de 10 digitos (sin +52) y monto; envia la **solicitud de cobro CoDi** a ese celular |
| 3 Enlace de pago | Crea un enlace de Pey (incluye tarjeta si tu cuenta lo permite) y lo muestra como QR |
| 4 Historial | `1`-`5` abre un cobro; `#` consulta a Pey, `1` lo marca pagado y `0` cancelado |
| 5 Reportes | Hoy y [meta semanal](#meta-semanal), ultimos 7 dias y totales (`#` cambia de vista) |
| 6 Conciliar | Actualiza los cobros con los ultimos pagos de Pey |
| 7 Ajustes | Modo demo, probar gateway, microSD, informacion, borrar datos demo, vigencia (10, 30 o 60 min), volumen, brillo (1 a 5) y calibrar el tactil |
| 0 (inicio) | Acariciar a Gotchi |

## Estado de un cobro

Todo cobro se guarda como **pendiente** en cuanto Pey lo crea. El servidor
**avisa** cuando se paga, aunque ya no este en pantalla; como respaldo, mientras
lo esta, PagoGotchi pregunta cada 20 s:

- **Pagado:** Pey lo confirma y Gotchi celebra, sin pulsar nada.
- **Vencido:** al terminar la vigencia se consulta una ultima vez. Si no hay
  respuesta en 60 s, queda pendiente.
- **Pendiente:** al salir con `0` (QR) o `*` (telefono). Un enlace deja de
  consultarse a los 10 minutos, porque no vence en Pey.
- **Cancelado:** solo cambia el registro. **Pey no permite anular** un cobro: un
  QR sigue pagable hasta vencer, y un enlace no vence.
- **Pagado a mano:** `#` dos veces en el QR, tras revisar el banco. No esta
  disponible para montos libres.

Un QR puede pagarse mas de una vez antes de vencer; cada pago adicional se
registra aparte al consultarlo o al conciliar.

## Conciliar

Revisa la primera pagina de movimientos de tu llave de Pey (hasta 80) y recibe
los 16 pagos mas recientes:

1. Marca como pagados los cobros pendientes, vencidos o cancelados que aparezcan.
2. Vincula cobros marcados a mano que coincidan en monto y fecha (24 h).
3. Agrega los pagos de los ultimos 7 dias que no estaban registrados, incluidos
   los hechos con la misma llave desde otros sistemas.
4. Muestra cuantos cobros hubo hoy segun Pey y su total.

Los cobros creados antes de esta version no tienen identificador de Pey; solo se
vinculan por monto y fecha.

Un aviso que llega en modo demo se deja sin confirmar para que el servidor lo
repita despues.

## Modo demo

En Ajustes, opcion `1`. Simula todo sin usar la radio (el pago se
refleja a los 10 s, aproximadamente) y usa archivos separados. La etiqueta `DEMO` aparece en el encabezado.

## Gotchi

| Elemento | Regla |
|---|---|
| Energia | Sube 35 puntos con cada cobro pagado y baja 1 cada 20 s. Con menos de 25 tiene hambre. Se reinicia en 60 al encender |
| Nivel | Cuenta los cobros pagados, sin importar el monto. Cada nivel pide uno mas que el anterior, hasta el nivel 10 |
| Nivel | Gotchi sigue siendo el mismo pato; al subir de nivel se anuncia con su numero |
| Sueno | Tras 60 s sin teclas, salvo con un cobro en curso |

### Niveles

Gotchi es un pato blanco, el mismo en todos los niveles: no cambia de forma,
solo sube de nivel.

| Nivel | Cobros pagados |
|---|---|
| 1 | 0 |
| 2 | 1 |
| 3 | 3 |
| 4 | 6 |
| 5 | 10 |
| 6 | 15 |
| 7 | 21 |
| 8 | 28 |
| 9 | 36 |
| 10 | 45 |

El nivel se calcula con los cobros pagados de la microSD, incluidos los marcados
a mano; el modo demo lleva el suyo.

| Momento | Animacion |
|---|---|
| Al encender | La pantalla se enciende poco a poco; el pato se agacha, brinca dos veces diciendo "Cuac" y "CUAC" (con el sonido); apenas aterriza (a 1 s) empieza a caer el nombre, letra por letra, mientras parpadea y da un ultimo brinco feliz con destellos. Una barra marca los pasos (unos 3.5 s). Es igual en todos los niveles y se dibuja desde el firmware, no desde la microSD, asi que se ve aunque la tarjeta tarde en montarse |
| En reposo | Se balancea y parpadea |
| Con hambre, en el inicio | Piensa en monedas y le ruge la panza |
| Escribir un monto | Con una calculadora |
| Pantallas de telefono | Con un telefono que suena |
| Historial y detalle | Hojea una libreta |
| Reportes | Con una grafica |
| Ajustes | Con engranes |
| QR o enlace en pantalla | Una flecha senala el codigo |
| Creando un cobro o conciliando | Busca con una lupa |
| Cobro vencido o cancelado | La moneda se le escapa rodando |
| Un error | Se marea |
| Cobro pagado | Se come la moneda con varios gags y celebra (unos 6 s) |
| Subir de nivel | Primero el cobro; despues se ilumina, aparece con corona y rayos y el aviso "NIVEL n" (unos 4 s en total) |
| `0` en el inicio | Brinca entre corazones |
| Sin teclas por 60 s | Duerme |

Al encender o cambiar de tarjeta o de modo, el nivel cambia sin animacion.

## Animaciones en la microSD

Estan en `/pagogotchi/mascota/` (23 archivos, menos de 1 MB: 14 animaciones y una subida por nivel, `nivel_02` a `nivel_10`; la de encendido no esta aqui, va dentro del firmware). Se generan y se
copian por USB, con el equipo en el inicio y el Monitor Serie cerrado:

```powershell
py scripts/mascota/exportar.py
uv run --with pyserial scripts/mascota/enviar.py COM7
```

Tambien se puede copiar a mano la carpeta
`scripts/mascota/salida/sd/pagogotchi/` a la tarjeta. Si faltan los archivos o
no hay tarjeta, se dibuja la mascota anterior.

## Meta semanal

La meta es el **numero de cobros pagados** en la semana, de lunes a domingo. La
propone Gotchi; no se puede editar. Se calcula con las semanas anteriores
registradas en la microSD (hasta 104):

| Semana anterior | Siguiente meta |
|---|---|
| Primera vez | 3 cobros |
| Cumplida | Un poco mas que lo logrado (al menos 1 o un 20 % mas), sin pasar del doble |
| Entre la mitad y la meta | Igual |
| Menos de la mitad | Baja 1 o un 20 %, nunca menos de 3 |
| Sin cobros | Igual |

Por ejemplo, con 5 cobros cada semana la meta pasa de 3 a 6; con 30, sube a 6,
12, 24 y 31. Gotchi la anuncia al encender y cada lunes, y celebra al cumplirla.
Necesita la hora del servidor; sin ella cuenta los cobros desde que se encendio.
El modo demo calcula su propia meta con sus datos.

## Sonidos

La voz de Gotchi se genera por codigo, sin archivos: cuacs grabados (de `Pato blanco animaciones/cuack*.mp3`, convertidos con `scripts/mascota/exportar_sonidos.py`) que se tocan a distinta velocidad, y campanitas de moneda. En Ajustes, la opcion `7`
sube el volumen de 1 a 5, pasa a silencio y vuelve a empezar; inicia en 1.

| Momento | Sonido (nombre en `A`) |
|---|---|
| Encender | `saludo` |
| Pulsar una tecla / despertar a Gotchi / dormirse | `tecla`, `despierta`, `duerme` |
| Gotchi empieza a tener hambre | `hambre` |
| Acariciar a Gotchi (`0` en el inicio) | `caricia` |
| Pedir una segunda confirmacion | `pregunta` |
| Proponer la meta, revisar la microSD, cambiar el volumen o conciliar sin novedades | `guardado` |
| QR o enlace en pantalla / solicitud al telefono enviada | `qr listo`, `solicitud enviada` |
| Consultar un cobro que aun no se paga | `sin pago` |
| Cobro pagado, subir de nivel o cumplir la meta semanal | `pagado`, `subio de nivel`, `meta cumplida` |
| Dejar pendiente, cancelar o vencer un cobro | `pendiente`, `cancelado`, `vencido` |
| Un error | `error` |

Un sonido solo interrumpe a otro si importa igual o mas: pulsar teclas no corta
el aviso de pago. Las consultas automaticas mientras se espera un pago no
suenan.

## Datos en la microSD

| Archivo en `/pagogotchi/` | Contenido |
|---|---|
| `cobros.csv` | `id,fecha,tipo,centavos,estado,telefono,idPey,idPago,vence`. Cada cambio agrega otra linea con el mismo id |
| `demo.csv` | Lo mismo para el modo demo |

Si la tarjeta solo tiene la carpeta anterior, `/tamakodi/`, la aplicacion la
renombra a `/pagogotchi/` para conservar el historial.

Tipos: `QR`, `TEL`, `ENLACE`. Estados: `PAGADO`, `PENDIENTE`, `VENCIDO`,
`CANCELADO`. La hora la entrega el servidor (centro de Mexico). La fecha de un
cobro confirmado es la del pago. Sin hora se guarda `0` y "hoy" significa los
cobros desde que se encendio. Se cargan en memoria hasta 1500 cobros. Si la
tarjeta falla, la pantalla lo avisa; los cambios quedan en memoria y se intentan escribir al recuperarla, pero se pierden si se apaga
antes.

La vigencia, el volumen, el brillo y el modo demo se guardan en la memoria interna. La
meta no se guarda: se calcula con los cobros.

## Pruebas por el puerto serie

A 115200 baudios:

| Letra | Accion |
|---|---|
| `T` | Prueba 9 pasos por LoRa, gateway y servidor con respuestas ficticias, incluido un aviso: no llama a Pey ni escribe en la microSD |
| `V` | Dibuja vistas de ejemplo en memoria y las envia como capturas, sin ejecutar acciones |
| `S` | Captura de la pantalla actual |
| `A` | Toca el siguiente sonido, sin ejecutar acciones |
| `D` | Registro de los ultimos 12 arranques: motivo, etapa alcanzada, duracion y voltaje de la bateria (inicial y minimo) |
| `E` | Desde el inicio, muestra la subida al siguiente nivel sin escribir en la microSD; despues vuelve el nivel real |
| `P` | Desde el inicio, muestra la animacion de cobro sin cobrar ni escribir |
| `W<ms>,<salto>` | Desde el inicio, dibuja en memoria la animacion de encendido a los `ms` indicados (0 a 4000) y la envia como captura, sin tocar la pantalla. `salto` es cada cuantos cuadros se dibujan (0 = todos); sirve para comparar con `exportar_inicio.py` |
| `F` | Recibe un archivo de la mascota (lo usa `enviar.py`) |
| `?` | Estado, cuadros por segundo y audio |
| `0`-`9`, `*`, `#`, `H` | Teclas internas (`H` es Inicio) |

Cualquier programa con acceso al puerto USB puede pulsar esas teclas, crear
cobros o marcarlos pagados; desactiva `SERIAL_TEST_KEYS` en `config.h` fuera de
las pruebas.

## Estructura

| Archivo | Responsabilidad |
|---|---|
| `pagogotchi_app.ino` | Flujo de pantallas, teclas y reglas de la mascota |
| `ui.cpp` | Dibujo de las pantallas en un lienzo en PSRAM |
| `pet.cpp` | Reacciones de Gotchi y la mascota dibujada de respaldo |
| `clips.cpp` | Animaciones de Gotchi leidas de la microSD |
| `splash.cpp` | Animacion de encendido: coloca los sprites a 30 cuadros por segundo segun el reloj, dibuja solo lo que cambia, y escribe en el registro `INICIO:` cuantos cuadros dibujo; el nombre sale de `scripts/mascota/titulo.py` |
| `splash_art.h` | Sprites y guion del pato al encender (generado por `scripts/mascota/exportar_inicio.py`; no se edita a mano) |
| `transfer.cpp` | Recepcion de esas animaciones por USB |
| `blit.cpp` | Envio rapido a la TFT |
| `charges.cpp` | Cobros, consultas, conciliacion y modo demo |
| `payments.cpp` | Solicitudes, reintentos, avisos, hora y matriz QR |
| `protocol.cpp` | Cifrado y mensajes del protocolo 3 |
| `lora_link.cpp` | Radio (identico en el gateway) |
| `storage.cpp` | microSD y ajustes |
| `diag.cpp` | Registro de arranques y voltaje de la bateria |
| `battery.cpp` | Nivel de la bateria |
| `keypad.cpp` | Teclado |
| `touch.cpp` | Tactil XPT2046: lectura, toque sostenido y calibracion |
| `audio.cpp` | Sonidos por I2S |
