# PagoGotchi

**Un vendedor sin internet cobra el monto exacto con CoDi y sabe en el momento
que le pagaron.**

## El problema

En mercados, tianguis, ferias y zonas con poca cobertura, los datos del vendedor
fallan o se agotan. Un QR impreso permite recibir el pago, pero el cliente escribe
el monto y el vendedor no puede confirmar que le llegó.

## La solución

PagoGotchi es un cobrador de bolsillo con pantalla táctil que se comunica por
radio LoRa con un gateway que sí tiene internet. El puesto no necesita Wi-Fi ni
datos; el cliente paga con la app de su banco, con su propia conexión.

El vendedor escribe el monto, el equipo muestra el QR, el cliente lo escanea y
paga, y PagoGotchi muestra "¡COBRADO!". Además guarda el historial, muestra
reportes y propone una meta semanal de cobros. Gotchi, un pato blanco que vive en
el equipo, celebra cada venta y sube de nivel con los cobros pagados.

## Cómo usa el API de pey

Un servidor propio es el único que guarda el token y llama al API:

- `POST /codi/qr`: genera el cobro con código QR.
- `POST /codi/pn`: envía el cobro al celular del cliente.
- `POST /payment-link/create`: crea un enlace de pago.
- `GET /transaction/...` y `GET /payment-link/{id}`: consultan el estado. Cuando
  el cobro está pagado, el servidor avisa por radio al equipo, que responde
  confirmando que recibió el aviso.
- `GET /transaction/api-key`: concilia los pagos registrados con los del equipo.

Los mensajes entre el equipo y el servidor van cifrados con AES-CCM, con una clave
distinta por equipo. El gateway y el repetidor no tienen claves ni el token.

## Lo que está probado

- Cobro real por QR de punta a punta, con pago y aviso en el equipo, también a
  través de un repetidor de radio.
- Cobro por teléfono, enlaces de pago y conciliación, probados con cobros reales.
- Pruebas de distancia en zona urbana, con repetidor: hasta 689 m en línea recta
  entre el gateway y PagoGotchi. No es un alcance garantizado.

## Qué construimos

El hardware y el software se construyeron durante el Hackatón: el equipo de mano
(Heltec ESP32 LoRa 32 V4, pantalla, microSD, audio y batería), el gateway, el
repetidor, el protocolo cifrado, el servidor, el sitio público y un simulador de
la red.

## Para quién y qué sigue

Para vendedores ambulantes y de mercado, ferias y comunidades con mala señal. Un
gateway puede compartirse entre varios puestos. Sigue probar con vendedores, medir
el alcance en otros entornos, atender varios equipos a la vez y definir costos.

Demo y video: <https://oscarismael47.github.io/PagoGotchi/>
