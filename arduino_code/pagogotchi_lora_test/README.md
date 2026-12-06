# Prueba LoRa entre dos Heltec ESP32 LoRa 32 V4

> Codigo de la prueba 3, util para medir alcance. La aplicacion actual,
> [`pagogotchi_app`](../pagogotchi_app/README.md), usa un protocolo firmado distinto.

Este sketch valida el enlace punto a punto del SX1262: cualquiera de las dos
placas puede enviar texto, numeros o JSON, y el receptor responde con un ACK.
El emisor reintenta hasta tres veces si no recibe la confirmacion. No usa
Wi-Fi, LoRaWAN, internet ni la pantalla TFT; usa la OLED integrada.

## Pantalla OLED

| Linea | Contenido |
|---|---|
| 1 | Nodo y contadores: `ok` confirmados, `f` fallidos, `rx` recibidos |
| 2 | Estado: envio e intento, espera o resultado del ACK, recepcion, errores y avance `[n/N]` de `test` |
| 3 | `TX:` ultimo contenido enviado |
| 4 | `RX:` ultimo contenido recibido |
| 5 | RSSI y SNR del ultimo paquete recibido |

Los contenidos largos se recortan con `...`; el texto completo aparece en el
Monitor Serie. `reset` tambien limpia la pantalla.

## Preparacion

