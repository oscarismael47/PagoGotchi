// Pruebas de las reglas de reenvio (reenvio.cpp) en la computadora.
// Se ejecutan con pruebas/ejecutar.ps1.
#include <stdio.h>
#include <string.h>

#include "reenvio.h"

using reenvio::Forwarder;
using reenvio::Verdict;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(condition)                                                     \
  do {                                                                       \
    ++checks;                                                                \
    if (!(condition)) {                                                      \
      ++failures;                                                            \
      printf("  FALLA linea %d: %s\n", __LINE__, #condition);                \
    }                                                                        \
  } while (0)

// Trama con la forma del protocolo; el contenido no importa al repetidor.
LinkFrame makeFrame(uint8_t direction, uint32_t device, uint32_t counter,
                    uint8_t ttl = 3, uint8_t length = 26, int8_t snr = 5) {
  LinkFrame frame = {};
  frame.length = length;
  frame.data[0] = FRAME_MAGIC;
  frame.data[1] = FRAME_VERSION;
  frame.data[2] = ttl;
  frame.data[FRAME_DIRECTION] = direction;
  for (int i = 0; i < 4; ++i) {
    frame.data[4 + i] = static_cast<uint8_t>(device >> (8 * i));
    frame.data[8 + i] = static_cast<uint8_t>(counter >> (8 * i));
  }
  for (int i = 12; i < length; ++i) frame.data[i] = static_cast<uint8_t>(i * 7);
  frame.rssi = -80;
  frame.snr = snr;
  return frame;
}

// Avanza el reloj hasta que la trama en espera sale; devuelve cuanto espero.
uint32_t drain(Forwarder& forwarder, uint32_t& now, LinkFrame* out = nullptr) {
  const uint32_t start = now;
  for (int i = 0; i < 5000; ++i, ++now) {
    const LinkFrame* frame = forwarder.next(now);
    if (frame) {
      if (out) *out = *frame;
      forwarder.sent();
      return now - start;
    }
  }
  return 0xFFFFFFFF;
}

void test_airtime() {
  printf("tiempo en el aire\n");
  CHECK(reenvio::airtimeMs(220) == 1107);  // lo que dice PROTOCOLO.md: ~1.1 s
  CHECK(reenvio::airtimeMs(26) == 206);
  CHECK(reenvio::airtimeMs(21) < reenvio::airtimeMs(26));
  CHECK(reenvio::airtimeMs(100) < reenvio::airtimeMs(101) + 1);
}

void test_forwards_and_decrements_ttl() {
  printf("reenvia y resta un salto\n");
  Forwarder forwarder;
  uint32_t now = 1000;
  const LinkFrame original = makeFrame(FRAME_UP, 0x11223344, 7);
  CHECK(forwarder.hear(original, now, 0) == Verdict::FORWARD);
  CHECK(forwarder.pending() == 1);
  CHECK(forwarder.next(now) == nullptr);  // todavia no le toca
  LinkFrame sent;
  const uint32_t waited = drain(forwarder, now, &sent);
  CHECK(waited >= 60 && waited < 1000);
  CHECK(sent.length == original.length);
  CHECK(sent.data[2] == 2);
  // Nada mas cambia: la firma sigue valida.
  bool same = true;
  for (int i = 0; i < original.length; ++i) {
    if (i != 2 && sent.data[i] != original.data[i]) same = false;
  }
  CHECK(same);
  CHECK(forwarder.pending() == 0);
  CHECK(forwarder.stats().forwarded == 1);
  CHECK(forwarder.next(now + 5000) == nullptr);
}

void test_ttl_rules() {
  printf("reglas del ttl\n");
  Forwarder forwarder;
  uint32_t now = 0;
  // ttl 1: se reenvia con ttl 0, y ese ya no da otro salto.
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 1, 1, 1), now, 0) == Verdict::FORWARD);
  LinkFrame sent;
  drain(forwarder, now, &sent);
  CHECK(sent.data[2] == 0);
  Forwarder next;
  CHECK(next.hear(sent, now, 0) == Verdict::NO_HOPS);
  CHECK(next.pending() == 0);
  // ttl 0 llegando directo.
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 1, 2, 0), now, 0) == Verdict::NO_HOPS);
  // ttl alterado a 255: se recorta, nadie gana saltos.
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 1, 3, 255), now, 0) == Verdict::FORWARD);
  drain(forwarder, now, &sent);
  CHECK(sent.data[2] == reenvio::MAX_HOPS - 1);
  CHECK(forwarder.stats().clamped == 1);
  CHECK(forwarder.stats().noHops == 1);
}

