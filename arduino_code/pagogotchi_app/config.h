// Pines, limites y distribucion de la pantalla.
// Los pines de la TFT estan en tft_setup.h (deben coincidir con el diagrama
// hardware/diagrama_conexiones.png).
#pragma once

#include <Arduino.h>

constexpr uint8_t SD_CS_PIN = 21;  // reset de la OLED, que no se usa aqui
constexpr uint8_t BOARD_LED_PIN = 35;  // LED de la placa: se deja apagado
constexpr uint32_t SD_FREQUENCY = 4000000;

// Entradas. El panel tactil (XPT2046) comparte el bus SPI de la TFT (SCK 44,
// MOSI 16, MISO 6) y solo agrega su CS en el GPIO 4. La TFT ocupa ahora los
// pines que eran del teclado (3, 15, 16 y 44), asi que el teclado ya no puede
// conectarse: HAS_KEYPAD debe seguir en false (keypad.cpp queda como
// referencia).
constexpr bool HAS_TOUCH = true;
constexpr bool HAS_KEYPAD = false;
constexpr uint8_t TOUCH_CS_PIN = 4;  // igual que TOUCH_CS en tft_setup.h
constexpr uint8_t KEYPAD_ROW_PINS[4] = {44, 43, 34, 3};
constexpr uint8_t KEYPAD_COL_PINS[3] = {4, 15, 16};  // 15 y 16 van soldados

constexpr bool usesKeypadPin(uint8_t pin) {
  for (uint8_t used : KEYPAD_ROW_PINS) {
    if (used == pin) return true;
  }
  for (uint8_t used : KEYPAD_COL_PINS) {
    if (used == pin) return true;
  }
  return false;
}

// Modulo GPS en el conector GNSS de la placa (cable de 8 pines; GPIO 38 a 42,
// libres porque la TFT ya no los usa). Todavia no hay firmware: los pines estan
// reservados. Segun el pinout de Heltec: GNSS_TX en 39, GNSS_RX en 38, Wake 40,
// PPS 41, RST 42 y VGNSS_Ctrl en 34 (energia del modulo). Verifica el sentido
// de RX y TX con tu modulo antes de usarlo.
constexpr bool HAS_GPS = false;
constexpr int8_t GPS_RX_PIN = 39;  // recibe el TX del modulo
constexpr int8_t GPS_TX_PIN = 38;  // envia al RX del modulo
constexpr int8_t GPS_WAKE_PIN = 40;
constexpr int8_t GPS_PPS_PIN = 41;
constexpr int8_t GPS_RST_PIN = 42;
constexpr int8_t GPS_POWER_PIN = 34;  // VGNSS_Ctrl
constexpr uint32_t GPS_BAUD = 9600;

// Brillo de la pantalla: el pin LED del modulo (lleva un transistor, Q1) va al
// GPIO 43 y se atenua con PWM. Con el pin LED fijo a 3V3 el brillo no cambia.
constexpr int8_t BACKLIGHT_PIN = 43;
constexpr bool BACKLIGHT_ACTIVE_HIGH = true;  // false con un MOSFET de canal P
constexpr uint8_t BRIGHTNESS_LEVELS = 5;
constexpr uint8_t DEFAULT_BRIGHTNESS = BRIGHTNESS_LEVELS;

// Amplificador MAX98357A (I2S).
constexpr int8_t AUDIO_LRC_PIN = 33;
constexpr int8_t AUDIO_BCLK_PIN = 47;
constexpr int8_t AUDIO_DIN_PIN = 48;
constexpr uint8_t AUDIO_MAX_LEVEL = 5;
constexpr uint8_t DEFAULT_VOLUME = 1;  // 0 = silencio

constexpr uint32_t MAX_AMOUNT_CENTS = 99999999;
constexpr uint8_t PHONE_DIGITS = 10;

// Meta semanal de cobros pagados; Gotchi la propone segun el historial.
constexpr uint16_t FIRST_WEEKLY_GOAL = 3;
constexpr uint16_t MAX_WEEKLY_GOAL = 999;

// Vigencia de los cobros (Pey exige al menos 6 minutos).
constexpr uint8_t DEFAULT_VALID_MINUTES = 10;
// El servidor avisa los pagos; la consulta del equipo es solo un respaldo.
constexpr uint32_t CHECK_EVERY_MS = 20000;
constexpr uint32_t CHECK_SLOW_MS = 40000;  // tras el limite de llamadas
constexpr uint32_t DEMO_CHECK_MS = 8000;
constexpr uint32_t FINAL_CHECK_SECONDS = 60;  // espera maxima tras vencer
constexpr uint32_t LINK_WATCH_SECONDS = 600;  // el enlace no vence en Pey
// Al conciliar solo se agregan pagos de los ultimos 7 dias.
constexpr uint32_t SYNC_ADD_SECONDS = 7UL * 86400;

// Centro de Mexico: UTC-6 sin horario de verano.
constexpr char TIME_ZONE[] = "CST6";
constexpr int32_t TIME_OFFSET_SECONDS = -6 * 3600;

// Permite pulsar teclas desde el Monitor Serie. Desactivalo fuera de pruebas.
constexpr bool SERIAL_TEST_KEYS = true;

constexpr uint32_t SLEEP_AFTER_MS = 60000;
constexpr uint32_t PET_FRAME_MS = 66;

// Orientacion de la TFT: 1 y 3 son horizontales, giradas 180 grados entre si.
constexpr uint8_t SCREEN_ROTATION = 3;

// Pantalla 480 x 320: encabezado, contenido a la izquierda, mascota a la
// derecha; bajo la mascota van los botones de cada pantalla.
constexpr int16_t SCREEN_W = 480;
constexpr int16_t SCREEN_H = 320;
constexpr int16_t HEADER_H = 36;
constexpr int16_t CONTENT_X = 8;
constexpr int16_t CONTENT_Y = 42;
constexpr int16_t CONTENT_W = 284;
constexpr int16_t CONTENT_H = 274;
constexpr int16_t PANEL_X = 298;
constexpr int16_t PANEL_Y = 42;
constexpr int16_t PANEL_W = 176;
constexpr int16_t PANEL_H = 274;
constexpr int16_t PET_X = 300;
constexpr int16_t PET_Y = 82;
constexpr int16_t PET_W = 172;
constexpr int16_t PET_H = 150;
