# Protocolo PagoGotchi 3

Comunica cada PagoGotchi con el [servidor](README.md) a través de un gateway.
Todo el contenido va **cifrado entre el PagoGotchi y el servidor**: ni el gateway
ni un futuro router tienen la clave.

```text
PagoGotchi ◀── LoRa ──▶ [router, a futuro] ◀── LoRa ──▶ Gateway ◀── HTTPS ──▶ Servidor
```

> **Estado:** implementado en el [servidor](protocolo.py) y en el firmware
> ([`protocol.cpp`](../arduino_code/pagogotchi_app/protocol.cpp)), y probado con las
> dos placas. No es compatible con la versión 2.

Los números de varios bytes van en *little endian*. Los textos van como un byte
de longitud seguido del texto en UTF-8.

## Trama

Máximo 220 bytes: 12 de cabecera, hasta 200 cifrados y 8 de firma.

| Byte | Tamaño | Campo | Contenido |
|---|---|---|---|
| 0 | 1 | magia | `0x54` (`T`) |
| 1 | 1 | versión | `3` |
| 2 | 1 | ttl | Saltos restantes; inicia en 3. **No autenticado** |
| 3 | 1 | sentido | `0` subida (PagoGotchi → servidor), `1` bajada |
| 4 | 4 | equipo | ID del PagoGotchi: origen en subida, destino en bajada |
| 8 | 4 | contador | Nunca se repite con la misma clave |
| 12 | 1 a 200 | contenido | Mensaje cifrado |
| final | 8 | firma | Etiqueta de AES-CCM |

No hay dirección de gateway: las subidas las recoge cualquiera y el servidor
elige por cuál responder.

## Cifrado

| Elemento | Valor |
|---|---|
| Algoritmo | AES-128-CCM con etiqueta de 8 bytes |
| Clave del equipo | 16 bytes al azar, distinta en cada PagoGotchi |
| Clave de subida | Primeros 16 bytes de `HMAC-SHA256(clave, "TK3 subida")` |
| Clave de bajada | Primeros 16 bytes de `HMAC-SHA256(clave, "TK3 bajada")` |
| Nonce (13 bytes) | sentido (1), equipo (4), contador (4), cuatro ceros |
| Datos autenticados | Bytes 0, 1 y 3 a 11 de la cabecera (sin el ttl) |

En el ESP32 se puede usar `mbedtls_ccm` y `mbedtls_md_hmac`.

### Vector de prueba

Clave `000102030405060708090a0b0c0d0e0f`, subida, equipo `0x11223344`, contador
`1`, ttl `3`, mensaje `PING` con referencia `0x01020304`:

```text
540303004433221101000000f221e8412f546e789f06eb7436
```

## Contadores y repeticiones

- **Cada transmisión usa un contador nuevo**, también los reintentos. Lo que
  identifica una solicitud repetida es su referencia.
- El PagoGotchi guarda su contador en la memoria interna por bloques: reserva 256,
  los usa y, al arrancar, sigue desde el último bloque reservado. Si se borra la
  memoria, hay que darle de alta otra vez con una clave nueva.
- El servidor usa como contador de bajada el mayor entre el anterior más uno y la
  hora en segundos.
- Ambos lados aceptan cada contador una sola vez, con una ventana de 64 para
  tramas desordenadas.

## Mensajes

El contenido descifrado empieza con `tipo (1)` y `referencia (4)`.