void test_ttl_zero_does_not_block_a_better_copy() {
  printf("una copia con ttl 0 no bloquea al original\n");
  Forwarder forwarder;
  uint32_t now = 0;
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 5, 9, 0), now, 0) == Verdict::NO_HOPS);
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 5, 9, 3), now + 10, 0) == Verdict::FORWARD);
}

void test_bad_frames() {
  printf("tramas que no son PagoGotchi 3\n");
  Forwarder forwarder;
  LinkFrame frame = makeFrame(FRAME_UP, 1, 1);
  frame.data[0] = 'X';
  CHECK(forwarder.hear(frame, 0, 0) == Verdict::BAD_FRAME);
  frame = makeFrame(FRAME_UP, 1, 1);
  frame.data[1] = 2;  // version vieja
  CHECK(forwarder.hear(frame, 0, 0) == Verdict::BAD_FRAME);
  frame = makeFrame(FRAME_UP, 1, 1);
  frame.length = FRAME_MIN - 1;
  CHECK(forwarder.hear(frame, 0, 0) == Verdict::BAD_FRAME);
  frame = makeFrame(FRAME_UP, 1, 1);
  frame.data[FRAME_DIRECTION] = 2;
  CHECK(forwarder.hear(frame, 0, 0) == Verdict::BAD_FRAME);
  CHECK(forwarder.pending() == 0);
  CHECK(forwarder.stats().badFrame == 4);
  // El tamano maximo si se reenvia.
  CHECK(forwarder.hear(makeFrame(FRAME_DOWN, 1, 1, 3, FRAME_MAX), 0, 0) ==
        Verdict::FORWARD);
}

void test_duplicates() {
  printf("duplicados\n");
  Forwarder forwarder;
  uint32_t now = 0;
  const LinkFrame frame = makeFrame(FRAME_UP, 0xAA, 100);
  CHECK(forwarder.hear(frame, now, 0) == Verdict::FORWARD);
  drain(forwarder, now);
  CHECK(forwarder.hear(frame, now, 0) == Verdict::DUPLICATE);
  // Otro contador, otro equipo y otro sentido son tramas distintas.
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 0xAA, 101), now, 0) == Verdict::FORWARD);
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 0xAB, 100), now, 0) == Verdict::FORWARD);
  CHECK(forwarder.hear(makeFrame(FRAME_DOWN, 0xAA, 100), now, 0) == Verdict::FORWARD);
  // Pasado el tiempo se vuelve a aceptar (el destino la descartara por contador).
  now += reenvio::DUPLICATE_MS + 1;
  CHECK(forwarder.hear(frame, now, 0) == Verdict::FORWARD);
}

void test_seen_cache_wraps() {
  printf("la memoria de duplicados es un anillo\n");
  Forwarder forwarder;
  uint32_t now = 0;
  const LinkFrame first = makeFrame(FRAME_UP, 0xBEEF, 1);
  CHECK(forwarder.hear(first, now, 0) == Verdict::FORWARD);
  drain(forwarder, now);
  // 64 tramas mas, de equipos distintos para no topar con el limite por equipo.
  for (uint32_t i = 0; i < reenvio::SEEN_SIZE; ++i) {
    CHECK(forwarder.hear(makeFrame(FRAME_UP, 0x1000 + i, 1, 3, 21), now, 0) ==
          Verdict::FORWARD);
    drain(forwarder, now);
  }
  // La primera ya se olvido (se reemplazo la entrada mas vieja).
  CHECK(forwarder.hear(first, now, 0) == Verdict::FORWARD);
}

