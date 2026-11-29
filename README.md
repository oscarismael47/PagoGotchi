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


## Estado actual del desarrollo

En desarrollo- Actualmente, todavía no se ha recibido la placa Heltec ESP32 LoRa 32 V4.
Mientras tanto, se está utilizando una placa ESP32-WROOM-32 para avanzar con el desarrollo de la interfaz gráfica y las funcionalidades básicas del dispositivo.

Esta etapa permitirá desarrollar y probar componentes del sistema sin depender todavía de la conectividad LoRa.

## Plan de pruebas

### Primera prueba. Integración de ESP32 con pantalla TFT
Objetivo: Conectar la placa ESP32-WROOM-32 con la pantalla TFT LCD 3.5 Pulgadas ILI9488 480x320 SPI Serial 4 Hilos

Actividades:
1. Conectar la ESP32-WROOM-32 a la pantalla ILI9488 SPI de 3.5 pulgadas.
2. Mostrar una pantalla estilo app con seis accesos funcionales ilustrados a la izquierda y avatar animado a la derecha.
Resultado esperado:

Confirmar que la pantalla muestra la interfaz TamaCoDi en orientacion horizontal. La interaccion se agregara despues de elegir un metodo de entrada.

Nota de arquitectura: La ESP32-WROOM-32 se utilizará inicialmente para desarrollar la interfaz. Posteriormente, se migrará el desarrollo a la Heltec ESP32 LoRa 32 V4, integrando la comunicación LoRa y las funcionalidades restantes.

El desarrollo se dividirá en etapas para validar cada componente antes de integrar el sistema completo.

El cableado y el sketch de esta primera prueba estan en
[`arduino_code/tamacodi_first_test`](./arduino_code/tamacodi_first_test/README.md).

### Segunda prueba. Simulación e interacción de TamaCoDi desde computadora

**Objetivo:** Crear un simulador web local para probar las funciones de TamaCoDi, controlar las vistas de la ESP32 mediante USB serial y generar códigos QR CoDi reales desde la placa.

**Actividades:**
1. Implementar el sitio en `web_site` con las seis funciones del menú TamaCoDi.
2. Conectar la ESP32-WROOM-32 a una red Wi‑Fi de 2.4 GHz y guardar sus credenciales en un archivo local ignorado por Git.
3. Conectar desde Chrome o Edge usando Web Serial a 115200 baudios.
4. Ingresar el monto desde el teclado web; el ESP32 refleja el monto y el estado del flujo.
5. Solicitar el QR a Pey desde la placa, mostrarlo en la TFT y transmitir la matriz para actualizar el espejo del sitio.

**Resultado esperado:**

Poder navegar el simulador web, confirmar que cada comando cambia la vista de la TFT y que el sitio refleja el estado informado por la placa. El token API no se envía al navegador; la integración directa requiere configurarlo localmente en el firmware y es extraíble de la flash.

**Nota de arquitectura:** El navegador se conecta directamente al puerto serial desde un loopback local. La ESP32 solicita el QR por HTTPS a través de Wi‑Fi. Consulta [web_site/README.md](./web_site/README.md) para ejecutar el simulador y ver el protocolo.

### Tercer Prueba. Comunicacion entre dos Heltec ESP32 LoRa 32 V4

**Objetivo:** Implementar y validar un enlace de comunicación inalámbrica LoRa entre dos placas Heltec ESP32 LoRa 32 V4, permitiendo el intercambio bidireccional de información sin necesidad de una conexión directa a internet. Esta prueba busca establecer las bases para la comunicación entre el dispositivo TamaCoDi y un servidor o gateway central encargado de procesar las solicitudes de generación de códigos QR CoDi.

**Actividades:**
1. Configurar ambas placas Heltec ESP32 LoRa 32 V4 para utilizar el módulo de comunicación LoRa SX1262, estableciendo los mismos parámetros de comunicación: frecuencia, ancho de banda, factor de expansión (Spreading Factor), tasa de codificación (Coding Rate) y potencia de transmisión.
2. Configurar una placa como transmisor y la segunda como receptor para realizar las primeras pruebas de comunicación inalámbrica.
3. Implementar un protocolo básico de intercambio de mensajes que permita identificar el dispositivo emisor, el dispositivo receptor y el contenido de cada mensaje.
4. Desarrollar una prueba de comunicación bidireccional para permitir que ambas placas puedan enviar y recibir información, simulando la interacción entre TamaCoDi y un gateway.
5. Implementar el envío de diferentes tipos de datos, incluyendo mensajes de texto, valores numéricos y solicitudes estructuradas en formato JSON.
6. Evaluar la capacidad de transmisión de mensajes de diferentes tamaños, registrando el tiempo de envío, recepción y respuesta, así como la integridad de los datos transmitidos.
7. Realizar pruebas de alcance y estabilidad de la comunicación en diferentes condiciones y distancias, identificando posibles pérdidas de paquetes o interrupciones en el enlace.
8. Implementar mecanismos básicos de confirmación de recepción (ACK) y reintentos de transmisión para verificar que los mensajes lleguen correctamente a su destino.

**Resultado esperado:**

Establecer una comunicación inalámbrica bidireccional y estable entre dos placas Heltec ESP32 LoRa 32 V4, permitiendo enviar y recibir mensajes estructurados sin depender de una conexión Wi-Fi o acceso directo a internet.

Se espera comprobar la integridad de los datos transmitidos, medir el alcance de comunicación, identificar las limitaciones de tamaño de los mensajes y evaluar los tiempos de respuesta.

Como resultado de esta prueba, se deberá contar con una base de comunicación que permita posteriormente transmitir solicitudes de generación de códigos QR, montos de cobro y respuestas del servidor entre el dispositivo TamaCoDi y un gateway central.

**Nota de arquitectura:**

Para esta prueba se utilizarán dos placas Heltec ESP32 LoRa 32 V4, ambas equipadas con el transceptor LoRa SX1262. Una placa representará el dispositivo TamaCoDi y la otra el gateway central.

La comunicación se realizará directamente mediante LoRa, sin utilizar Wi-Fi, MQTT o internet durante esta etapa. Se buscará establecer un protocolo de comunicación propio que posteriormente pueda ampliarse para incorporar identificadores de dispositivos, tipos de solicitudes, identificadores de transacción, confirmaciones de recepción y respuestas del servidor.