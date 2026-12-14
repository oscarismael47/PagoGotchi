# Servidor PagoGotchi

Servidor propio para que varios PagoGotchi cobren a través de sus gateways. Guarda
el token de Pey, relaciona cada equipo con su cuenta bancaria, crea los cobros y
avisa cuando se pagan. Habla el [protocolo 3](PROTOCOLO.md).

```text
PagoGotchi ◀── LoRa ──▶ Gateway ◀── HTTPS ──▶ Servidor ◀── HTTPS ──▶ Pey
                                               ▲
                                   avisos de Pey (webhooks)
```

> **Estado:** probado en la computadora y con las placas Heltec. Contra Pey real
> se probaron el cobro QR con su aviso (también a través del
> [repetidor](../arduino_code/pagogotchi_repetidor/README.md)), el cobro por
> teléfono, los enlaces de pago y la conciliación. Falta probar el registro de
> una cuenta.

Es distinto de [`sitio_pagogotchi_admin`](../sitio_pagogotchi_admin/README.md), que simula la red
en un mapa y nunca llama a Pey.

## Probarlo

Requiere Python (probado con 3.14) y las bibliotecas `cryptography` y
`python-dotenv`. Desde esta carpeta:

```powershell
py -m pip install -r requirements.txt
py pruebas.py
py simulador.py
py simulador.py --perdida 20
```

El simulador levanta un servidor temporal y recorre: cobro rechazado sin cuenta,
registro de una cuenta ficticia, QR, cobro por teléfono, avisos de pago y
conciliación. Informa cuánto habría ocupado el canal de radio.

## Usarlo

```powershell
py servidor.py nuevo-equipo --nombre "Puesto 1" --principal
py servidor.py nuevo-gateway --nombre "Mercado"
py servidor.py servir
```

| Comando | Qué hace |
|---|---|
| `nuevo-equipo --nombre N [--principal]` | Crea el ID y la clave de un PagoGotchi; se muestran una vez |
| `nuevo-gateway --nombre N` | Crea el token de un gateway; se muestra una vez |
| `lista` | Equipos, estado de sus cuentas y última conexión de los gateways |
| `desactivar ID` / `activar ID` | Deja de atender un equipo perdido, o lo recupera |
| `quitar-cuenta ID` | Permite que el equipo registre otra cuenta |
| `url-aviso` | Ruta secreta para configurar los avisos en Pey |
| `servir [--host] [--port] [--pey simulado\|real] [--variable N]` | Inicia en `127.0.0.1:8200` con Pey simulado |

Los datos quedan en `datos/pagogotchi.sqlite3`, fuera de Git. **Contiene las claves
de los equipos:** limita quién lo lee y haz respaldos. Con `--base RUTA`, antes
del comando, se usa otro archivo.

### Pey real

El token se lee de un archivo `.env`, en la raíz del repositorio o en esta
carpeta (ambos excluidos de Git). Con `--variable` se elige la variable; sin la
opción se usa `PEY_API_KEY`. Una variable ya definida en la terminal tiene
prioridad sobre el archivo.

```powershell
py servidor.py servir --host 0.0.0.0 --pey real --variable PEY-API-KEY-DEVELOPER
```

