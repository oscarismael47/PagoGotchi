// Prueba de cableado: Heltec WiFi LoRa 32 V4 + TFT ILI9488 SPI 480x320.
// No usa LoRa ni requiere la licencia de Heltec.
#include <TFT_eSPI.h>

#if TFT_CS != 38 || TFT_SCLK != 42
#error "TFT_eSPI no esta usando tft_setup.h de esta carpeta."
#endif

TFT_eSPI tft = TFT_eSPI();
uint32_t seconds = 0;
uint32_t lastTick = 0;

void drawColorBar(int16_t x, uint16_t color, const char* label) {
  tft.fillRect(x, 90, 140, 90, color);
  tft.setTextColor(TFT_WHITE, color);
  tft.drawCentreString(label, x + 70, 122, 4);
}

void drawTestScreen() {
  tft.fillScreen(TFT_BLACK);
  // El marco debe verse completo en los cuatro bordes.
  tft.drawRect(0, 0, tft.width(), tft.height(), TFT_WHITE);

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawCentreString("PagoGotchi", tft.width() / 2, 15, 4);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawCentreString("Heltec V4 + ILI9488", tft.width() / 2, 50, 4);

  drawColorBar(15, TFT_RED, "ROJO");
  drawColorBar(170, TFT_DARKGREEN, "VERDE");
  drawColorBar(325, TFT_BLUE, "AZUL");

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawCentreString("Segundos encendido", tft.width() / 2, 205, 4);
}

void drawCounter() {
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextPadding(200);
  tft.drawCentreString(String(seconds), tft.width() / 2, 245, 6);
  tft.setTextPadding(0);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("Iniciando pantalla TFT...");

  tft.init();
  tft.setRotation(1);  // horizontal
  drawTestScreen();
  drawCounter();

  Serial.printf("Pantalla configurada: %d x %d\n", tft.width(), tft.height());
}

void loop() {
  if (millis() - lastTick >= 1000) {
    lastTick = millis();
    ++seconds;
    drawCounter();
    Serial.printf("Activo: %lu s\n", static_cast<unsigned long>(seconds));
  }
}