void test_suppression() {
  printf("se cancela si otro repetidor ya la reenvio\n");
  Forwarder forwarder;
  uint32_t now = 0;
  const LinkFrame original = makeFrame(FRAME_UP, 0xCC, 5, 3);
  CHECK(forwarder.hear(original, now, 0) == Verdict::FORWARD);
  // Una copia con el mismo ttl del original no es un reenvio: sigue en espera.
  CHECK(forwarder.hear(original, now + 10, 0) == Verdict::DUPLICATE);
  CHECK(forwarder.pending() == 1);
  // El otro repetidor la transmite con ttl 2: la nuestra sale sobrando.
  LinkFrame heard = original;
  heard.data[2] = 2;
  CHECK(forwarder.hear(heard, now + 20, 0) == Verdict::DUPLICATE);
  CHECK(forwarder.pending() == 0);
  CHECK(forwarder.next(now + 5000) == nullptr);
  CHECK(forwarder.stats().suppressed == 1);
  CHECK(forwarder.stats().forwarded == 0);
  // Un reenvio mas adelantado (ttl 1) tambien la cancela.
  const LinkFrame second = makeFrame(FRAME_UP, 0xCC, 6, 3);
  CHECK(forwarder.hear(second, now, 0) == Verdict::FORWARD);
  heard = second;
  heard.data[2] = 1;
  forwarder.hear(heard, now + 5, 0);
  CHECK(forwarder.pending() == 0);
}

void test_suppression_refunds_budget() {
  printf("lo cancelado devuelve sus fichas\n");
  Forwarder forwarder;
  uint32_t now = 0;
  // Llena el limite por equipo con tramas que se cancelan: no deben contar.
  for (uint32_t i = 0; i < 3 * reenvio::DEVICE_BURST; ++i) {
    const LinkFrame frame = makeFrame(FRAME_UP, 0xD0, i, 3);
    CHECK(forwarder.hear(frame, now, 0) == Verdict::FORWARD);
    LinkFrame other = frame;
    other.data[2] = 2;
    forwarder.hear(other, now, 0);
  }
  CHECK(forwarder.stats().deviceLimit == 0);
  CHECK(forwarder.stats().suppressed == 3 * reenvio::DEVICE_BURST);
}

