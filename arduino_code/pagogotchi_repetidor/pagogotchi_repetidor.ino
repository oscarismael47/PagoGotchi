// Repetidor de PagoGotchi: reenvia por LoRa las tramas entre los equipos y el
// gateway cuando no se alcanzan directamente. No tiene claves, ni Wi-Fi, ni
// token: copia tramas sin leerlas. Las reglas estan en reenvio.cpp y el formato
// en servidor_pagogotchi/PROTOCOLO.md.
// Heltec WiFi LoRa 32 V4.
#include "HT_SSD1306Wire.h"
#include "lora_link.h"
#include "reenvio.h"

SSD1306Wire oled(0x3c, 500000, SDA_OLED, SCL_OLED, GEOMETRY_128_64, RST_OLED);
reenvio::Forwarder forwarder;

bool verbose = true;
bool forwardUp = true;   // 'u': para pruebas, deja de reenviar las subidas
bool forwardAny = true;  // 'x': para pruebas, no reenvia nada
uint32_t lastDraw = 0;
bool heard = false;
int16_t lastRssi = 0;
int8_t lastSnr = 0;
uint32_t lastHeardAt = 0;

uint32_t deviceOf(const LinkFrame& frame) {
  return static_cast<uint32_t>(frame.data[4]) |
         static_cast<uint32_t>(frame.data[5]) << 8 |
         static_cast<uint32_t>(frame.data[6]) << 16 |
         static_cast<uint32_t>(frame.data[7]) << 24;
}

uint32_t counterOf(const LinkFrame& frame) {
  return static_cast<uint32_t>(frame.data[8]) |
         static_cast<uint32_t>(frame.data[9]) << 8 |
         static_cast<uint32_t>(frame.data[10]) << 16 |
         static_cast<uint32_t>(frame.data[11]) << 24;
}

const char* directionText(const LinkFrame& frame) {
  return frame.data[FRAME_DIRECTION] == FRAME_UP ? "subida" : "bajada";
}

const char* verdictText(reenvio::Verdict verdict) {
  switch (verdict) {
    case reenvio::Verdict::FORWARD: return "en espera para reenviar";
    case reenvio::Verdict::BAD_FRAME: return "descartada: no es una trama PagoGotchi 3";
    case reenvio::Verdict::NO_HOPS: return "descartada: sin saltos (ttl 0)";
    case reenvio::Verdict::DUPLICATE: return "descartada: repetida";
    case reenvio::Verdict::DEVICE_LIMIT: return "descartada: el equipo manda demasiado";
    case reenvio::Verdict::AIRTIME_LIMIT: return "descartada: sin tiempo de aire";
    case reenvio::Verdict::QUEUE_FULL: return "descartada: cola llena";
  }
  return "?";
}

void onFrame(const LinkFrame& frame) {
  if (!forwardAny) return;
  if (!forwardUp && frame.data[FRAME_DIRECTION] == FRAME_UP) {
    if (verbose) {
      Serial.printf("RX subida equipo=0x%08lX ctr=%lu: ignorada (modo solo bajada)\n",
                    static_cast<unsigned long>(deviceOf(frame)),
                    static_cast<unsigned long>(counterOf(frame)));
    }
    return;
  }
  const uint32_t supersededBefore = forwarder.stats().superseded;
  const reenvio::Verdict verdict = forwarder.hear(frame, millis(), linkRandom());
  if (verdict != reenvio::Verdict::BAD_FRAME) {
    heard = true;
    lastRssi = frame.rssi;
    lastSnr = frame.snr;
    lastHeardAt = millis();
  }
  if (!verbose) return;
  if (verdict == reenvio::Verdict::BAD_FRAME) {
    Serial.printf("RX trama ajena de %u bytes, rssi=%d: %s\n", frame.length,
                  frame.rssi, verdictText(verdict));
    return;
  }
  Serial.printf(
      "RX %s equipo=0x%08lX ctr=%lu ttl=%u largo=%u rssi=%d snr=%d: %s\n",
      directionText(frame), static_cast<unsigned long>(deviceOf(frame)),
      static_cast<unsigned long>(counterOf(frame)), frame.data[2], frame.length,
      frame.rssi, frame.snr, verdictText(verdict));
  if (forwarder.stats().superseded != supersededBefore) {
    Serial.println("   se cancela la bajada pendiente: el equipo ya siguio adelante");
  }
}

