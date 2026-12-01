# Simulador serial PagoGotchi

> Solo para las pruebas 1 y 2 con la ESP32-WROOM-32. La aplicacion actual,
> [`pagogotchi_app`](../arduino_code/pagogotchi_app/README.md), usa teclado propio y no necesita este sitio.

Sitio local para controlar la ESP32 por USB serial y reflejar sus pantallas.
En **Cobro QR**, el navegador envía el monto y la placa se conecta por Wi‑Fi a
la API de Pey/CoDi; el sitio refleja el QR que la ESP32 genera y muestra.

## Requisitos

- Google Chrome o Microsoft Edge actualizado.
- Python 3.13 o posterior para `create_qr.py`.
- ESP32-WROOM-32 conectada por USB y una red Wi‑Fi de 2.4 GHz.
- ArduinoJson y TFT_eSPI instaladas en Arduino CLI/IDE. La generacion QR usa
  el componente incluido con el core ESP32.
- Credencial Pey válida configurada localmente en el firmware.

## Credenciales del firmware

La placa toma el SSID, la contraseña Wi‑Fi y el token de Pey desde
`arduino_code/pagogotchi_first_test/arduino_secrets.h`, que está excluido de Git.
Edita ese archivo localmente con la red de **2.4 GHz** y un token API válido.
El archivo de ejemplo está en `arduino_secrets.h.example`.

La integración directa requiere que el token API se incluya en el firmware
compilado y, por tanto, puede extraerse de la flash. Usa un token limitado,
rotatable y solo para pruebas; no lo compartas ni subas ese archivo o el
firmware compilado. Los tokens incrustados anteriormente en scripts se
retiraron; rótalos antes de volver a usarlos.

## Ejecutar en Windows

Desde la carpeta del repositorio:

```powershell
py -m http.server 8000 --bind 127.0.0.1 --directory web_site
```

Abre `http://127.0.0.1:8000` en Chrome o Edge, pulsa **Conectar ESP32** y
selecciona el puerto. Cierra el Monitor Serie de Arduino mientras Web Serial
usa la placa.

## Cobro QR

1. Selecciona **Cobro QR**. El teclado aparece a la izquierda; el avatar y los
   botones **Atrás** y **Generar QR** quedan a la derecha.
2. Ingresa el monto en centavos: `1234` representa `$12.34`. `CLR` limpia y
   `DEL` borra un dígito. El límite de entrada es `$999999.99`.
3. Pulsa **Generar QR**. La ESP32 debe estar conectada a Wi‑Fi. La placa envía
   el monto en MXN a `POST https://api.pey.mx/codi/qr` por HTTPS, crea el QR en
   memoria, lo muestra en la TFT y transmite la matriz por USB serial para que
   el sitio la refleje.
4. **Atrás** vuelve al inicio desde el teclado y regresa al teclado desde el
   QR generado. **Nuevo cobro** limpia el monto.

La conexión HTTPS valida certificados con el bundle integrado de ESP32. No se
llama a la API durante la compilación ni en las pruebas automatizadas; solo al
pulsar **Generar QR** con un monto válido.

`create_qr.py` sigue disponible como utilidad independiente. Para usarlo,
configura `PEY_API_KEY` en el entorno de Python; no contiene credenciales.

## Protocolo serial

Cada comando termina con salto de línea; velocidad `115200` baudios.

| Comando | Respuesta / acción |
|---|---|
| `PING` | Responde `PONG` |
| `SYNC` | Responde con la vista, el estado Wi‑Fi y el estado QR actual |
| `SCREEN:HOME` | Muestra el menú principal |
| `SCREEN:QR` | Muestra el ingreso del monto |
| `SCREEN:PHONE` | Muestra la vista de cobro telefónico |
| `SCREEN:HISTORY` | Muestra el historial de prueba |
| `SCREEN:CLIENTS` | Muestra clientes |
| `SCREEN:REPORTS` | Muestra reportes |
| `SCREEN:SETTINGS` | Muestra ajustes |
| `QR:KEY:<dígito\|CLEAR\|BACK>` | Actualiza el monto; `BACK` borra un dígito |
| `QR:GENERATE` | Le indica a la placa que solicite el QR a Pey |
| `QR:BACK` | Regresa al menú o al ingreso del monto |
| `QR:NEW` | Regresa al ingreso y limpia el monto |

La placa publica estados `STATE:SCREEN:<nombre>`,
`STATE:WIFI:<estado>` y `STATE:QR:ENTRY:<centavos>`,
`STATE:QR:GENERATING:<centavos>` o `STATE:QR:RESULT:<centavos>:<tamaño>`.
Si se desconecta del punto de acceso, registra
`ERR:WIFI_DISCONNECT_REASON:<id>` con el motivo numérico de ESP-IDF.
Después del resultado, envía `STATE:QR:DATA:BEGIN:<tamaño>`, las filas
`STATE:QR:ROW:<fila>:<hex>` y `STATE:QR:DATA:END` para mantener el espejo web.

Web Serial solo funciona en contextos seguros, como direcciones loopback, y
requiere que el usuario autorice el puerto desde el navegador.
