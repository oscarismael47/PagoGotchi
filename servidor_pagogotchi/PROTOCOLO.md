# Protocolo PagoGotchi 3

Comunica cada PagoGotchi con el [servidor](README.md) a través de un gateway.
Todo el contenido va **cifrado entre el PagoGotchi y el servidor**: ni el gateway
ni un repetidor tienen la clave.

```text
PagoGotchi ◀── LoRa ──▶ [repetidor, opcional] ◀── LoRa ──▶ Gateway ◀── HTTPS ──▶ Servidor
```

> **Estado:** implementado en el [servidor](protocolo.py) y en el firmware
> ([`protocol.cpp`](../arduino_code/pagogotchi_app/protocol.cpp)), y probado con las
> dos placas. No es compatible con la versión 2. El
> [repetidor](../arduino_code/pagogotchi_repetidor/README.md) está escrito, sus
> reglas probadas en la computadora y la subida y la bajada verificadas en el
> aire con tres placas juntas. **Falta una prueba donde el repetidor sea
> necesario** y medir un cobro completo (ver [Repetidor](#repetidor)).

Los números de varios bytes van en *little endian*. Los textos van como un byte
de longitud seguido del texto en UTF-8.

## Trama

Máximo 220 bytes: 12 de cabecera, hasta 200 cifrados y 8 de firma.

| Byte | Tamaño | Campo | Contenido |
|---|---|---|---|
| 0 | 1 | magia | `0x54` (`T`) |
| 1 | 1 | versión | `3` |
| 2 | 1 | ttl | Saltos restantes; inicia en 3 (`MAX_HOPS`). **No autenticado** |
| 3 | 1 | sentido | `0` subida (PagoGotchi → servidor), `1` bajada |
| 4 | 4 | equipo | ID del PagoGotchi: origen en subida, destino en bajada |
| 8 | 4 | contador | Nunca se repite con la misma clave |
| 12 | 1 a 200 | contenido | Mensaje cifrado |
| final | 8 | firma | Etiqueta de AES-CCM |

No hay dirección de gateway ni de repetidor: las subidas las recoge cualquiera y
el servidor elige por cuál responder. Un repetidor solo cambia el `ttl`; lo demás
se queda igual, por eso la firma sigue siendo válida.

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
  tramas desordenadas. Así, la misma trama que llega directo y también por un
  repetidor se procesa una vez.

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

| Regla | Valor (firmware actual, sin repetidor) |
|---|---|
| Espera de respuesta | 3.5 s; hasta 4 intentos |
| Tras `WORKING` | Repetir `REQUEST` cada 8 s; límite de 45 s |
| `PING` en reposo | Cada 30 a 60 s, con variación al azar |
| Una trama del servidor | El gateway la descarta pasados 10 s |

Los 3.5 s incluyen el viaje al servidor. Con el servidor en la red local una
consulta tomó cerca de 1 s; **falta comprobarlo contra un servidor en internet**. Una
trama llena tarda cerca de 1.1 s en el aire con SF9 y 125 kHz, y 0.27 s con
500 kHz.

**Con un repetidor** cada trama se transmite dos veces y espera su turno en el
medio. Son cálculos con el tiempo en el aire, **no mediciones**:

| Trama | Tiempo en el aire | Espera del repetidor |
|---|---|---|
| `PING`, `WORKING` (25 bytes) | 0.21 s | 60 a 180 ms |
| `REQUEST` típica (90 bytes) | 0.51 s | 60 a 360 ms |
| Trama llena (220 bytes) | 1.11 s | 60 a 700 ms |

Una solicitud típica hasta su `WORKING` sumaría hasta unos 2.8 s: 0.5 + 0.2 + 0.5
de subida, cerca de 1 s del servidor y 0.2 + 0.1 + 0.2 de bajada. Queda cerca de
los 3.5 s de espera actual. Si se agota, el equipo repite
la misma referencia y el servidor contesta lo mismo, así que no hay cobros dobles,
pero conviene que el PagoGotchi alargue sus esperas según los saltos. Los saltos
que dio una bajada son `3 - ttl` de la trama recibida.

## Repetidor

Firmware en [`pagogotchi_repetidor`](../arduino_code/pagogotchi_repetidor/README.md),
una placa Heltec V4 sin claves, sin Wi-Fi y sin token. Recoge tramas de
cualquier sentido y las vuelve a transmitir con los mismos parámetros de radio.
Las reglas están en `reenvio.cpp` y se prueban en la computadora.

1. **Forma.** Solo reenvía tramas con magia `0x54`, versión 3, sentido 0 o 1 y un
   tamaño entre 21 y 220 bytes. No revisa la firma: no puede.
2. **Saltos.** Con `ttl = 0` la descarta. Sale con `min(ttl, 3) - 1`, así que un
   `ttl` inflado no da saltos de más. Es lo único que cambia de la trama.
3. **Duplicados.** Recuerda 64 tramas por `(sentido, equipo, contador)` durante
   30 s y no repite ninguna. Una copia con `ttl = 0` no cuenta como oída: no
   bloquea a un original que llegue después con saltos.
4. **Espera.** Antes de transmitir espera `60 ms + hasta 1/3 del tiempo en el aire
   según la señal + al azar hasta 1/4 del tiempo en el aire`. La parte de señal
   crece con el SNR (de -20 a +10 dB): el repetidor más cercano al emisor espera
   más y el más lejano sale primero.
5. **Cancelación.** Si mientras espera oye la misma trama con un `ttl` igual o
   menor al que él pondría, otro repetidor ya la reenvió y la suya se cancela
   (se devuelve lo que se reservó en los límites).
   También se cancela **una bajada en espera cuando el mismo equipo manda una
   subida nueva**: ya la recibió directo del gateway, y reenviarla ocuparía el
   canal justo cuando el equipo habla. Si el equipo la necesitara, no podría
   haber mandado nada nuevo. Una subida repetida (duplicado) no cuenta.
6. **Límites**, para que nadie lo use para llenar el aire con basura:

   | Límite | Valor |
   |---|---|
   | Por equipo | 30 tramas de golpe y después una cada 2 s; tabla de 16 equipos |
   | General | 15 s de tiempo en el aire de golpe y después el 40 % |
   | Cola | 8 tramas esperando; si se llena, descarta sin marcarla como oída |

7. **Un solo canal.** Recibe y transmite en la misma frecuencia. Mientras
   transmite no oye. Antes de transmitir escucha el canal (ver
   [Escuchar antes de transmitir](#escuchar-antes-de-transmitir)).

Cada trama hace como máximo `MAX_HOPS` saltos, y el gateway y el servidor
transmiten ya con `ttl = 3`.

### Escuchar antes de transmitir

Lo hace la radio compartida (`lora_link.cpp`, igual en el PagoGotchi, el gateway
y el repetidor), no el repetidor: antes de cada transmisión mide la energía del
canal (`Radio.Rssi`, sin interrumpir la recepción). Si supera en 12 dB al ruido de
fondo, otro nodo habla: espera de 15 a 85 ms al azar y vuelve a mirar, hasta 2 s.
Pasado ese límite transmite de todos modos.

El ruido de fondo **se mide, no se fija**: es el menor de los últimos ocho máximos
de 400 ms (una trama ocupa pocas ventanas). Un umbral fijo de -100 dBm falló: en
la mesa de pruebas el canal vacío marca **-65 dBm**, y cada trama esperaba 2.5 s
antes de salir. En campo abierto se espera cerca de -115 dBm.

### Cómo se ve en el gateway y el servidor

- Si el gateway oye la misma subida directa y por el repetidor, la sube dos veces;
  el servidor ignora la segunda por su contador.
- Con la bajada pasa igual al revés: el PagoGotchi acepta cada contador una vez.
- El repetidor no responde ni genera tramas propias.

### Verificado en el aire

6/12/2026, tres Heltec V4 juntas sobre la mesa (el PagoGotchi alcanza al gateway
directo):

- **Subida** (gateway sin servidor): en 130 s el PagoGotchi mandó 10 `PING` y el
  repetidor reenvió las 10 con `ttl=3` → `ttl=2`. El gateway registró 20 subidas,
  una directa y otra por el repetidor, con RSSI distinto (cerca de -45 y -38 dBm).
- **Bajada** (servidor en la computadora, Pey simulado): el gateway transmitió
  cada `PONG` (30 bytes) y el repetidor lo recibió con `ttl=3` y lo reenvió con
  `ttl=2`. Para verlo hubo que dejar al repetidor en modo de prueba `u`, que no
  reenvía subidas (ver abajo). Con las respuestas, el PagoGotchi pasó de repetir
  el `PING` cada 13 s a mandarlo cada 30 a 60 s.
- **No se vio** que el PagoGotchi reciba la copia reenviada y no la directa: oye
  las dos y acepta una. Hay que probarlo con el gateway fuera de su alcance.

- **Cobro real** (servidor con Pey real, repetidor reenviando en los dos
  sentidos, las tres placas a la vista): un QR de $1.00 llegó completo en 20.3 s
  (3 partes, con 4 reintentos sin respuesta entre la 2 y la 3), se pagó desde un
  banco y el aviso llegó al PagoGotchi unos 40 s después, sin pulsar nada. El
  repetidor reenvió la parte de 219 bytes y las demás bajadas. Los 20 s duplican
  lo que se espera sin repetidor; los reintentos coinciden con la colisión de
  abajo, pero no se midió el mismo cobro sin repetidor para compararlo.

**Tiempos tras escuchar antes de transmitir y cancelar bajadas** (prueba `T` del
PagoGotchi, servidor simulado, las tres placas a la vista; el QR de prueba lleva 531
bytes en 3 partes):

| Paso | Antes | Radio nueva en gateway y repetidor | Con las tres placas | Sin repetidor |
|---|---|---|---|---|
| QR (3 partes) | cobro real: 20.3 s | 9.0 s | **5.4 s** | 5.1 s |
| Conciliación (7 partes) | 40.4 s | 11.8 s | 15.8 s | 11.1 s |
| Consulta corta | 8 s | 1.3 a 5 s | 1.3 a 5 s | 1.2 a 1.9 s |
| Reintentos en toda la prueba | 19 | 5 | 5 | 0 |

Los pasos de la prueba `T` van pegados: un reenvío viejo del paso anterior choca con
la primera solicitud del siguiente, y por eso algunas consultas siguen en unos 5 s.
En el uso real, tras recibir el QR el equipo no manda nada de inmediato.

**Colisión con las tres a la vista.** Con el repetidor reenviando subidas y el
gateway oyendo también la copia directa, la bajada **no** pasó por el repetidor:
el servidor local contesta en unos 100 ms y el gateway transmite el `PONG` justo
mientras el repetidor reenvía la subida (espera de 130 a 180 ms). Ninguno oye
al otro mientras transmite, así que el repetidor no oyó la bajada y el gateway
perdió la copia reenviada de la subida. El PagoGotchi sí oyó el `PONG` directo.
Con el PagoGotchi fuera del alcance del gateway no ocurre, porque el gateway solo
responde después de oír al repetidor. Con coberturas que se traslapan sí, y lo
cubren las repeticiones del protocolo.

### Límites conocidos

- **Reenvíos viejos.** Una trama entregada a la radio puede quedarse esperando el
  canal más de un segundo (por ejemplo, mientras el gateway transmite una parte
  de 1.1 s) y salir cuando ya no hace falta, justo cuando el equipo habla. Solo
  pasa con cobertura que se traslapa; con una cola en la radio que descarte lo
  vencido se evitaría.
- **Escuchar no evita los nodos ocultos.** Dos nodos que no se oyen entre sí
  pueden transmitir a la vez y chocar en un tercero. El protocolo lo cubre con
  `GET_PART`, la repetición de `REQUEST` y el reenvío de avisos, pero sube la
  latencia.
- **El límite por equipo se basa en un ID sin firma.** Quien oiga un ID puede
  mandar tramas falsas con él y agotar su cuota en el repetidor, y ese equipo
  dejaría de pasar por ahí. Es equivalente a interferir la radio; no hay cómo
  evitarlo sin una firma de red que el repetidor pueda verificar.
- **Sin rutas.** Con varios repetidores se inunda con `ttl`; no se guarda el
  camino de vuelta.

## Qué queda expuesto

Quien escuche la radio ve el ID del equipo, el sentido, el contador, el tamaño y
el momento de cada trama, pero no montos, teléfonos, cuentas ni QR. Quien
obtenga un PagoGotchi puede extraer **su** clave de la memoria: se desactiva ese
equipo en el servidor sin afectar a los demás.

## Pendiente en el firmware

- Forzar que el PagoGotchi no alcance al gateway (bajar la potencia, alejarlo o
  poner una pared) y comprobar que el cobro completo pasa por el repetidor en
  los dos sentidos. Medir su latencia y los tiempos de arriba.
- Que el PagoGotchi alargue sus esperas según los saltos de la bajada.
- Pedir las partes del resultado sin esperar `GET_PART` entre una y otra ahorra
  unos 0.5 s por parte (cambia el PagoGotchi y el servidor).
- Probar SF8 o SF7 y 250 kHz: el tiempo en el aire baja a 0.55, 0.31 y 0.5 veces,
  a cambio de 3 a 6 dB de alcance. Hay que medir el alcance primero.
- Registrar la cuenta desde el equipo. La CLABE se puede escribir con el teclado
  numérico, pero falta decidir cómo capturar el nombre del titular.
- Fijar la radio después de medir el alcance (hoy 915 MHz, SF9, 125 kHz).
- El equipo guarda el mayor contador de bajada cada 600 unidades: tras
  reiniciarse podría aceptar otra vez un aviso muy reciente, que no duplica el
  pago porque se identifica por su `id`.
