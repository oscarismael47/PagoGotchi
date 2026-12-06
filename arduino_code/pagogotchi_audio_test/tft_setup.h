// Configuracion de TFT_eSPI para Heltec WiFi LoRa 32 V4 + ILI9488 SPI.
// TFT_eSPI la toma de esta carpeta en lugar del User_Setup.h de la libreria.
#define USER_SETUP_INFO "PagoGotchi Heltec V4 + ILI9488 SPI"

#define ILI9488_DRIVER

// Pines consecutivos del header J3; MOSI y SCLK se comparten con la microSD.
// Evitan LoRa (8-14), OLED (17, 18, 21),
// el amplificador LoRa (2, 5, 7, 46) y el USB (19, 20).
#define TFT_MISO 6  // lo usa la microSD; no conectar SDO de la TFT
#define TFT_CS 38
#define TFT_RST 39
#define TFT_DC 40
#define TFT_MOSI 41
#define TFT_SCLK 42

// El SX1262 usa el otro bus SPI. Sin esta linea TFT_eSPI tambien puede
// reiniciar el ESP32-S3 al iniciar la pantalla.
#define USE_HSPI_PORT

#define SPI_FREQUENCY 20000000

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
