#include "Arduino.h"
#include "LoRaWan_APP.h"
#include "HT_SSD1306Wire.h"
#include <string.h>

// Placa 1: DEVICE_ID "GOTCHI",    PEER_ID "GATEWAY"
// Placa 2: DEVICE_ID "GATEWAY", PEER_ID "GOTCHI"
#define DEVICE_ID "GOTCHI"
#define PEER_ID "GATEWAY"

#define RF_FREQUENCY 915000000
#define TX_OUTPUT_POWER 10
#define LORA_BANDWIDTH 0  // 0 = 125 kHz
#define LORA_SPREADING_FACTOR 9
#define LORA_CODINGRATE 1  // 1 = 4/5
#define LORA_PREAMBLE_LENGTH 8
#define LORA_SYMBOL_TIMEOUT 0
#define LORA_FIX_LENGTH_PAYLOAD_ON false
#define LORA_IQ_INVERSION_ON false

constexpr size_t PACKET_BUFFER_SIZE = 256;
constexpr size_t MAX_MESSAGE_LENGTH = 180;
constexpr size_t MIN_TEST_LENGTH = 24;
constexpr uint8_t MAX_ATTEMPTS = 3;
constexpr uint32_t ACK_TIMEOUT_MS = 2500;
constexpr uint32_t ACK_JITTER_MS = 600;
constexpr uint32_t TEST_GAP_MS = 1000;
constexpr uint8_t BUTTON_PIN = 0;  // boton PRG; activo en LOW
constexpr uint32_t BUTTON_DEBOUNCE_MS = 30;

enum class LinkState : uint8_t {
  LISTENING,
  TRANSMITTING,
  WAITING_FOR_ACK
};

enum class PacketType : uint8_t {
  DATA,
  ACK
};

struct LinkStats {
  uint32_t dataSent = 0;      // mensajes nuevos enviados
  uint32_t txAttempts = 0;    // transmisiones DATA, incluye reintentos
  uint32_t acked = 0;
  uint32_t failed = 0;
  uint32_t rttMin = UINT32_MAX;
  uint32_t rttMax = 0;
  uint64_t rttSum = 0;
  uint32_t dataReceived = 0;  // mensajes nuevos recibidos
  uint32_t duplicates = 0;
  uint32_t rxErrors = 0;      // CRC u otros errores de recepcion
  uint32_t ignored = 0;
  int16_t rssiMin = INT16_MAX;
  int16_t rssiMax = INT16_MIN;
  int32_t rssiSum = 0;
  int32_t snrSum = 0;
  uint32_t rssiSamples = 0;
};

char txPacket[PACKET_BUFFER_SIZE];
char rxPacket[PACKET_BUFFER_SIZE];
RadioEvents_t radioEvents;
LinkState linkState = LinkState::LISTENING;
PacketType txPacketType = PacketType::DATA;
bool rxPending = false;
bool ackPending = false;  // hay un DATA propio esperando ACK
uint32_t nextMessageId = 1;
uint32_t activeMessageId = 0;
uint32_t ackStartedAt = 0;
uint32_t ackTimeoutMs = ACK_TIMEOUT_MS;
uint32_t firstTxAt = 0;
uint8_t txAttempts = 0;
uint16_t activeBytes = 0;
int16_t lastRssi = 0;
int8_t lastSnr = 0;
uint32_t lastPeerMessageId = 0;
bool hasPeerMessage = false;
String activePayload;
LinkStats stats;

// Prueba automatica: test <cantidad> <bytes>
uint32_t testRemaining = 0;
uint32_t testTotal = 0;
size_t testLength = 0;
uint32_t testNextAt = 0;

// OLED integrada de 128x64.
SSD1306Wire oled(0x3c, 500000, SDA_OLED, SCL_OLED, GEOMETRY_128_64, RST_OLED);
String uiStatus = "Listo";
String uiTx = "-";
String uiRx = "-";
bool uiHasSignal = false;
bool uiDirty = true;

void OnTxDone();
void OnTxTimeout();
void OnRxDone(uint8_t* payload, uint16_t size, int16_t rssi, int8_t snr);
void OnRxError();

