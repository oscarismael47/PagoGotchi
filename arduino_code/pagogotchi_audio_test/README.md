# Prueba de audio: Heltec ESP32 LoRa 32 V4 + MAX98357A

Toca sonidos por el amplificador I2S MAX98357A y muestra en la TFT la tecla
pulsada. Sirve para comprobar el audio y el teclado despues de moverlo a los
GPIO 15 y 16. No usa LoRa ni microSD.

> La aplicacion [`pagogotchi_app`](../pagogotchi_app/README.md#sonidos) ya usa este
> cableado. Este sketch sirve para revisarlo.

## Material

- Modulo MAX98357A, con su tira de pines y bornera soldadas.
- Bocina de 4 ohm 3 W, o de 8 ohm 1 W o mas (la de 8 ohm consume menos).
- Recomendado: capacitor de 220 a 470 uF entre `Vin` y `GND`, junto al modulo.

## Cableado

![Diagrama de conexiones](../../hardware/diagrama_conexiones.png)

**Mueve primero los dos hilos del teclado y despues carga el sketch.** Si el
teclado sigue en GPIO 47 y 48, el audio y el teclado quedarian unidos y podrian
poner en corto dos salidas.

Haz todo con la placa sin USB ni bateria.

### 1. Teclado: columnas 2 y 3 a GPIO 15 y 16

| Cinta | Senal | Antes | Ahora |
|---|---|---|---|
| 6 | Columna 2 | GPIO 47 | GPIO 15 |
| 7 | Columna 3 | GPIO 48 | GPIO 16 |

GPIO 15 y 16 son contactos superiores sin pines. Visto de frente, con el USB
abajo, estan arriba a la izquierda: 15 es el exterior y 16 el contiguo al
conector de antena. Confirma con la serigrafia. Evita puentes entre ellos y con
el conector de antena, revisa con el multimetro y sujeta los cables (por
ejemplo, con silicon caliente) para no arrancar los contactos. No sueldes 17 ni
18: son el I2C de la OLED.

### 2. Amplificador

Los pines estan en el orden del modulo
([foto](../../hardware/MAX%2098357A/image.png)): de izquierda a derecha, con la
bornera arriba y las letras de frente. Guiate siempre por la serigrafia de tu
modulo.

| MAX98357A | Heltec | Posicion |
|---|---|---|
| LRC | GPIO 33 | J2-12 |
| BCLK | GPIO 47 | J2-13 |
| DIN | GPIO 48 | J2-14 |
| GAIN | sin conectar | ganancia de 9 dB |
| SD | sin conectar | activo; mezcla los dos canales |
| GND | GND | J2-1 (compartido con la microSD) |
| Vin | 5V (solo para esta prueba con USB; con bateria, ver el diagrama) | J2-2 |

`SD` es el pin de apagado del amplificador; no tiene relacion con la microSD. La
bocina va solo a los bornes `-` (izquierdo) y `+` (derecho): **ninguno se
conecta a GND**.

El pin `5V` entrega voltaje con el USB conectado. Con bateria, `Vin` va del lado
de la Heltec en el interruptor, como muestra la franja inferior del diagrama (el
modulo admite de 2.5 a 5.5 V).

El resto del cableado no cambia; consulta
[`pagogotchi_heltec_perifericos_test`](../pagogotchi_heltec_perifericos_test/README.md).

## Carga

```text
arduino-cli compile --upload --fqbn Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc --port COM7 arduino_code/pagogotchi_audio_test
```

Librerias: `TFT_eSPI`; `ESP_I2S` viene con el paquete de la placa.

## Prueba

1. Al iniciar debe mostrar `I2S: iniciado` y sonar un saludo. `iniciado` no
   comprueba el cableado: solo indica que el ESP32 genera la senal.
2. Pulsa las 12 teclas y confirma que cada una aparece en la pantalla.

| Tecla | Sonido |
|---|---|
| `1` | Tecla |
| `2` | QR listo |
| `3` | Pago confirmado |
| `4` | Error |
| `5` | Gotchi con hambre |
| `6` | Gotchi despierta |
| `7`, `8`, `9` | Tonos de 220, 1000 y 3000 Hz |
| `0` | Escala |
| `*` / `#` | Baja / sube el volumen (0 a 5; inicia en 2) |

3. Sube el volumen poco a poco hasta el 5 y confirma que no se reinicia. Un
   aviso de `Reinicio por bajo voltaje` indica que la fuente no alcanza: agrega
   el capacitor, usa un cargador o puerto con mas corriente, o baja el volumen.

Las mismas teclas se pueden escribir en el Monitor Serie (115200).

## Si no suena

- Revisa que `Vin` tenga voltaje y que el volumen no este en 0.
- Revisa el orden de `LRC`, `BCLK` y `DIN`.
- Revisa la bornera de la bocina y las soldaduras del modulo.
- `SD` conectado a GND apaga el amplificador.
