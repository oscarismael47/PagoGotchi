// Prueba de audio: Heltec WiFi LoRa 32 V4 con amplificador MAX98357A, TFT
// ILI9488 y teclado matricial.
// No usa LoRa ni requiere la licencia de Heltec.
#include <ESP_I2S.h>
#include <TFT_eSPI.h>
#include <esp_system.h>
#include "pins.h"

#if !ARDUINO_USB_CDC_ON_BOOT
#error "Activa USB CDC On Boot: los GPIO 43 y 44 los usa el teclado."
#endif
#if TFT_CS != 38 || TFT_MISO != 6
#error "TFT_eSPI no esta usando tft_setup.h de esta carpeta."
#endif

constexpr uint32_t SAMPLE_RATE = 22050;
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr size_t BLOCK_FRAMES = 128;
constexpr uint32_t RAMP_FRAMES = SAMPLE_RATE * 3 / 1000;  // evita chasquidos

// Amplitud de cada nivel de volumen (maximo posible: 32767). El nivel 0 es
// silencio. Los niveles altos piden mas corriente a la fuente.
constexpr int16_t VOLUMES[] = {0, 1000, 2500, 5000, 9000, 16000};
constexpr uint8_t MAX_VOLUME = sizeof(VOLUMES) / sizeof(VOLUMES[0]) - 1;

struct Note {
  uint16_t hz;  // 0 es una pausa
  uint16_t ms;
};

struct Sound {
  char key;
  const char* name;
  const Note* notes;
  uint8_t count;
};

const Note TAP[] = {{1760, 40}};
const Note QR_READY[] = {{784, 90}, {1047, 90}, {1319, 160}};
const Note PAID[] = {{988, 80}, {1319, 320}};
const Note FAILED[] = {{330, 150}, {0, 60}, {220, 300}};
const Note HUNGRY[] = {{659, 150}, {523, 150}, {440, 250}};
const Note WAKE[] = {{523, 80}, {659, 80}, {784, 80}, {1047, 160}};
const Note LOW_TONE[] = {{220, 1000}};
const Note MID_TONE[] = {{1000, 1000}};
const Note HIGH_TONE[] = {{3000, 1000}};
const Note SCALE_NOTES[] = {{523, 200}, {587, 200}, {659, 200}, {698, 200},
                            {784, 200}, {880, 200}, {988, 200}, {1047, 400}};

#define SOUND(key, name, notes) \
  {key, name, notes, sizeof(notes) / sizeof(notes[0])}

const Sound SOUNDS[] = {
    SOUND('1', "Tecla", TAP),
    SOUND('2', "QR listo", QR_READY),
    SOUND('3', "Pago confirmado", PAID),
    SOUND('4', "Error", FAILED),
    SOUND('5', "Gotchi con hambre", HUNGRY),
    SOUND('6', "Gotchi despierta", WAKE),
    SOUND('7', "Tono 220 Hz", LOW_TONE),
    SOUND('8', "Tono 1000 Hz", MID_TONE),
    SOUND('9', "Tono 3000 Hz", HIGH_TONE),
    SOUND('0', "Escala", SCALE_NOTES),
};
constexpr uint8_t SOUND_COUNT = sizeof(SOUNDS) / sizeof(SOUNDS[0]);

const char KEYS[4][3] = {
    {'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}};

TFT_eSPI tft = TFT_eSPI();
I2SClass i2s;
QueueHandle_t soundQueue = nullptr;
volatile uint8_t volume = 2;
bool audioReady = false;

// ------------------------------------------------------------------- Audio

// Genera una onda cuadrada (sonido de 8 bits) en los dos canales. Devuelve
// false si hay otro sonido esperando o si fallo la escritura.
bool playNote(const Note& note) {
  static int16_t block[BLOCK_FRAMES * 2];
  const uint32_t total = SAMPLE_RATE * note.ms / 1000;
  const uint32_t step =
      static_cast<uint32_t>((static_cast<uint64_t>(note.hz) << 32) /
                            SAMPLE_RATE);
  uint32_t phase = 0;
  for (uint32_t done = 0; done < total;) {
    if (uxQueueMessagesWaiting(soundQueue)) return false;
    const size_t frames = min<uint32_t>(BLOCK_FRAMES, total - done);
    const int32_t amplitude = note.hz ? VOLUMES[volume] : 0;
    for (size_t i = 0; i < frames; ++i, ++done) {
      const uint32_t edge = min(done, total - 1 - done);
      const int32_t level =
          amplitude * static_cast<int32_t>(min(edge, RAMP_FRAMES)) /
          static_cast<int32_t>(RAMP_FRAMES);
      const int16_t sample = phase < 0x80000000UL ? level : -level;
      phase += step;
      block[i * 2] = sample;
      block[i * 2 + 1] = sample;
    }
    const size_t bytes = frames * 2 * sizeof(int16_t);
    if (i2s.write(reinterpret_cast<const uint8_t*>(block), bytes) != bytes) {
      Serial.println("ERROR: fallo la escritura I2S.");
      return false;
    }
  }
  return true;
}

// El audio va en su propia tarea para que dibujar la pantalla no lo corte.
void audioTask(void*) {
  uint8_t index = 0;
  for (;;) {
    if (xQueueReceive(soundQueue, &index, portMAX_DELAY) != pdTRUE) continue;
    const Sound& sound = SOUNDS[index];
    for (uint8_t i = 0; i < sound.count; ++i) {
      if (!playNote(sound.notes[i])) break;
    }
  }
}

// Un sonido nuevo interrumpe al anterior.
void play(uint8_t index) {
  if (audioReady) xQueueOverwrite(soundQueue, &index);
}

bool audioBegin() {
  i2s.setPins(AUDIO_BCLK_PIN, AUDIO_LRC_PIN, AUDIO_DIN_PIN);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                 I2S_SLOT_MODE_STEREO)) {
    return false;
  }
  soundQueue = xQueueCreate(1, sizeof(uint8_t));
  return soundQueue && xTaskCreatePinnedToCore(audioTask, "audio", 4096,
                                               nullptr, 2, nullptr,
                                               1) == pdPASS;
}