void test_downlink_superseded_by_new_uplink() {
  printf("la bajada que el equipo ya recibio no se reenvia\n");
  const uint32_t now = 1000;
  LinkFrame sent;
  uint32_t clock = now;

  // Una subida NUEVA del mismo equipo mientras la bajada espera: se cancela la
  // bajada y solo sale la subida.
  Forwarder first;
  CHECK(first.hear(makeFrame(FRAME_DOWN, 0xF1, 50, 3, 220), now, 0) == Verdict::FORWARD);
  CHECK(first.hear(makeFrame(FRAME_UP, 0xF2, 1), now + 100, 0) == Verdict::FORWARD);
  CHECK(first.pending() == 2);  // otro equipo: no tiene que ver
  CHECK(first.hear(makeFrame(FRAME_UP, 0xF1, 51, 3, 26), now + 250, 0) == Verdict::FORWARD);
  CHECK(first.stats().superseded == 1);
  CHECK(first.pending() == 2);  // quedan las dos subidas
  drain(first, clock, &sent);
  CHECK(sent.data[FRAME_DIRECTION] == FRAME_UP);
  drain(first, clock, &sent);
  CHECK(sent.data[FRAME_DIRECTION] == FRAME_UP);
  CHECK(first.pending() == 0);

  // Se devuelven las fichas de la bajada cancelada. Cada vuelta gasta una ficha
  // (la subida); sin devolucion serian dos y 25 vueltas pasarian de las 30.
  Forwarder refunds;
  clock = now;
  for (uint32_t i = 0; i < 25; ++i) {
    CHECK(refunds.hear(makeFrame(FRAME_DOWN, 0xF3, i, 3, 220), clock, 0) == Verdict::FORWARD);
    CHECK(refunds.hear(makeFrame(FRAME_UP, 0xF3, 1000 + i, 3, 21), clock, 0) == Verdict::FORWARD);
    drain(refunds, clock, &sent);  // sale la subida
    CHECK(sent.data[FRAME_DIRECTION] == FRAME_UP);
  }
  CHECK(refunds.stats().deviceLimit == 0);
  CHECK(refunds.stats().airtimeLimit == 0);

  // Al reves no aplica: una bajada no cancela una subida en espera.
  Forwarder reverse;
  CHECK(reverse.hear(makeFrame(FRAME_UP, 0xF4, 1), now, 0) == Verdict::FORWARD);
  CHECK(reverse.hear(makeFrame(FRAME_DOWN, 0xF4, 1), now + 10, 0) == Verdict::FORWARD);
  CHECK(reverse.pending() == 2);
  CHECK(reverse.stats().superseded == 0);

  // Una subida repetida (duplicado) no cuenta como que el equipo siguio adelante.
  Forwarder duplicate;
  const LinkFrame up = makeFrame(FRAME_UP, 0xF5, 9);
  clock = now;
  CHECK(duplicate.hear(up, clock, 0) == Verdict::FORWARD);
  drain(duplicate, clock);
  CHECK(duplicate.hear(makeFrame(FRAME_DOWN, 0xF5, 9, 3, 220), clock, 0) == Verdict::FORWARD);
  CHECK(duplicate.hear(up, clock + 5, 0) == Verdict::DUPLICATE);
  CHECK(duplicate.pending() == 1);
  CHECK(duplicate.stats().superseded == 0);
}

void test_device_limit() {
  printf("limite por equipo\n");
  Forwarder forwarder;
  uint32_t now = 0;
  uint32_t limited = 0;
  // Un equipo manda muchas tramas seguidas (cada una con contador nuevo).
  for (uint32_t i = 0; i < 50; ++i) {
    const Verdict verdict = forwarder.hear(makeFrame(FRAME_UP, 0xE1, i, 3, 21), now, 0);
    if (verdict == Verdict::DEVICE_LIMIT) ++limited;
    if (verdict == Verdict::QUEUE_FULL) {
      drain(forwarder, now);  // la radio se tarda: se espera y se reintenta
      --i;
      continue;
    }
    now += 5;
  }
  // 30 de golpe; el reloj avanzo poco, asi que a lo mas se recupero una o dos.
  while (forwarder.pending()) drain(forwarder, now);
  CHECK(limited >= 15);
  CHECK(forwarder.stats().forwarded >= reenvio::DEVICE_BURST);
  CHECK(forwarder.stats().forwarded <= reenvio::DEVICE_BURST + 3);
  // Otro equipo no se afecta.
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 0xE2, 1, 3, 21), now, 0) == Verdict::FORWARD);
  drain(forwarder, now);
  // El equipo castigado se recupera con el tiempo: una ficha cada 2 s.
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 0xE1, 1000, 3, 21), now, 0) ==
        Verdict::DEVICE_LIMIT);
  now += reenvio::DEVICE_REFILL_MS;
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 0xE1, 1001, 3, 21), now, 0) ==
        Verdict::FORWARD);
  drain(forwarder, now);
  CHECK(forwarder.hear(makeFrame(FRAME_UP, 0xE1, 1002, 3, 21), now, 0) ==
        Verdict::DEVICE_LIMIT);
}