void setStatus(const String& status) {
  uiStatus = status;
  if (testTotal > 0) {
    uiStatus += " [";
    uiStatus += testTotal - testRemaining;
    uiStatus += "/";
    uiStatus += testTotal;
    uiStatus += "]";
  }
  uiDirty = true;
}

// Recorta el texto para que quepa en una linea de la pantalla.
String fitLine(String text) {
  if (oled.getStringWidth(text) <= oled.width()) return text;
  while (text.length() > 0 &&
         oled.getStringWidth(text + "...") > oled.width()) {
    text.remove(text.length() - 1);
  }
  return text + "...";
}

void drawScreen() {
  uiDirty = false;
  oled.clear();

  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.drawString(0, 0, DEVICE_ID);
  // ok = confirmados, f = fallidos, rx = recibidos
  String counters = "ok";
  counters += stats.acked;
  counters += " f";
  counters += stats.failed;
  counters += " rx";
  counters += stats.dataReceived;
  oled.setTextAlignment(TEXT_ALIGN_RIGHT);
  oled.drawString(oled.width(), 0, counters);
  oled.drawHorizontalLine(0, 12, oled.width());

  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.drawString(0, 13, fitLine(uiStatus));
  oled.drawString(0, 25, fitLine("TX: " + uiTx));
  oled.drawString(0, 37, fitLine("RX: " + uiRx));
  String signal = "RSSI --  SNR --";
  if (uiHasSignal) {
    signal = "RSSI ";
    signal += lastRssi;
    signal += " dBm  SNR ";
    signal += lastSnr;
  }
  oled.drawString(0, 49, signal);
  oled.display();
}

void setupScreen() {
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // LOW alimenta la pantalla
  delay(100);
  oled.init();
  oled.setFont(ArialMT_Plain_10);
  // Visible mientras Mcu.begin() no termine, por ejemplo sin licencia.
  oled.clear();
  oled.drawString(0, 0, "PagoGotchi LoRa");
  oled.drawString(0, 13, "Nodo: " DEVICE_ID);
  oled.drawString(0, 31, "Iniciando radio...");
  oled.drawString(0, 49, "Si no avanza: licencia");
  oled.display();
}

void startReceive() {
  linkState = ackPending ? LinkState::WAITING_FOR_ACK : LinkState::LISTENING;
  Radio.Rx(0);
}

void sendPacket(char* packet, PacketType type) {
  txPacketType = type;
  linkState = LinkState::TRANSMITTING;
  Radio.Send(reinterpret_cast<uint8_t*>(packet), strlen(packet));
}

void finishExchange() {
  ackPending = false;
  activePayload = "";
  if (testRemaining > 0) testNextAt = millis() + TEST_GAP_MS;
  startReceive();
}

void sendData() {
  const int written =
      snprintf(txPacket, sizeof(txPacket), "DATA|%s|%s|%lu|%s", DEVICE_ID,
               PEER_ID, static_cast<unsigned long>(activeMessageId),
               activePayload.c_str());
  if (written < 0 || static_cast<size_t>(written) >= sizeof(txPacket)) {
    Serial.println("ERROR: el paquete excede el limite.");
    ++stats.failed;
    setStatus("Error: paquete largo");
    finishExchange();
    return;
  }

  ++txAttempts;
  ++stats.txAttempts;
  if (txAttempts == 1) firstTxAt = millis();
  Serial.printf("TX DATA intento %u/%u, id=%lu, bytes=%d, aire=%lu ms\n",
                txAttempts, MAX_ATTEMPTS,
                static_cast<unsigned long>(activeMessageId), written,
                static_cast<unsigned long>(
                    Radio.TimeOnAir(MODEM_LORA, static_cast<uint8_t>(written))));
  activeBytes = static_cast<uint16_t>(written);
  uiTx = activePayload;
  setStatus(String("Enviando ") + txAttempts + "/" + MAX_ATTEMPTS);
  sendPacket(txPacket, PacketType::DATA);
}

void beginMessage(const String& payload) {
  activePayload = payload;
  activeMessageId = nextMessageId++;
  if (nextMessageId == 0) nextMessageId = 1;
  txAttempts = 0;
  ackPending = true;
  ++stats.dataSent;
  sendData();
}

