// Gotchi, el pollito: reproduce las animaciones guardadas en la microSD, un
// cuadro a la vez. Las genera scripts/mascota/exportar.py, donde se describe el
// formato. Si faltan, pet.cpp dibuja la mascota anterior.
#pragma once

#include <TFT_eSPI.h>

constexpr char CLIPS_DIR[] = "/pagogotchi/mascota";

enum class Clip : uint8_t {
  // Del cobro y la caricia.
  IDLE,
  SLEEP,
  LOVE,
  PAY,
  EVOLVE,
  // De cada pantalla.
  AMOUNT,
  PHONE,
  READ,
  CHART,
  TOOLS,
  SIGN,
  SEARCH,
  // De otros estados.
  HUNGRY,
  ERROR,
  UNPAID,
  // Al encender.
  HELLO
};

// Reserva la memoria para leer y descomprimir.
bool clipsBegin();
// Suelta el archivo abierto: antes de volver a montar la tarjeta o de cambiar
// los archivos.
void clipsClose();
void clipsSetLevel(uint8_t level);  // cambiar de nivel corta lo que se vea
// Reproduce una vez cobro, caricia, error o sin pago. Nada interrumpe una
// evolucion, y solo otro cobro interrumpe un cobro.
void clipsPlay(Clip clip);
// Cobro con la forma de `from` y evolucion a la del nivel actual. Devuelve en
// cuantos ms aparece la forma nueva, o 0 si faltan los archivos.
uint32_t clipsEvolve(uint8_t from);
// Dibuja un cuadro concreto de una animacion del nivel indicado.
bool clipsDrawFrame(TFT_eSprite& sprite, uint8_t level, Clip clip,
                    uint16_t frame);
// Dibuja el cuadro que toca en un sprite de 16 bits de PET_W x PET_H. `base`
// se repite cuando no hay nada reproduciendose; si falta su archivo se usa el
// reposo. Devuelve false si no se pudo leer.
bool clipsDraw(TFT_eSprite& sprite, uint32_t now, Clip base);
