#include "payments.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <atomic>
#include <esp_random.h>
#include <qrcode.h>

#include "config.h"

#if __has_include("arduino_secrets.h")
#include "arduino_secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define PEY_API_KEY ""
#endif

// Certificados raiz incluidos en el core de ESP32.
extern const uint8_t caBundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caBundleEnd[] asm("_binary_x509_crt_bundle_end");

namespace {

constexpr char PEY_API_URL[] = "https://api.pey.mx/codi/qr";
constexpr uint8_t QR_MAX_MODULES = 121;
constexpr uint8_t QR_PACKED_BYTES = (QR_MAX_MODULES + 7) / 8;
constexpr uint8_t QR_MAX_VERSION = 24;
constexpr size_t PAYLOAD_SIZE = 1600;

enum class Job : uint8_t { IDLE, RUNNING, DONE };

std::atomic<Job> job{Job::IDLE};
TaskHandle_t taskHandle = nullptr;
uint32_t jobCents = 0;
QrError jobError = QrError::NONE;
char jobPayload[PAYLOAD_SIZE];
bool jobCanceled = false;  // solo la usa la tarea principal

int httpStatus = 0;

uint8_t matrix[QR_MAX_MODULES][QR_PACKED_BYTES];
uint8_t matrixSize = 0;

QrError requestQr(uint32_t cents) {
  WiFiClientSecure client;
  client.setCACertBundle(caBundleStart, caBundleEnd - caBundleStart);
  HTTPClient http;
  http.setTimeout(20000);
  if (!http.begin(client, PEY_API_URL)) return QrError::CONNECTION;

  JsonDocument request;
  request["amount"] = static_cast<double>(cents) / 100.0;
  request["concept"] = "Cobro TamaCoDi";
  request["expiration"] = 0;
  char reference[8];
  snprintf(reference, sizeof(reference), "%07lu",
           static_cast<unsigned long>(esp_random() % 10000000UL));
  request["numRef"] = reference;

  String body;
  serializeJson(request, body);
  http.addHeader("Accept", "application/json");
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + PEY_API_KEY);
  Serial.println("PEY: solicitando QR...");
  const int status = http.POST(body);
  httpStatus = status;
  Serial.printf("PEY: estado HTTP %d\n", status);
  if (status < 0) {
    char detail[96] = "";
    const int code = client.lastError(detail, sizeof(detail));
    Serial.printf("ERR:PEY_CONEXION:%s tls=%d %s\n",
                  HTTPClient::errorToString(status).c_str(), code, detail);
    http.end();
    return QrError::CONNECTION;
  }
  if (status < 200 || status >= 300) {
    // El cuerpo suele explicar el rechazo; nunca se imprime el token.
    Serial.println("ERR:PEY_RESPUESTA:" + http.getString().substring(0, 300));
    http.end();
    return QrError::HTTP;
  }

  const String responseBody = http.getString();
  http.end();
  JsonDocument response;
  if (deserializeJson(response, responseBody)) return QrError::BAD_RESPONSE;
  const char* qrString = response["qrString"] | "";
  if (qrString[0] == '\0') return QrError::BAD_RESPONSE;
  Serial.printf("PEY: qrString de %u caracteres\n",
                static_cast<unsigned>(strlen(qrString)));
  if (strlcpy(jobPayload, qrString, sizeof(jobPayload)) >=
      sizeof(jobPayload)) {
    return QrError::TOO_LARGE;
  }
  return QrError::NONE;
}

// La tarea solo usa la red; la pantalla y la microSD quedan en loop().
void peyTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    jobError = requestQr(jobCents);
    job.store(Job::DONE);
  }
}

void captureMatrix(esp_qrcode_handle_t code) {
  const int modules = esp_qrcode_get_size(code);
  if (modules < 21 || modules + 8 > QR_MAX_MODULES) return;
  memset(matrix, 0, sizeof(matrix));
  matrixSize = modules + 8;
  for (int row = 0; row < modules; ++row) {
    for (int column = 0; column < modules; ++column) {
      if (!esp_qrcode_get_module(code, column, row)) continue;
      const uint8_t c = column + 4;
      matrix[row + 4][c / 8] |= static_cast<uint8_t>(1U << (7 - c % 8));
    }
  }
}

bool wifiConfigured() {
  return strlen(WIFI_SSID) > 0 && strlen(WIFI_PASSWORD) > 0;
}

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

}  // namespace

void netBegin() {
  xTaskCreatePinnedToCore(peyTask, "pey", 12288, nullptr, 1, &taskHandle, 0);
  if (!wifiConfigured()) return;
  // La hora se sincroniza sola en cuanto haya internet.
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.google.com");
  connectWifi();
}

void netReconnect() {
  if (!wifiConfigured()) return;
  WiFi.disconnect();
  connectWifi();
}

WifiState netState() {
  if (!wifiConfigured()) return WifiState::NOT_CONFIGURED;
  return WiFi.status() == WL_CONNECTED ? WifiState::CONNECTED
                                       : WifiState::CONNECTING;
}

String netIp() {
  return netState() == WifiState::CONNECTED ? WiFi.localIP().toString()
                                            : String("-");
}

bool peyConfigured() { return strlen(PEY_API_KEY) > 0; }

QrError peyStart(uint32_t cents) {
  if (netState() != WifiState::CONNECTED) return QrError::NO_WIFI;
  if (!peyConfigured()) return QrError::NO_TOKEN;
  if (job.load() == Job::RUNNING || !taskHandle) return QrError::BUSY;
  jobCents = cents;
  jobCanceled = false;
  matrixSize = 0;
  job.store(Job::RUNNING);
  xTaskNotifyGive(taskHandle);
  return QrError::NONE;
}

bool peyPoll(QrError& error) {
  if (job.load() != Job::DONE) return false;
  job.store(Job::IDLE);
  if (jobCanceled) return false;
  error = jobError;
  if (error == QrError::NONE && !qrBuild(jobPayload)) {
    error = QrError::TOO_LARGE;
  }
  return true;
}

void peyCancel() { jobCanceled = true; }

bool qrBuild(const char* payload) {
  matrixSize = 0;
  esp_qrcode_config_t config = ESP_QRCODE_CONFIG_DEFAULT();
  config.display_func = captureMatrix;
  config.max_qrcode_version = QR_MAX_VERSION;
  config.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
  const bool ok =
      esp_qrcode_generate(&config, payload) == ESP_OK && matrixSize > 0;
  if (ok) {
    Serial.printf("QR: %u modulos por lado (con margen)\n", matrixSize);
  } else {
    Serial.println("ERR:QR_NO_CABE");
  }
  return ok;
}

uint8_t qrSize() { return matrixSize; }

bool qrModule(uint8_t row, uint8_t column) {
  return (matrix[row][column / 8] & (1U << (7 - column % 8))) != 0;
}

const char* qrErrorText(QrError error) {
  switch (error) {
    case QrError::NO_WIFI:
      return "Sin Wi-Fi todavia";
    case QrError::NO_TOKEN:
      return "Falta el token de Pey";
    case QrError::BUSY:
      return "Termino la anterior...";
    case QrError::CONNECTION:
      return "No pude conectar";
    case QrError::HTTP: {
      static char message[32];
      snprintf(message, sizeof(message), "Pey respondio %d", httpStatus);
      return message;
    }
    case QrError::BAD_RESPONSE:
      return "Respuesta sin QR";
    case QrError::TOO_LARGE:
      return "QR demasiado grande";
    default:
      return "";
  }
}