// El ACK incluye RSSI/SNR con que el receptor escucho el DATA, para medir
// la calidad del enlace en ambos sentidos.
void sendAck(uint32_t messageId) {
  snprintf(txPacket, sizeof(txPacket), "ACK|%s|%s|%lu|%d|%d", DEVICE_ID,
           PEER_ID, static_cast<unsigned long>(messageId), lastRssi, lastSnr);
  Serial.printf("TX ACK id=%lu\n", static_cast<unsigned long>(messageId));
  sendPacket(txPacket, PacketType::ACK);
}

// Divide "A|B|C|..." en hasta maxFields campos; el ultimo conserva el resto.
uint8_t splitFields(const String& packet, String* fields, uint8_t maxFields) {
  uint8_t count = 0;
  int start = 0;
  while (count < maxFields - 1) {
    const int end = packet.indexOf('|', start);
    if (end < 0) break;
    fields[count++] = packet.substring(start, end);
    start = end + 1;
  }
  fields[count++] = packet.substring(start);
  return count;
}

bool parseId(const String& text, uint32_t& value) {
  if (text.length() == 0) return false;
  for (size_t i = 0; i < text.length(); ++i) {
    if (!isDigit(text[i])) return false;
  }
  value = strtoul(text.c_str(), nullptr, 10);
  return true;
}

void recordRssi() {
  stats.rssiMin = min(stats.rssiMin, lastRssi);
  stats.rssiMax = max(stats.rssiMax, lastRssi);
  stats.rssiSum += lastRssi;
  stats.snrSum += lastSnr;
  ++stats.rssiSamples;
}

void handleAck(String* f, uint8_t count) {
  uint32_t messageId = 0;
  if (!parseId(f[3], messageId) || !ackPending ||
      linkState != LinkState::WAITING_FOR_ACK || f[1] != PEER_ID ||
      f[2] != DEVICE_ID || messageId != activeMessageId) {
    Serial.println("ACK ignorado: no corresponde al mensaje pendiente.");
    ++stats.ignored;
    setStatus("ACK ignorado");
    startReceive();
    return;
  }

  const uint32_t rtt = millis() - firstTxAt;
  ++stats.acked;
  stats.rttMin = min(stats.rttMin, rtt);
  stats.rttMax = max(stats.rttMax, rtt);
  stats.rttSum += rtt;

  const String peerRssi = count >= 5 ? f[4] : "?";
  const String peerSnr = count >= 6 ? f[5] : "?";
  Serial.printf("ACK confirmado id=%lu, tiempo=%lu ms, intentos=%u\n",
                static_cast<unsigned long>(messageId),
                static_cast<unsigned long>(rtt), txAttempts);
  // Linea CSV para copiar a una hoja de calculo durante pruebas de alcance:
  // LOG,id,bytes,intentos,rtt_ms,rssi_local,snr_local,rssi_remoto,snr_remoto
  Serial.printf("LOG,%lu,%u,%u,%lu,%d,%d,%s,%s\n",
                static_cast<unsigned long>(messageId),
                static_cast<unsigned>(activeBytes), txAttempts,
                static_cast<unsigned long>(rtt), lastRssi, lastSnr,
                peerRssi.c_str(), peerSnr.c_str());
  setStatus(String("ACK OK ") + rtt + " ms");
  finishExchange();
}

void handleData(String* f, uint8_t count) {
  uint32_t messageId = 0;
  if (count < 5 || !parseId(f[3], messageId) || f[4].length() == 0 ||
      f[1] != PEER_ID || f[2] != DEVICE_ID) {
    Serial.println("DATA ignorado: emisor, destinatario o formato invalido.");
    ++stats.ignored;
    setStatus("DATA ignorado");
    startReceive();
    return;
  }

  // Si se perdio nuestro ACK, el emisor reintenta con el mismo id: se vuelve
  // a confirmar, pero el contenido no se entrega dos veces.
  if (hasPeerMessage && messageId == lastPeerMessageId) {
    ++stats.duplicates;
    setStatus("Duplicado, ACK enviado");
    Serial.printf("DATA duplicado id=%lu; se reenvia ACK.\n",
                  static_cast<unsigned long>(messageId));
  } else {
    hasPeerMessage = true;
    lastPeerMessageId = messageId;
    ++stats.dataReceived;
    uiRx = f[4];
    setStatus("Recibido, ACK enviado");
    Serial.printf("Mensaje de %s, id=%lu, contenido: %s\n", f[1].c_str(),
                  static_cast<unsigned long>(messageId), f[4].c_str());
  }
  sendAck(messageId);
}

