# Sitio PagoGotchi: cuentas y simulador de la red

Continuación de la [décima prueba](../Experiments.md). Muestra cómo crecería
PagoGotchi con muchos equipos, repetidores, gateways y un servidor propio.

> **Es una simulación.** No llama a Pey, no usa ningún token, no se conecta con
> las placas y los cobros no mueven dinero. Los códigos QR no se pueden escanear.

## Abrirlo

Solo necesita Python; no hay que instalar bibliotecas.

```powershell
py sitio_pagogotchi_admin/servidor.py
```

Abre `http://127.0.0.1:8100`. Para detenerlo, pulsa `Ctrl+C`. Con `--port` se
cambia el puerto.

Para ponerlo en internet sin servidor, ver [Publicarlo](#publicarlo-sin-servidor).

## Secciones

| Sección | Qué hace |
|---|---|
| Red | Mapa de León con PagoGotchi, repetidores, gateways y servidores |
| Cuentas | Registra y busca cuentas bancarias; cada una recibe un ID (`CTA-…`) |
| Equipos | Agrega y busca PagoGotchi (`PG-…`), enlaza cada uno con una cuenta y muestra el nivel de su Gotchi |
| Cobros | Total cobrado en la red y por cuenta, y últimos cobros |

Un PagoGotchi puede cobrar cuando está enlazado con una cuenta **activa**. Varios
equipos pueden compartir una cuenta.

## Usar el mapa

- **Moverte:** arrastra el mapa o usa las flechas.
- **Acercar:** rueda del ratón, dos dedos, `+` / `−` o los botones. **Centro**
  regresa al inicio y **Ciudad** muestra toda la red.
- Los PagoGotchi **solo aparecen mientras hacen una transacción**, sin moverse, y
  desaparecen al terminar. Si buscas uno en espera, un círculo marca su lugar.
  De lejos se ven como puntos de color; al acercarte aparecen la mascota, su
  nombre y el monto.
- Las casillas de **Mostrar** ocultan o muestran PagoGotchi, repetidores, gateways
  y servidores. La simulación sigue funcionando aunque no se vean.
- Toca un equipo, antena o servidor, o búscalo por ID o nombre, para ver qué
  hace.
- **PagoGotchi simulados** (100 a 1500) y **Actividad** cambian la carga de la red.
  **Radio** permite cambiar ancho de banda, canales, alcances y pérdida.

## Gotchi, la mascota

Cada PagoGotchi se ve en el mapa como **Gotchi**, el pato blanco de la mascota,
con la pose de lo que hace el equipo:

| Estado | Pose |
|---|---|
| Espera el pago | De pie, de frente, con el monto en el globo |
| Pide el cobro | Corriendo, con ondas de radio |
| Cobro pagado | Con las alas arriba y una moneda |
| Falla o rechazo | De perfil, mirando a otro lado, con una cruz roja |

Gotchi es el mismo en todos los niveles; no cambia de forma. Su **nivel (1 a 10)**
sube con los cobros pagados del equipo, igual que en el firmware: se alcanza con
0, 1, 3, 6, 10, 15, 21, 28, 36 y 45 cobros. El panel del equipo y la tabla
**Equipos** muestran el nivel y cuántos cobros faltan para el siguiente. Las
imágenes están en `public/gotchi/` y son poses de
`scripts/mascota/Pato blanco animaciones/poses/`.

## Cobros y pagos simulados

| Tipo | Qué ocurre | El cliente paga en |
|---|---|---|
| Código QR | La respuesta (520 bytes) llega en tres partes y se muestra el QR | 85 % de los casos, en 4 a 14 s |
| Por teléfono | Se envía la solicitud a un celular ficticio y se espera la aprobación | 75 %, en 6 a 25 s |
| Enlace de pago | Llega el enlace y se muestra como QR | 70 %, en 8 a 30 s |

Los cobros y pagos ocurren solos: la página sirve para **observar** la red. El
equipo espera el pago 90 segundos (tiempo de la simulación). **Cobros
automáticos** detiene o reanuda la creación de cobros y **Actividad** cambia su
frecuencia.

El **enlace de pago** solo funciona en equipos de la cuenta principal
(`CTA-DEMO01`, el titular del token), porque Pey no permite indicar la cuenta que
recibe un enlace. Algunos equipos simulados comparten esa cuenta como puestos del
mismo negocio. Un cobro por QR o teléfono sin pagar vence a los 10 minutos; un
enlace queda pendiente.

Los tiempos y porcentajes del cliente son supuestos. Usa solo teléfonos
ficticios: el servidor guarda los últimos cuatro dígitos.

## Recorrido sugerido para mostrarlo

1. En **Red**, pulsa **Ciudad** para ver toda la red y luego **Centro**.
2. Toca un PagoGotchi que esté cobrando y observa el tipo de cobro, la ruta, la
   respuesta y el pago. Baja la **Velocidad** o pulsa **Pausar** para explicarlo.
3. Apaga un gateway cercano y revisa cómo cambian las rutas.
4. En **Cuentas**, registra una cuenta con la CLABE de ejemplo y apruébala.
5. En **Equipos**, enlázala con `PG-0006`, que empieza sin cuenta y por eso se
   rechazan sus cobros.
6. En **Cobros**, comprueba el total de la red.

## Cómo funciona la red simulada

- La red se planea sola sobre las calles: 55 repetidores, 27 gateways y 6
  servidores de zona. Un repetidor queda a dos saltos o menos de un gateway.
- La solicitud avanza solo por los repetidores que la acercan a un gateway. Cada
  reintento permite un camino un salto más largo.
- Cada gateway entrega los mensajes a su servidor de zona, que consulta las
  cuentas en el servidor central (`servidor.py`).
- El servidor crea un solo cobro aunque la solicitud llegue por varios gateways
  o se reintente.
- La respuesta regresa por la ruta de la solicitud, en partes de hasta 192
  bytes. Si falta alguna, el equipo pide solo esa.
- Las tramas miden como las del protocolo v3, que va cifrado con AES-CCM: 25
  bytes de cabecera, mensaje y etiqueta más los datos, hasta 219 bytes por parte
  de resultado. Los tamaños de las solicitudes, consultas y avisos salen de
  tramas medidas con las placas; el de los errores es un supuesto.
- El aviso de pago se repite si no se confirma; además, el equipo consulta cada
  cierto tiempo.
- Cada cobro usa uno de 8 canales. Los nodos escuchan antes de transmitir, y los
  mensajes que se enciman en un canal se pierden.

**Supuestos sin comprobar:** alcances, pérdidas, ubicación de antenas, y antenas
y gateways capaces de recibir los 8 canales a la vez (tus placas solo reciben
uno). El mapa no considera edificios, cerros ni interiores. Cada equipo se queda
en un lugar fijo.

**El repetidor real no sigue rutas.** El firmware reenvía toda trama que no haya
visto, con un salto menos (hasta 3), espera según la señal con que la oyó, se
calla si otro repetidor ya la reenvió, limita lo que reenvía por equipo y por
tiempo de aire, y escucha antes de transmitir. El simulador, en cambio, solo usa
los repetidores que acercan la solicitud a un gateway (hasta 4 saltos) y no
incluye esas reglas ni sus esperas, así que no sirve para medir el repetidor.

La red es una propuesta. Lo que ya existe se ha probado con **un** PagoGotchi,
**un** repetidor y **un** gateway, más un servidor propio con cobros reales de
Pey: [servidor_pagogotchi](../servidor_pagogotchi/README.md) y el
[repetidor](../arduino_code/pagogotchi_repetidor/README.md). Falta probar varios
PagoGotchi con un gateway, varios gateways y el alcance en más entornos. Este sitio no usa ese
servidor: tiene el suyo, con Pey simulado y otra base de datos.

## Publicarlo sin servidor

Está publicado en <https://oscarismael47.github.io/PagoGotchi/simulador/>: el flujo
`.github/workflows/pages.yml` copia `public/` junto al sitio público cada vez que
cambia en `main`.

El sitio también funciona como **archivos estáticos**. Si no encuentra
`servidor.py`, usa un respaldo dentro del navegador (`public/respaldo.js`) que
aplica las mismas reglas con cuentas, equipos, cobros y pagos ficticios. Los datos
viven en la memoria de cada pestaña: no se envían a ningún lado, no se guardan y
se pierden al recargar. Por eso la carpeta `public/` se puede publicar tal cual,
sin base de datos ni nada que proteger. El encabezado indica "Demostración en tu
navegador".

| Servicio | Cómo |
|---|---|
| Netlify o Cloudflare Pages | Publica la carpeta `sitio_pagogotchi_admin/public`, sin comando de compilación |
| GitHub Pages | En *Settings → Pages* elige *GitHub Actions* y sube `sitio_pagogotchi_admin/public` como artefacto de Pages |

Para probarlo así en tu computadora:

```powershell
py -m http.server 8000 --directory sitio_pagogotchi_admin/public
```

Ábrelo en `http://127.0.0.1:8000`. Con doble clic en `index.html` no funciona: el
navegador no deja leer `calles.json` desde un archivo.

Antes de publicarlo:

- Es una simulación pública: cualquiera la ve. Aunque el formulario de cuentas no
  envía nada, pide a los visitantes que usen solo cuentas de ejemplo.
- Los mosaicos del mapa se piden a `tile.openstreetmap.org` (en `mapa.js`), cuya
  [política de uso](https://operations.osmfoundation.org/policies/tiles/) no está
  pensada para sitios con mucho tráfico. Si esperas muchas visitas, cambia a un
  proveedor de mosaicos propio.
- **No publiques `servidor_pagogotchi`:** es otro servidor, con el token de Pey y
  las claves de los equipos.
- La página no nombra al proveedor de pagos, igual que el resto del sitio
  público: si agregas textos visibles, di «el proveedor de pagos».
- Si cambias una regla en `servidor.py`, cámbiala también en `respaldo.js` y
  corre `node --test sitio_pagogotchi_admin/pruebas_respaldo.js`.

## Mapa

Zona de 22 × 17 km que cubre casi toda la ciudad de León, Guanajuato. El fondo
son mosaicos de [OpenStreetMap](https://www.openstreetmap.org/copyright), que
requieren internet: su servidor recibe tu dirección IP y las zonas que miras. Sin
internet se ven las calles principales guardadas en `public/calles.json`
(© colaboradores de OpenStreetMap, licencia ODbL), sobre las que se ubican los
equipos. Las antenas y los servidores son ubicaciones propuestas; no hay nada
instalado.

## Alcance de LoRa

El alcance sí puede ser de kilómetros, pero depende sobre todo de la altura de
las antenas y de los obstáculos.

| Entorno | Alcance | Condiciones | Fuente |
|---|---|---|---|
| Ciudad densa | Cerca de 1 km estable; máximo 1.5 km; llega 70–80 % de los mensajes | Heltec V3, 915 MHz, SF9, 250 kHz, 14 dBm, receptor de 5 dBi a 4 m, nodo en un auto | [Estudio de rastreo vehicular][estudio] (sin revisión por pares) |
| Periferia con línea de vista | Cerca de 4.5 km; llega 78–98 % | Mismo equipo, receptor a 8 m | [Mismo estudio][estudio] |
| Cifra general del fabricante | Hasta 5 km en ciudad y 15 km o más en campo con línea de vista | No indica configuración | [Semtech][semtech] |

[estudio]: https://assets-eu.researchsquare.com/files/rs-9618739/v1/98e00dd9-a9d5-4666-bada-7f160821050c.pdf
[semtech]: https://www.semtech.com/uploads/technology/LoRa/lora-and-lorawan.pdf

El firmware actual usa SF9, 125 kHz y 10 dBm; en pruebas en zona urbana, con un
repetidor, llegó hasta 689 m en línea recta entre el gateway y el PagoGotchi
([resultados](../Experiments.md)).
El simulador empieza con 1.5 km hacia un PagoGotchi y 3 km entre antenas. Es un
supuesto optimista para la ciudad, que exige antenas en alto; ambos valores se
pueden cambiar. La página lo avisa en una nota sobre las estadísticas, junto con
la distancia medida (689 m): actualízala en `public/index.html` si se mide otra.

### Resultados del modelo

Veinte minutos simulados, promedio de tres corridas, actividad normal (un cobro
por equipo cada 7 minutos en promedio, unos tres de cada cuatro con QR y el resto
casi todos por teléfono), 1.5 y 3 km de alcance, 3 % de pérdida base, con los
tamaños de trama del protocolo v3:

| Configuración | Cobros entregados | Tiempo medio de entrega |
|---|---|---|
| 600 equipos, 500 kHz, 8 canales | 97 % | 10 s |
| 1000 equipos, 500 kHz, 8 canales | 95 % | 12 s |
| 1500 equipos, 500 kHz, 8 canales | 91 % | 14 s |
| 600 equipos, 125 kHz, 8 canales | 81 % | 20 s |
| 600 equipos, 500 kHz, 1 canal | 87 % | 13 s |
| 600 equipos, 500 kHz, actividad alta | 94 % | 12 s |

Se repiten sin navegador (necesita Node.js) con, por ejemplo,
`node sitio_pagogotchi_admin/modelo.js 600 500000 8 normal` (equipos, ancho de banda
en Hz, canales y actividad `baja`, `normal` o `alta`).

El límite principal son los gateways: mientras transmiten no pueden escuchar.
Ayudan más gateways, mensajes más cortos en el aire y varios canales. La
simulación usa los mismos alcances con 125 y 500 kHz; en la realidad, 500 kHz
llega menos lejos.

### Normas en México (por revisar)

La [Disposición Técnica IFT-008-2015][norma] regula en 902–928 MHz los equipos
de espectro disperso: con salto de frecuencia (en canales menores de 250 kHz,
más de 50 canales, hasta 0.4 s en cada uno y 1 W), con modulación digital
(ancho mínimo de 500 kHz y hasta 1 W) o híbridos, y pide homologarlos.
El firmware actual usa **un solo canal de 125 kHz**, que no corresponde a
ninguna de esas modalidades. No se revisó el documento completo, cambios
posteriores ni otras reglas aplicables, y esto no es una asesoría legal.

Por eso el simulador empieza con **500 kHz**, como propuesta. Falta confirmar que
cumpla todas las condiciones de la norma y medir cuánto alcance se pierde.

[norma]: https://sidof.segob.gob.mx/notas/docFuente/5411997

## Archivos

| Archivo | Responsabilidad |
|---|---|
| `servidor.py` | API, base de datos y entrega de la página |
| `public/sim.js` | Planeación de la red, radio, nodos y cobros (no usa el navegador) |
| `public/calles.json` | Calles principales de León (se genera con `descargar_calles.py`) |
| `public/mapa.js` | Dibujo del mapa |
| `public/app.js` | Panel de administración e interacción |
| `public/respaldo.js` | Servidor dentro del navegador, para publicar el sitio sin servidor |
| `pruebas_respaldo.js` | Pruebas de `respaldo.js` (necesita Node.js) |
| `public/gotchi/` | Poses de Gotchi, el pato blanco, que se ven en el mapa |
| `modelo.js` | Corre la simulación sin navegador y muestra entrega y tiempos (necesita Node.js) |
