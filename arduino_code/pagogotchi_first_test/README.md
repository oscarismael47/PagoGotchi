# Interfaz PagoGotchi: ESP32-WROOM-32 + TFT ILI9488 SPI

> Codigo de las pruebas 1 y 2, conservado como referencia. La aplicacion
> actual es [`pagogotchi_app`](../pagogotchi_app/README.md).

El sketch dibuja una pantalla de inicio estilo app en la TFT ILI9488 de
3.5 pulgadas, 480 x 320: seis accesos a la izquierda y el robot pixel art
animado a la derecha, como en `home.png`. Los accesos son Cobro QR, Cobro por
telefono, Historial, Clientes, Reportes y Ajustes. No usa panel tactil ni
botones fisicos; el sitio de [`web_site`](../../web_site/README.md) puede
cambiar las vistas enviando comandos por USB serial.

El avatar se dibuja en un sprite para evitar parpadeos y aparece en todas las
vistas. Conserva el mismo diseño y realiza una actividad diferente en cada
pantalla: pulsa una calculadora, atiende una llamada, revisa datos en una
computadora, saluda contactos, señala gráficas o ajusta un engrane. Cada acción
tiene su propio ritmo y varios movimientos; no necesita GIF ni tarjeta SD.

En **Cobro QR**, el monto y el teclado numérico ocupan el panel izquierdo sin
barra superior; las teclas tienen más espacio y el QR generado usa un área más
grande. El avatar animado y los botones **ATRAS** y **GENERAR QR** quedan a la
derecha. No hay panel táctil ni botones físicos: la interacción se envía desde
el sitio web por USB serial. La animación usa un sprite y los cambios de monto
actualizan solo el campo, reduciendo el parpadeo. Al generar, la ESP32 solicita
el QR real a Pey por Wi‑Fi y lo construye en la placa; la matriz se envía al
sitio para mantener el espejo.

Las vistas usan un rótulo pequeño, como **PANEL PRINCIPAL**, en lugar de una
barra superior. El contenido se reacomoda debajo y el espejo web muestra el
mismo rótulo; el encabezado de controles del sitio queda fuera del espejo.

## Libreria y placa

Instala `TFT_eSPI` y `ArduinoJson` desde el Administrador de Librerias de
Arduino y selecciona `ESP32 Dev Module`. La generacion QR usa el componente
incluido con el core ESP32. El controlador y los pines de pantalla estan
definidos en el archivo `User_Setup.h` de esta carpeta.

Completa localmente `arduino_secrets.h` con el SSID y la contraseña de una red
Wi‑Fi de 2.4 GHz, además de un token API Pey válido. El archivo está ignorado
por Git; no compartas ni subas sus valores. El token se incluye en el firmware
y puede extraerse de la flash, así que usa un token limitado y rótalo para
pruebas. La compilación no contacta a Pey; la solicitud solo ocurre al pulsar
**Generar QR**.

Compila y carga desde la carpeta del repositorio, cambiando `COM3` por el
puerto de la placa:

```text
arduino-cli compile --fqbn esp32:esp32:esp32 arduino_code/pagogotchi_first_test
arduino-cli upload --fqbn esp32:esp32:esp32 --port COM3 arduino_code/pagogotchi_first_test
```

Abre el Monitor Serie a 115200 baudios. Debe mostrar `Iniciando interfaz
PagoGotchi...`, `Interfaz lista; esperando comandos seriales.` y `READY`.
La pantalla publica su vista actual como `STATE:SCREEN:<nombre>` al iniciar
y despues de cada cambio; `SYNC` solicita nuevamente ese estado. En el flujo QR
tambien publica `STATE:QR:<etapa>:<centavos>`, su estado Wi‑Fi y las filas del
QR para que el sitio refleje la matriz. Consulta
[`web_site/README.md`](../../web_site/README.md) para el protocolo serial.

## Cableado de la pantalla

Conecta los pines rotulados en el modulo al ESP32-WROOM-32:

| Pin del modulo | GPIO / alimentacion ESP32 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| CS | GPIO 5 |
| RESET | GPIO 33 |
| DC/RS | GPIO 27 |
| SDI (MOSI) | GPIO 23 |
| SCK | GPIO 18 |
| LED | 3V3 |

Deja `SDO (MISO)` y los cuatro pines de la microSD sin conectar. Usa 3.3 V
para las senales hacia el ESP32; nunca conectes 5 V a un GPIO. Conecta con la
alimentacion apagada y verifica las etiquetas del modulo antes de energizarlo.
Solo alimenta `VCC` con 5 V si las especificaciones del fabricante de tu
modulo lo permiten.

## Si la pantalla sigue en blanco

1. Revisa si la retroiluminacion (LED) enciende. Si no enciende, verifica
   `VCC`, `GND` y `LED`, y confirma que la fuente entrega el voltaje permitido
   por el modulo.
2. Si la retroiluminacion enciende pero no aparece el menu, confirma que
   cada cable va al nombre impreso en el modulo y al GPIO de la tabla. En
   especial revisa `CS`, `RESET`, `DC/RS`, `SDI (MOSI)` y `SCK`, ademas del
   GND comun.
3. Abre el Monitor Serie a 115200 y confirma que el sketch cargado imprime
   `Iniciando interfaz PagoGotchi...` y el mensaje de interfaz lista. La
   resolucion que reporta el sketch es la configurada en software; por si sola
   no confirma que la pantalla este respondiendo.
4. Si el modulo se calienta o el cableado de alimentacion no coincide con sus
   especificaciones, desconectalo antes de continuar.

## Resultado esperado

La pantalla muestra a la izquierda los accesos Cobro QR, Cobro por telefono,
Historial, Clientes, Reportes y Ajustes; el avatar animado aparece a la
derecha. Al abrir Cobro QR, aparece el teclado de monto y el robot con su
calculadora; el QR real se muestra tras solicitarlo a Pey desde la ESP32.

Esta prueba usa TFT_eSPI con el ILI9488 en SPI. No usa panel tactil,
botones externos, `MCUFRIEND_kbv`, la shield paralela ILI9325 ni la microSD.
