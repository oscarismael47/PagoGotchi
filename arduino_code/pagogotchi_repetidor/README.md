# Repetidor PagoGotchi

Tercera Heltec ESP32 LoRa 32 V4. Amplía el alcance entre los PagoGotchi y el
[gateway](../pagogotchi_gateway/README.md): oye una trama por LoRa y la vuelve a
transmitir. **No tiene claves, ni Wi-Fi, ni token de Pey**: no descifra nada y
no genera tramas propias.

```text
PagoGotchi ◀── LoRa ──▶ Repetidor ◀── LoRa ──▶ Gateway ◀── Wi-Fi ──▶ Servidor
```

Las reglas (duplicados, saltos, esperas y límites) están en
[PROTOCOLO.md](../../servidor_pagogotchi/PROTOCOLO.md#repetidor). El diseño toma
de MeshCore la idea de repetidores dedicados que no reenvían todo, con límite de
saltos, descarte de duplicados y espera al azar; no es compatible con sus
paquetes.

> **Estado:** las reglas de reenvío están probadas en la computadora (396
> comprobaciones). Con las tres placas juntas se verificaron en el aire la
> **subida** (10 de 10 `PING` reenviados con `ttl=3` → `ttl=2`) y la **bajada**
> (cada `PONG` del servidor reenviado). Con las tres a la vista la bajada y el
> reenvío de la subida chocan entre sí; ver
> [PROTOCOLO.md](../../servidor_pagogotchi/PROTOCOLO.md#verificado-en-el-aire).
> **Falta una prueba donde el repetidor sea necesario.**

## Archivos

| Archivo | Contenido |
|---|---|
| `reenvio.h/.cpp` | Reglas de reenvío. No usan Arduino ni la radio. |
| `pagogotchi_repetidor.ino` | Radio, pantalla OLED (siempre encendida) y comandos por serial. |
| `lora_link.h/.cpp` | Radio, con escucha antes de transmitir. **Idénticos** en `pagogotchi_app`, `pagogotchi_gateway` y aquí. |
| `pruebas/` | Pruebas de `reenvio.cpp` con MSVC. |

Comprueba que la radio sigue igual en las tres (no debe imprimir nada):

```text
cmp arduino_code/pagogotchi_repetidor/lora_link.cpp arduino_code/pagogotchi_app/lora_link.cpp
cmp arduino_code/pagogotchi_repetidor/lora_link.h arduino_code/pagogotchi_app/lora_link.h
cmp arduino_code/pagogotchi_gateway/lora_link.cpp arduino_code/pagogotchi_app/lora_link.cpp
cmp arduino_code/pagogotchi_gateway/lora_link.h arduino_code/pagogotchi_app/lora_link.h
```

## Dónde colocarlo

Lo más alto y despejado posible, entre el PagoGotchi y el gateway, con su antena
puesta antes de encenderlo. Necesita alimentación permanente (USB o batería); no
usa Wi-Fi y la pantalla se queda siempre encendida. En pruebas en zona urbana se lograron hasta 689 m en línea recta entre el
gateway y el PagoGotchi con un repetidor ([resultados](../../Experiments.md));
no es un alcance garantizado.

## Carga

Usa la partición **por defecto**, igual que el gateway: la licencia de Heltec
vive en `app1`. Cambia el puerto (`arduino-cli board list`):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled" --port COM9 arduino_code/pagogotchi_repetidor
```

La placa necesita su [licencia de Heltec](../pagogotchi_lora_test/README.md#licencia-heltec);
sin ella la pantalla dice "Radio iniciando (licencia?)".

## Uso

Pantalla: tramas oídas y reenviadas, repetidas, descartadas por límites, tramas en
espera y la última señal. Siempre está encendida.

Comandos por serial (115200):

| Tecla | Acción |
|---|---|
| `?` | Una línea con todos los contadores |
| `v` | Activa o desactiva el registro de cada trama (`RX` y `TX`) |
| `0` | Reinicia los contadores |
| `u` | Modo de prueba: deja de reenviar subidas (solo bajada). Se quita con `u` o al reiniciar |
| `x` | Modo de prueba: no reenvía nada, para medir el enlace sin repetidor. Se quita con `x` o al reiniciar |

Registro de ejemplo:

```text
RX subida equipo=0x11223344 ctr=1 ttl=3 largo=25 rssi=-71 snr=8: en espera para reenviar
TX subida equipo=0x11223344 ctr=1 ttl=2 largo=25
RX subida equipo=0x11223344 ctr=1 ttl=3 largo=25 rssi=-71 snr=8: descartada: repetida
```

## Pruebas

En la computadora, sin placas (requiere Visual Studio con C++):

```text
powershell -File arduino_code/pagogotchi_repetidor/pruebas/ejecutar.ps1
```

Cubren la forma de las tramas, el `ttl`, los duplicados, la cancelación (incluida
la de bajadas que el equipo ya recibió), los límites por equipo y de tiempo de aire,
la cola llena, el orden de salida y la vuelta de `millis()`. También reenvían la trama de ejemplo de PROTOCOLO.md; el
resultado se comprueba en `servidor_pagogotchi/pruebas.py`.

### Prueba con tres placas

El repetidor solo se demuestra si **es necesario**: el PagoGotchi no debe alcanzar
al gateway directo. Baja la potencia de transmisión, aleja el PagoGotchi o pon una
pared entre ambos, con el repetidor a media distancia.

0. Levanta el servidor (`py servidor.py servir --host 0.0.0.0`) y comprueba que
   la IP de la computadora sea la de `PAGOGOTCHI_SERVER_URL` en el gateway; si el
   router la cambió, hay que corregirla y cargar el gateway otra vez.
1. Sin el repetidor encendido, un cobro de prueba debe fallar o tardar (`?` en el
   gateway no cuenta subidas).
2. Con el repetidor encendido, el cobro debe completarse. En su registro se ven
   `RX subida ... ttl=3` y `TX subida ... ttl=2`, y en el gateway
   `LORA: subida ...`; después `RX bajada` y `TX bajada` por cada respuesta.
3. Si el gateway también oye al PagoGotchi directo, el registro del gateway
   muestra la subida dos veces y el servidor ignora la segunda.
4. Mide cuánto tarda un cobro hasta mostrar el QR y compáralo con PROTOCOLO.md,
   sección Tiempos.
5. Manda varias solicitudes seguidas: el contador `limite_equipo` del repetidor
   debe subir pasando de 30 tramas en poco tiempo.
