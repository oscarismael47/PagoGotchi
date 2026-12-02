// Configuracion de TFT_eSPI para Heltec WiFi LoRa 32 V4 + ILI9488 SPI.
// TFT_eSPI la toma de esta carpeta en lugar del User_Setup.h de la libreria.
#define USER_SETUP_INFO "PagoGotchi Heltec V4 + ILI9488 SPI"

#define ILI9488_DRIVER

// Dejan libres los GPIO 38 a 42 para el conector GNSS de la placa (GPS), y
// aprovechan los pines que quedaron sin el teclado. 15 y 16 son los contactos
// superiores ya soldados. Se evita el GPIO 43 (TX de arranque) y el 34
// (VGNSS_Ctrl, energia del GPS). MOSI y SCLK se comparten con la microSD y el
// tactil. Tampoco usan LoRa (8-14), OLED (17, 18, 21), el amplificador LoRa
// (2, 5, 7, 46) ni el USB (19, 20).
#define TFT_MISO 6  // lo usa la microSD; no conectar SDO de la TFT
#define TFT_CS 3
#define TFT_RST -1  // RESET de la TFT al pin RST de la placa; ademas se reinicia por comando
#define TFT_DC 15
#define TFT_MOSI 16
#define TFT_SCLK 44

// El SX1262 usa el otro bus SPI. Sin esta linea TFT_eSPI tambien puede
// reiniciar el ESP32-S3 al iniciar la pantalla.
#define USE_HSPI_PORT

#define SPI_FREQUENCY 20000000

// Panel tactil XPT2046: T_CLK, T_DIN y T_DO van a los mismos pines que SCLK,
// MOSI y MISO; solo su CS es propio. T_IRQ no se conecta (se consulta).
// Debe coincidir con TOUCH_CS_PIN de config.h.
#define TOUCH_CS 4
#define SPI_TOUCH_FREQUENCY 2500000

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
