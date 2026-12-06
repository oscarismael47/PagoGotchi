// La voz de Gotchi, un pato, sale de una tarea propia: cuacs grabados (ver
// quack_samples.h) que se tocan mas rapido o mas lento para cambiar su tono, y
// campanitas de moneda generadas por codigo. Todo vive en la memoria del
// programa: no usa la microSD, que comparte bus con la pantalla.
#include "audio.h"

#include <ESP_I2S.h>
#include <math.h>

#include "config.h"
#include "quack_samples.h"

namespace {

constexpr uint32_t SAMPLE_RATE = 22050;
constexpr size_t BLOCK_FRAMES = 128;
constexpr uint16_t TABLE_SIZE = 512;  // potencia de 2
// Pico de cada nivel de volumen (maximo posible: 32767).
constexpr int16_t VOLUMES[AUDIO_MAX_LEVEL + 1] = {0,    1800,  4000,
                                                  8000, 14000, 24000};

enum class Tone : uint8_t {
  REST,
  BELL,  // campanita: golpe rapido que se desvanece
  SAMPLE  // cuac grabado; from y to son la velocidad (100 = la original)
};

enum class Voice : uint8_t { QUACK, ERROR, WHINE };

struct Note {
  uint16_t from;  // Hz al empezar (o velocidad en %); si cambia, se desliza
  uint16_t to;    // Hz (o velocidad en %) al terminar
  uint16_t ms;
  Tone tone;
  Voice voice;
};

constexpr Note rest(uint16_t ms) {
  return {0, 0, ms, Tone::REST, Voice::QUACK};
}
constexpr Note bell(uint16_t hz, uint16_t ms) {
  return {hz, hz, ms, Tone::BELL, Voice::QUACK};
}
constexpr uint32_t LENGTHS[] = {SAMPLE_QUACK_LEN, SAMPLE_ERROR_LEN,
                                SAMPLE_WHINE_LEN};
// Un cuac grabado entero, de la velocidad `from` % a la `to` %: a mas
// velocidad, mas agudo y mas corto.
constexpr Note voice(Voice which, uint16_t from, uint16_t to) {
  return {from, to,
          static_cast<uint16_t>(LENGTHS[static_cast<uint8_t>(which)] * 200000ULL /
                                (SAMPLE_RATE * (from + to))),
          Tone::SAMPLE, which};
}
constexpr Note quack(uint16_t from, uint16_t to) {
  return voice(Voice::QUACK, from, to);
}
constexpr Note whine(uint16_t from, uint16_t to) {
  return voice(Voice::WHINE, from, to);
}

struct Sound {
  const char* name;
  uint8_t priority;  // 1 tecla, 2 mascota, 3 avisos, 4 dinero
  uint8_t gain;      // porcentaje del volumen elegido
  const Note* notes;
  uint8_t count;
};

// cuac chiquito
const Note KEY_NOTES[] = {quack(190, 170)};
// "cuac, cuac!" (la pantalla de inicio salta al ritmo de estos dos)
const Note HELLO_NOTES[] = {quack(100, 100), rest(90), quack(108, 108)};
const Note WAKE_NOTES[] = {quack(115, 125), rest(60), quack(130, 145)};
// bostezo
const Note SLEEP_NOTES[] = {quack(90, 100), whine(78, 52)};
// quejidos
const Note HUNGRY_NOTES[] = {whine(105, 90), rest(120), whine(95, 80)};
const Note LOVE_NOTES[] = {quack(115, 125), rest(50), quack(125, 140),
                           rest(40), bell(2349, 220)};
// "cuac?"
const Note ASK_NOTES[] = {quack(100, 100), rest(60), quack(95, 150)};
const Note SAVED_NOTES[] = {bell(1319, 80), bell(1976, 200), rest(30),
                            quack(160, 150)};
const Note QR_READY_NOTES[] = {bell(1047, 90), bell(1319, 90),
                               bell(1568, 90), bell(2093, 220), rest(30),
                               quack(120, 110)};
// algo que sale volando
const Note SENT_NOTES[] = {quack(85, 170), rest(40), bell(1976, 200)};
const Note NOT_YET_NOTES[] = {quack(88, 88), rest(80), quack(88, 88)};
// moneda y festejo
const Note PAID_NOTES[] = {bell(1976, 80), bell(2637, 340), rest(40),
                           quack(112, 112), rest(50), quack(125, 140)};
const Note LEVEL_UP_NOTES[] = {
    bell(1976, 70), bell(2637, 180), rest(60),       bell(1047, 80),
    bell(1319, 80), bell(1568, 80),  bell(2093, 80), bell(1568, 80),
    bell(2093, 200), rest(50), quack(110, 110), rest(50), quack(125, 150)};
const Note GOAL_NOTES[] = {
    bell(1976, 70),  bell(2637, 180), rest(60),        bell(1568, 120),
    bell(1568, 120), bell(1568, 120), bell(2093, 300), rest(50),
    quack(110, 110), rest(40), quack(120, 120), rest(40), quack(130, 160)};
const Note PENDING_NOTES[] = {bell(1175, 130), bell(988, 220), rest(30),
                              quack(90, 85)};
const Note CANCELED_NOTES[] = {whine(110, 95), rest(60), quack(78, 70)};
const Note EXPIRED_NOTES[] = {whine(100, 88), rest(90), whine(85, 65)};
// "uh-oh": el aviso de error grabado, con sus dos cuacs
const Note ERROR_NOTES[] = {voice(Voice::ERROR, 100, 100)};

#define SOUND(name, priority, gain, notes) \
  {name, priority, gain, notes, sizeof(notes) / sizeof(notes[0])}

// En el mismo orden que Sfx.
const Sound SOUNDS[] = {
    SOUND("tecla", 1, 55, KEY_NOTES),
    SOUND("saludo", 2, 100, HELLO_NOTES),
    SOUND("despierta", 2, 100, WAKE_NOTES),
    SOUND("duerme", 2, 70, SLEEP_NOTES),
    SOUND("hambre", 2, 100, HUNGRY_NOTES),
    SOUND("caricia", 2, 100, LOVE_NOTES),
    SOUND("pregunta", 2, 90, ASK_NOTES),
    SOUND("guardado", 2, 90, SAVED_NOTES),
    SOUND("qr listo", 3, 100, QR_READY_NOTES),
    SOUND("solicitud enviada", 3, 100, SENT_NOTES),
    SOUND("sin pago", 2, 80, NOT_YET_NOTES),
    SOUND("pagado", 4, 100, PAID_NOTES),
    SOUND("subio de nivel", 4, 100, LEVEL_UP_NOTES),
    SOUND("meta cumplida", 4, 100, GOAL_NOTES),
    SOUND("pendiente", 2, 90, PENDING_NOTES),
    SOUND("cancelado", 2, 90, CANCELED_NOTES),
    SOUND("vencido", 3, 90, EXPIRED_NOTES),
    SOUND("error", 3, 100, ERROR_NOTES),
};
static_assert(sizeof(SOUNDS) / sizeof(SOUNDS[0]) ==
                  static_cast<size_t>(Sfx::COUNT),
              "Falta un sonido en la tabla.");

I2SClass i2s;
QueueHandle_t queue = nullptr;
volatile uint8_t volume = DEFAULT_VOLUME;
volatile uint8_t playingPriority = 0;  // 0 = en silencio
float sine[TABLE_SIZE];

// phase va de 0 a 1; los armonicos dan cuerpo y suman como maximo 1.
float wave(float phase, Tone tone) {
  const uint16_t i = static_cast<uint16_t>(phase * TABLE_SIZE);
  const float base = sine[i & (TABLE_SIZE - 1)];
  const float second = sine[(i * 2) & (TABLE_SIZE - 1)];
  if (tone == Tone::BELL) {
    const float third = sine[(i * 3) & (TABLE_SIZE - 1)];
    return 0.72f * base + 0.18f * second + 0.10f * third;
  }
  return 0.82f * base + 0.18f * second;
}

const int16_t* const SAMPLES[] = {SAMPLE_QUACK, SAMPLE_ERROR, SAMPLE_WHINE};

// Cuac grabado en la posicion `at` (en muestras, con decimales).
float sampleAt(Voice which, float at) {
  const uint8_t index = static_cast<uint8_t>(which);
  const uint32_t whole = static_cast<uint32_t>(at);
  if (whole + 1 >= LENGTHS[index]) return 0;
  const float a = static_cast<int16_t>(pgm_read_word(&SAMPLES[index][whole]));
  const float b =
      static_cast<int16_t>(pgm_read_word(&SAMPLES[index][whole + 1]));
  return (a + (b - a) * (at - whole)) / 32768.0f;
}

// Forma del volumen de una nota: empieza y termina en cero para no chasquear.
float envelope(Tone tone, uint32_t n, uint32_t total) {
  const uint32_t left = total - 1 - n;
  const bool isBell = tone == Tone::BELL;
  const uint32_t attack = SAMPLE_RATE * 3 / 1000;
  const uint32_t release =
      isBell ? SAMPLE_RATE * 10 / 1000
             : tone == Tone::SAMPLE ? SAMPLE_RATE * 4 / 1000
                                    : max<uint32_t>(total * 35 / 100, 1);
  float level = isBell ? expf(-3.0f * n / total) : 1.0f;
  if (n < attack) level *= static_cast<float>(n) / attack;
  if (left < release) {
    const float x = static_cast<float>(left) / release;
    level *= x * x * (3.0f - 2.0f * x);  // salida redondeada
  }
  return level;
}

// Devuelve false si hay otro sonido esperando o si fallo la escritura.
bool playNote(const Note& note, uint8_t gain) {
  static int16_t block[BLOCK_FRAMES * 2];
  const uint32_t total = SAMPLE_RATE * note.ms / 1000;
  float phase = 0;
  float position = 0;  // en muestras del cuac grabado
  for (uint32_t done = 0; done < total;) {
    // Si llega otro sonido, este bloque se apaga poco a poco y termina.
    const bool interrupted = uxQueueMessagesWaiting(queue) > 0;
    const size_t frames = min<uint32_t>(BLOCK_FRAMES, total - done);
    const float peak = VOLUMES[volume] * gain / 100.0f;
    for (size_t i = 0; i < frames; ++i, ++done) {
      float value = 0;
      if (note.tone != Tone::REST) {
        const float progress = static_cast<float>(done) / total;
        const float hz = note.from + (note.to - note.from) * progress;
        if (note.tone == Tone::SAMPLE) {
          value = sampleAt(note.voice, position) *
                  envelope(note.tone, done, total);
          position += hz / 100.0f;  // la velocidad cambia el tono
        } else {
          value = wave(phase, note.tone) * envelope(note.tone, done, total);
        }
        phase += hz / SAMPLE_RATE;
        if (phase >= 1.0f) phase -= 1.0f;
      }
      if (interrupted) value *= 1.0f - static_cast<float>(i) / frames;
      const int16_t sample = static_cast<int16_t>(value * peak);
      block[i * 2] = sample;
      block[i * 2 + 1] = sample;
    }
    const size_t bytes = frames * 2 * sizeof(int16_t);
    if (i2s.write(reinterpret_cast<const uint8_t*>(block), bytes) != bytes ||
        interrupted) {
      return false;
    }
  }
  return true;
}

void audioTask(void*) {
  uint8_t index = 0;
  for (;;) {
    if (xQueueReceive(queue, &index, portMAX_DELAY) != pdTRUE) continue;
    const Sound& sound = SOUNDS[index];
    playingPriority = sound.priority;
    for (uint8_t i = 0; i < sound.count; ++i) {
      if (!playNote(sound.notes[i], sound.gain)) break;
    }
    playingPriority = 0;
  }
}

}  // namespace

