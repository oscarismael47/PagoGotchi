# Sitio TamaKodi: cuentas y simulador de la red

Continuación de la [décima prueba](../Experiments.md). Muestra cómo crecería
TamaKodi con muchos equipos, repetidores, gateways y un servidor propio.

> **Es una simulación.** No llama a Pey, no usa ningún token, no se conecta con
> las placas y los cobros no mueven dinero. Los códigos QR no se pueden escanear.

## Abrirlo

Solo necesita Python; no hay que instalar bibliotecas.

```powershell
py sitio_tamakodi/servidor.py
```

Abre `http://127.0.0.1:8100`. Para detenerlo, pulsa `Ctrl+C`. Con `--port` se
cambia el puerto.

## Secciones

| Sección | Qué hace |
|---|---|
| Red | Mapa de León con TamaKodi, repetidores, gateways y servidores |
| Cuentas | Registra y busca cuentas bancarias; cada una recibe un ID (`CTA-…`) |
| Equipos | Agrega y busca TamaKodi (`TK-…`) y enlaza cada uno con una cuenta |
| Cobros | Total cobrado en la red y por cuenta, y últimos cobros |

Un TamaKodi puede cobrar cuando está enlazado con una cuenta **activa**. Varios
equipos pueden compartir una cuenta.

## Usar el mapa

- **Moverte:** arrastra el mapa o usa las flechas.
- **Acercar:** rueda del ratón, dos dedos, `+` / `−` o los botones. **Centro**
  regresa al inicio y **Ciudad** muestra toda la red.
- Los TamaKodi **solo aparecen mientras hacen una transacción**, sin moverse, y
  desaparecen al terminar. Si buscas uno en espera, un círculo marca su lugar.
  De lejos se ven como puntos de color; al acercarte aparecen la mascota, su
  nombre y el monto.
- Las casillas de **Mostrar** ocultan o muestran TamaKodi, repetidores, gateways
  y servidores. La simulación sigue funcionando aunque no se vean.
- Toca un equipo, antena o servidor, o búscalo por ID o nombre, para ver qué
  hace.
- **TamaKodi simulados** (100 a 1500) y **Actividad** cambian la carga de la red.
  **Radio** permite cambiar ancho de banda, canales, alcances y pérdida.

## Cobros y pagos simulados

| Tipo | Qué ocurre | El cliente paga solo en |
|---|---|---|
| Código QR | La respuesta (520 bytes) llega en tres partes y se muestra el QR | 85 % de los casos, en 4 a 14 s |
| Por teléfono | Se envía la solicitud a un celular ficticio y se espera la aprobación | 75 %, en 6 a 25 s |
| Enlace de pago | Llega el enlace y se muestra como QR | 70 %, en 8 a 30 s |

Para cobrar a mano, elige un TamaKodi, el **tipo**, el monto y pulsa **Cobrar**.
Con **Simular pago** el cliente paga en ese momento. Si desmarcas **El cliente
paga solo**, solo se paga con ese botón y el equipo espera hasta 5 minutos; con
la opción marcada espera 90 segundos. Los tiempos son de la simulación.

El **enlace de pago** solo funciona en equipos de la cuenta principal
(`CTA-DEMO01`, el titular del token), porque Pey no permite indicar la cuenta que
recibe un enlace. Algunos equipos simulados comparten esa cuenta como puestos del
mismo negocio. Un cobro por QR o teléfono sin pagar vence a los 10 minutos; un
enlace queda pendiente.

Los tiempos y porcentajes del cliente son supuestos. Usa solo teléfonos
ficticios: el servidor guarda los últimos cuatro dígitos.

## Recorrido sugerido para mostrarlo

1. En **Red**, pulsa **Ciudad** para ver toda la red y luego **Centro**.
2. Busca `TK-0001`, pulsa **Cobrar** y observa la ruta y el QR; págalo con
   **Simular pago**. Repite por teléfono y con enlace.
3. Apaga un gateway cercano y revisa cómo cambia la ruta.
4. Busca `TK-0006` (sin cuenta): el servidor rechaza su cobro.
5. En **Cuentas**, registra una cuenta con la CLABE de ejemplo y apruébala.
6. En **Equipos**, enlázala con `TK-0006` y vuelve a cobrar.
7. En **Cobros**, comprueba el total de la red.

## Cómo funciona la red simulada

- La red se planea sola sobre las calles: 55 repetidores, 27 gateways y 6
  servidores de zona. Un repetidor queda a dos saltos o menos de un gateway.
- La solicitud avanza solo por los repetidores que la acercan a un gateway. Cada
  reintento permite un camino un salto más largo.
- Cada gateway entrega los mensajes a su servidor de zona, que consulta las
  cuentas en el servidor central (`servidor.py`).
- El servidor crea un solo cobro aunque la solicitud llegue por varios gateways
  o se reintente.
- La respuesta regresa por la ruta de la solicitud, en partes de hasta 200
  bytes. Si falta alguna, el equipo pide solo esa.
- El aviso de pago se repite si no se confirma; además, el equipo consulta cada
  cierto tiempo.
- Cada cobro usa uno de 8 canales. Los nodos escuchan antes de transmitir, y los
  mensajes que se enciman en un canal se pierden.

**Supuestos sin comprobar:** alcances, pérdidas, ubicación de antenas, y antenas
y gateways capaces de recibir los 8 canales a la vez (tus placas solo reciben
uno). El mapa no considera edificios, cerros ni interiores. Cada equipo se queda
en un lugar fijo.

La red es una propuesta: el firmware actual comunica **un** TamaKodi con **un**
gateway, sin repetidores ni servidor.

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

El firmware actual usa SF9, 125 kHz y 10 dBm, y **no se ha medido su alcance**.
El simulador empieza con 1.5 km hacia un TamaKodi y 3 km entre antenas. Es un
supuesto optimista para la ciudad, que exige antenas en alto; ambos valores se
pueden cambiar.

### Resultados del modelo

Veinte minutos simulados, actividad normal (un cobro por equipo cada 7 minutos
en promedio, unos tres de cada cuatro con QR y el resto casi todos por
teléfono), 1.5 y 3 km de alcance, 3 % de pérdida base:

| Configuración | Cobros entregados | Tiempo medio de entrega |
|---|---|---|
| 600 equipos, 500 kHz, 8 canales | 98 % | 11 s |
| 1000 equipos, 500 kHz, 8 canales | 95 % | 11 s |
| 1500 equipos, 500 kHz, 8 canales | 92 % | 13 s |
| 600 equipos, 125 kHz, 8 canales | 81 % | 20 s |
| 600 equipos, 500 kHz, 1 canal | 86 % | 12 s |
| 600 equipos, 500 kHz, actividad alta | 94 % | 12 s |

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
