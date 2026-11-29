# TamaCoDi

## Descripción general
TamaCoDi es un dispositivo portátil diseñado para generar códigos QR de cobro sin necesidad de contar con una conexión directa a internet.

El dispositivo permite que un usuario ingrese el monto que desea cobrar y genere un código QR mediante comunicación inalámbrica LoRa con un servidor que sí cuenta con acceso a internet. 

El objetivo es facilitar la recepción de pagos de productos o servicios en lugares donde no existe conectividad a internet.

## Funcionamiento general
El proceso de generación y confirmación del pago funciona de la siguiente manera:

1. Ingreso del monto   
   El cliente desea pagar un producto o servicio. El usuario utiliza TamaCoDi para ingresar el monto que desea cobrar.

2. Solicitud de generación del QR
   TamaCoDi envía una solicitud al servidor mediante comunicación inalámbrica LoRa. La solicitud contiene los datos necesarios para generar el código QR.

3. Generación del código QR
   El servidor recibe la solicitud y, utilizando su conexión a internet, realiza una petición HTTP al servicio correspondiente para obtener el QR String.

4. Recepción y visualización del QR   
   El servidor envía el QR String de regreso a TamaCoDi mediante LoRa. El dispositivo recibe la información y genera visualmente el código QR en su pantalla.

5. Realización del pago
   El cliente escanea el código QR con la aplicación bancaria compatible y realiza el pago.

6. Confirmación del pago
   El servidor permanece escuchando las notificaciones webhook del servicio de pagos. Cuando recibe la confirmación del pago, envía una notificación a TamaCoDi mediante LoRa.

7. Notificación al usuario
   TamaCoDi recibe la confirmación y muestra en su pantalla que el pago ha sido realizado correctamente.

## Arquitectura de hardware
Los componentes considerados para el desarrollo del dispositivo son:

1. Heltec ESP32 LoRa 32 V4. Microcontrolador principal con conectividad LoRa mediante el chip SX1262. Será responsable de la comunicación inalámbrica con el servidor y del control general del dispositivo.

2. Servidor. Otro Heltec ESP32 LoRa 32 V4 conectado a Una Laptop

3. TFT LCD 3.5 Pulgadas ILI9488 480x320 SPI Serial 4 Hilos. Esta pantalla no tiene suporte para touch

4. Módulo lector de memoria SD. Permitirá incorporar almacenamiento externo para guardar configuraciones, registros de operaciones y otros datos del dispositivo.


## Software
- Arduino IDE para programar Heltec ESP32 LoRa 32 V4


## Scripts y referencias
create_qr.py. Python script donde se genera el codigo qr

