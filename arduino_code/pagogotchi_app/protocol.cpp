#include "protocol.h"

#include <Preferences.h>
#include <mbedtls/ccm.h>
#include <mbedtls/md.h>

#include "lora_link.h"

#if __has_include("server_secrets.h")
#include "server_secrets.h"
#endif
#ifndef PAGOGOTCHI_DEVICE_ID
#define PAGOGOTCHI_DEVICE_ID 0
#endif
#ifndef PAGOGOTCHI_DEVICE_KEY
#define PAGOGOTCHI_DEVICE_KEY ""
#endif

namespace {

constexpr size_t HEADER = 12;
constexpr size_t TAG = 8;
constexpr size_t KEY = 16;
constexpr size_t NONCE = 13;
constexpr size_t PAYLOAD_MAX = FRAME_MAX - HEADER - TAG;
constexpr size_t PREFIX = 5;  // tipo y referencia
constexpr uint8_t TTL = 3;    // saltos para un futuro router
// Contadores: se reservan por bloques para escribir poco en la memoria.
constexpr uint32_t COUNTER_BLOCK = 256;
constexpr uint32_t SAVE_EVERY = 600;

uint8_t upKey[KEY];
uint8_t downKey[KEY];
bool ready = false;
Preferences store;
uint32_t counter = 0;   // ultimo usado en subida
uint32_t reserved = 0;  // hasta donde esta guardado
uint32_t highest = 0;   // mayor contador de bajada aceptado
uint32_t savedHighest = 0;
uint64_t seen = 0;  // bit n: ya llego el contador highest - n

void put32(uint8_t* out, uint32_t value) {
  for (int i = 0; i < 4; ++i) out[i] = (value >> (8 * i)) & 0xFF;
}

// Cada sentido usa una clave derivada distinta.
bool derive(const uint8_t* master, const char* label, uint8_t* out) {
  uint8_t digest[32];
  const int result = mbedtls_md_hmac(
      mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), master, KEY,
      reinterpret_cast<const uint8_t*>(label), strlen(label), digest);
  memcpy(out, digest, KEY);
  return result == 0;
}

// Cifra o descifra el contenido de una trama cuya cabecera ya esta escrita.
bool crypt(const uint8_t* key, bool seal, uint8_t* frame, size_t length,
           uint8_t* plain) {
  uint8_t nonce[NONCE] = {frame[FRAME_DIRECTION]};
  memcpy(nonce + 1, frame + 4, 8);  // equipo y contador
  // La cabecera se autentica sin el TTL, que un router puede cambiar.
  uint8_t authenticated[HEADER - 1];
  memcpy(authenticated, frame, 2);
  memcpy(authenticated + 2, frame + 3, HEADER - 3);

  mbedtls_ccm_context context;
  mbedtls_ccm_init(&context);
  int result = mbedtls_ccm_setkey(&context, MBEDTLS_CIPHER_ID_AES, key, 128);
  if (!result) {
    uint8_t* body = frame + HEADER;
    result = seal ? mbedtls_ccm_encrypt_and_tag(
                        &context, length, nonce, NONCE, authenticated,
                        sizeof(authenticated), plain, body, body + length, TAG)
                  : mbedtls_ccm_auth_decrypt(
                        &context, length, nonce, NONCE, authenticated,
                        sizeof(authenticated), body, plain, body + length, TAG);
  }
  mbedtls_ccm_free(&context);
  return result == 0;
}

size_t sealFrame(const uint8_t* key, uint32_t device, uint32_t number,
                 uint8_t* plain, size_t length, uint8_t* frame) {
  frame[0] = FRAME_MAGIC;
  frame[1] = FRAME_VERSION;
  frame[2] = TTL;
  frame[FRAME_DIRECTION] = FRAME_UP;
  put32(frame + 4, device);
  put32(frame + 8, number);
  return crypt(key, true, frame, length, plain) ? HEADER + length + TAG : 0;
}

// Compara con la trama de referencia del servidor (mismo vector de prueba).
bool selfTest() {
  uint8_t master[KEY];
  for (size_t i = 0; i < KEY; ++i) master[i] = i;
  uint8_t key[KEY];
  uint8_t plain[PREFIX] = {1, 4, 3, 2, 1};
  const uint8_t expected[] = {0x54, 0x03, 0x03, 0x00, 0x44, 0x33, 0x22,
                              0x11, 0x01, 0x00, 0x00, 0x00, 0xf2, 0x21,
                              0xe8, 0x41, 0x2f, 0x54, 0x6e, 0x78, 0x9f,
                              0x06, 0xeb, 0x74, 0x36};
  uint8_t frame[sizeof(expected)];
  uint8_t opened[PREFIX] = {};
  return derive(master, "TK3 subida", key) &&
         sealFrame(key, 0x11223344, 1, plain, PREFIX, frame) ==
             sizeof(expected) &&
         memcmp(frame, expected, sizeof(expected)) == 0 &&
         crypt(key, false, frame, PREFIX, opened) &&
         memcmp(opened, plain, PREFIX) == 0;
}