// ---------------------------------------------------------------- Pantalla

void showLine(uint8_t row, const char* label, const String& value,
              uint16_t color) {
  const int16_t y = 52 + row * 34;
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString(label, 15, y, 4);
  tft.setTextColor(color, TFT_BLACK);
  tft.setTextPadding(tft.width() - 150);
  tft.drawString(value, 140, y, 4);
  tft.setTextPadding(0);
}

void showVolume() {
  const String value = volume ? String(volume) + " de " + String(MAX_VOLUME)
                              : String("silencio");
  showLine(3, "Volumen", value, TFT_YELLOW);
  Serial.println("Volumen: " + value);
}

void drawBaseScreen() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawCentreString("Prueba de audio", tft.width() / 2, 12, 4);
  showLine(1, "Tecla", "-", TFT_WHITE);
  showLine(2, "Sonido", "-", TFT_WHITE);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString("1 tecla   2 QR listo   3 pago", 15, 200, 4);
  tft.drawString("4 error   5 hambre   6 despierta", 15, 228, 4);
  tft.drawString("7, 8, 9 tonos   0 escala", 15, 256, 4);
  tft.drawString("* baja el volumen   # lo sube", 15, 284, 4);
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

  if (key == '*' || key == '#') {
    if (key == '*' && volume > 0) volume = volume - 1;
    if (key == '#' && volume < MAX_VOLUME) volume = volume + 1;
    showVolume();
    showLine(2, "Sonido", SOUNDS[0].name, TFT_WHITE);
    play(0);
    return;
  }
  for (uint8_t i = 0; i < SOUND_COUNT; ++i) {
    if (SOUNDS[i].key != key) continue;
    showLine(2, "Sonido", SOUNDS[i].name, TFT_WHITE);
    Serial.printf("Sonido: %s\n", SOUNDS[i].name);
    play(i);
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
  if ((c >= '0' && c <= '9') || c == '*' || c == '#') handleKey(c);
}

// ------------------------------------------------------------------ Inicio

void setup() {
  Serial.begin(115200);
  // Sin computadora conectada, imprimir no debe detener la prueba.
  Serial.setTxTimeoutMs(5);
  delay(500);
  Serial.println("Iniciando prueba de audio...");

  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, LOW);  // LED de la placa apagado
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // habilita los pines Ve (3.3 V)
  // La tarjeta debe ignorar el bus de la pantalla.
  pinMode(SD_CS_PIN, OUTPUT);
  digitalWrite(SD_CS_PIN, HIGH);

  setupKeypad();
  tft.init();
  tft.setRotation(1);
  drawBaseScreen();

  audioReady = audioBegin();
  // Que I2S inicie no comprueba el cableado: solo el oido lo confirma.
  showLine(0, "I2S", audioReady ? "iniciado" : "ERROR",
           audioReady ? TFT_GREEN : TFT_RED);
  Serial.println(audioReady ? "I2S: iniciado" : "I2S: ERROR");
  showVolume();

  if (esp_reset_reason() == ESP_RST_BROWNOUT) {
    showLine(2, "Sonido", "Reinicio por bajo voltaje", TFT_RED);
    Serial.println("AVISO: el reinicio anterior fue por bajo voltaje.");
  } else {
    play(5);  // saludo
  }
  Serial.println("Listo. Comandos: 0-9 * # como teclas");
}

void loop() {
  processKeypad();
  processSerialInput();
  delay(2);
}
