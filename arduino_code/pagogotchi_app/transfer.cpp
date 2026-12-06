#include "transfer.h"

#include <Arduino.h>
#include <SD.h>
#include <esp_rom_crc.h>

#include "clips.h"
#include "storage.h"

namespace {

constexpr size_t CHUNK = 4096;
constexpr uint32_t MAX_FILE = 2 * 1024 * 1024;
constexpr uint32_t WAIT_MS = 3000;
constexpr uint32_t QUIET_MS = 1500;
constexpr size_t NAME_SIZE = 41;

uint8_t buffer[CHUNK];

// Solo nombres simples: letras minusculas, numeros y guion bajo, con .pgc.
bool validName(const char* name) {
  const size_t length = strlen(name);
  if (length < 5 || strcmp(name + length - 4, ".pgc") != 0) return false;
  for (size_t i = 0; i < length - 4; ++i) {
    const char c = name[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
      return false;
    }
  }
  return true;
}

bool sameFile(const char* path, uint32_t size, uint32_t crc) {
  if (!SD.exists(path)) return false;
  File file = SD.open(path, FILE_READ);
  if (!file || file.size() != size) return false;
  uint32_t found = 0;
  for (uint32_t left = size; left;) {
    const size_t want = min<uint32_t>(left, CHUNK);
    if (file.read(buffer, want) != want) return false;
    found = esp_rom_crc32_le(found, buffer, want);
    left -= want;
  }
  return found == crc;
}

// Tras un fallo descarta lo que siga llegando: sin esto, los datos binarios se
// leerian como teclas.
void drain() {
  uint32_t last = millis();
  while (millis() - last < QUIET_MS) {
    if (Serial.available()) {
      Serial.read();
      last = millis();
    } else {
      delay(2);
    }
  }
}

void reject(const char* reason) {
  drain();
  Serial.printf("ARCHIVO ERROR %s\n", reason);
}

void receive(bool allowed) {
  char line[96] = "";
  line[Serial.readBytesUntil('\n', line, sizeof(line) - 1)] = '\0';
  char name[NAME_SIZE] = "";
  unsigned long size = 0, crc = 0;
  if (sscanf(line, "%40s %lu %lx", name, &size, &crc) != 3 ||
      !validName(name) || !size || size > MAX_FILE) {
    return reject("solicitud no valida");
  }
  if (!allowed) return reject("vuelve a la pantalla de inicio");
  if (!storageReady()) return reject("sin microSD");
  if (!SD.exists(CLIPS_DIR) && !SD.mkdir(CLIPS_DIR)) {
    return reject("no pude crear la carpeta");
  }
  clipsClose();  // puede estar abierto el archivo que se va a reemplazar

  char path[96], temporary[96];
  snprintf(path, sizeof(path), "%s/%s", CLIPS_DIR, name);
  snprintf(temporary, sizeof(temporary), "%s/recibiendo.tmp", CLIPS_DIR);
  if (sameFile(path, size, crc)) {
    Serial.println("ARCHIVO IGUAL");
    return;
  }

  File file = SD.open(temporary, FILE_WRITE);
  if (!file) return reject("no pude escribir");
  Serial.println("ARCHIVO ENVIA");
  uint32_t found = 0;
  const char* problem = nullptr;
  for (uint32_t left = size; left && !problem;) {
    const size_t want = min<uint32_t>(left, CHUNK);
    if (Serial.readBytes(buffer, want) != want) {
      problem = "dejaron de llegar datos";
    } else if (file.write(buffer, want) != want) {
      problem = "fallo la escritura";
    } else {
      found = esp_rom_crc32_le(found, buffer, want);
      left -= want;
      Serial.println("ARCHIVO +");
    }
  }
  file.close();
  if (!problem && found != crc) problem = "los datos llegaron mal";
  if (!problem && ((SD.exists(path) && !SD.remove(path)) ||
                   !SD.rename(temporary, path))) {
    problem = "no pude guardar";
  }
  if (problem) {
    SD.remove(temporary);
    return reject(problem);
  }
  Serial.println("ARCHIVO LISTO");
}

}  // namespace

void transferReceive(bool allowed) {
  Serial.setTimeout(WAIT_MS);
  Serial.setTxTimeoutMs(500);
  receive(allowed);
  Serial.setTxTimeoutMs(5);
}