1. Instala el framework de placas **Heltec ESP32** y la libreria **Heltec ESP32**
   siguiendo la [guia oficial de Heltec](https://docs.heltec.org/en/node/esp32/esp32_general_docs/quick_start.html).
   La API SX1262 de este ejemplo requiere esos componentes; la libreria `LoRa.h`
   para SX127x no sirve para estas placas.
2. En Arduino IDE, selecciona **Heltec WiFi LoRa 32(V4)**. Activa USB CDC al
   arranque si necesitas el Monitor Serie por el USB nativo.
3. Comprueba que ambas placas y sus antenas corresponden a la misma region y
   banda permitida. El sketch inicia en 915 MHz y 10 dBm; cambia `RF_FREQUENCY`
   a una frecuencia legal para tu ubicacion antes de transmitir si es necesario.
   No transmitas con la antena desconectada.
4. Abre `pagogotchi_lora_test.ino` y configura los identificadores. Para la
   primera placa deja:

   ```cpp
   #define DEVICE_ID "GOTCHI"
   #define PEER_ID "GATEWAY"
   ```

   Para la segunda, invierte esos valores:

   ```cpp
   #define DEVICE_ID "GATEWAY"
   #define PEER_ID "GOTCHI"
   ```

5. Carga el sketch en la primera placa. Luego cambia los IDs por los de la
   segunda, carga de nuevo en esa placa y deja la primera sin volver a cargar;
   cada una conserva su propio firmware.

## Licencia Heltec

La libreria de Heltec exige una licencia por placa. Si falta, el Monitor Serie
muestra `Please provide a correct license!` junto con `ESP32ChipID=...` y el
sketch no continua.

1. Copia el `ESP32ChipID` de la placa.
2. Consulta su licencia en <https://resource.heltec.cn/search>.
3. En el Monitor Serie (115200, con fin de linea) envia `AT+CDKEY=` seguido de
   los 32 caracteres de la licencia, sin espacios, comas ni `0x`.

La licencia queda guardada en la flash de esa placa. No la subas a Git. Consulta
la [guia de licencias de Heltec](https://wiki.heltec.org/docs/devices/general-docs/how_to_use_license).

## Prueba

Abre el Monitor Serie de cada placa a **115200 baudios**. Desde un monitor,
envia una linea como:

```text
send {"type":"test","value":123}
```

El monitor emisor debe mostrar `TX DATA completado` y `ACK confirmado`. El
receptor debe mostrar el contenido recibido y `TX ACK completado`. Repite
desde el otro nodo con texto, por ejemplo `send hola`, y con un numero,
por ejemplo `send 1250`. En cada recepcion tambien se muestran RSSI y SNR.
Los mensajes permiten hasta 180 caracteres; el ACK y hasta dos reintentos
adicionales se gestionan automaticamente.

En Arduino CLI, sustituye `COM6` por el puerto de cada placa (consulta
`arduino-cli board list`). `CDCOnBoot=cdc` es necesario para ver el Monitor
Serie por el USB nativo:

```text
arduino-cli compile --fqbn Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc "D:\python_scripts\git_repo\TamaCoDi\arduino_code\pagogotchi_lora_test"
arduino-cli upload --fqbn Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc --port COM6 "D:\python_scripts\git_repo\TamaCoDi\arduino_code\pagogotchi_lora_test"
arduino-cli monitor --port COM6 --config baudrate=115200
```

Cierra el monitor antes de volver a cargar firmware en ese puerto.

## Comandos del Monitor Serie

| Comando | Accion |
|---|---|
| `send <contenido>` | Envia texto, numero o JSON (1 a 180 caracteres) |
| `test <cantidad> <bytes>` | Envia mensajes JSON numerados de 24 a 180 bytes, uno tras otro |
| `stop` | Detiene la prueba automatica |
| `stats` | Entrega, reintentos, RTT, RSSI/SNR, duplicados y errores |
| `reset` | Reinicia las estadisticas (hazlo en ambas placas) |

Cada mensaje enviado termina con una linea CSV:

```text
LOG,id,bytes,intentos,rtt_ms,rssi_local,snr_local,rssi_remoto,snr_remoto
```

`rtt_ms` se mide desde el primer intento e incluye reintentos. `local` es como
este nodo escucho el ACK; `remoto` es como el otro nodo escucho el mensaje.
Un envio sin ACK registra `FALLO` en `rtt_ms`. `bytes` es la trama completa,
con encabezado.

## Enviar sin computadora

Una pulsacion del boton **PRG** envia `boton 1`, `boton 2`, etc. al otro nodo.
La OLED muestra el resultado (`ACK OK` o `SIN ACK`), asi que la placa puede
alimentarse con una bateria o cargador USB. Mientras haya un intercambio o una
prueba en curso, el boton se ignora. No mantengas PRG presionado al encender o
reiniciar: la placa entra en modo de carga. El numero vuelve a 1 al reiniciar.

## Pruebas de tamano y alcance

1. Con las placas cercanas (1 a 2 m), ejecuta `reset` y despues `test 20 24`,
   `test 20 80`, `test 20 130` y `test 20 180`.
2. Para alcance, deja `GATEWAY` fijo y aleja `GOTCHI` (conectada a la laptop o a
   una bateria con la laptop). En cada punto ejecuta `reset` y `test 50 80`.
3. Anota los resultados:

| Lugar / distancia | Linea de vista | Bytes | Entrega % | Reintentos | RTT prom (ms) | RSSI prom | SNR prom |
|---|---|---|---|---|---|---|---|
|  |  |  |  |  |  |  |  |

## Resultados a corta distancia

Medidos con ambas placas conectadas a la misma computadora (distancia no
registrada), de `GOTCHI` a `GATEWAY`, 915 MHz, SF9, 125 kHz y 10 dBm. 20 mensajes
por tamano.

| Contenido (bytes) | Trama (bytes) | Entrega | Reintentos | RTT (ms) | RSSI prom en GATEWAY (dBm) | SNR prom (dB) |
|---|---|---|---|---|---|---|
| 24 | 49 | 20/20 | 0 | 580 | -34 | 10 |
| 80 | 105 | 20/20 | 0 | 827 | -34 | 11 |
| 130 | 155 | 20/20 | 0 | 1053 | -34 | 10 |
| 180 | 205 | 20/20 | 0 | 1280 | -34 | 11 |

## Parametros LoRa

Los dos nodos deben conservar los mismos valores: frecuencia, ancho de banda
(125 kHz), factor de expansion (SF9), tasa de codificacion (4/5), preambulo
(8), CRC habilitado y polaridad IQ normal. La potencia inicial es 10 dBm.
Utiliza antenas y una frecuencia autorizadas en tu region; aumentar potencia
no es necesario para la prueba inicial.

La trama de datos tiene el formato `DATA|emisor|destinatario|id|contenido`;
la confirmacion usa `ACK|emisor|destinatario|id|rssi|snr`. El receptor
vuelve a confirmar un mensaje repetido (mismo `id`) sin procesarlo de nuevo. Es un protocolo de prueba,
sin cifrado ni autenticacion, y no debe usarse para transmitir datos sensibles.
