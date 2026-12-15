# Sitio público de PagoGotchi

Página de presentación para el público general. Es estática (HTML, CSS y un poco de JS), sin dependencias ni peticiones externas, y todas las rutas son relativas (la única excepción son las direcciones completas de la vista previa; ver "Vista previa e icono").

- Ver en local: `py sitio_pagogotchi_public/servir.py 8200` y abrir http://127.0.0.1:8200 (usa un servidor con soporte de Range; con `http.server` los videos no dejan adelantar ni retroceder). También sirve el simulador de la red (`sitio_pagogotchi_admin/public`) en `/simulador/`, igual que el flujo de GitHub Pages (`.github/workflows/pages.yml`), para que ese enlace de la página funcione en local.
- Publicar: subir la carpeta tal cual a cualquier hosting estático (GitHub Pages, Netlify, etc.).
- Mapas de las pruebas de distancia (`img/pruebas/`): copias en WebP de `mapas/`, que se generan con `scripts/create_distance_maps.py`.
- Imágenes: copiadas de `scripts/mascota/Pato blanco animaciones/` (poses y GIF).

Reglas de contenido: no mencionar precios, no nombrar al proveedor de pagos, no prometer alcances de radio (solo se citan los medidos, como resultados de prueba y no como garantía) y presentar cobro QR, por teléfono y enlace de pago como funciones disponibles.

## Simulador de la pantalla

La sección "Pruébalo tú mismo" es el simulador de `simulador_pagogotchi/` incrustado: solo la pantalla, en modo demo, sin guardar nada en el navegador (`PAGOGOTCHI_EMBED`). Los archivos de `pantalla/` son copia de esa carpeta; si cambia el simulador, vuelve a copiar `sim.js`, `qr.js`, `cuack.js` y `mascota/`.

- Marco gris, botón de encendido redondo (`#pgPower`) y un recuadro que narra lo que hace el equipo (`#pgNota`); en el celular el equipo ocupa casi todo el ancho.
- Aquí no se nombra al proveedor de pagos: en la pantalla incrustada los textos que en el equipo dicen su nombre salen neutros ("El banco aun no lo ha confirmado.", "Datos del servidor"…), con la función `pub(real, publico)` de `sim.js`. El simulador independiente conserva los textos del equipo.
- Si en Ajustes se apaga el modo demo ("servidor simulado"), el servidor simulado paga solo unos 5 s después de mostrar el QR, porque la página no tiene el panel lateral con "El cliente paga".
- Se carga bajo demanda: `app.js` descarga el simulador y el modelo 3D solo cuando su sección se acerca a la pantalla (si la persona solo pasa de largo con un salto del menú, no se descargan). Con eso la página inicial pesa unos 0.7 MB (antes 2.8 MB).

## Vista previa e icono

`scripts/create_site_icons.py` genera con Pillow el icono de pestaña (`img/favicon-32.png`, `favicon-192.png`, `apple-touch-icon.png`) y la imagen de vista previa de 1200×630 (`img/vista_previa.jpg`), a partir de la foto real del equipo y de Gotchi; sigue las reglas de contenido de arriba (sin precios, proveedor ni alcances). Las etiquetas `canonical` y Open Graph del `<head>` llevan la dirección completa del sitio publicado (`https://oscarismael47.github.io/PagoGotchi/`) a propósito: los chats y las redes no resuelven rutas relativas. Si el sitio cambia de dirección, cámbiala ahí (`canonical`, `og:url`, `og:image`).

## Modelo 3D

La sección "Míralo por todos lados" es un modelo hecho con objetos 3D reales (caja, pantalla, placa perforada, Heltec, microSD, amplificador, TP4056, bocina, batería, bornera, cables y cable plano), colocados como en las fotos del equipo abierto de `hardware/PagoGotchi/`. Las fotos de los componentes solo se usan como textura. Está hecho con three.js y se empaqueta en un solo archivo clásico, así que la página también abre desde disco.

- Código fuente: `src/modelo3d.js` (medidas en milímetros). El archivo que carga la página es `modelo3d.js`, generado.
- Reconstruirlo (en una carpeta temporal, para no guardar `node_modules` aquí):
  `npm i three esbuild --no-save` y luego
  `NODE_PATH=<carpeta>/node_modules npx esbuild src/modelo3d.js --bundle --minify --format=iife --outfile=modelo3d.js`
- Sin WebGL la sección muestra una foto del equipo.
- `modelo3d.js` (~610 KB) no está en el HTML: `app.js` lo carga cuando la sección `#modelo` se acerca a la pantalla.

El video `media/como_funciona.mp4` es una copia del que genera `publicacion/crear_video.py`. El video `media/prueba_real.mp4` es una copia del original en `hardware/PagoGotchi/` (cobro real con PagoGotchi, repetidor y gateway).
