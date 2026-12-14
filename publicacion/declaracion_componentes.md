# Declaración de componentes previos y de terceros

## Componentes previos

No hay componentes previos. PagoGotchi se empezó durante el Hackatón (primer
commit del repositorio: 29 de noviembre de 2026). El hardware y el software del
proyecto se construyeron en ese periodo.

## Componentes de terceros

**Hardware comercial:** placas Heltec ESP32 LoRa 32 V4, pantalla táctil ILI9488
con XPT2046, lector y tarjeta microSD, amplificador MAX98357A, bocina, cargador
TP4056 y batería. El diseño, el armado y el cableado del equipo son propios.

**Firmware:** núcleo Arduino para ESP32 y paquete de placas de Heltec (incluye
mbedTLS, miniz y el generador de códigos QR), librería Heltec ESP32 (radio LoRa),
TFT_eSPI y ArduinoJson.

**Servidor y herramientas en Python:** cryptography, python-dotenv, Pillow,
qrcode, requests, pyserial, NumPy, edge-tts (voz del video) y FFmpeg.

**Sitios web:** three.js y esbuild (modelo 3D).

**Datos e imágenes:** mapa y calles de OpenStreetMap (© colaboradores de
OpenStreetMap, ODbL) en el simulador; imágenes satelitales de Esri, Maxar y
Earthstar Geographics en los mapas de las pruebas de distancia.

**Audio:** los cuacs de Gotchi provienen de Pixabay
(<https://pixabay.com/sound-effects/search/duck/>), bajo la licencia de contenido
de Pixabay, y se integran modificados en el equipo y en el video. La música de
fondo del video se descargó de una página gratuita.

**Servicios:** API de pey para los cobros CoDi y GitHub Pages para el sitio.

Cada librería, dato y servicio se usa conforme a su licencia o sus términos.
