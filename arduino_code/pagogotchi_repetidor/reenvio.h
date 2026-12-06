// Reglas de reenvio del repetidor PagoGotchi. No usa Arduino ni la radio: solo
// recibe tramas y decide cuales reenviar y cuando, para poder probarlas en la
// computadora (ver pruebas/). El formato de la trama esta en
// servidor_pagogotchi/PROTOCOLO.md.
#pragma once

#include <stdint.h>

#include "lora_link.h"

namespace reenvio {

constexpr uint8_t MAX_HOPS = 3;  // saltos con los que inician las tramas

// Cuanto tiempo se recuerda una trama para no reenviarla otra vez.
constexpr uint32_t DUPLICATE_MS = 30000;
constexpr uint8_t SEEN_SIZE = 64;
constexpr uint8_t PENDING_SIZE = 8;

// Limite por equipo: 30 tramas de golpe y despues una cada 2 s (30 por minuto).
constexpr uint8_t DEVICES = 16;
constexpr uint16_t DEVICE_BURST = 30;
constexpr uint32_t DEVICE_REFILL_MS = 2000;

// Limite general, en tiempo de aire: hasta 15 s de golpe y despues el 40 %.
constexpr uint32_t AIRTIME_BURST_MS = 15000;
constexpr uint32_t AIRTIME_PERMILLE = 400;

enum class Verdict : uint8_t {
  FORWARD,        // se reenviara cuando llegue su hora
  BAD_FRAME,      // no tiene la forma de una trama PagoGotchi 3
  NO_HOPS,        // ttl 0: ya no puede dar mas saltos
  DUPLICATE,      // ya se habia oido
  DEVICE_LIMIT,   // ese equipo manda demasiadas tramas
  AIRTIME_LIMIT,  // el repetidor ya uso su tiempo de aire
  QUEUE_FULL,     // demasiadas tramas esperando su turno
};

struct Stats {
  uint32_t heard;         // tramas que llegaron
  uint32_t forwarded;     // tramas entregadas a la radio
  uint32_t badFrame;
  uint32_t noHops;
  uint32_t duplicate;
  uint32_t suppressed;    // canceladas porque otro repetidor ya la reenvio
  uint32_t superseded;    // bajadas canceladas porque el equipo ya siguio adelante
  uint32_t deviceLimit;
  uint32_t airtimeLimit;
  uint32_t queueFull;
  uint32_t clamped;       // ttl mayor al permitido, recortado
};

// Tiempo en el aire de una trama con los parametros de lora_link.cpp
// (SF9, 125 kHz, CR 4/5, preambulo 8, con CRC). Si cambian alla, cambian aqui.
uint32_t airtimeMs(uint8_t length);

// Espera antes de reenviar: un minimo, mas una parte que crece con la senal
// (el repetidor mas cercano al emisor espera mas, asi el lejano reenvia
// primero y el cercano puede callarse) y una parte al azar.
uint32_t forwardDelayMs(int8_t snr, uint8_t length, uint32_t random);

class Forwarder {
 public:
  // Procesa una trama oida. Si el veredicto es FORWARD, queda en espera.
  Verdict hear(const LinkFrame& frame, uint32_t now, uint32_t random);

  // Trama lista para transmitir, o nullptr. Despues de entregarla a la radio
  // hay que llamar a sent(); si la radio no la acepta, no se llama y se
  // vuelve a ofrecer.
  const LinkFrame* next(uint32_t now) const;
  void sent();

  uint8_t pending() const;
  // Milisegundos hasta la siguiente trama en espera; 0 si ya toca o no hay.
  uint32_t waitMs(uint32_t now) const;

  const Stats& stats() const { return stats_; }
  void resetStats() { stats_ = Stats{}; }

 private:
  struct Seen {
    uint8_t direction;
    uint32_t device;
    uint32_t counter;
    uint32_t at;
    bool used;
  };
  struct Pending {
    LinkFrame frame;  // ya con el ttl que llevara
    uint8_t direction;
    uint32_t device;
    uint32_t counter;
    uint32_t dueAt;
    uint32_t cost;    // tiempo de aire reservado
    bool used;
  };
  struct Bucket {
    uint32_t device;
    uint16_t tokens;
    uint32_t stamp;
    bool used;
  };

  bool wasSeen(uint8_t direction, uint32_t device, uint32_t counter,
               uint32_t now) const;
  void markSeen(uint8_t direction, uint32_t device, uint32_t counter,
                uint32_t now);
  Bucket& bucketFor(uint32_t device, uint32_t now);
  void refillAirtime(uint32_t now);
  void cancel(Pending& entry, uint32_t now);
  void supersede(uint32_t device, uint32_t now);

  Seen seen_[SEEN_SIZE] = {};
  uint8_t seenNext_ = 0;
  Pending pending_[PENDING_SIZE] = {};
  Bucket buckets_[DEVICES] = {};
  uint32_t airtimeLevel_ = AIRTIME_BURST_MS;
  uint32_t airtimeStamp_ = 0;
  bool airtimeStarted_ = false;
  mutable int nextIndex_ = -1;
  Stats stats_ = {};
};

}  // namespace reenvio