bool audioBegin() {
  for (uint16_t i = 0; i < TABLE_SIZE; ++i) {
    sine[i] = sinf(2.0f * PI * i / TABLE_SIZE);
  }
  i2s.setPins(AUDIO_BCLK_PIN, AUDIO_LRC_PIN, AUDIO_DIN_PIN);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                 I2S_SLOT_MODE_STEREO)) {
    return false;
  }
  queue = xQueueCreate(1, sizeof(uint8_t));
  // Prioridad mayor que loop() y el teclado: dibujar no corta el sonido.
  if (queue && xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 3,
                                       nullptr, 1) != pdPASS) {
    vQueueDelete(queue);
    queue = nullptr;
  }
  return queue != nullptr;
}

bool audioReady() { return queue != nullptr; }

void audioSetVolume(uint8_t level) {
  volume = min(level, AUDIO_MAX_LEVEL);
}

void audioPlay(Sfx sfx) {
  if (!queue || !volume) return;
  const uint8_t index = static_cast<uint8_t>(sfx);
  const uint8_t priority = SOUNDS[index].priority;
  uint8_t waiting = 0;
  if (priority < playingPriority) return;
  if (xQueuePeek(queue, &waiting, 0) == pdTRUE &&
      SOUNDS[waiting].priority > priority) {
    return;
  }
  xQueueOverwrite(queue, &index);
}

const char* audioName(Sfx sfx) {
  return SOUNDS[static_cast<uint8_t>(sfx)].name;
}