void test_airtime_limit() {
  printf("limite de tiempo de aire\n");
  Forwarder forwarder;
  uint32_t now = 0;
  uint32_t accepted = 0;
  Verdict last = Verdict::FORWARD;
  // Equipos distintos mandando tramas llenas: cada uno cabe en su limite, pero
  // juntos agotan el aire. Las 8 en espera se drenan sin avanzar mucho el reloj.
  for (uint32_t i = 0; i < 40; ++i) {
    last = forwarder.hear(makeFrame(FRAME_DOWN, 0x100 + i, 1, 3, FRAME_MAX), now, 0);
    if (last == Verdict::QUEUE_FULL) {
      drain(forwarder, now);
      --i;
      continue;
    }
    if (last == Verdict::FORWARD) ++accepted;
    if (last == Verdict::AIRTIME_LIMIT) break;
  }
  CHECK(last == Verdict::AIRTIME_LIMIT);
  // 15 s de golpe / 1.1 s por trama: unas 13 (mas lo que se recupero al drenar).
  CHECK(accepted >= 13 && accepted <= 22);
  // Con el tiempo se recupera 400 ms de aire por segundo.
  while (forwarder.pending()) drain(forwarder, now);
  now += 10000;
  CHECK(forwarder.hear(makeFrame(FRAME_DOWN, 0x900, 1, 3, FRAME_MAX), now, 0) ==
        Verdict::FORWARD);
  CHECK(forwarder.stats().airtimeLimit >= 1);
}

void test_queue_full() {
  printf("cola llena\n");
  Forwarder forwarder;
  uint32_t now = 0;
  for (uint32_t i = 0; i < reenvio::PENDING_SIZE; ++i) {
    CHECK(forwarder.hear(makeFrame(FRAME_UP, 0x200 + i, 1, 3, 21), now, 0) ==
          Verdict::FORWARD);
  }
  const LinkFrame extra = makeFrame(FRAME_UP, 0x300, 1, 3, 21);
  CHECK(forwarder.hear(extra, now, 0) == Verdict::QUEUE_FULL);
  // No se marco como oida: al vaciarse un lugar, otra copia si pasa.
  drain(forwarder, now);
  CHECK(forwarder.hear(extra, now, 0) == Verdict::FORWARD);
  CHECK(forwarder.stats().queueFull == 1);
}

void test_order_and_retry() {
  printf("orden de salida y reintento\n");
  Forwarder forwarder;
  uint32_t now = 0;
  // Senal fuerte espera mas que senal debil (sin parte al azar).
  const uint32_t weak = reenvio::forwardDelayMs(-20, 100, 0);
  const uint32_t strong = reenvio::forwardDelayMs(10, 100, 0);
  CHECK(strong > weak);
  CHECK(weak == 60);
  CHECK(reenvio::forwardDelayMs(-30, 100, 0) == weak);  // fuera de rango
  CHECK(reenvio::forwardDelayMs(30, 100, 0) == strong);
  // Cota maxima con la trama mas larga.
  CHECK(reenvio::forwardDelayMs(10, FRAME_MAX, 0xFFFFFFFF) <= 800);

  forwarder.hear(makeFrame(FRAME_UP, 1, 1, 3, 26, 10), now, 0);   // fuerte: tarde
  forwarder.hear(makeFrame(FRAME_UP, 2, 1, 3, 26, -20), now, 0);  // debil: temprano
  LinkFrame first, second;
  drain(forwarder, now, &first);
  drain(forwarder, now, &second);
  CHECK(first.data[4] == 2);
  CHECK(second.data[4] == 1);
  // Si la radio no la acepta (no se llama a sent), se vuelve a ofrecer.
  forwarder.hear(makeFrame(FRAME_UP, 3, 1), now, 0);
  now += 2000;
  const LinkFrame* offered = forwarder.next(now);
  CHECK(offered != nullptr);
  CHECK(forwarder.next(now) == offered);
  CHECK(forwarder.pending() == 1);
  CHECK(forwarder.waitMs(now) == 0);
  forwarder.sent();
  CHECK(forwarder.pending() == 0);
}

void test_millis_wraparound() {
  printf("millis() da la vuelta\n");
  Forwarder forwarder;
  uint32_t now = 0xFFFFFF00u;
  const LinkFrame frame = makeFrame(FRAME_UP, 0x77, 1);
  CHECK(forwarder.hear(frame, now, 0) == Verdict::FORWARD);
  LinkFrame sent;
  const uint32_t waited = drain(forwarder, now, &sent);  // cruza el cero
  CHECK(waited < 1000);
  CHECK(sent.data[2] == 2);
  CHECK(forwarder.hear(frame, now, 0) == Verdict::DUPLICATE);
}

