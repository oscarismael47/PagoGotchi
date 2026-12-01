// Gateway de PagoGotchi: puente entre LoRa y el servidor. Copia las tramas sin
// leerlas: no tiene las claves de los equipos ni el token de Pey.
// Heltec WiFi LoRa 32 V4.
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <mbedtls/base64.h>

#include "HT_SSD1306Wire.h"
#include "lora_link.h"

#if __has_include("arduino_secrets.h")
#include "arduino_secrets.h"
#endif
#if __has_include("server_secrets.h")
#include "server_secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef PAGOGOTCHI_SERVER_URL
#define PAGOGOTCHI_SERVER_URL ""
#endif
#ifndef PAGOGOTCHI_GATEWAY_TOKEN
#define PAGOGOTCHI_GATEWAY_TOKEN ""
#endif

// Certificados raiz incluidos en el core de ESP32, para servidores HTTPS.
extern const uint8_t caBundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caBundleEnd[] asm("_binary_x509_crt_bundle_end");

constexpr uint8_t BATCH = 4;           // tramas por subida
constexpr uint8_t WAIT_SECONDS = 20;   // espera de la bajada
constexpr uint16_t UPLOAD_TIMEOUT_MS = 8000;
constexpr uint16_t DOWNLOAD_TIMEOUT_MS = (WAIT_SECONDS + 8) * 1000;
constexpr uint32_t RETRY_MS = 2000;
constexpr size_t BASE64_SIZE = (FRAME_MAX + 2) / 3 * 4 + 1;

// Una conexion por tarea, que se reutiliza entre peticiones.
struct Channel {
  WiFiClient plain;
  WiFiClientSecure secure;
  HTTPClient http;
};

SSD1306Wire oled(0x3c, 500000, SDA_OLED, SCL_OLED, GEOMETRY_128_64, RST_OLED);
QueueHandle_t uplinks = nullptr;

volatile uint32_t uplinkCount = 0;
volatile uint32_t downlinkCount = 0;
volatile int serverCode = 0;  // ultimo estado HTTP; 200 = bien
volatile uint32_t serverOkAt = 0;
int16_t lastRssi = 0;
int8_t lastSnr = 0;
bool heard = false;
uint32_t lastDraw = 0;

bool configured() {
  return strlen(WIFI_SSID) && strlen(PAGOGOTCHI_SERVER_URL) &&
         strlen(PAGOGOTCHI_GATEWAY_TOKEN);
}

bool wifiOnline() { return WiFi.status() == WL_CONNECTED; }

bool serverOnline() {
  return serverOkAt && millis() - serverOkAt < DOWNLOAD_TIMEOUT_MS + 5000;
}

// ----------------------------------------------------------------- Servidor

// GET si body esta vacio; POST en caso contrario. Devuelve el estado HTTP.
int exchange(Channel& channel, const String& path, const String& body,
             uint16_t timeout, String& response) {
  const String url = String(PAGOGOTCHI_SERVER_URL) + path;
  HTTPClient& http = channel.http;
  http.setReuse(true);
  http.setTimeout(timeout);
  const bool begun = url.startsWith("https://")
                         ? http.begin(channel.secure, url)
                         : http.begin(channel.plain, url);
  if (!begun) return -1;
  http.addHeader("Authorization", String("Bearer ") + PAGOGOTCHI_GATEWAY_TOKEN);
  if (body.length()) http.addHeader("Content-Type", "application/json");
  const int code = body.length() ? http.POST(body) : http.GET();
  if (code == 200) response = http.getString();
  http.end();
  return code;
}

// Transmite por LoRa las tramas que entrega el servidor.
void transmit(const String& response) {
  JsonDocument document;
  if (deserializeJson(document, response)) return;
  for (JsonVariant item : document["tramas"].as<JsonArray>()) {
    const char* text = item | "";
    LinkFrame frame = {};
    size_t length = 0;
    if (mbedtls_base64_decode(frame.data, sizeof(frame.data), &length,
                              reinterpret_cast<const uint8_t*>(text),
                              strlen(text)) ||
        !isFrame(frame.data, length) ||
        frame.data[FRAME_DIRECTION] != FRAME_DOWN) {
      continue;
    }
    frame.length = length;
    // Con la cola llena se espera: la radio tarda en cada trama.
    for (int i = 0; i < 30 && !linkSend(frame); ++i) {
      vTaskDelay(pdMS_TO_TICKS(100));
    }
    downlinkCount = downlinkCount + 1;
    Serial.printf("LORA: bajada de %u bytes\n", frame.length);
  }
}

void noteServer(int code) {
  if (code != serverCode) {
    Serial.printf("SERVIDOR: estado %d\n", code);
  }
  serverCode = code;
  if (code == 200) serverOkAt = millis();
}