void processReceivedPacket() {
  rxPending = false;
  const String packet(rxPacket);
  recordRssi();
  uiHasSignal = true;
  uiDirty = true;
  Serial.printf("RX RSSI=%d dBm, SNR=%d dB: %s\n", lastRssi, lastSnr,
                packet.c_str());

  String fields[6];
  if (packet.startsWith("ACK|")) {
    const uint8_t count = splitFields(packet, fields, 6);
    if (count >= 4) {
      handleAck(fields, count);
      return;
    }
  } else if (packet.startsWith("DATA|")) {
    handleData(fields, splitFields(packet, fields, 5));
    return;
  }

  Serial.println("Paquete ignorado: formato desconocido.");
  ++stats.ignored;
  setStatus("Paquete desconocido");
  startReceive();
}

String buildTestPayload(uint32_t seq, size_t length) {
  String payload = "{\"seq\":";
  payload += seq;
  payload += ",\"pad\":\"";
  while (payload.length() + 2 < length) payload += 'x';
  payload += "\"}";
  return payload;
}

void printStats() {
  Serial.println("---- Estadisticas ----");
  Serial.printf("Enviados=%lu, confirmados=%lu, fallidos=%lu, transmisiones=%lu\n",
                static_cast<unsigned long>(stats.dataSent),
                static_cast<unsigned long>(stats.acked),
                static_cast<unsigned long>(stats.failed),
                static_cast<unsigned long>(stats.txAttempts));
  if (stats.dataSent > 0) {
    Serial.printf("Entrega=%.1f%%, reintentos=%lu\n",
                  100.0 * stats.acked / stats.dataSent,
                  static_cast<unsigned long>(stats.txAttempts - stats.dataSent));
  }
  if (stats.acked > 0) {
    Serial.printf("RTT min/prom/max=%lu/%lu/%lu ms\n",
                  static_cast<unsigned long>(stats.rttMin),
                  static_cast<unsigned long>(stats.rttSum / stats.acked),
                  static_cast<unsigned long>(stats.rttMax));
  }
  Serial.printf("Recibidos=%lu, duplicados=%lu, errores RX=%lu, ignorados=%lu\n",
                static_cast<unsigned long>(stats.dataReceived),
                static_cast<unsigned long>(stats.duplicates),
                static_cast<unsigned long>(stats.rxErrors),
                static_cast<unsigned long>(stats.ignored));
  if (stats.rssiSamples > 0) {
    Serial.printf("RSSI min/prom/max=%d/%ld/%d dBm, SNR prom=%ld dB\n",
                  stats.rssiMin, static_cast<long>(stats.rssiSum / (int32_t)stats.rssiSamples),
                  stats.rssiMax, static_cast<long>(stats.snrSum / (int32_t)stats.rssiSamples));
  }
  Serial.println("----------------------");
}

void printHelp() {
  Serial.println("Comandos:");
  Serial.println("  send <texto, numero o JSON>  envia un mensaje con ACK");
  Serial.println("  test <cantidad> <bytes>      envia mensajes JSON de prueba");
  Serial.println("  stop                         detiene la prueba automatica");
  Serial.println("  stats                        muestra estadisticas");
  Serial.println("  reset                        reinicia estadisticas");
  Serial.println("Boton PRG: envia un mensaje numerado.");
}

