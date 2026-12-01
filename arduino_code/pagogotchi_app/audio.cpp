// La voz de Gotchi se genera por codigo en una tarea propia: ondas suaves con
// campanitas, pios que se deslizan y trinos. No usa archivos ni la microSD, que
// comparte bus con la pantalla.
#include "audio.h"

#include <ESP_I2S.h>
#include <math.h>

#include "config.h"

namespace {

constexpr uint32_t SAMPLE_RATE = 22050;
constexpr size_t BLOCK_FRAMES = 128;
constexpr uint16_t TABLE_SIZE = 512;  // potencia de 2
constexpr float TRILL_HZ = 18.0f;
constexpr float TRILL_DEPTH = 0.05f;  // fraccion de la frecuencia
// Pico de cada nivel de volumen (maximo posible: 32767).
constexpr int16_t VOLUMES[AUDIO_MAX_LEVEL + 1] = {0,    1800,  4000,
                                                  8000, 14000, 24000};

enum class Tone : uint8_t {
  REST,
  BELL,  // campanita: golpe rapido que se desvanece
  PEEP,  // pio de la mascota: entra y sale suave
  TRILL  // pio con vibrato
};

struct Note {
  uint16_t from;  // Hz al empezar
  uint16_t to;    // Hz al terminar: si cambia, el tono se desliza
  uint16_t ms;
  Tone tone;
};

constexpr Note rest(uint16_t ms) { return {0, 0, ms, Tone::REST}; }
constexpr Note bell(uint16_t hz, uint16_t ms) {
  return {hz, hz, ms, Tone::BELL};
}
constexpr Note peep(uint16_t from, uint16_t to, uint16_t ms) {
  return {from, to, ms, Tone::PEEP};
}
constexpr Note trill(uint16_t from, uint16_t to, uint16_t ms) {
  return {from, to, ms, Tone::TRILL};
}

struct Sound {
  const char* name;
  uint8_t priority;  // 1 tecla, 2 mascota, 3 avisos, 4 dinero
  uint8_t gain;      // porcentaje del volumen elegido
  const Note* notes;
  uint8_t count;
};

// "plop"
const Note KEY_NOTES[] = {peep(750, 1250, 40)};
// campanitas y "pi-pio!"
const Note HELLO_NOTES[] = {bell(1047, 90),  bell(1319, 90),
                            bell(1568, 130), rest(60),
                            peep(1000, 1500, 70), rest(40),
                            peep(1300, 2300, 170)};
const Note WAKE_NOTES[] = {peep(800, 1300, 90), rest(50),
                           peep(1200, 2100, 150)};
// bostezo
const Note SLEEP_NOTES[] = {peep(800, 1200, 200), peep(1200, 560, 480)};
// quejidos
const Note HUNGRY_NOTES[] = {trill(1200, 900, 240), rest(80),
                             trill(1100, 720, 360)};
const Note LOVE_NOTES[] = {peep(1100, 1700, 90), rest(30),
                           trill(1500, 1950, 420), bell(2349, 200)};
// "mm?"
const Note ASK_NOTES[] = {peep(950, 900, 90), rest(40),
                          peep(950, 1650, 160)};
const Note SAVED_NOTES[] = {bell(1319, 80), bell(1976, 240)};
const Note QR_READY_NOTES[] = {bell(1047, 90), bell(1319, 90),
                               bell(1568, 90), bell(2093, 300)};
// algo que sale volando
const Note SENT_NOTES[] = {peep(700, 2000, 200), rest(50), bell(1976, 200)};
const Note NOT_YET_NOTES[] = {peep(950, 860, 100), rest(60),
                              peep(950, 860, 100)};
// moneda y grito de alegria
const Note PAID_NOTES[] = {bell(1976, 80), bell(2637, 380), rest(40),
                           peep(1200, 1900, 80), rest(30),
                           peep(1500, 2500, 160)};
const Note LEVEL_UP_NOTES[] = {
    bell(1976, 70), bell(2637, 180), rest(60),       bell(1047, 80),
    bell(1319, 80), bell(1568, 80),  bell(2093, 80), bell(1568, 80),
    bell(2093, 220), trill(1700, 2400, 360)};
const Note GOAL_NOTES[] = {
    bell(1976, 70),  bell(2637, 180), rest(60),        bell(1568, 120),
    bell(1568, 120), bell(1568, 120), bell(2093, 320), rest(40),
    peep(1300, 2100, 90), peep(1500, 2500, 90), trill(1900, 2300, 300)};
const Note PENDING_NOTES[] = {bell(1175, 130), bell(988, 260)};
const Note CANCELED_NOTES[] = {peep(1300, 900, 150), rest(40),
                               peep(1000, 650, 220)};
const Note EXPIRED_NOTES[] = {peep(1150, 920, 180), rest(60),
                              peep(980, 780, 180),  rest(60),
                              trill(850, 580, 400)};
// "uh-oh"
const Note ERROR_NOTES[] = {peep(950, 920, 140), rest(70),
                            peep(720, 620, 280)};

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

// Forma del volumen de una nota: empieza y termina en cero para no chasquear.
float envelope(Tone tone, uint32_t n, uint32_t total) {
  const uint32_t left = total - 1 - n;
  const bool isBell = tone == Tone::BELL;
  const uint32_t attack = SAMPLE_RATE * (isBell ? 3 : 10) / 1000;
  const uint32_t release =
      isBell ? SAMPLE_RATE * 10 / 1000 : max<uint32_t>(total * 35 / 100, 1);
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
  for (uint32_t done = 0; done < total;) {
    // Si llega otro sonido, este bloque se apaga poco a poco y termina.
    const bool interrupted = uxQueueMessagesWaiting(queue) > 0;
    const size_t frames = min<uint32_t>(BLOCK_FRAMES, total - done);
    const float peak = VOLUMES[volume] * gain / 100.0f;
    for (size_t i = 0; i < frames; ++i, ++done) {
      float value = 0;
      if (note.tone != Tone::REST) {
        const float progress = static_cast<float>(done) / total;
        float hz = note.from + (note.to - note.from) * progress;
        if (note.tone == Tone::TRILL) {
          const float cycles = TRILL_HZ * done / SAMPLE_RATE;
          const uint16_t at = static_cast<uint16_t>(cycles * TABLE_SIZE);
          hz *= 1.0f + TRILL_DEPTH * sine[at & (TABLE_SIZE - 1)];
        }
        value = wave(phase, note.tone) * envelope(note.tone, done, total);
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
