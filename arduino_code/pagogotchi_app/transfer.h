// Recibe por el puerto serie los archivos de la mascota y los guarda en la
// microSD. Lo usa scripts/mascota/enviar.py.
#pragma once

// Se llama despues de leer la letra `F`. Espera la linea
// "<nombre>.pgc <bytes> <crc32 en hexadecimal>" y luego los datos en bloques de
// 4096 bytes, uno por cada respuesta. Solo escribe en la carpeta de la mascota.
// Si `allowed` es false, lee la linea y rechaza el envio.
void transferReceive(bool allowed);
