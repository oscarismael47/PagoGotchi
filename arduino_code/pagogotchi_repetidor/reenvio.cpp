#include "reenvio.h"

#include <string.h>

namespace reenvio {

namespace {

// Los mismos parametros que lora_link.cpp.
constexpr uint32_t SPREADING_FACTOR = 9;
constexpr uint32_t BANDWIDTH_HZ = 125000;
constexpr uint32_t PREAMBLE_SYMBOLS = 8;

constexpr uint32_t GUARD_MS = 60;  // el emisor termina de pasar a escuchar
constexpr uint8_t SNR_MIN = 20;    // -20 dB o menos: sin espera por senal
constexpr uint8_t SNR_RANGE = 30;  // de -20 a +10 dB
constexpr uint32_t MAX_ELAPSED_MS = 60000;

uint32_t readLe32(const uint8_t* data) {
  return static_cast<uint32_t>(data[0]) | static_cast<uint32_t>(data[1]) << 8 |
         static_cast<uint32_t>(data[2]) << 16 |
         static_cast<uint32_t>(data[3]) << 24;
}

bool plausible(const LinkFrame& frame) {
  return frame.length >= FRAME_MIN && frame.length <= FRAME_MAX &&
         frame.data[0] == FRAME_MAGIC && frame.data[1] == FRAME_VERSION &&
         frame.data[FRAME_DIRECTION] <= FRAME_DOWN;
}

// Diferencia con signo: sigue bien cuando millis() da la vuelta.
bool reached(uint32_t now, uint32_t moment) {
  return static_cast<int32_t>(now - moment) >= 0;
}

uint32_t elapsedSince(uint32_t now, uint32_t stamp) {
  const int32_t elapsed = static_cast<int32_t>(now - stamp);
  if (elapsed <= 0) return 0;
  return static_cast<uint32_t>(elapsed) > MAX_ELAPSED_MS
             ? MAX_ELAPSED_MS
             : static_cast<uint32_t>(elapsed);
}

}  // namespace

uint32_t airtimeMs(uint8_t length) {
  // Formula del SX126x con cabecera explicita, CRC y CR 4/5. Con SF9 y 125 kHz
  // no hace falta la optimizacion de baja tasa.
  const uint32_t numerator = 8u * length - 4u * SPREADING_FACTOR + 28 + 16;
  const uint32_t denominator = 4u * SPREADING_FACTOR;
  const uint32_t blocks = (numerator + denominator - 1) / denominator;
  const uint32_t payloadSymbols = 8 + blocks * 5;
  // (preambulo + 4.25 + simbolos del contenido) simbolos, en cuartos.
  const uint32_t quarters = 4 * PREAMBLE_SYMBOLS + 17 + 4 * payloadSymbols;
  const uint32_t symbolUs = (1u << SPREADING_FACTOR) * 1000000u / BANDWIDTH_HZ;
  const uint32_t microseconds = quarters * (symbolUs / 4);
  return (microseconds + 999) / 1000;
}

uint32_t forwardDelayMs(int8_t snr, uint8_t length, uint32_t random) {
  const uint32_t slot = airtimeMs(length);
  int32_t level = static_cast<int32_t>(snr) + SNR_MIN;
  if (level < 0) level = 0;
  if (level > SNR_RANGE) level = SNR_RANGE;
  const uint32_t bySignal = slot * static_cast<uint32_t>(level) / (SNR_RANGE * 3);
  const uint32_t jitter = random % (slot / 4 + 1);
  return GUARD_MS + bySignal + jitter;
}

bool Forwarder::wasSeen(uint8_t direction, uint32_t device, uint32_t counter,
                        uint32_t now) const {
  for (const Seen& entry : seen_) {
    if (entry.used && entry.direction == direction && entry.device == device &&
        entry.counter == counter &&
        static_cast<uint32_t>(now - entry.at) <= DUPLICATE_MS) {
      return true;
    }
  }
  return false;
}

void Forwarder::markSeen(uint8_t direction, uint32_t device, uint32_t counter,
                         uint32_t now) {
  // Anillo: la entrada mas vieja se reemplaza.
  seen_[seenNext_] = {direction, device, counter, now, true};
  seenNext_ = (seenNext_ + 1) % SEEN_SIZE;
}

Forwarder::Bucket& Forwarder::bucketFor(uint32_t device, uint32_t now) {
  Bucket* free = nullptr;
  Bucket* victim = &buckets_[0];
  for (Bucket& bucket : buckets_) {
    if (bucket.used && bucket.device == device) {
      // Fichas ganadas desde la ultima vez.
      const uint32_t gained = elapsedSince(now, bucket.stamp) / DEVICE_REFILL_MS;
      if (gained) {
        const uint32_t total = bucket.tokens + gained;
        bucket.tokens = static_cast<uint16_t>(total > DEVICE_BURST ? DEVICE_BURST : total);
        bucket.stamp += gained * DEVICE_REFILL_MS;
      }
      if (bucket.tokens >= DEVICE_BURST) bucket.stamp = now;
      return bucket;
    }
    if (!bucket.used) {
      if (!free) free = &bucket;
    } else if (bucket.tokens > victim->tokens) {
      victim = &bucket;
    }
  }
  // Equipo nuevo: sin lugar se reemplaza el que tiene mas fichas, porque uno
  // lleno equivale a uno nuevo; los que se pasaron del limite se conservan.
  Bucket& slot = free ? *free : *victim;
  slot = {device, DEVICE_BURST, now, true};
  return slot;
}

void Forwarder::refillAirtime(uint32_t now) {
  if (!airtimeStarted_) {
    airtimeStarted_ = true;
    airtimeLevel_ = AIRTIME_BURST_MS;
    airtimeStamp_ = now;
    return;
  }
  // El nivel va en milisegundos; las fracciones se acumulan en el sello.
  const uint32_t elapsed = elapsedSince(now, airtimeStamp_);
  const uint32_t gained = elapsed * AIRTIME_PERMILLE / 1000;
  if (gained) {
    airtimeLevel_ += gained;
    if (airtimeLevel_ > AIRTIME_BURST_MS) airtimeLevel_ = AIRTIME_BURST_MS;
    // Avanza el sello solo lo que ya se convirtio en milisegundos de aire.
    airtimeStamp_ += gained * 1000 / AIRTIME_PERMILLE;
  }
  if (airtimeLevel_ >= AIRTIME_BURST_MS) airtimeStamp_ = now;
}

void Forwarder::cancel(Pending& entry, uint32_t now) {
  // Se devuelve lo que se reservo para esta trama.
  Bucket& bucket = bucketFor(entry.device, now);
  if (bucket.tokens < DEVICE_BURST) ++bucket.tokens;
  refillAirtime(now);
  airtimeLevel_ += entry.cost;
  if (airtimeLevel_ > AIRTIME_BURST_MS) airtimeLevel_ = AIRTIME_BURST_MS;
  entry.used = false;
}

// Si un equipo manda algo nuevo mientras una bajada para el esta en espera, ya
// la recibio por otro camino (lo normal es que oiga al gateway directo) y
// reenviarla solo estorbaria su siguiente trama. Si la necesitara, no podria
// haber seguido: su siguiente trama es consecuencia de haberla recibido.
void Forwarder::supersede(uint32_t device, uint32_t now) {
  for (Pending& entry : pending_) {
    if (entry.used && entry.direction == FRAME_DOWN && entry.device == device) {
      cancel(entry, now);
      ++stats_.superseded;
    }
  }
}

Verdict Forwarder::hear(const LinkFrame& frame, uint32_t now, uint32_t random) {
  ++stats_.heard;
  if (!plausible(frame)) {
    ++stats_.badFrame;
    return Verdict::BAD_FRAME;
  }
  const uint8_t direction = frame.data[FRAME_DIRECTION];
  const uint32_t device = readLe32(&frame.data[4]);
  const uint32_t counter = readLe32(&frame.data[8]);
  const uint8_t ttl = frame.data[2];

  if (wasSeen(direction, device, counter, now)) {
    ++stats_.duplicate;
    // Si otro repetidor ya la reenvio con los mismos saltos restantes o con
    // menos, reenviarla otra vez no aporta nada.
    for (Pending& entry : pending_) {
      if (entry.used && entry.direction == direction && entry.device == device &&
          entry.counter == counter && ttl <= entry.frame.data[2]) {
        cancel(entry, now);
        ++stats_.suppressed;
      }
    }
    return Verdict::DUPLICATE;
  }

  if (direction == FRAME_UP) supersede(device, now);

  if (ttl == 0) {
    ++stats_.noHops;
    return Verdict::NO_HOPS;
  }

  Pending* slot = nullptr;
  for (Pending& entry : pending_) {
    if (!entry.used) {
      slot = &entry;
      break;
    }
  }
  if (!slot) {
    ++stats_.queueFull;
    return Verdict::QUEUE_FULL;
  }

  // De aqui en adelante la trama ya se evaluo: otra copia no se reevalua.
  markSeen(direction, device, counter, now);

  const uint32_t cost = airtimeMs(frame.length);
  Bucket& bucket = bucketFor(device, now);
  if (bucket.tokens == 0) {
    ++stats_.deviceLimit;
    return Verdict::DEVICE_LIMIT;
  }
  refillAirtime(now);
  if (airtimeLevel_ < cost) {
    ++stats_.airtimeLimit;
    return Verdict::AIRTIME_LIMIT;
  }
  --bucket.tokens;
  airtimeLevel_ -= cost;

  // Un ttl mayor al que usa el protocolo se recorta: nadie gana saltos extra.
  uint8_t outgoing = ttl;
  if (outgoing > MAX_HOPS) {
    outgoing = MAX_HOPS;
    ++stats_.clamped;
  }
  --outgoing;

  slot->frame = frame;
  slot->frame.data[2] = outgoing;
  slot->direction = direction;
  slot->device = device;
  slot->counter = counter;
  slot->cost = cost;
  slot->dueAt = now + forwardDelayMs(frame.snr, frame.length, random);
  slot->used = true;
  return Verdict::FORWARD;
}

const LinkFrame* Forwarder::next(uint32_t now) const {
  nextIndex_ = -1;
  for (int i = 0; i < PENDING_SIZE; ++i) {
    if (!pending_[i].used || !reached(now, pending_[i].dueAt)) continue;
    if (nextIndex_ < 0 ||
        static_cast<int32_t>(pending_[i].dueAt - pending_[nextIndex_].dueAt) < 0) {
      nextIndex_ = i;
    }
  }
  return nextIndex_ < 0 ? nullptr : &pending_[nextIndex_].frame;
}

void Forwarder::sent() {
  if (nextIndex_ < 0) return;
  pending_[nextIndex_].used = false;
  nextIndex_ = -1;
  ++stats_.forwarded;
}

uint8_t Forwarder::pending() const {
  uint8_t count = 0;
  for (const Pending& entry : pending_) count += entry.used;
  return count;
}

uint32_t Forwarder::waitMs(uint32_t now) const {
  bool found = false;
  uint32_t least = 0;
  for (const Pending& entry : pending_) {
    if (!entry.used) continue;
    const int32_t left = static_cast<int32_t>(entry.dueAt - now);
    const uint32_t value = left > 0 ? static_cast<uint32_t>(left) : 0;
    if (!found || value < least) least = value;
    found = true;
  }
  return least;
}

}  // namespace reenvio
