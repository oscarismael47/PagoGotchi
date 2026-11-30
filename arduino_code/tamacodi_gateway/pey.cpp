#include "pey.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <atomic>
#include <time.h>

#if __has_include("arduino_secrets.h")
#include "arduino_secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef PEY_API_KEY
#define PEY_API_KEY ""
#endif
// Opcional: cuenta bancaria registrada que recibe los cobros CoDi.
#ifndef PEY_BANK_ACCOUNT_ID
#define PEY_BANK_ACCOUNT_ID ""
#endif
// Paginas a las que Pey redirige despues de un enlace de pago (HTTPS).
#ifndef PEY_SUCCESS_URL
#define PEY_SUCCESS_URL "https://pey.mx"
#endif
#ifndef PEY_BACK_URL
#define PEY_BACK_URL "https://pey.mx"
#endif

// Certificados raiz incluidos en el core de ESP32.
extern const uint8_t caBundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caBundleEnd[] asm("_binary_x509_crt_bundle_end");

namespace {

constexpr char PEY_BASE_URL[] = "https://api.pey.mx";
constexpr size_t TEXT_SIZE = RESULT_MAX - 4;  // la hora ocupa 4 bytes
constexpr uint32_t MIN_PUSH_EXPIRY = 360;
constexpr uint8_t MAX_SYNC_ITEMS = 16;
constexpr int32_t TIME_OFFSET_SECONDS = -6 * 3600;  // centro de Mexico
constexpr size_t TEST_QR_LENGTH = 520;

enum class Job : uint8_t { IDLE, RUNNING, DONE };

std::atomic<Job> job{Job::IDLE};
TaskHandle_t taskHandle = nullptr;
PayParams params;
bool jobOk = false;
Fail jobFailure = Fail::CONNECTION;
int jobStatus = 0;
char result[TEXT_SIZE];
size_t resultLength = 0;
uint8_t testPolls = 0;  // en pruebas, el pago llega en la tercera consulta

bool failWith(Fail failure) {
  jobFailure = failure;
  return false;
}

// Agrega una linea completa; devuelve false si ya no cabe.
bool append(const String& line) {
  if (resultLength + line.length() + 1 > TEXT_SIZE - 1) return false;
  memcpy(result + resultLength, line.c_str(), line.length());
  resultLength += line.length();
  result[resultLength++] = '\n';
  result[resultLength] = '\0';
  return true;
}

uint32_t toCents(JsonVariantConst amount) {
  return static_cast<uint32_t>(llround(amount.as<double>() * 100.0));
}

// Los identificadores van en la ruta de la URL.
bool validId(const char* id) {
  if (!id[0]) return false;
  for (const char* c = id; *c; ++c) {
    if (!isAlphaNumeric(*c) && *c != '-' && *c != '_') return false;
  }
  return true;
}

// --------------------------------------------------------- Modo de prueba

// Respuestas con la forma que documenta Pey, para probar todo sin llamarlo.
String testResponse(const String& path) {
  const uint32_t now = currentEpoch();
  const uint32_t cents = params.cents ? params.cents : 4200;
  const String amount = String(cents / 100.0, 2);
  const String paid = "{\"id\":\"TXTEST0001\",\"status\":\"PAID\",\"amount\":" +
                      amount + ",\"datePaid\":" + String(now) + "}";
  if (path == "/codi/qr") {
    String qr = "TamaKodi PRUEBA LORA - NO ES UN COBRO - ";
    while (qr.length() < TEST_QR_LENGTH) {
      qr += static_cast<char>('A' + qr.length() % 26);
    }
    return "{\"id\":\"QRTEST0001\",\"qrString\":\"" + qr + "\"}";
  }
  if (path == "/codi/pn") {
    return "{\"transactionId\":\"TXTEST0001\",\"codiId\":\"00000000000000000001\"}";
  }
  if (path == "/payment-link/create") {
    return "{\"id\":\"PLTEST0001\",\"url\":\"https://example.invalid/prueba\"}";
  }
  const bool done = ++testPolls >= 3;
  if (path.startsWith("/transaction/codi/qr/")) {
    return done ? "{\"items\":[" + paid + "]}" : String("{\"items\":[]}");
  }
  if (path.startsWith("/payment-link/")) {
    return done ? "{\"status\":\"PAID\",\"transactions\":[{\"transactionId\":"
                  "\"TXTEST0001\",\"amount\":" +
                      amount + ",\"datePaid\":" + String(now) + "}]}"
                : String("{\"status\":\"PENDING\",\"transactions\":[]}");
  }
  if (path == "/transaction/api-key") {
    String list = "{\"items\":[";
    for (int i = 0; i < 20; ++i) {
      if (i) list += ',';
      list += "{\"id\":\"01TESTTRANSACTION00000" + String(100 + i) +
              "\",\"status\":\"PAID\",\"amount\":" + String(10 + i) +
              ".50,\"payableType\":\"API_CODI_QR\",\"payableId\":"
              "\"01TESTPAYABLE0000000000" +
              String(100 + i) + "\",\"datePaid\":" + String(now - i * 60) +
              "}";
    }
    return list + "],\"nextToken\":null}";
  }
  return done ? paid
              : String("{\"id\":\"TXTEST0001\",\"status\":\"PENDING\"}");
}

// -------------------------------------------------------------------- HTTP

// GET si body esta vacio; POST en caso contrario.
bool call(const String& path, const String& body, String& response) {
  if (params.flags & REQUEST_TEST) {
    jobStatus = 200;
    response = testResponse(path);
    return true;
  }
  WiFiClientSecure client;
  client.setCACertBundle(caBundleStart, caBundleEnd - caBundleStart);
  HTTPClient http;
  http.setTimeout(20000);
  if (!http.begin(client, PEY_BASE_URL + path)) {
    return failWith(Fail::CONNECTION);
  }
  http.addHeader("Accept", "application/json");
  http.addHeader("Authorization", String("Bearer ") + PEY_API_KEY);
  if (body.length()) http.addHeader("Content-Type", "application/json");

  // La ruta puede incluir identificadores, pero nunca el token.
  Serial.printf("PEY: %s %s\n", body.length() ? "POST" : "GET", path.c_str());
  jobStatus = body.length() ? http.POST(body) : http.GET();
  Serial.printf("PEY: estado HTTP %d\n", jobStatus);
  if (jobStatus < 0) {
    char detail[96] = "";
    const int code = client.lastError(detail, sizeof(detail));
    Serial.printf("ERR:PEY_CONEXION:%s tls=%d %s\n",
                  HTTPClient::errorToString(jobStatus).c_str(), code, detail);
    http.end();
    return failWith(Fail::CONNECTION);
  }
  if (jobStatus < 200 || jobStatus >= 300) {
    // El cuerpo suele explicar el rechazo.
    Serial.println("ERR:PEY_RESPUESTA:" + http.getString().substring(0, 300));
    http.end();
    return failWith(Fail::HTTP);
  }
  response = http.getString();
  http.end();
  return true;
}

// Campos comunes de los cobros nuevos.
void addCommon(JsonDocument& request) {
  if (params.label[0]) request["concept"] = params.label;
  request["numRef"] = String(params.numRef % 10000000UL);
  if (PEY_BANK_ACCOUNT_ID[0]) request["bankAccountId"] = PEY_BANK_ACCOUNT_ID;
  request["metadata"]["origen"] = "TamaKodi";
}

// Respuesta "primero\nsegundo" con dos campos obligatorios.
bool creation(const String& path, JsonDocument& request, const char* idField,
              const char* contentField) {
  String body;
  serializeJson(request, body);
  String response;
  if (!call(path, body, response)) return false;
  JsonDocument document;
  if (deserializeJson(document, response)) return failWith(Fail::BAD_RESPONSE);
  const char* id = document[idField] | "";
  const char* content = document[contentField] | "";
  if (!id[0] || !content[0] || strlen(id) >= PEY_ID_SIZE) {
    return failWith(Fail::BAD_RESPONSE);
  }
  if (!append(id) || !append(content)) return failWith(Fail::TOO_LARGE);
  result[--resultLength] = '\0';  // sin salto de linea final
  Serial.printf("PEY: creado %s (%u caracteres)\n", id,
                static_cast<unsigned>(strlen(content)));
  return true;
}

bool createQr() {
  JsonDocument request;
  request["amount"] = params.cents / 100.0;
  request["expiration"] = params.expiry;
  addCommon(request);
  testPolls = 0;
  return creation("/codi/qr", request, "id", "qrString");
}

bool createPush() {
  if (params.cents == 0 || strlen(params.phone) != 10) {
    return failWith(Fail::BAD_REQUEST);
  }
  JsonDocument request;
  request["amount"] = params.cents / 100.0;
  request["phoneNumber"] = params.phone;
  request["expiration"] = max(params.expiry, MIN_PUSH_EXPIRY);
  addCommon(request);
  testPolls = 0;
  return creation("/codi/pn", request, "transactionId", "codiId");
}

bool createLink() {
  if (params.cents == 0) return failWith(Fail::BAD_REQUEST);
  JsonDocument request;
  request["amount"] = params.cents / 100.0;
  request["successUrl"] = PEY_SUCCESS_URL;
  request["backUrl"] = PEY_BACK_URL;
  request["clientReferenceId"] = String(params.numRef);
  request["metadata"]["origen"] = "TamaKodi";
  if (params.label[0]) request["metadata"]["concepto"] = params.label;
  testPolls = 0;
  return creation("/payment-link/create", request, "id", "url");
}

bool appendPayment(const char* id, JsonVariantConst item) {
  return append(String(id) + "," + toCents(item["amount"]) + "," +
                item["datePaid"].as<uint32_t>());
}

bool status() {
  if (!validId(params.peyId)) return failWith(Fail::BAD_REQUEST);
  const String id(params.peyId);
  const String path = params.op == Op::QR_STATUS ? "/transaction/codi/qr/" + id
                      : params.op == Op::PUSH_STATUS ? "/transaction/" + id
                                                     : "/payment-link/" + id;
  String response;
  if (!call(path, "", response)) return false;

  // La metadata puede ser grande y no se necesita.
  JsonDocument filter;
  for (JsonVariant item : {filter["items"][0].to<JsonVariant>(),
                           filter.as<JsonVariant>()}) {
    item["id"] = true;
    item["status"] = true;
    item["amount"] = true;
    item["datePaid"] = true;
  }
  filter["transactions"][0]["transactionId"] = true;
  filter["transactions"][0]["amount"] = true;
  filter["transactions"][0]["datePaid"] = true;
  JsonDocument document;
  if (deserializeJson(document, response,
                      DeserializationOption::Filter(filter))) {
    return failWith(Fail::BAD_RESPONSE);
  }

  if (params.op == Op::QR_STATUS) {
    if (!document["items"].is<JsonArray>()) {
      return failWith(Fail::BAD_RESPONSE);
    }
    bool paid = false;
    for (JsonObject item : document["items"].as<JsonArray>()) {
      if (strcmp(item["status"] | "", "PAID") == 0) paid = true;
    }
    append(paid ? "PAID" : "PENDING");
    for (JsonObject item : document["items"].as<JsonArray>()) {
      if (strcmp(item["status"] | "", "PAID") != 0) continue;
      if (!appendPayment(item["id"] | "", item)) break;
    }
    return true;
  }

  const char* state = document["status"] | "";
  if (!state[0]) return failWith(Fail::BAD_RESPONSE);
  const bool paid = strcmp(state, "PAID") == 0;
  append(paid                              ? "PAID"
         : strcmp(state, "PROCESSING") == 0 ? "PROCESSING"
                                            : "PENDING");
  if (!paid) return true;
  if (params.op == Op::PUSH_STATUS) {
    appendPayment(document["id"] | params.peyId, document.as<JsonVariant>());
    return true;
  }
  for (JsonObject item : document["transactions"].as<JsonArray>()) {
    if (!appendPayment(item["transactionId"] | "", item)) break;
  }
  return true;
}

// Ultimos pagos de la llave API (primera pagina: hasta 80 movimientos).
bool synchronize() {
  String response;
  if (!call("/transaction/api-key", "", response)) return false;
  JsonDocument filter;
  const char* fields[] = {"id",          "status",    "amount",
                          "payableType", "payableId", "datePaid"};
  for (const char* field : fields) filter["items"][0][field] = true;
  JsonDocument document;
  if (deserializeJson(document, response,
                      DeserializationOption::Filter(filter)) ||
      !document["items"].is<JsonArray>()) {
    return failWith(Fail::BAD_RESPONSE);
  }

  const uint32_t now = currentEpoch();
  const int32_t today = (static_cast<int64_t>(now) + TIME_OFFSET_SECONDS) / 86400;
  uint32_t count = 0;
  uint64_t total = 0;
  for (JsonObject item : document["items"].as<JsonArray>()) {
    if (strcmp(item["status"] | "", "PAID") != 0 || !now) continue;
    const int64_t paidAt = item["datePaid"].as<uint32_t>();
    if ((paidAt + TIME_OFFSET_SECONDS) / 86400 != today) continue;
    ++count;
    total += toCents(item["amount"]);
  }
  append(String(count) + "," + String(static_cast<uint32_t>(total)));

  uint8_t listed = 0;
  for (JsonObject item : document["items"].as<JsonArray>()) {
    if (strcmp(item["status"] | "", "PAID") != 0) continue;
    const char* type = item["payableType"] | "";
    const char kind = strcmp(type, "API_CODI_PN") == 0    ? 'P'
                      : strcmp(type, "PAYMENT_LINK") == 0 ? 'L'
                                                          : 'Q';
    const String line = String(kind) + "," + (item["payableId"] | "") + "," +
                        (item["id"] | "") + "," + toCents(item["amount"]) +
                        "," + item["datePaid"].as<uint32_t>();
    if (!append(line) || ++listed >= MAX_SYNC_ITEMS) break;
  }
  return true;
}

bool run() {
  jobStatus = 0;
  resultLength = 0;
  result[0] = '\0';
  switch (params.op) {
    case Op::CREATE_QR:
      return createQr();
    case Op::CREATE_PUSH:
      return createPush();
    case Op::CREATE_LINK:
      return createLink();
    case Op::SYNC:
      return synchronize();
    default:
      return status();
  }
}

// La tarea solo usa la red; la radio y la OLED quedan en otras tareas.
void peyTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    jobOk = run();
    job.store(Job::DONE);
  }
}

}  // namespace

bool wifiConfigured() {
  return strlen(WIFI_SSID) > 0 && strlen(WIFI_PASSWORD) > 0;
}

bool tokenConfigured() { return strlen(PEY_API_KEY) > 0; }

bool wifiOnline() { return WiFi.status() == WL_CONNECTED; }

String wifiIp() {
  return wifiOnline() ? WiFi.localIP().toString() : String("-");
}

uint32_t currentEpoch() {
  const time_t now = time(nullptr);
  return now > 1700000000 ? static_cast<uint32_t>(now) : 0;
}

void peyBegin() {
  xTaskCreatePinnedToCore(peyTask, "pey", 14336, nullptr, 1, &taskHandle, 0);
  if (!wifiConfigured()) return;
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

bool peyStart(const PayParams& request) {
  if (job.load() == Job::RUNNING || !taskHandle) return false;
  params = request;
  job.store(Job::RUNNING);
  xTaskNotifyGive(taskHandle);
  return true;
}

bool peyPoll(bool& ok, Fail& failure, int& httpStatus, const char*& text) {
  if (job.load() != Job::DONE) return false;
  job.store(Job::IDLE);
  ok = jobOk;
  failure = jobFailure;
  httpStatus = jobStatus;
  text = result;
  return true;
}