| Tipo | Nombre | Sentido | Referencia | Datos |
|---|---|---|---|---|
| 1 | `PING` | subida | al azar | — |
| 2 | `PONG` | bajada | la del ping | hora (4), estado (1): bit 0 cuenta activa, bit 1 Pey simulado |
| 3 | `REQUEST` | subida | solicitud | operación y parámetros |
| 4 | `WORKING` | bajada | solicitud | — |
| 5 | `PART` | bajada | solicitud | parte (1), total (1), hasta 192 bytes |
| 6 | `GET_PART` | subida | solicitud | parte (1) |
| 7 | `FAIL` | bajada | solicitud | causa (1), estado HTTP (2) |
| 8 | `NOTICE` | bajada | número de aviso | ver [Avisos](#avisos) |
| 9 | `NOTICE_ACK` | subida | número de aviso | — |

El resultado completo (máximo 1604 bytes) es `hora (4)` seguida de un texto.

### Solicitudes

Todas las operaciones salvo la 8:

`operación (1)`, `centavos (4)`, `vigencia en segundos (4)`, `referencia
numérica (4)`, textos `teléfono` (10), `concepto` (40) e `id del cobro` (47).

Con el bit 7 del byte de operación encendido, la solicitud es **de prueba**: el
servidor contesta datos ficticios sin llamar a Pey ni registrar nada, y tras la
de estado de cuenta envía un aviso `TESTAVISO`.

Operación 8: `operación (1)`, `es empresa (1)`, textos `CLABE` (18), `titular`
(60) y `RFC` (13, puede ir vacío).

| Op | Nombre | Texto del resultado |
|---|---|---|
| 1 | Crear QR (centavos 0 = monto libre) | `id` y `qrString` |
| 2 | Cobro por teléfono | `transactionId` y `codiId` |
| 3 | Enlace de pago | `id` y `url` |
| 4, 5, 6 | Consultar QR, teléfono o enlace | `estado`, y una línea `tx,centavos,fecha` por pago |
| 7 | Conciliar | `cobrosHoy,centavosHoy`, y hasta 16 líneas `tipo,id,tx,centavos,fecha` (`Q`, `P`, `L`) |
| 8 | Registrar cuenta | `estado`, `últimos 4 dígitos`, línea vacía |
| 9 | Estado de la cuenta | `estado`, `últimos 4 dígitos`, `motivo` |

Estados de cuenta: `NONE`, `PENDING`, `PROCESSING`, `ACTIVE`, `ERROR` y
`PRINCIPAL` (cobra en la cuenta del titular del token).

Las operaciones 1 a 7 conservan el formato de la versión 2, así que la
aplicación puede seguir interpretando igual las respuestas.

### Causas de `FAIL`

| Causa | Significado | ¿Se recuerda? |
|---|---|---|
| 4 `BUSY` | Muy seguido; reintentar con la misma referencia | No |
| 5 `CONNECTION` | El servidor no pudo consultar a Pey | Sí |
| 6 `HTTP` | Pey rechazó; se incluye el estado | Sí |
| 7 `BAD_RESPONSE` | Respuesta inesperada de Pey | Sí |
| 8 `TOO_LARGE` | El resultado no cabe | Sí |
| 9 `BAD_REQUEST` | Datos no válidos o cobro de otro equipo | No |
| 10 `NO_ACCOUNT` | Sin cuenta activa para esa operación | No |
| 11 `UNKNOWN_RESULT` | No se sabe si se creó: **conciliar antes de repetir** | Sí |
| 12 `ACCOUNT_LOCKED` | Ya hay una cuenta; la cambia el administrador | No |

Si una causa se recuerda, repetir la misma referencia devuelve lo mismo; para
intentarlo otra vez hace falta una referencia nueva.

## Avisos

El servidor avisa sin que el equipo pregunte.

| Clase | Datos |
|---|---|
| 1 pago | `1`, textos `id del cobro` y `id del pago`, centavos (4), fecha (4) |
| 2 cuenta | `2`, texto `estado` |

- El PagoGotchi responde `NOTICE_ACK` **cada vez** que recibe un aviso.
- Un pago puede avisarse más de una vez o llegar también en una consulta: se
  identifica por el `id del pago` y se registra una sola vez.
- Sin confirmación, el servidor repite a los 8, 20 y 60 s y después cada 5 min,
  durante 24 h. También entrega los pendientes al recibir un `PING`.

## Secuencias

```text
Cobro                                     Aviso de pago
PagoGotchi            Servidor              PagoGotchi            Servidor
   │── REQUEST r ──────▶│                    │                    │── consulta a Pey
   │◀───── WORKING r ───│── llama a Pey      │◀────── NOTICE n ───│
   │◀──── PART r 0/3 ───│                    │── NOTICE_ACK n ───▶│
   │── GET_PART r 1 ───▶│
   │◀──── PART r 1/3 ───│
```

## Tiempos

| Regla | Sin router |
|---|---|
| Espera de respuesta | 3.5 s; hasta 4 intentos |
| Tras `WORKING` | Repetir `REQUEST` cada 8 s; límite de 45 s |
| `PING` en reposo | Cada 30 a 60 s, con variación al azar |
| Una trama del servidor | El gateway la descarta pasados 10 s |

Los 3.5 s incluyen el viaje al servidor. Con el servidor en la red local una
consulta tomó cerca de 1 s; **falta comprobarlo contra un servidor en internet**. Una
trama llena tarda cerca de 1.1 s en el aire con SF9 y 125 kHz, y 0.27 s con
500 kHz.

## Router (a futuro)

La trama ya lo permite sin cambiar de versión:

1. Reenviar solo tramas con magia y versión correctas y `ttl > 0`, restando 1.
2. Descartar las repetidas comparando `sentido`, `equipo` y `contador` durante
   unos segundos.
3. Esperar un tiempo al azar y escuchar antes de transmitir.
4. Alargar las esperas del PagoGotchi según los saltos.

El router no autentica las tramas, así que alguien podría hacerle reenviar basura.
Antes de desplegarlo hay que limitar cuántas reenvía por equipo y minuto, o
agregar una firma de red.

## Qué queda expuesto

Quien escuche la radio ve el ID del equipo, el sentido, el contador, el tamaño y
el momento de cada trama, pero no montos, teléfonos, cuentas ni QR. Quien
obtenga un PagoGotchi puede extraer **su** clave de la memoria: se desactiva ese
equipo en el servidor sin afectar a los demás.

## Pendiente en el firmware

- Registrar la cuenta desde el equipo. La CLABE se puede escribir con el teclado
  numérico, pero falta decidir cómo capturar el nombre del titular.
- Fijar la radio después de medir el alcance (hoy 915 MHz, SF9, 125 kHz).
- El equipo guarda el mayor contador de bajada cada 600 unidades: tras
  reiniciarse podría aceptar otra vez un aviso muy reciente, que no duplica el
  pago porque se identifica por su `id`.
