// Prueba de perifericos: Heltec WiFi LoRa 32 V4 con TFT ILI9488, lector
// microSD y teclado matricial.
// No usa LoRa ni requiere la licencia de Heltec.
#include <SD.h>
#include <TFT_eSPI.h>
#include "pins.h"

#if !ARDUINO_USB_CDC_ON_BOOT
#error "Activa USB CDC On Boot: los GPIO 43 y 44 los usa el teclado."
#endif
#if TFT_CS != 38 || TFT_MISO != 6
#error "TFT_eSPI no esta usando tft_setup.h de esta carpeta."
#endif

constexpr uint32_t SD_FREQUENCY = 4000000;
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr uint32_t MAX_AMOUNT_CENTS = 99999999;
const char* const TEST_TEXT_PATH = "/pagogotchi_test.txt";
const char* const LOG_PATH = "/pagogotchi_cobros.csv";

const char KEYS[4][3] = {
    {'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}};

TFT_eSPI tft = TFT_eSPI();
bool sdReady = false;
uint32_t amountCents = 0;

// ---------------------------------------------------------------- Pantalla

void showLine(uint8_t row, const char* label, const String& value,
              uint16_t color) {
  const int16_t y = 60 + row * 40;
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString(label, 15, y, 4);
  tft.setTextColor(color, TFT_BLACK);
  tft.setTextPadding(tft.width() - 160);
  tft.drawString(value, 150, y, 4);
  tft.setTextPadding(0);
}

void showSd(const String& value, bool ok) {
  showLine(0, "microSD", value, ok ? TFT_GREEN : TFT_RED);
  Serial.println("SD: " + value);
}

void showStatus(const String& value, bool ok) {
  showLine(3, "Estado", value, ok ? TFT_GREEN : TFT_RED);
  Serial.println("Estado: " + value);
}

String formatAmount() {
  char text[16];
  snprintf(text, sizeof(text), "$%lu.%02lu",
           static_cast<unsigned long>(amountCents / 100),
           static_cast<unsigned long>(amountCents % 100));
  return String(text);
}

void showAmount() { showLine(2, "Monto", formatAmount(), TFT_YELLOW); }

void drawBaseScreen() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawCentreString("Prueba de perifericos", tft.width() / 2, 12, 4);
  showLine(1, "Tecla", "-", TFT_WHITE);
  showAmount();
  showLine(3, "Estado", "-", TFT_WHITE);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString("* borra el monto    # lo guarda", 15, 250, 4);
  tft.drawString("Serie: s = revisar SD", 15, 282, 4);
}

// ----------------------------------------------------------------- microSD

bool writeAndVerify() {
  const String expected = "PagoGotchi " + String(millis());
  File file = SD.open(TEST_TEXT_PATH, FILE_WRITE);
  if (!file) return false;
  file.print(expected);
  file.close();

  file = SD.open(TEST_TEXT_PATH, FILE_READ);
  if (!file) return false;
  const String actual = file.readString();
  file.close();
  return actual == expected;
}

void checkSd() {
  SD.end();
  sdReady = false;
  if (!SD.begin(SD_CS_PIN, tft.getSPIinstance(), SD_FREQUENCY)) {
    showSd("No se detecta tarjeta", false);
    return;
  }
  if (!writeAndVerify()) {
    showSd("Error al escribir/leer", false);
    return;
  }
  sdReady = true;
  showSd("OK, " + String(static_cast<uint32_t>(SD.cardSize() >> 20)) + " MB",
         true);
}

bool saveAmount() {
  if (!sdReady) return false;
  File file = SD.open(LOG_PATH, FILE_APPEND);
  if (!file) return false;
  const bool ok = file.printf("%lu,%lu\n",
                              static_cast<unsigned long>(millis()),
                              static_cast<unsigned long>(amountCents)) > 0;
  file.close();
  return ok;
}

// ----------------------------------------------------------------- Teclado

void setupKeypad() {
  for (uint8_t pin : KEYPAD_ROW_PINS) pinMode(pin, INPUT);
  for (uint8_t pin : KEYPAD_COL_PINS) pinMode(pin, INPUT_PULLUP);
}

// Devuelve la primera tecla presionada, o 0. Las filas inactivas quedan en
// alta impedancia para que dos teclas a la vez no pongan en corto dos salidas.
char scanKeypad() {
  char found = 0;
  for (uint8_t row = 0; row < 4 && !found; ++row) {
    pinMode(KEYPAD_ROW_PINS[row], OUTPUT);
    digitalWrite(KEYPAD_ROW_PINS[row], LOW);
    delayMicroseconds(20);
    for (uint8_t col = 0; col < 3; ++col) {
      if (digitalRead(KEYPAD_COL_PINS[col]) == LOW) {
        found = KEYS[row][col];
        break;
      }
    }
    pinMode(KEYPAD_ROW_PINS[row], INPUT);
  }
  return found;
}

void handleKey(char key) {
  showLine(1, "Tecla", String(key), TFT_WHITE);
  Serial.printf("Tecla: %c\n", key);

  if (key >= '0' && key <= '9') {
    const uint64_t next = static_cast<uint64_t>(amountCents) * 10 + key - '0';
    if (next <= MAX_AMOUNT_CENTS) amountCents = next;
    showAmount();
  } else if (key == '*') {
    amountCents = 0;
    showAmount();
  } else if (key == '#') {
    if (amountCents == 0) {
      showStatus("Monto en cero", false);
    } else if (!saveAmount()) {
      showStatus("No se pudo guardar", false);
    } else {
      showStatus("Guardado " + formatAmount(), true);
      amountCents = 0;
      showAmount();
    }
  }
}

void processKeypad() {
  static char lastReading = 0;
  static char stableKey = 0;
  static uint32_t changedAt = 0;

  const char reading = scanKeypad();
  if (reading != lastReading) {
    lastReading = reading;
    changedAt = millis();
  }
  if (millis() - changedAt < DEBOUNCE_MS || reading == stableKey) return;
  stableKey = reading;
  if (stableKey) handleKey(stableKey);
}

void processSerialInput() {
  if (!Serial.available()) return;
  const char c = Serial.read();
  if ((c >= '0' && c <= '9') || c == '*' || c == '#') {
    handleKey(c);
  } else if (c == 's') {
    checkSd();
  }
}

// ------------------------------------------------------------------ Inicio

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("Iniciando prueba de perifericos...");

  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, LOW);  // LED de la placa apagado
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // habilita los pines Ve (3.3 V)
  // La tarjeta debe ignorar el bus mientras se inicia la pantalla.
  pinMode(SD_CS_PIN, OUTPUT);
  digitalWrite(SD_CS_PIN, HIGH);

  setupKeypad();
  tft.init();
  tft.setRotation(1);
  drawBaseScreen();

  checkSd();
  Serial.println("Listo. Comandos: 0-9 * # como teclas, s");
}

void loop() {
  processKeypad();
  processSerialInput();
}