void handleCommand(String command) {
  command.trim();
  if (command.length() == 0) return;

  if (command == "stats") {
    printStats();
  } else if (command == "reset") {
    stats = LinkStats();
    uiTx = "-";
    uiRx = "-";
    uiHasSignal = false;
    setStatus("Listo");
    Serial.println("Estadisticas reiniciadas.");
  } else if (command == "stop") {
    testRemaining = 0;
    testTotal = 0;
    setStatus("Prueba detenida");
    Serial.println("Prueba automatica detenida.");
  } else if (command == "help") {
    printHelp();
  } else if (command.startsWith("test ")) {
    long count = 0;
    long length = 0;
    if (sscanf(command.c_str() + 5, "%ld %ld", &count, &length) != 2 ||
        count < 1 || length < (long)MIN_TEST_LENGTH ||
        length > (long)MAX_MESSAGE_LENGTH) {
      Serial.printf("Uso: test <cantidad >= 1> <bytes %u-%u>\n",
                    static_cast<unsigned>(MIN_TEST_LENGTH),
                    static_cast<unsigned>(MAX_MESSAGE_LENGTH));
      return;
    }
    if (ackPending || testRemaining > 0) {
      Serial.println("Espera a que termine el intercambio actual.");
      return;
    }
    testTotal = testRemaining = static_cast<uint32_t>(count);
    testLength = static_cast<size_t>(length);
    testNextAt = millis();
    Serial.printf("Prueba: %lu mensajes de %u bytes.\n",
                  static_cast<unsigned long>(testTotal),
                  static_cast<unsigned>(testLength));
  } else if (command.startsWith("send ")) {
    if (linkState != LinkState::LISTENING || ackPending || testRemaining > 0) {
      Serial.println("Espera a que termine el intercambio actual.");
      return;
    }
    String payload = command.substring(5);
    payload.trim();
    if (payload.length() == 0 || payload.length() > MAX_MESSAGE_LENGTH) {
      Serial.printf("El mensaje debe tener entre 1 y %u caracteres.\n",
                    static_cast<unsigned int>(MAX_MESSAGE_LENGTH));
      return;
    }
    beginMessage(payload);
  } else {
    printHelp();
  }
}

// Cada pulsacion del boton PRG envia un mensaje numerado.
void processButton() {
  static bool lastReading = HIGH;
  static bool pressed = false;
  static uint32_t changedAt = 0;
  static uint32_t presses = 0;

  const bool reading = digitalRead(BUTTON_PIN);
  if (reading != lastReading) {
    lastReading = reading;
    changedAt = millis();
  }
  if (millis() - changedAt < BUTTON_DEBOUNCE_MS) return;

  const bool isDown = reading == LOW;
  if (isDown == pressed) return;
  pressed = isDown;
  if (!pressed) return;

  if (linkState != LinkState::LISTENING || ackPending || testTotal > 0) {
    Serial.println("Boton ignorado: espera a que termine el intercambio.");
    return;
  }
  String payload = "boton ";
  payload += ++presses;
  beginMessage(payload);
}

void processSerialInput() {
  static String line;
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) handleCommand(line);
      line = "";
    } else if (line.length() < MAX_MESSAGE_LENGTH + 16) {
      line += c;
    }
  }
}

void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  // Sin computadora conectada, imprimir no debe retrasar la radio.
  Serial.setTxTimeoutMs(5);
#endif
  setupScreen();
  Mcu.begin(HELTEC_BOARD, SLOW_CLK_TPYE);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  radioEvents.TxDone = OnTxDone;
  radioEvents.TxTimeout = OnTxTimeout;
  radioEvents.RxDone = OnRxDone;
  radioEvents.RxError = OnRxError;

  Radio.Init(&radioEvents);
  Radio.SetChannel(RF_FREQUENCY);
  Radio.SetTxConfig(MODEM_LORA, TX_OUTPUT_POWER, 0, LORA_BANDWIDTH,
                    LORA_SPREADING_FACTOR, LORA_CODINGRATE,
                    LORA_PREAMBLE_LENGTH, LORA_FIX_LENGTH_PAYLOAD_ON, true, 0,
                    0, LORA_IQ_INVERSION_ON, 3000);
  Radio.SetRxConfig(MODEM_LORA, LORA_BANDWIDTH, LORA_SPREADING_FACTOR,
                    LORA_CODINGRATE, 0, LORA_PREAMBLE_LENGTH,
                    LORA_SYMBOL_TIMEOUT, LORA_FIX_LENGTH_PAYLOAD_ON, 0, true,
                    0, 0, LORA_IQ_INVERSION_ON, true);

  // Id inicial aleatorio: tras reiniciar una placa, el otro nodo no confunde
  // sus mensajes nuevos con duplicados.
  nextMessageId = (Radio.Random() % 1000000UL) + 1;
  randomSeed(Radio.Random());

  Serial.printf("\nPagoGotchi LoRa prueba, nodo=%s, receptor=%s\n", DEVICE_ID,
                PEER_ID);
  Serial.printf("Frecuencia=%lu Hz, SF=%u, BW=125 kHz, potencia=%u dBm\n",
                static_cast<unsigned long>(RF_FREQUENCY),
                LORA_SPREADING_FACTOR, TX_OUTPUT_POWER);
  printHelp();
  startReceive();
}