void printStatus() {
  const reenvio::Stats& s = forwarder.stats();
  Serial.printf(
      "REPETIDOR v3 reenvio=%d solo_bajada=%d radio=%u oidas=%lu reenviadas=%lu pendientes=%u "
      "repetidas=%lu canceladas=%lu adelantadas=%lu ajenas=%lu sin_saltos=%lu limite_equipo=%lu "
      "limite_aire=%lu cola_llena=%lu ttl_recortado=%lu rssi=%d snr=%d\n",
      forwardAny, !forwardUp, static_cast<unsigned>(linkRadioState()),
      static_cast<unsigned long>(s.heard),
      static_cast<unsigned long>(s.forwarded), forwarder.pending(),
      static_cast<unsigned long>(s.duplicate),
      static_cast<unsigned long>(s.suppressed),
      static_cast<unsigned long>(s.superseded),
      static_cast<unsigned long>(s.badFrame),
      static_cast<unsigned long>(s.noHops),
      static_cast<unsigned long>(s.deviceLimit),
      static_cast<unsigned long>(s.airtimeLimit),
      static_cast<unsigned long>(s.queueFull),
      static_cast<unsigned long>(s.clamped), lastRssi, lastSnr);
}

void drawOled() {
  const reenvio::Stats& s = forwarder.stats();
  oled.clear();
  oled.drawString(0, 0, "PagoGotchi REPETIDOR v3");
  oled.drawHorizontalLine(0, 12, oled.width());
  oled.drawString(0, 13, linkRadioState() != RadioState::READY
                             ? "Radio iniciando (licencia?)"
                             : forwardUp ? "Radio lista"
                                         : "Radio lista - SOLO BAJADA");
  oled.drawString(0, 25, "Oidas " + String(s.heard) + "  Reenv " +
                             String(s.forwarded));
  oled.drawString(0, 37, "Rep " + String(s.duplicate) + "  Lim " +
                             String(s.deviceLimit + s.airtimeLimit +
                                    s.queueFull) +
                             "  Pend " + String(forwarder.pending()));
  String signal = "Sin senal";
  if (heard) {
    signal = "RSSI " + String(lastRssi) + "  SNR " + String(lastSnr) + "  " +
             String((millis() - lastHeardAt) / 1000) + " s";
  }
  oled.drawString(0, 49, signal);
  oled.display();
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(5);  // sin computadora, imprimir no debe detener nada
  delay(300);
  Serial.println("Iniciando repetidor PagoGotchi...");

  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // alimenta la OLED
  delay(100);
  oled.init();
  oled.setFont(ArialMT_Plain_10);

  linkBegin();
  drawOled();
  Serial.println(
      "Repetidor listo. ? estado, v registro, 0 reiniciar contadores, "
      "u solo bajada y x no reenviar (pruebas).");
}

void loop() {
  LinkFrame frame;
  while (linkReceive(frame)) onFrame(frame);

  // Reenvia lo que ya cumplio su espera. Si la radio no lo acepta, se ofrece
  // otra vez en la siguiente vuelta.
  while (const LinkFrame* ready = forwarder.next(millis())) {
    if (!linkSend(*ready)) break;
    if (verbose) {
      Serial.printf("TX %s equipo=0x%08lX ctr=%lu ttl=%u largo=%u\n",
                    directionText(*ready),
                    static_cast<unsigned long>(deviceOf(*ready)),
                    static_cast<unsigned long>(counterOf(*ready)),
                    ready->data[2], ready->length);
    }
    forwarder.sent();
  }

  // La pantalla se queda siempre encendida.
  if (millis() - lastDraw >= 500) {
    lastDraw = millis();
    drawOled();
  }

  if (Serial.available()) {
    const char c = Serial.read();
    if (c == '?') {
      printStatus();
    } else if (c == 'v') {
      verbose = !verbose;
      Serial.println(verbose ? "Registro de tramas: si" : "Registro de tramas: no");
    } else if (c == '0') {
      forwarder.resetStats();
      Serial.println("Contadores en cero");
    } else if (c == 'x') {
      forwardAny = !forwardAny;
      Serial.println(forwardAny ? "Reenvio: si"
                                : "Reenvio: no (modo de prueba, no reenvia nada)");
    } else if (c == 'u') {
      forwardUp = !forwardUp;
      Serial.println(forwardUp ? "Reenvio de subidas: si"
                               : "Reenvio de subidas: no (modo de prueba, solo bajada)");
    }
  }
  delay(2);
}
