#include "clips.h"

#include <SD.h>
#include <esp_heap_caps.h>
#include <miniz.h>  // descompresor incluido en la ROM del ESP32-S3

#include "config.h"
#include "storage.h"

namespace {

constexpr size_t PIXELS = static_cast<size_t>(PET_W) * PET_H;
constexpr size_t MAX_PACKED = PIXELS + 1024;  // un cuadro comprimido
constexpr uint16_t MAX_FRAMES = 200;
constexpr uint16_t MAX_COLORS = 128;
constexpr uint8_t TOP_LEVEL = 10;
constexpr uint32_t RETRY_MS = 10000;  // tras un archivo que no se pudo leer
// En el mismo orden que Clip.
const char* const FILE_NAMES[] = {
    "reposo", "sueno",    "caricia", "cobro",    "nivel",
    "monto",  "telefono", "leyendo", "reportes", "ajustes",
    "qr",     "buscando", "hambre",  "error",    "sinpago"};
constexpr uint8_t CLIP_COUNT = sizeof(FILE_NAMES) / sizeof(FILE_NAMES[0]);
static_assert(CLIP_COUNT == static_cast<uint8_t>(Clip::UNPAID) + 1,
              "Falta el nombre de una animacion.");

struct __attribute__((packed)) Header {
  char magic[4];
  uint16_t width, height, colors, frames, frameMs, mark;
};

// `level` solo importa en la subida de nivel: lleva el numero escrito.
struct Step {
  Clip clip;
  uint8_t level;
};

tinfl_decompressor* inflater = nullptr;
uint8_t* indices = nullptr;
uint8_t* packed = nullptr;

// Archivo abierto.
File file;
Header header = {};
uint16_t palette[MAX_COLORS];  // con los bytes invertidos, como el sprite
uint32_t offsets[MAX_FRAMES + 1];
uint32_t dataStart = 0;
int openKey = -1;
int decoded = -1;  // cuadro que ya esta descomprimido
int failedKey = -1;
uint32_t failedAt = 0;

// Lo que se esta reproduciendo; sin pasos se ve el reposo.
uint8_t level = 1;
Step steps[2];
uint8_t stepCount = 0;
uint8_t stepIndex = 0;
uint32_t stepStart = 0;

void closeFile() {
  if (file) file.close();
  openKey = -1;
  decoded = -1;
}

bool fail(int key) {
  closeFile();
  failedKey = key;
  failedAt = millis();
  return false;
}

bool readExactly(void* out, size_t size) {
  return file.read(static_cast<uint8_t*>(out), size) == size;
}

// El pato es el mismo en todos los niveles: solo la subida tiene un archivo
// por nivel.
bool open(Clip clip, uint8_t wanted = 0) {
  if (clip != Clip::LEVEL_UP) wanted = 0;
  const int key = wanted * CLIP_COUNT + static_cast<int>(clip);
  if (key == openKey) return true;
  if (!indices || !storageReady()) return false;
  if (key == failedKey && millis() - failedAt < RETRY_MS) return false;
  closeFile();

  char path[64];
  if (clip == Clip::LEVEL_UP) {
    snprintf(path, sizeof(path), "%s/nivel_%02u.pgc", CLIPS_DIR, wanted);
  } else {
    snprintf(path, sizeof(path), "%s/%s.pgc", CLIPS_DIR,
             FILE_NAMES[static_cast<int>(clip)]);
  }
  // Sin preguntar antes si existe: cada busqueda en la carpeta toma tiempo.
  file = SD.open(path, FILE_READ);
  if (!file || !readExactly(&header, sizeof(header)) ||
      memcmp(header.magic, "PGC1", 4) != 0 || header.width != PET_W ||
      header.height != PET_H || !header.colors || header.colors > MAX_COLORS ||
      !header.frames || header.frames > MAX_FRAMES || !header.frameMs ||
      header.mark >= header.frames ||
      !readExactly(palette, header.colors * sizeof(palette[0])) ||
      !readExactly(offsets, (header.frames + 1) * sizeof(offsets[0]))) {
    return fail(key);
  }
  for (uint16_t i = 0; i < header.frames; ++i) {
    if (offsets[i + 1] <= offsets[i] ||
        offsets[i + 1] - offsets[i] > MAX_PACKED) {
      return fail(key);
    }
  }
  for (uint16_t i = 0; i < MAX_COLORS; ++i) {
    palette[i] = i < header.colors ? __builtin_bswap16(palette[i]) : 0;
  }
  dataStart = file.position();
  openKey = key;
  return true;
}

bool unpack(uint16_t frame) {
  if (frame == decoded) return true;
  const size_t size = offsets[frame + 1] - offsets[frame];
  if (!file.seek(dataStart + offsets[frame]) || !readExactly(packed, size)) {
    return fail(openKey);
  }
  size_t input = size;
  size_t output = PIXELS;
  tinfl_init(inflater);
  if (tinfl_decompress(inflater, packed, &input, indices, indices, &output,
                       TINFL_FLAG_PARSE_ZLIB_HEADER |
                           TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) !=
          TINFL_STATUS_DONE ||
      output != PIXELS) {
    return fail(openKey);
  }
  decoded = frame;
  return true;
}

bool show(TFT_eSprite& sprite, uint16_t frame) {
  uint16_t* pixels = static_cast<uint16_t*>(sprite.getPointer());
  if (!pixels || !unpack(frame)) return false;
  for (size_t i = 0; i < PIXELS; ++i) {
    pixels[i] = palette[indices[i] % MAX_COLORS];
  }
  return true;
}

bool playing(Clip clip) {
  for (uint8_t i = stepIndex; i < stepCount; ++i) {
    if (steps[i].clip == clip) return true;
  }
  return false;
}

}  // namespace

