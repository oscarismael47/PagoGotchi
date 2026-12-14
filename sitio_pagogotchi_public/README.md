# Sitio público de PagoGotchi

Página de presentación para el público general. Es estática (HTML, CSS y un poco de JS), sin dependencias ni peticiones externas, y todas las rutas son relativas.

- Ver en local: `py sitio_pagogotchi_public/servir.py 8200` y abrir http://127.0.0.1:8200 (usa un servidor con soporte de Range; con `http.server` los videos no dejan adelantar ni retroceder)
- Publicar: subir la carpeta tal cual a cualquier hosting estático (GitHub Pages, Netlify, etc.).
- Mapas de las pruebas de distancia (`img/pruebas/`): copias en WebP de `mapas/`, que se generan con `scripts/create_distance_maps.py`.
- Imágenes: copiadas de `scripts/mascota/Pato blanco animaciones/` (poses y GIF).

Reglas de contenido: no mencionar precios, no nombrar al proveedor de pagos, no prometer alcances de radio (solo se citan los medidos, como resultados de prueba y no como garantía) y presentar cobro QR, por teléfono y enlace de pago como funciones disponibles.

## Modelo 3D

La sección "Míralo por todos lados" es un modelo hecho con objetos 3D reales (caja, pantalla, placa perforada, Heltec, microSD, amplificador, TP4056, bocina, batería, bornera, cables y cable plano), colocados como en las fotos del equipo abierto de `hardware/PagoGotchi/`. Las fotos de los componentes solo se usan como textura. Está hecho con three.js y se empaqueta en un solo archivo clásico, así que la página también abre desde disco.

- Código fuente: `src/modelo3d.js` (medidas en milímetros). El archivo que carga la página es `modelo3d.js`, generado.
- Reconstruirlo (en una carpeta temporal, para no guardar `node_modules` aquí):
  `npm i three esbuild --no-save` y luego
  `NODE_PATH=<carpeta>/node_modules npx esbuild src/modelo3d.js --bundle --minify --format=iife --outfile=modelo3d.js`
- Sin WebGL la sección muestra una foto del equipo.

El video `media/como_funciona.mp4` es una copia del que genera `publicacion/crear_video.py`. El video `media/prueba_real.mp4` es una copia del original en `hardware/PagoGotchi/` (cobro real con PagoGotchi, repetidor y gateway).