Con [uv](https://docs.astral.sh/uv/), sin instalar nada aparte, desde la raíz
del repositorio:

```powershell
uv run --python 3.14 --with-requirements servidor_pagogotchi/requirements.txt servidor_pagogotchi/servidor.py servir --host 0.0.0.0 --pey real --variable PEY-API-KEY-DEVELOPER
```

`--python 3.14` usa el intérprete que el firewall de la computadora de pruebas ya
permite en redes privadas. En otra computadora, permite el que uses.

En este modo **cada cobro y cada cuenta registrada son reales**. Antes de usarlo
con equipos de terceros hay que confirmar con Pey que sus condiciones lo
permiten.

## Reglas

| Tema | Regla |
|---|---|
| Cuentas | Un equipo `principal` cobra en la cuenta del titular del token. Los demás registran su CLABE desde el equipo y cobran cuando Pey la marca `ACTIVE` (hasta 5 días hábiles) |
| Cambio de cuenta | Solo el administrador (`quitar-cuenta`), para que un equipo robado no desvíe pagos |
| Enlaces de pago | Solo equipos principales: Pey no permite indicar la cuenta que los recibe |
| Privacidad | Cada equipo consulta y concilia solo sus cobros. De la CLABE se guardan los últimos 4 dígitos; los teléfonos no se guardan |
| Sin cobros dobles | Cada referencia llama a Pey una sola vez. Si el servidor se reinicia a media creación, responde que el resultado es desconocido y no lo repite |
| Límites | Por equipo, 3 s entre cobros nuevos y 1.5 s entre consultas |

### Confirmación de pagos

El servidor consulta a Pey por cada cobro abierto, **una consulta por segundo
como máximo**:

| Cobro | Frecuencia | Hasta |
|---|---|---|
| QR y teléfono | 6 s los primeros 2 min; luego 20 s | 1 min después de vencer |
| Enlace | 6 s los primeros 10 min; luego 60 s | 24 h |

Con muchos cobros abiertos las consultas se atrasan. Si Pey responde `429`, se
pausan 30 s. Al detectar un pago, el servidor avisa al equipo y repite hasta que
confirme.

**Webhooks:** `POST /pey/aviso/<secreto>` acepta cualquier JSON. No se cree su
contenido: si menciona un cobro o una cuenta conocidos, se consulta a Pey de
inmediato. Así funciona sin conocer su formato, que la especificación local no
detalla.

## API de gateways

El gateway no interpreta las tramas: las copia en base64. Se identifica con
`Authorization: Bearer <token>`.

| Petición | Uso | Respuesta |
|---|---|---|
| `POST /gw/subida` con `{"tramas": [{"datos": "…", "rssi": -80}]}` | Entrega lo oído por LoRa (hasta 16 tramas) | `{"tramas": ["…"]}` con lo que ya hay que transmitir |
| `GET /gw/bajada?espera=25` | Espera tramas hasta 25 s (*long polling*) | `{"tramas": ["…"]}` |
| `GET /salud` | Comprueba que responde (sin token) | `{"estado": "ok", "pey": "simulado"}` |

El gateway necesita las dos peticiones a la vez: una tarea que suba lo que oye y
otra que mantenga abierta la bajada. Debe transmitir cada trama tal cual y puede
descartar las que no empiecen con `54 03`.

Si dos gateways oyen la misma trama, se atiende una vez y se responde por el de
mejor señal conocida.

## Publicarlo en internet

El programa habla HTTP. Para usarlo fuera de tu computadora:

- Pon delante un proxy con HTTPS y un dominio; sin él, el token de cada gateway
  viaja legible. Los webhooks de Pey también necesitan esa dirección pública.
- Ejecuta el servidor como servicio, con respaldo de la base de datos.
- Limita en el proxy el número de peticiones por dirección.

## Archivos

| Archivo | Responsabilidad |
|---|---|
| `protocolo.py` | Tramas, cifrado y mensajes |
| `servicio.py` | Solicitudes, reglas, pagos y avisos |
| `pey.py` | Pey simulado y real |
| `base.py` | Base de datos y altas |
| `servidor.py` | HTTP y administración |
| `simulador.py` | PagoGotchi y gateway virtuales; referencia para el firmware |
| `pruebas.py` | Pruebas automáticas |

## Pendiente

1. Registrar la cuenta desde el PagoGotchi
   ([pendiente en el firmware](PROTOCOLO.md#pendiente-en-el-firmware)).
2. Probar con `--pey real` el registro de cuenta y confirmar los webhooks con Pey.
3. Probar un caso donde el repetidor sea necesario, y varios canales de radio.
4. Panel de administración y publicación con HTTPS.
