# Preguntas posibles del jurado

Lista para ensayar. Las respuestas son cortas y se apoyan en lo que ya está
construido y verificado. Las marcadas con ⚠️ tienen un punto débil hoy: la
respuesta dice lo que sí hay y lo que falta, y conviene tener algo más
preparado antes de presentar.

Las preguntas con 🌐 también están en la sección "Preguntas frecuentes" del
[sitio público](sitio_pagogotchi_public/index.html).

## Negocio y mercado

### ¿Quién lo usaría y por qué no usa un celular con datos? 🌐
Vendedores de tianguis, mercados y ferias, y de zonas rurales o con cobertura
mala. Ahí los datos fallan o se agotan. Con PagoGotchi el equipo del vendedor no
necesita conexión; solo el gateway la necesita, y está diseñado para que uno
atienda a varios equipos (falta probarlo).

### ¿Cuánto cuesta cada equipo y cómo se gana dinero? ⚠️
Es el punto más débil: hay lista de componentes (placa Heltec V4, pantalla
táctil, microSD, bocina, batería, caja), pero no hay un costo por equipo ni un
modelo de ingresos definidos. **Pendiente:** calcular el costo de materiales y
decidir si se vende el equipo, se renta o se cobra por servicio.

### ¿Quién pone el gateway? ⚠️
Se necesita un Wi-Fi con internet donde poner el gateway, y un servidor. **Pendiente:** decidir si
lo pone el propio vendedor, un comercio ancla o una red comunitaria. Está
diseñado para compartirse entre varios equipos; falta probarlo.

### ¿Ya lo probó alguien que no sea el equipo? ⚠️
Hasta ahora, no hay pruebas con vendedores reales. Sí hay un cobro real
completo ($30.00): QR, pago con la app del banco, confirmación y "¡COBRADO!" en
el equipo, pasando por repetidor y gateway (video en el sitio).
**Pendiente:** hablar y probar con vendedores.

### ¿Por qué el equipo tiene una mascota? 🌐
Para que dé gusto usarlo todos los días. Gotchi, un patito blanco, come monedas
cuando cobras, sube de nivel con cada cobro (10 niveles) y pide cobros cuando
tiene hambre. Además propone una meta semanal de cobros según el historial.

### ¿Qué sigue?
Medir en campo la capacidad de la radio y el alcance en más entornos, probar con vendedores, definir
costo y modelo de negocio, y revisar los requisitos legales de la banda.

## Técnicas

### ¿Cómo trabajan juntos el PagoGotchi, el repetidor, el gateway y el servidor? 🌐
1. El vendedor teclea el monto; el equipo arma un mensaje pequeño, lo cifra con
   su clave y lo manda por radio (LoRa, 915 MHz) con un contador que no se
   repite.
2. El gateway lo oye directo o por un repetidor (hasta 3 saltos). Si dos
   repetidores lo oyen, el más lejano del equipo sale primero y el otro cancela
   su copia.
3. El gateway lo pasa al servidor por internet sin saber qué dice. El servidor
   usa la clave del equipo, descifra, revisa el contador (ignora copias) y pide
   el QR al proveedor de pagos.
4. El QR vuelve partido en pedazos cifrados; el equipo los junta y lo dibuja.
5. El cliente paga; el servidor consulta al proveedor de pagos y, al ver el pago,
   manda la confirmación cifrada; el equipo muestra "¡COBRADO!". Hasta entonces no se da por pagado.

### ¿Qué alcance tiene? ⚠️
En tres pruebas en zona urbana, con un repetidor, funcionó con 327, 365 y 689 m
en línea recta entre el gateway y el PagoGotchi; el salto más largo fue de 400 m
(mapas en el sitio). No es una distancia garantizada: depende de edificios,
paredes y altura de las antenas. **Pendiente:** medir otros entornos, buscar el
límite y comprobar un caso donde se confirme que el repetidor es necesario.

### ¿Cuántos equipos aguanta un solo canal? ⚠️
No está medido. Todos comparten una frecuencia y solo uno transmite a la vez.
Lo que hay es el diseño para repartir el canal: escuchar antes de hablar,
esperas al azar, límite por equipo y de tiempo en el aire en los repetidores, y
cancelación de copias. El simulador de red del sitio permite explorarlo.
**Pendiente:** prueba con varios equipos.