void loop() {
  Radio.IrqProcess();

  if (rxPending) {
    processReceivedPacket();
  }

  if (linkState == LinkState::WAITING_FOR_ACK &&
      millis() - ackStartedAt >= ackTimeoutMs) {
    if (txAttempts < MAX_ATTEMPTS) {
      Serial.println("ACK no recibido; reintentando.");
      sendData();
    } else {
      Serial.printf("ERROR: se agotaron los reintentos; sin ACK id=%lu.\n",
                    static_cast<unsigned long>(activeMessageId));
      Serial.printf("LOG,%lu,%u,%u,FALLO,,,,\n",
                    static_cast<unsigned long>(activeMessageId),
                    static_cast<unsigned>(activeBytes), txAttempts);
      ++stats.failed;
      setStatus(String("SIN ACK (") + txAttempts + " intentos)");
      finishExchange();
    }
  }

  if (testRemaining > 0 && linkState == LinkState::LISTENING && !ackPending &&
      static_cast<int32_t>(millis() - testNextAt) >= 0) {
    const uint32_t seq = testTotal - testRemaining + 1;
    --testRemaining;
    beginMessage(buildTestPayload(seq, testLength));
  }

  if (testTotal > 0 && testRemaining == 0 && !ackPending &&
      linkState == LinkState::LISTENING) {
    setStatus("Fin de prueba");
    testTotal = 0;
    Serial.println("Prueba automatica terminada.");
    printStats();
  }

  processSerialInput();
  processButton();

  // Dibujar tarda varios ms: se evita durante una transmision para atender
  // TxDone a tiempo y volver a escuchar antes de que llegue el ACK.
  if (uiDirty && linkState != LinkState::TRANSMITTING && !rxPending) {
    drawScreen();
  }
}

void OnTxDone() {
  if (txPacketType == PacketType::DATA) {
    Serial.println("TX DATA completado; esperando ACK.");
    ackStartedAt = millis();
    // Jitter para que dos nodos que chocan no reintenten al mismo tiempo.
    ackTimeoutMs = ACK_TIMEOUT_MS + random(ACK_JITTER_MS);
    setStatus(String("Esperando ACK ") + txAttempts + "/" + MAX_ATTEMPTS);
  } else {
    Serial.println("TX ACK completado.");
  }
  // Si se envio un ACK mientras se esperaba el propio, se vuelve a esperar.
  startReceive();
}

void OnTxTimeout() {
  Serial.println("ERROR: timeout de transmision.");
  setStatus("Error de transmision");
  if (txPacketType == PacketType::DATA) {
    ackStartedAt = millis();
    ackTimeoutMs = 0;  // se reintenta en el siguiente loop
  }
  startReceive();
}

void OnRxDone(uint8_t* payload, uint16_t size, int16_t rssi, int8_t snr) {
  if (size >= sizeof(rxPacket)) {
    size = sizeof(rxPacket) - 1;
  }
  memcpy(rxPacket, payload, size);
  rxPacket[size] = '\0';
  lastRssi = rssi;
  lastSnr = snr;
  rxPending = true;
  Radio.Sleep();
}

void OnRxError() {
  ++stats.rxErrors;
  setStatus("Error CRC");
  Serial.println("RX error (CRC); paquete descartado.");
  startReceive();
}
