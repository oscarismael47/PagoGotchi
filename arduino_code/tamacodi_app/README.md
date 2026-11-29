# TamaCoDi: tu mascota de cobros

Aplicacion para la Heltec ESP32 LoRa 32 V4 con TFT ILI9488, teclado matricial y
microSD. Codi, la mascota, acompana cada pantalla: come monedas al cobrar, sube
de nivel, se duerme y pide cobros cuando tiene hambre. Esta version solicita el
QR por Wi-Fi; todavia no usa LoRa.

## Preparacion

1. Cablea segun [el diagrama](../../hardware/diagrama_conexiones.png).
2. Copia `arduino_secrets.h.example` como `arduino_secrets.h` y completa el
   Wi-Fi de 2.4 GHz y el token de Pey. El archivo esta excluido de Git; el
   token queda dentro del firmware y se puede extraer de la flash.
3. Librerias: `TFT_eSPI` y `ArduinoJson`. Inserta una microSD en FAT32.
4. Compila y carga (cambia `COM7`):

```text
arduino-cli compile --upload --fqbn "Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=huge_app" --port COM7 "D:\python_scripts\git_repo\TamaCoDi\arduino_code\tamacodi_app"
```

Las tres opciones son obligatorias: puerto USB (el teclado usa 43 y 44), PSRAM
(para la pantalla) y particion grande (el programa no cabe en la normal).
En Arduino IDE: `USB CDC On Boot: Enabled`, `PSRAM: QSPI PSRAM`,
`Partition Scheme: Huge APP`. No requiere la licencia de Heltec.

## Teclado

`#` confirma, `*` borra o regresa y mantener `*` vuelve al inicio (excepto con
un QR en pantalla). El pie de cada pantalla indica las teclas disponibles.

| Menu | Que hace |
|---|---|
| 1 Cobro QR | Monto en centavos, `#` genera el QR. Despues: `#` dos veces = pagado, `0` = pendiente, `*` dos veces = cancelar |
| 2 Por telefono | Numero y monto; registra un cobro **pendiente**. No envia ninguna solicitud todavia |
| 3 Historial | `1`-`5` abre un cobro; los pendientes se marcan pagados (`#`) o cancelados (`0`) |
| 4 Clientes | `0` agrega un numero; `1`-`5` abre un cliente para cobrarle |
| 5 Reportes | Hoy contra la meta, ultimos 7 dias y totales (`#` cambia de vista) |
| 6 Ajustes | Modo demo, meta diaria, Wi-Fi, microSD, informacion y borrar datos demo |
| 0 (inicio) | Acariciar a Codi |

TamaCoDi **no verifica pagos**: "pagado" lo confirma la persona que cobra
despues de revisar su banco.

## Cobro real con Pey

Con el modo demo apagado y Wi-Fi conectado, `#` en Cobro QR envia el monto a
`POST https://api.pey.mx/codi/qr` y muestra el `qrString` recibido. El QR ocupa
toda la altura de la pantalla. El Monitor Serie (115200) informa el progreso:
`PEY: estado HTTP`, el largo del `qrString` y el tamano del QR; si falla,
`ERR:PEY_CONEXION` o `ERR:PEY_RESPUESTA` con la causa. El token no se imprime.

## Modo demo

En Ajustes, opcion `1`. Genera un QR de prueba sin llamar a Pey y usa archivos
separados, asi que no altera los cobros ni clientes reales. Si no hay token
configurado, inicia en demo. La etiqueta `DEMO` aparece en el encabezado.

## Codi

| Elemento | Regla |
|---|---|
| Energia | Sube 35 puntos con cada cobro pagado y baja 1 cada 20 s. Con menos de 25 tiene hambre. Se reinicia en 60 al encender |
| Nivel | Cada cobro pagado da 20 puntos mas 1 por cada 10 pesos (maximo 100 extra). Nivel 2 con 40 puntos, 3 con 160, 4 con 360 |
| Apariencia | Brote (niveles 1-2), monio (3-5), audifonos (6-9), corona (10 o mas) |
| Sueno | Tras 60 s sin teclas, salvo con un QR en pantalla |

## Datos en la microSD

| Archivo en `/tamacodi/` | Contenido |
|---|---|
| `cobros.csv` | `id,fecha,tipo,centavos,estado,contacto`. Un cambio de estado agrega otra linea con el mismo id |
| `clientes.csv` | `nombre,telefono`. Edita los nombres desde la computadora (sin comas) |
| `demo.csv`, `demo_clientes.csv` | Lo mismo para el modo demo |

La fecha es la hora de internet (centro de Mexico). Sin hora sincronizada se
guarda `0` y "hoy" significa los cobros desde que se encendio. Se cargan en
memoria hasta 1500 cobros y 60 clientes. Si la tarjeta falla, la pantalla lo
avisa; los cobros quedan en memoria y se intentan escribir al recuperarla, pero
se pierden si se apaga antes.

La meta diaria y el modo demo se guardan en la memoria interna.

## Pruebas por el puerto serie

A 115200 baudios se pueden escribir las teclas (`0`-`9`, `*`, `#`), `H`
(mantener `*`), `?` (estado y cuadros por segundo) y `S` (captura de la imagen).
Cualquier programa con acceso al puerto USB puede asi marcar cobros; desactiva
`SERIAL_TEST_KEYS` en `config.h` fuera de las pruebas.

## Estructura

| Archivo | Responsabilidad |
|---|---|
| `tamacodi_app.ino` | Flujo de pantallas, teclas y reglas de la mascota |
| `ui.cpp` | Dibujo de las pantallas en un lienzo en PSRAM |
| `pet.cpp` | Animaciones de Codi |
| `blit.cpp` | Envio rapido a la TFT |
| `payments.cpp` | Wi-Fi, solicitud a Pey en otra tarea y matriz QR |
| `storage.cpp` | microSD y ajustes |
| `keypad.cpp` | Teclado |