bool clipsBegin() {
  inflater = static_cast<tinfl_decompressor*>(
      heap_caps_malloc(sizeof(tinfl_decompressor), MALLOC_CAP_8BIT));
  packed = static_cast<uint8_t*>(heap_caps_malloc(MAX_PACKED,
                                                  MALLOC_CAP_SPIRAM));
  indices = static_cast<uint8_t*>(heap_caps_malloc(PIXELS, MALLOC_CAP_8BIT));
  if (inflater && packed && indices) return true;
  heap_caps_free(indices);
  indices = nullptr;  // sin memoria no se abre ningun archivo
  return false;
}

void clipsClose() {
  closeFile();
  failedKey = -1;
}

void clipsSetLevel(uint8_t value) {
  const uint8_t next = constrain(value, 1, TOP_LEVEL);
  if (next != level) stepCount = 0;
  level = next;
}

void clipsPlay(Clip clip) {
  if (playing(Clip::LEVEL_UP)) return;
  if (clip != Clip::PAY && playing(Clip::PAY)) return;
  steps[0] = {clip, level};
  stepCount = 1;
  stepIndex = 0;
  stepStart = millis();
}

uint32_t clipsLevelUp() {
  stepCount = 0;
  if (!open(Clip::PAY)) return 0;
  const uint32_t payMs = header.frames * header.frameMs;
  if (!open(Clip::LEVEL_UP, level)) return 0;
  const uint32_t reveal = payMs + header.mark * header.frameMs;
  steps[0] = {Clip::PAY, level};
  steps[1] = {Clip::LEVEL_UP, level};
  stepCount = 2;
  stepIndex = 0;
  stepStart = millis();
  return reveal;
}

bool clipsDraw(TFT_eSprite& sprite, uint32_t now, Clip base) {
  while (stepIndex < stepCount) {
    if (!open(steps[stepIndex].clip, steps[stepIndex].level)) break;
    // `now` puede ser algo anterior al momento en que empezo el paso.
    const int32_t elapsed = static_cast<int32_t>(now - stepStart);
    const uint32_t frame = max<int32_t>(elapsed, 0) / header.frameMs;
    if (frame < header.frames) return show(sprite, frame);
    ++stepIndex;
    stepStart = now;
  }
  stepCount = 0;
  if (!open(base) && !open(Clip::IDLE)) return false;
  return show(sprite, (now / header.frameMs) % header.frames);
}
