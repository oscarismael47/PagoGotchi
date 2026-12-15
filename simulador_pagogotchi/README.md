# Simulador web de PagoGotchi

Copia en el navegador de la aplicación del equipo
([`arduino_code/pagogotchi_app`](../arduino_code/pagogotchi_app/README.md)): la
misma pantalla de 480 × 320, las mismas tarjetas, botones, textos y reglas
(niveles, energía, meta semanal, vigencia, confirmaciones, sueño de Gotchi...).

## Usarlo

Abre `index.html` en el navegador (no necesita servidor ni internet) y pulsa
**Encender**. Se toca la pantalla con el ratón o el dedo; también sirve el
teclado: `0-9`, `Retroceso` (borrar), `Enter` (confirmar), `Esc` (inicio).

Lo que en el equipo hacen el gateway, el servidor y el cliente se maneja desde
el panel lateral: **El cliente paga**, **Vencer el cobro**, **Gateway sin
respuesta**, USB, cobros de ejemplo y borrar datos.

- Sin modo demo (como el firmware por defecto) el servidor es simulado
  (etiqueta `SIMUL`): el cobro queda pendiente hasta que pulses *El cliente
  paga*, y el aviso llega al instante.
- Con *Ajustes → Modo demo* el pago llega solo (~10 s), como en el equipo.

Los cobros y ajustes se guardan en el navegador (equivalen a la microSD y la
memoria interna); los de modo demo van aparte.

## Qué es simulado

Todo: no llama a Pey ni usa LoRa. Los QR se generan en el navegador (`qr.js`,
verificado con un decodificador) pero son de demostración y no se pueden pagar.
La animación de encendido y los sonidos son aproximaciones (el cuac del equipo,
recortado y modificado, más campanitas sintetizadas; el mp3 original de Pixabay no
se publica); las animaciones de Gotchi son las mismas hojas de
`scripts/mascota/Pato blanco animaciones/hojas/`. La subida de nivel usa la
animación de evolución con el número escrito encima, no los `nivel_xx.pgc`.

## En el sitio público

[`sitio_pagogotchi_public/pantalla/`](../sitio_pagogotchi_public/pantalla/) lleva una
copia de `sim.js`, `qr.js`, `cuack.js` y `mascota/` (vuelve a copiarlos después de
cada cambio). Con `window.PAGOGOTCHI_EMBED = true` solo se maneja la pantalla:
modo demo, nada se guarda, arranca solo al verse, con botón de encendido y un
recuadro que narra lo que hace el equipo. Ahí los textos que nombran al proveedor
de pagos salen neutros (`pub(real, publico)` en `sim.js`; el sitio no lo nombra) y,
con el modo demo apagado, el servidor simulado paga solo ~5 s después del QR,
porque no hay panel lateral.

## Archivos

| Archivo | Contenido |
|---|---|
| `index.html` | Página: pantalla y panel de simulación |
| `sim.js` | Port de `ui.cpp`, `pagogotchi_app.ino`, `charges.cpp` y `storage.cpp` |
| `qr.js` | Codificador QR (modo byte, versiones 1 a 10) |
| `cuack.js` | Cuac de Gotchi (el `SAMPLE_QUACK` del equipo) en base64; lo genera `scripts/mascota/exportar_cuack_web.py` |
| `mascota/` | Hojas de 12 cuadros de 172 × 150 de cada animación |