### ¿Qué pasa si el gateway se cae? ⚠️
Hoy hay un solo gateway y es un punto único de falla. No se pueden generar
cobros nuevos, pero el historial, los reportes y el marcado manual de cobros
siguen disponibles en el equipo. **Pendiente:** definir si habrá gateways de
respaldo.

### ¿Qué pasa si se corta la radio a media operación?
El equipo reintenta el envío (cada reintento con un contador nuevo). Un cobro
solo se da por pagado cuando llega la confirmación del banco.

### ¿Qué pasa si dos equipos hablan al mismo tiempo?
Cada pieza escucha el canal antes de transmitir y, si está ocupado, espera un
rato al azar. Si aun así chocan, el equipo reintenta. Los repetidores evitan
reenviar duplicados.

### ¿Cuánto tarda en aparecer el código QR? 🌐
Alrededor de 5 segundos en una prueba real, con las placas y el servidor
funcionando en una laptop. El tiempo depende de la conexión del gateway y del
banco.

### ¿Cuánto dura la batería? ⚠️
No está medido. **Pendiente:** medir consumo en uso y en reposo.

### ¿Funciona totalmente sin internet?
No para cobros nuevos, porque el banco vive en internet. Lo que se evita es que
cada vendedor necesite conexión: solo la necesitan el gateway y el servidor. El historial y los
reportes sí funcionan sin conexión.

### ¿Por qué LoRa y no Wi-Fi, Bluetooth o redes celulares? 
Wi-Fi y Bluetooth tienen poco alcance y necesitan infraestructura o
emparejamiento. Las redes celulares necesitan plan de datos y cobertura. LoRa
manda mensajes pequeños a gran distancia con muy poca energía, y los cobros solo
necesitan mensajes pequeños.

### ¿Dónde se guarda el historial? 🌐
En una tarjeta microSD dentro del equipo, así que se consulta sin conexión:
cobros, reportes y la meta semanal. No se guardan claves del banco.

### ¿Cómo se maneja el equipo? 🌐
Con una pantalla táctil a color de 3.5 pulgadas: se teclea el monto, se ve el
QR, el estado del cobro y a Gotchi, que además hace sonidos.

## Seguridad y legal

### ¿Es seguro lo que viaja por radio? 🌐
Los mensajes van cifrados de punta a punta con AES-CCM, con una clave distinta
por equipo. Cada mensaje lleva un contador, así que uno copiado se rechaza. El
gateway y los repetidores solo reenvían texto cifrado y no tienen claves.

### ¿Qué pasa si alguien intenta falsificar un cobro? 🌐
No puede: el servidor solo acepta mensajes cifrados con la clave de ese equipo,
y esa clave no viaja por el aire. Un mensaje inventado, alterado o copiado se
rechaza.

### ¿Qué pasa si roban o pierden el equipo? 🌐
Se desactiva desde el servidor, y el equipo no guarda claves del banco.

### ¿Qué pasa si se filtran las claves del servidor? ⚠️
El servidor guarda la clave de cada equipo, así que es la parte más sensible.
Un equipo comprometido se puede desactivar y reemplazar por otro con clave
nueva. **Pendiente:** definir cómo se protegen y respaldan las claves del
servidor en producción.

### ¿Es legal usar la banda de 915 MHz en México? ⚠️
**Pendiente de verificar** con la normativa vigente (banda, potencia y
requisitos de homologación) antes de presentar. No se debe afirmar sin
confirmarlo.

### ¿Quién responde por un cobro mal hecho? ⚠️
El sistema solo marca un cobro como pagado cuando el banco lo confirma, y
guarda el historial. La responsabilidad sobre la transferencia es del banco y de
CoDi; PagoGotchi no es un banco ni está afiliado a ninguno. **Pendiente:**
definir el alcance de la responsabilidad del proyecto.

### ¿Qué es CoDi? 🌐
La plataforma de cobros digitales del sistema financiero mexicano:
transferencias directas entre cuentas, con un código QR o una solicitud al
celular.