bool parseKey(const char* hex, uint8_t* out) {
  if (strlen(hex) != KEY * 2) return false;
  for (size_t i = 0; i < KEY; ++i) {
    const char pair[3] = {hex[i * 2], hex[i * 2 + 1], '\0'};
    char* end = nullptr;
    out[i] = strtoul(pair, &end, 16);
    if (end != pair + 2) return false;
  }
  return true;
}

void loadCounters() {
  store.begin("tk3", false);
  // Otro equipo dado de alta: sus contadores empiezan de nuevo.
  if (store.getUInt("id", 0) != static_cast<uint32_t>(PAGOGOTCHI_DEVICE_ID)) {
    store.putUInt("id", PAGOGOTCHI_DEVICE_ID);
    store.putUInt("sub", 0);
    store.putUInt("baj", 0);
  }
  counter = store.getUInt("sub", 0);
  reserved = counter + COUNTER_BLOCK;
  store.putUInt("sub", reserved);
  highest = savedHighest = store.getUInt("baj", 0);
  seen = highest ? ~0ULL : 0;
}

// Acepta cada contador una sola vez, aunque lleguen en desorden.
bool acceptCounter(uint32_t number) {
  if (number > highest) {
    const uint32_t shift = number - highest;
    seen = (shift < 64 ? seen << shift : 0) | 1;
    highest = number;
    if (highest - savedHighest >= SAVE_EVERY) {
      savedHighest = highest;
      store.putUInt("baj", highest);
    }
    return true;
  }
  const uint32_t age = highest - number;
  if (age >= 64 || (seen >> age & 1)) return false;
  seen |= 1ULL << age;
  return true;
}

void packText(const char* value, uint8_t*& out) {
  const size_t length = strlen(value);
  *out++ = length;
  memcpy(out, value, length);
  out += length;
}

}  // namespace

uint32_t get32(const uint8_t* in) {
  uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value |= static_cast<uint32_t>(in[i]) << (8 * i);
  return value;
}

void protocolBegin() {
  if (!selfTest()) {
    Serial.println("CIFRADO: ERROR, no coincide con el vector de prueba");
    return;
  }
  Serial.println("CIFRADO: vector de prueba correcto");
  uint8_t master[KEY];
  if (!PAGOGOTCHI_DEVICE_ID || !parseKey(PAGOGOTCHI_DEVICE_KEY, master)) {
    Serial.println("CIFRADO: falta server_secrets.h (ID y clave del equipo)");
    return;
  }
  ready = derive(master, "TK3 subida", upKey) &&
          derive(master, "TK3 bajada", downKey);
  memset(master, 0, sizeof(master));
  loadCounters();
}

bool protocolReady() { return ready; }

bool protocolSend(Msg type, uint32_t ref, const uint8_t* data, size_t length) {
  if (!ready || PREFIX + length > PAYLOAD_MAX) return false;
  uint8_t plain[PAYLOAD_MAX];
  plain[0] = static_cast<uint8_t>(type);
  put32(plain + 1, ref);
  if (length) memcpy(plain + PREFIX, data, length);
  if (counter >= reserved) {
    reserved += COUNTER_BLOCK;
    store.putUInt("sub", reserved);
  }
  // Cada transmision lleva un contador nuevo, tambien los reintentos.
  static LinkFrame frame;
  frame.length = sealFrame(upKey, PAGOGOTCHI_DEVICE_ID, ++counter, plain,
                           PREFIX + length, frame.data);
  return frame.length && linkSend(frame);
}

bool protocolReceive(Message& message) {
  static LinkFrame frame;
  while (linkReceive(frame)) {
    if (!ready || frame.data[FRAME_DIRECTION] != FRAME_DOWN ||
        get32(frame.data + 4) != static_cast<uint32_t>(PAGOGOTCHI_DEVICE_ID)) {
      continue;
    }
    const size_t length = frame.length - HEADER - TAG;
    uint8_t plain[PAYLOAD_MAX];
    if (length < PREFIX || length > PAYLOAD_MAX ||
        !crypt(downKey, false, frame.data, length, plain)) {
      Serial.println("LORA: trama ignorada (firma)");
      continue;
    }
    if (!acceptCounter(get32(frame.data + 8))) continue;
    message.type = static_cast<Msg>(plain[0]);
    message.ref = get32(plain + 1);
    message.length = length - PREFIX;
    memcpy(message.data, plain + PREFIX, message.length);
    message.rssi = frame.rssi;
    message.snr = frame.snr;
    return true;
  }
  return false;
}

size_t packRequest(const PayParams& params, uint8_t* out) {
  uint8_t* at = out;
  *at++ = static_cast<uint8_t>(params.op) | (params.test ? 0x80 : 0);
  put32(at, params.cents);
  put32(at + 4, params.expiry);
  put32(at + 8, params.numRef);
  at += 12;
  packText(params.phone, at);
  packText(params.label, at);
  packText(params.peyId, at);
  return at - out;
}