void test_many_devices() {
  printf("mas equipos que lugares en la tabla\n");
  Forwarder forwarder;
  uint32_t now = 0;
  for (uint32_t i = 0; i < 3 * reenvio::DEVICES; ++i) {
    const Verdict verdict = forwarder.hear(makeFrame(FRAME_UP, 0x5000 + i, 1, 3, 21), now, 0);
    CHECK(verdict == Verdict::FORWARD || verdict == Verdict::QUEUE_FULL);
    if (verdict == Verdict::QUEUE_FULL) drain(forwarder, now);
  }
  // Un abusador no se libra de su limite porque lleguen otros equipos.
  Forwarder strict;
  now = 0;
  uint32_t limited = 0;
  for (uint32_t i = 0; i < 60; ++i) {
    const Verdict verdict = strict.hear(makeFrame(FRAME_UP, 0xAB05, i, 3, 21), now, 0);
    if (verdict == Verdict::DEVICE_LIMIT) ++limited;
    if (i % 2 == 0) strict.hear(makeFrame(FRAME_UP, 0x6000 + i, 1, 3, 21), now, 0);
    while (strict.pending()) drain(strict, now);
  }
  CHECK(limited > 0);
}

void test_stats_reset() {
  printf("contadores\n");
  Forwarder forwarder;
  forwarder.hear(makeFrame(FRAME_UP, 1, 1), 0, 0);
  CHECK(forwarder.stats().heard == 1);
  forwarder.resetStats();
  CHECK(forwarder.stats().heard == 0);
  CHECK(forwarder.pending() == 1);  // lo pendiente no se pierde
}

// La trama de ejemplo de PROTOCOLO.md (PING del equipo 0x11223344).
void test_protocol_vector() {
  printf("vector de prueba de PROTOCOLO.md\n");
  static const char* hex = "540303004433221101000000f221e8412f546e789f06eb7436";
  LinkFrame frame = {};
  frame.length = static_cast<uint8_t>(strlen(hex) / 2);
  for (int i = 0; i < frame.length; ++i) {
    unsigned value = 0;
    sscanf(hex + 2 * i, "%2x", &value);
    frame.data[i] = static_cast<uint8_t>(value);
  }
  Forwarder forwarder;
  uint32_t now = 0;
  CHECK(forwarder.hear(frame, now, 0) == Verdict::FORWARD);
  LinkFrame sent;
  drain(forwarder, now, &sent);
  CHECK(sent.length == frame.length);
  CHECK(sent.data[2] == 2);
  CHECK(memcmp(sent.data + 3, frame.data + 3, frame.length - 3) == 0);
  // Esta es la trama que verifica el servidor tras un salto; ver pruebas.py.
  char out[2 * FRAME_MAX + 1];
  for (int i = 0; i < sent.length; ++i) sprintf(out + 2 * i, "%02x", sent.data[i]);
  printf("  tras un salto: %s\n", out);
  CHECK(strcmp(out, "540302004433221101000000f221e8412f546e789f06eb7436") == 0);
}

}  // namespace

int main() {
  test_airtime();
  test_forwards_and_decrements_ttl();
  test_ttl_rules();
  test_ttl_zero_does_not_block_a_better_copy();
  test_bad_frames();
  test_duplicates();
  test_seen_cache_wraps();
  test_suppression();
  test_suppression_refunds_budget();
  test_downlink_superseded_by_new_uplink();
  test_device_limit();
  test_airtime_limit();
  test_queue_full();
  test_order_and_retry();
  test_millis_wraparound();
  test_many_devices();
  test_stats_reset();
  test_protocol_vector();
  printf("\n%d comprobaciones, %d fallas\n", checks, failures);
  return failures ? 1 : 0;
}