void uploadTask(void*) {
  static Channel channel;
  channel.secure.setCACertBundle(caBundleStart, caBundleEnd - caBundleStart);
  static LinkFrame frame;
  for (;;) {
    if (xQueueReceive(uplinks, &frame, portMAX_DELAY) != pdTRUE) continue;
    JsonDocument document;
    JsonArray list = document["tramas"].to<JsonArray>();
    uint8_t count = 0;
    do {
      char encoded[BASE64_SIZE];
      size_t length = 0;
      mbedtls_base64_encode(reinterpret_cast<uint8_t*>(encoded),
                            sizeof(encoded), &length, frame.data, frame.length);
      encoded[length] = '\0';
      JsonObject item = list.add<JsonObject>();
      item["datos"] = encoded;
      item["rssi"] = frame.rssi;
    } while (++count < BATCH && xQueueReceive(uplinks, &frame, 0) == pdTRUE);

    if (!wifiOnline()) continue;  // el equipo reintentara
    String body;
    serializeJson(document, body);
    String response;
    int code = exchange(channel, "/gw/subida", body, UPLOAD_TIMEOUT_MS,
                        response);
    // La conexion reutilizada pudo cerrarse; repetir no duplica nada.
    if (code < 0) {
      code = exchange(channel, "/gw/subida", body, UPLOAD_TIMEOUT_MS, response);
    }
    noteServer(code);
    if (code == 200) transmit(response);
  }
}

void downloadTask(void*) {
  static Channel channel;
  channel.secure.setCACertBundle(caBundleStart, caBundleEnd - caBundleStart);
  const String path = "/gw/bajada?espera=" + String(WAIT_SECONDS);
  for (;;) {
    if (!wifiOnline()) {
      vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
      continue;
    }
    String response;
    const int code =
        exchange(channel, path, "", DOWNLOAD_TIMEOUT_MS, response);
    noteServer(code);
    if (code == 200) {
      transmit(response);
    } else {
      vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
    }
  }
}

// ------------------------------------------------------------------- Estado

String serverText() {
  if (!configured()) return "Falta configurar";
  if (serverCode == 401) return "Servidor: token no valido";
  return serverOnline() ? "Servidor: conectado" : "Servidor: sin respuesta";
}

void drawOled() {
  oled.clear();
  oled.drawString(0, 0, "PagoGotchi GATEWAY v3");
  oled.drawHorizontalLine(0, 12, oled.width());
  oled.drawString(0, 13, wifiOnline() ? "WiFi " + WiFi.localIP().toString()
                                      : String("WiFi: conectando..."));
  oled.drawString(0, 25, serverText());
  oled.drawString(0, 37, linkRadioState() == RadioState::READY
                             ? "Radio lista"
                             : "Radio iniciando (licencia?)");
  String signal = "Sin senal de PagoGotchi";
  if (heard) {
    signal = "RSSI " + String(lastRssi) + "  ^" + String(uplinkCount) + " v" +
             String(downlinkCount);
  }
  oled.drawString(0, 49, signal);
  oled.display();
}

// ------------------------------------------------------------------ Inicio

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(5);
  delay(300);
  Serial.println("Iniciando gateway PagoGotchi...");

  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // alimenta la OLED
  delay(100);
  oled.init();
  oled.setFont(ArialMT_Plain_10);

  uplinks = xQueueCreate(8, sizeof(LinkFrame));
  linkBegin();
  if (configured()) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    // La red usa el nucleo 0; la radio queda en el 1.
    xTaskCreatePinnedToCore(uploadTask, "subida", 10240, nullptr, 1, nullptr, 0);
    xTaskCreatePinnedToCore(downloadTask, "bajada", 10240, nullptr, 1, nullptr,
                            0);
  } else {
    Serial.println("AVISO: faltan datos en arduino_secrets.h o server_secrets.h");
  }
  drawOled();
  Serial.println("Gateway listo. Escribe ? para ver el estado.");
}

void loop() {
  LinkFrame frame;
  while (linkReceive(frame)) {
    // Solo suben las tramas de los equipos, no las de otros gateways.
    if (frame.data[FRAME_DIRECTION] != FRAME_UP) continue;
    heard = true;
    lastRssi = frame.rssi;
    lastSnr = frame.snr;
    uplinkCount = uplinkCount + 1;
    Serial.printf("LORA: subida de %u bytes, rssi=%d snr=%d\n", frame.length,
                  frame.rssi, frame.snr);
    xQueueSend(uplinks, &frame, 0);
  }

  if (millis() - lastDraw >= 500) {
    lastDraw = millis();
    drawOled();
  }
  if (Serial.available() && Serial.read() == '?') {
    Serial.printf(
        "GATEWAY v3 radio=%u wifi=%d configurado=%d servidor=%d http=%d "
        "subidas=%lu bajadas=%lu rssi=%d snr=%d\n",
        static_cast<unsigned>(linkRadioState()), wifiOnline(), configured(),
        serverOnline(), serverCode, static_cast<unsigned long>(uplinkCount),
        static_cast<unsigned long>(downlinkCount), lastRssi, lastSnr);
  }
  delay(2);
}
