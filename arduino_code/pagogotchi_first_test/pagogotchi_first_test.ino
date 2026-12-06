#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <qrcode.h>
#include <esp_system.h>
#include "arduino_secrets.h"
#include <stdio.h>
#include <string.h>

constexpr char PEY_API_URL[] = "https://api.pey.mx/codi/qr";
constexpr uint16_t COLOR_BACKGROUND = 0x0863;
constexpr uint16_t COLOR_CARD = 0x10C5;
constexpr uint16_t COLOR_CARD_EDGE = 0x29AA;
constexpr uint16_t COLOR_NAVY = 0x1128;
constexpr uint16_t COLOR_STEEL = 0x8D74;
constexpr uint16_t COLOR_STEEL_LIGHT = 0xBDF7;
constexpr uint16_t COLOR_STEEL_DARK = 0x4A92;
constexpr uint16_t COLOR_FACE = 0x1012;
constexpr uint16_t COLOR_TEAL = 0x6739;
constexpr uint16_t COLOR_PINK = 0xF0B4;
constexpr uint16_t COLOR_BLUE = 0x2D7F;
constexpr uint16_t COLOR_YELLOW = 0xFE20;
constexpr uint16_t COLOR_GREEN = 0x45A8;
constexpr uint16_t COLOR_ORANGE = 0xFC08;
constexpr uint16_t COLOR_PURPLE = 0xA29F;
constexpr uint16_t COLOR_CREAM = 0xFFDF;
constexpr uint16_t COLOR_SHADOW = 0x0020;

constexpr int16_t GRID_X = 5;
constexpr int16_t GRID_Y = 19;
constexpr int16_t GRID_COLUMN_GAP = 104;
constexpr int16_t GRID_ROW_GAP = 147;
constexpr int16_t APP_ICON_SIZE = 90;
constexpr int16_t APP_TILE_WIDTH = 98;
constexpr int16_t APP_TILE_HEIGHT = 140;
constexpr int16_t AVATAR_X = 320;
constexpr int16_t AVATAR_Y = 8;
constexpr int16_t DETAIL_AVATAR_X = 314;
constexpr int16_t DETAIL_AVATAR_Y = 52;
constexpr int16_t AVATAR_WIDTH = 160;
constexpr int16_t AVATAR_HEIGHT = 250;
constexpr size_t SERIAL_BUFFER_SIZE = 48;
constexpr uint8_t QR_MAX_MODULES = 121;
constexpr uint8_t QR_PACKED_BYTES = (QR_MAX_MODULES + 7) / 8;
constexpr uint8_t QR_MAX_VERSION = 24;

TFT_eSPI tft;
TFT_eSprite avatar(&tft);

enum class Screen : uint8_t {
  HOME,
  QR,
  PHONE,
  HISTORY,
  CLIENTS,
  REPORTS,
  SETTINGS
};

enum class QrStage : uint8_t {
  ENTRY,
  GENERATING,
  RESULT
};

Screen currentScreen = Screen::HOME;
QrStage currentQrStage = QrStage::ENTRY;
uint32_t qrAmountCents = 0;
uint8_t qrSize = 0;
uint8_t qrMatrix[QR_MAX_MODULES][QR_PACKED_BYTES] = {};
Screen lastAvatarScreen = Screen::HOME;
uint8_t lastActionFrame = 255;
bool wifiConfigured = false;
bool wifiConnectedLast = false;

void sendWifiState();

const char* screenName(Screen screen) {
  switch (screen) {
    case Screen::HOME:
      return "HOME";
    case Screen::QR:
      return "QR";
    case Screen::PHONE:
      return "PHONE";
    case Screen::HISTORY:
      return "HISTORY";
    case Screen::CLIENTS:
      return "CLIENTS";
    case Screen::REPORTS:
      return "REPORTS";
    case Screen::SETTINGS:
      return "SETTINGS";
  }
  return "HOME";
}

void sendQrMatrixToWeb() {
  if (qrSize == 0) return;

  Serial.print("STATE:QR:DATA:BEGIN:");
  Serial.println(qrSize);
  for (uint8_t row = 0; row < qrSize; ++row) {
    char encoded[QR_MAX_MODULES / 4 + 2];
    uint8_t encodedLength = 0;
    for (uint8_t column = 0; column < qrSize; column += 4) {
      uint8_t nibble = 0;
      for (uint8_t bit = 0; bit < 4 && column + bit < qrSize; ++bit) {
        bool dark = (qrMatrix[row][(column + bit) / 8] &
                     (1U << (7 - (column + bit) % 8))) != 0;
        if (dark) nibble |= 1U << (3 - bit);
      }
      encoded[encodedLength++] = "0123456789ABCDEF"[nibble];
    }
    encoded[encodedLength] = '\0';

    Serial.print("STATE:QR:ROW:");
    if (row < 100) Serial.print('0');
    if (row < 10) Serial.print('0');
    Serial.print(row);
    Serial.print(":");
    Serial.println(encoded);
  }
  Serial.println("STATE:QR:DATA:END");
}

void sendQrState() {
  Serial.print("STATE:QR:");
  if (currentQrStage == QrStage::GENERATING) {
    Serial.print("GENERATING:");
  } else if (currentQrStage == QrStage::RESULT) {
    Serial.print("RESULT:");
  } else {
    Serial.print("ENTRY:");
  }
  Serial.print(qrAmountCents);
  if (currentQrStage == QrStage::RESULT) {
    Serial.print(":");
    Serial.print(qrSize);
  }
  Serial.println();
  if (currentQrStage == QrStage::RESULT) {
    sendQrMatrixToWeb();
  }
}

void sendScreenState() {
  Serial.print("STATE:SCREEN:");
  Serial.println(screenName(currentScreen));
  if (currentScreen == Screen::QR) {
    sendQrState();
  }
  sendWifiState();
}

uint32_t lastAvatarFrame = 0;
uint8_t lastBob = 255;
bool lastBlink = false;
bool lastWave = false;
bool avatarReady = false;
char serialBuffer[SERIAL_BUFFER_SIZE];
size_t serialBufferLength = 0;
bool serialBufferOverflow = false;

const char* appLabels[] = {
  "COBRO QR",
  "COBRO TEL",
  "HISTORIAL",
  "CLIENTES",
  "REPORTES",
  "AJUSTES"
};
const char* appCaptions[] = {
  "SOLICITUD QR",
  "NUMERO MOVIL",
  "RECIENTES",
  "CONTACTOS",
  "RESUMEN",
  "PREFERENCIAS"
};
const uint16_t appIconBackgrounds[] = {
  0x11D7,
  0x1189,
  0x41A3,
  0x291E,
  0x3964,
  0x411D
};
constexpr uint8_t APP_COUNT = sizeof(appLabels) / sizeof(appLabels[0]);

void drawQrIcon(int16_t x, int16_t y, uint16_t accent) {
  const int16_t corners[][2] = {{18, 18}, {48, 18}, {18, 48}};
  for (uint8_t i = 0; i < 3; ++i) {
    int16_t px = x + corners[i][0];
    int16_t py = y + corners[i][1];
    tft.fillRect(px, py, 18, 18, accent);
    tft.fillRect(px + 4, py + 4, 10, 10, COLOR_CARD);
    tft.fillRect(px + 7, py + 7, 4, 4, accent);
  }
  tft.fillRect(x + 48, y + 48, 6, 6, accent);
  tft.fillRect(x + 60, y + 48, 6, 6, accent);
  tft.fillRect(x + 48, y + 60, 6, 6, accent);
  tft.fillRect(x + 60, y + 60, 10, 6, accent);
  tft.fillRect(x + 60, y + 58, 6, 12, accent);
}

void drawPhoneIcon(int16_t x, int16_t y, uint16_t accent) {
  tft.fillRoundRect(x + 27, y + 10, 34, 62, 7, accent);
  tft.fillRoundRect(x + 31, y + 16, 26, 44, 3, COLOR_CARD);
  tft.fillRect(x + 38, y + 20, 12, 3, COLOR_STEEL_LIGHT);
  tft.setTextColor(accent, COLOR_CARD);
  tft.drawCentreString("$", x + 44, y + 30, 4);
  tft.fillCircle(x + 44, y + 66, 2, COLOR_CREAM);
}

void drawHistoryIcon(int16_t x, int16_t y, uint16_t accent) {
  tft.drawCircle(x + 44, y + 43, 29, accent);
  tft.drawCircle(x + 44, y + 43, 27, accent);
  tft.fillRect(x + 42, y + 24, 4, 22, COLOR_CREAM);
  tft.fillRect(x + 44, y + 42, 17, 4, COLOR_CREAM);
  tft.fillRect(x + 16, y + 13, 12, 4, accent);
  tft.fillRect(x + 16, y + 13, 4, 12, accent);
}

void drawClientsIcon(int16_t x, int16_t y, uint16_t accent) {
  tft.fillCircle(x + 44, y + 28, 10, COLOR_CREAM);
  tft.fillCircle(x + 24, y + 35, 7, accent);
  tft.fillCircle(x + 64, y + 35, 7, accent);
  tft.fillRoundRect(x + 30, y + 42, 28, 23, 8, accent);
  tft.fillRoundRect(x + 11, y + 48, 22, 16, 6, COLOR_STEEL_LIGHT);
  tft.fillRoundRect(x + 55, y + 48, 22, 16, 6, COLOR_STEEL_LIGHT);
}

void drawReportsIcon(int16_t x, int16_t y, uint16_t accent) {
  tft.fillRect(x + 15, y + 62, 60, 4, COLOR_STEEL_LIGHT);
  tft.fillRoundRect(x + 20, y + 42, 12, 20, 3, accent);
  tft.fillRoundRect(x + 39, y + 29, 12, 33, 3, COLOR_TEAL);
  tft.fillRoundRect(x + 58, y + 16, 12, 46, 3, COLOR_YELLOW);
}

void drawSettingsIcon(int16_t x, int16_t y, uint16_t accent) {
  tft.fillRect(x + 39, y + 12, 10, 14, accent);
  tft.fillRect(x + 39, y + 60, 10, 14, accent);
  tft.fillRect(x + 15, y + 36, 14, 10, accent);
  tft.fillRect(x + 59, y + 36, 14, 10, accent);
  tft.fillRect(x + 22, y + 19, 10, 10, accent);
  tft.fillRect(x + 56, y + 53, 10, 10, accent);
  tft.fillRect(x + 56, y + 19, 10, 10, accent);
  tft.fillRect(x + 22, y + 53, 10, 10, accent);
  tft.fillCircle(x + 44, y + 41, 21, accent);
  tft.fillCircle(x + 44, y + 41, 10, COLOR_CARD);
  tft.fillCircle(x + 44, y + 41, 5, COLOR_CREAM);
}

void drawAppIcon(uint8_t index) {
  int16_t tileX = GRID_X + (index % 3) * GRID_COLUMN_GAP;
  int16_t tileY = GRID_Y + (index / 3) * GRID_ROW_GAP;
  int16_t iconX = tileX + 4;
  int16_t iconY = tileY + 4;
  uint16_t accent = COLOR_TEAL;

  tft.fillRoundRect(tileX, tileY, APP_TILE_WIDTH, APP_TILE_HEIGHT, 9, COLOR_CARD);
  tft.drawRoundRect(tileX, tileY, APP_TILE_WIDTH, APP_TILE_HEIGHT, 9, COLOR_CARD_EDGE);

  switch (index) {
    case 0:
      accent = COLOR_GREEN;
      break;
    case 1:
      accent = COLOR_BLUE;
      break;
    case 2:
      accent = COLOR_YELLOW;
      break;
    case 3:
      accent = COLOR_PURPLE;
      break;
    case 4:
      accent = COLOR_ORANGE;
      break;
    case 5:
      accent = COLOR_PINK;
      break;
  }

  tft.fillRoundRect(iconX, iconY, APP_ICON_SIZE, APP_ICON_SIZE, 10,
                    appIconBackgrounds[index]);
  tft.drawRoundRect(iconX, iconY, APP_ICON_SIZE, APP_ICON_SIZE, 10, COLOR_CARD_EDGE);

  switch (index) {
    case 0:
      drawQrIcon(iconX, iconY, accent);
      break;
    case 1:
      drawPhoneIcon(iconX, iconY, accent);
      break;
    case 2:
      drawHistoryIcon(iconX, iconY, accent);
      break;
    case 3:
      drawClientsIcon(iconX, iconY, accent);
      break;
    case 4:
      drawReportsIcon(iconX, iconY, accent);
      break;
    case 5:
      drawSettingsIcon(iconX, iconY, accent);
      break;
  }

  tft.setTextColor(TFT_WHITE, COLOR_CARD);
  tft.setTextSize(1);
  tft.drawCentreString(appLabels[index], tileX + APP_TILE_WIDTH / 2, tileY + 99, 1);
  tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_CARD);
  tft.drawCentreString(appCaptions[index], tileX + APP_TILE_WIDTH / 2, tileY + 115, 1);
}

void drawRobot(int8_t bob, bool blink, bool wave, Screen screen, uint8_t actionFrame) {
  constexpr int16_t ROBOT_X = 34;
  int16_t y = 39 + bob;
  int16_t armWave = wave ? -5 : 0;

  avatar.fillSprite(COLOR_BACKGROUND);
  avatar.fillRect(18, 30, 4, 4, COLOR_TEAL);
  avatar.fillRect(116, 52, 4, 4, COLOR_YELLOW);
  avatar.fillRect(10, 174, 4, 4, COLOR_PINK);
  avatar.fillRect(126, 202, 4, 4, COLOR_TEAL);

  avatar.fillRect(ROBOT_X + 40, y - 10, 12, 6, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 44, y - 18, 4, 8, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 40, y - 24, 12, 6,
                  actionFrame % 4 == 0 ? COLOR_CREAM : COLOR_TEAL);
  avatar.fillRect(ROBOT_X + 44, y - 22, 4, 2, COLOR_STEEL_LIGHT);

  avatar.fillRect(ROBOT_X + 21, y + 1, 50, 8, COLOR_NAVY);
  avatar.fillRect(ROBOT_X + 13, y + 9, 66, 8, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 5, y + 17, 82, 48, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 13, y + 65, 66, 8, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 21, y + 73, 50, 7, COLOR_NAVY);

  avatar.fillRect(ROBOT_X + 1, y + 29, 8, 24, COLOR_NAVY);
  avatar.fillRect(ROBOT_X - 3, y + 33, 5, 16, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 85, y + 29, 8, 24, COLOR_NAVY);
  avatar.fillRect(ROBOT_X + 90, y + 33, 5, 16, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 8, y + 21, 4, 40, COLOR_STEEL_LIGHT);
  avatar.fillRect(ROBOT_X + 80, y + 21, 4, 40, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 13, y + 22, 66, 42, COLOR_STEEL_LIGHT);
  avatar.fillRect(ROBOT_X + 18, y + 27, 56, 32, COLOR_FACE);

  if (blink) {
    avatar.fillRect(ROBOT_X + 28, y + 39, 11, 4, TFT_WHITE);
    avatar.fillRect(ROBOT_X + 53, y + 39, 11, 4, TFT_WHITE);
  } else {
    int8_t gazeShift = actionFrame % 8 < 3 ? 0 : actionFrame % 8 < 6 ? 1 : 0;
    avatar.fillRect(ROBOT_X + 29, y + 34, 9, 14, TFT_WHITE);
    avatar.fillRect(ROBOT_X + 54, y + 34, 9, 14, TFT_WHITE);
    avatar.fillRect(ROBOT_X + 31 + gazeShift, y + 36, 3, 10, COLOR_CREAM);
    avatar.fillRect(ROBOT_X + 56 + gazeShift, y + 36, 3, 10, COLOR_CREAM);
  }
  avatar.fillRect(ROBOT_X + 41, y + 51, 10, 3, COLOR_TEAL);
  avatar.fillRect(ROBOT_X + 38, y + 54, 16, 3, COLOR_TEAL);

  avatar.fillRect(ROBOT_X + 10, y + 83, 14, 28, COLOR_NAVY);
  avatar.fillRect(ROBOT_X + 72, y + 83, 14, 28, COLOR_NAVY);
  avatar.fillRect(ROBOT_X + 13, y + 87, 11, 22, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 73, y + 87 + armWave, 11, 22, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 8, y + 106, 19, 9, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 70, y + 106 + armWave, 19, 9, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 4, y + 109, 13, 9, COLOR_STEEL_LIGHT);
  avatar.fillRect(ROBOT_X + 76, y + 109 + armWave, 13, 9, COLOR_STEEL_LIGHT);

  avatar.fillRect(ROBOT_X + 22, y + 78, 52, 60, COLOR_NAVY);
  avatar.fillRect(ROBOT_X + 27, y + 83, 42, 49, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 32, y + 91, 32, 25, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 36, y + 95, 24, 17, COLOR_FACE);
  avatar.fillRect(ROBOT_X + 42, y + 99, 12, 5, COLOR_TEAL);
  avatar.fillRect(ROBOT_X + 38, y + 107, 20, 3, COLOR_STEEL_LIGHT);
  avatar.fillRect(ROBOT_X + 43, y + 120, 10, 5,
                  actionFrame % 4 < 2 ? COLOR_YELLOW : COLOR_TEAL);

  avatar.fillRect(ROBOT_X + 29, y + 138, 18, 28, COLOR_NAVY);
  avatar.fillRect(ROBOT_X + 51, y + 138, 18, 28, COLOR_NAVY);
  avatar.fillRect(ROBOT_X + 32, y + 141, 13, 23, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 53, y + 141, 13, 23, COLOR_STEEL);
  avatar.fillRect(ROBOT_X + 28, y + 162, 21, 9, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 50, y + 162, 21, 9, COLOR_STEEL_DARK);
  avatar.fillRect(ROBOT_X + 31, y + 164, 13, 3, COLOR_TEAL);
  avatar.fillRect(ROBOT_X + 54, y + 164, 13, 3, COLOR_TEAL);

  switch (screen) {
    case Screen::QR: {
      int8_t calculatorShift = actionFrame % 4 < 2 ? 0 : 1;
      avatar.fillRoundRect(105 + calculatorShift, y + 97, 26, 37, 3, COLOR_NAVY);
      avatar.fillRect(109 + calculatorShift, y + 101, 18, 9, COLOR_BLUE);
      avatar.fillRect(111 + calculatorShift, y + 103, 6, 2, COLOR_TEAL);
      avatar.fillRect(119 + calculatorShift, y + 103, 5, 2,
                      actionFrame % 2 ? COLOR_CREAM : COLOR_TEAL);
      uint8_t activeKey = actionFrame % 6;
      for (uint8_t key = 0; key < 6; ++key) {
        uint16_t color = key == activeKey ? COLOR_YELLOW : COLOR_STEEL_LIGHT;
        avatar.fillRoundRect(110 + calculatorShift + (key % 3) * 6,
                             y + 113 + (key / 3) * 7, 4, 4, 1, color);
      }
      if (actionFrame % 2 == 0) {
        avatar.fillRect(107 + calculatorShift + (activeKey % 3) * 6,
                        y + 112 + (activeKey / 3) * 7, 4, 3, COLOR_CREAM);
      }
      avatar.drawCircle(18, y + 119, 7, COLOR_YELLOW);
      avatar.drawFastVLine(18, y + 114, 10, COLOR_CREAM);
      avatar.drawFastHLine(15, y + 117, 6, COLOR_CREAM);
      break;
    }
    case Screen::PHONE: {
      int8_t phoneShift = actionFrame % 4 < 2 ? 0 : 2;
      avatar.fillRect(ROBOT_X + 5, y + 64, 10, 37, COLOR_NAVY);
      avatar.fillRect(ROBOT_X + 7, y + 52, 9, 20, COLOR_STEEL);
      avatar.fillRect(ROBOT_X + 1, y + 68, 12, 23, COLOR_STEEL);
      avatar.fillRect(ROBOT_X - 1, y + 62, 13, 9, COLOR_STEEL_LIGHT);
      avatar.fillRoundRect(ROBOT_X - 7 + phoneShift, y + 39, 19, 29, 3, COLOR_NAVY);
      avatar.fillRoundRect(ROBOT_X - 4 + phoneShift, y + 43, 13, 20, 2, COLOR_STEEL_DARK);
      avatar.fillRect(ROBOT_X - 2 + phoneShift, y + 47, 9, 2,
                      actionFrame % 2 ? COLOR_TEAL : COLOR_CREAM);
      avatar.fillCircle(ROBOT_X + 2 + phoneShift, y + 59, 2, COLOR_STEEL_LIGHT);
      if (actionFrame % 8 < 6) {
        avatar.drawFastVLine(15, y + 45, 10, COLOR_TEAL);
        avatar.drawFastVLine(20, y + 41, 18, COLOR_STEEL_LIGHT);
        if (actionFrame % 4 < 2) avatar.drawFastVLine(24, y + 46, 9, COLOR_TEAL);
      }
      break;
    }
    case Screen::HISTORY: {
      avatar.fillRoundRect(98, y + 96, 40, 34, 3, COLOR_NAVY);
      avatar.fillRect(102, y + 100, 32, 25, COLOR_BLUE);
      avatar.drawFastHLine(105, y + 121, 26, COLOR_STEEL_LIGHT);
      for (uint8_t bar = 0; bar < 4; ++bar) {
        uint8_t height = 5 + ((bar * 3 + actionFrame) % 6) * 2;
        uint16_t color = bar == actionFrame % 4 ? COLOR_YELLOW : COLOR_TEAL;
        avatar.fillRect(106 + bar * 6, y + 120 - height, 4, height, color);
      }
      avatar.fillRect(103, y + 131, 30, 4, COLOR_STEEL_LIGHT);
      avatar.fillRect(108 + (actionFrame % 4) * 5, y + 127, 5, 3, COLOR_CREAM);
      break;
    }
    case Screen::CLIENTS: {
      int8_t contactOffset = actionFrame % 8 < 4 ? 0 : -3;
      avatar.fillRoundRect(108, y + 35, 34, 22, 4, COLOR_CREAM);
      avatar.fillTriangle(119, y + 55, 124, y + 55, 119, y + 61, COLOR_CREAM);
      for (uint8_t dot = 0; dot < 3; ++dot) {
        uint16_t color = dot == actionFrame % 3 ? COLOR_TEAL : COLOR_STEEL_DARK;
        avatar.fillCircle(116 + dot * 9, y + 45, 2, color);
      }
      avatar.fillRoundRect(5, y + 105 + contactOffset, 25, 27, 4, COLOR_NAVY);
      avatar.fillCircle(17, y + 113 + contactOffset, 4, COLOR_CREAM);
      avatar.fillRoundRect(10, y + 119 + contactOffset, 14, 8, 3, COLOR_BLUE);
      avatar.fillRoundRect(132, y + 101 - contactOffset, 25, 27, 4, COLOR_NAVY);
      avatar.fillCircle(144, y + 109 - contactOffset, 4, COLOR_CREAM);
      avatar.fillRoundRect(137, y + 115 - contactOffset, 14, 8, 3, COLOR_TEAL);
      avatar.fillCircle(34, y + 117, 2, COLOR_YELLOW);
      avatar.fillCircle(128, y + 113, 2, COLOR_YELLOW);
      break;
    }
    case Screen::REPORTS: {
      avatar.fillRoundRect(98, y + 96, 42, 48, 3, COLOR_NAVY);
      avatar.fillRect(102, y + 100, 34, 39, COLOR_BLUE);
      avatar.drawFastHLine(106, y + 134, 26, COLOR_STEEL_LIGHT);
      for (uint8_t bar = 0; bar < 4; ++bar) {
        uint8_t height = 8 + ((bar * 2 + actionFrame) % 7) * 3;
        uint16_t color = bar == actionFrame % 4 ? COLOR_CREAM :
                         bar % 2 ? COLOR_TEAL : COLOR_YELLOW;
        avatar.fillRect(107 + bar * 6, y + 133 - height, 4, height, color);
      }
      avatar.fillCircle(108 + (actionFrame % 4) * 6, y + 133 -
                        (8 + ((actionFrame % 4) * 2 + actionFrame) % 7 * 3), 2,
                        COLOR_PINK);
      break;
    }
    case Screen::SETTINGS: {
      constexpr int8_t gearOffsetX[8] = {0, 6, 9, 6, 0, -6, -9, -6};
      constexpr int8_t gearOffsetY[8] = {-9, -6, 0, 6, 9, 6, 0, -6};
      for (uint8_t tooth = 0; tooth < 8; ++tooth) {
        uint16_t color = tooth == actionFrame ? COLOR_CREAM : COLOR_PINK;
        avatar.fillRect(129 + gearOffsetX[tooth], y + 122 + gearOffsetY[tooth],
                        5, 5, color);
      }
      avatar.fillCircle(132, y + 125, 8, COLOR_PINK);
      avatar.fillCircle(132, y + 125, 3, COLOR_NAVY);
      avatar.fillRect(112 + (actionFrame % 4) * 3, y + 139, 9, 4, COLOR_CREAM);
      break;
    }
    case Screen::HOME:
      break;
  }

  avatar.fillRect(ROBOT_X + 16, 238, 70, 5, COLOR_SHADOW);
  avatar.fillRect(ROBOT_X + 25, 243, 52, 3, COLOR_SHADOW);
  if (screen == Screen::HOME) {
    avatar.pushSprite(AVATAR_X, AVATAR_Y, COLOR_BACKGROUND);
  } else if (screen == Screen::QR) {
    avatar.pushSprite(310, 0, COLOR_BACKGROUND);
  } else {
    avatar.pushSprite(DETAIL_AVATAR_X, DETAIL_AVATAR_Y, COLOR_BACKGROUND);
  }
}

void drawHomeScreen() {
  tft.fillScreen(COLOR_BACKGROUND);
  tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_BACKGROUND);
  tft.setTextSize(1);
  tft.setCursor(10, 4);
  tft.print("PANEL PRINCIPAL");
  tft.fillRect(315, 12, 2, 296, COLOR_CARD_EDGE);

  for (uint8_t i = 0; i < APP_COUNT; ++i) {
    drawAppIcon(i);
  }

  tft.setTextColor(COLOR_TEAL, COLOR_BACKGROUND);
  tft.setTextSize(2);
  tft.drawCentreString("PagoGotchi", 400, 270, 2);

  tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_BACKGROUND);
  tft.setTextSize(1);
  tft.drawCentreString("COBROS OFFLINE", 400, 294, 1);
}

void drawScreenHeading(Screen screen) {
  const char* heading = "";
  switch (screen) {
    case Screen::QR:
      heading = "COBRO QR";
      break;
    case Screen::PHONE:
      heading = "COBRO POR TELEFONO";
      break;
    case Screen::HISTORY:
      heading = "HISTORIAL";
      break;
    case Screen::CLIENTS:
      heading = "CLIENTES";
      break;
    case Screen::REPORTS:
      heading = "REPORTES";
      break;
    case Screen::SETTINGS:
      heading = "AJUSTES";
      break;
    case Screen::HOME:
      return;
  }

  tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_BACKGROUND);
  tft.setTextSize(1);
  tft.setCursor(10, 4);
  tft.print(heading);
}

void drawDetailFooter() {
  tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_BACKGROUND);
  tft.setTextSize(1);
  tft.setCursor(24, 300);
  tft.print("Sitio web: Inicio");
}

void drawQrAvatarPanel() {
  tft.fillRoundRect(292, 20, 178, 240, 12, COLOR_CARD);
  tft.drawRoundRect(292, 20, 178, 240, 12, COLOR_CARD_EDGE);
}

void drawQrButton(int16_t x, const char* label, bool primary) {
  constexpr int16_t BUTTON_Y = 270;
  constexpr int16_t BUTTON_WIDTH = 77;
  constexpr int16_t BUTTON_HEIGHT = 40;
  uint16_t background = primary ? COLOR_TEAL : COLOR_NAVY;
  uint16_t foreground = primary ? COLOR_NAVY : TFT_WHITE;

  tft.fillRoundRect(x, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, 7, background);
  tft.drawRoundRect(x, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, 7, COLOR_CARD_EDGE);
  tft.setTextColor(foreground, background);
  tft.setTextSize(1);
  tft.drawCentreString(label, x + BUTTON_WIDTH / 2, BUTTON_Y + 12, 1);
}

void drawQrButtons() {
  const char* actionLabel = "GENERAR QR";
  bool primary = currentQrStage == QrStage::ENTRY;
  if (currentQrStage == QrStage::GENERATING) {
    actionLabel = "ESPERA...";
  } else if (currentQrStage == QrStage::RESULT) {
    actionLabel = "NUEVO COBRO";
  }

  drawQrButton(294, "ATRAS", false);
  drawQrButton(379, actionLabel, primary);
}

void drawQrAmount() {
  char amountText[20];
  unsigned long pesos = static_cast<unsigned long>(qrAmountCents / 100);
  unsigned long centavos = static_cast<unsigned long>(qrAmountCents % 100);
  snprintf(amountText, sizeof(amountText), "$%lu.%02lu", pesos, centavos);
  tft.fillRoundRect(24, 42, 242, 42, 6, COLOR_NAVY);
  tft.setTextColor(TFT_WHITE, COLOR_NAVY);
  tft.setTextSize(2);
  tft.drawCentreString(amountText, 145, 51, 2);
}

void drawQrEntryPanel() {
  static const char* keys[4][3] = {
    {"1", "2", "3"},
    {"4", "5", "6"},
    {"7", "8", "9"},
    {"CLR", "0", "DEL"}
  };
  constexpr int16_t PANEL_X = 10;
  constexpr int16_t KEY_X = 24;
  constexpr int16_t KEY_Y = 92;
  constexpr int16_t KEY_WIDTH = 76;
  constexpr int16_t KEY_HEIGHT = 44;
  constexpr int16_t KEY_GAP_X = 7;
  constexpr int16_t KEY_GAP_Y = 7;

  tft.fillRoundRect(PANEL_X, 20, 270, 292, 12, COLOR_CARD);
  tft.drawRoundRect(PANEL_X, 20, 270, 292, 12, COLOR_CARD_EDGE);
  tft.setTextColor(COLOR_TEAL, COLOR_CARD);
  tft.setTextSize(1);
  tft.drawCentreString("MONTO A COBRAR", 145, 28, 1);
  drawQrAmount();

  for (uint8_t row = 0; row < 4; ++row) {
    for (uint8_t column = 0; column < 3; ++column) {
      int16_t x = KEY_X + column * (KEY_WIDTH + KEY_GAP_X);
      int16_t y = KEY_Y + row * (KEY_HEIGHT + KEY_GAP_Y);
      uint16_t background = (row == 3 && column != 1) ? COLOR_STEEL_DARK : COLOR_NAVY;
      tft.fillRoundRect(x, y, KEY_WIDTH, KEY_HEIGHT, 6, background);
      tft.drawRoundRect(x, y, KEY_WIDTH, KEY_HEIGHT, 6, COLOR_CARD_EDGE);
      tft.setTextColor(TFT_WHITE, background);
      uint8_t textSize = row == 3 ? 1 : 2;
      tft.setTextSize(textSize);
      tft.drawCentreString(keys[row][column], x + KEY_WIDTH / 2,
                           y + (KEY_HEIGHT - 8 * textSize) / 2, textSize);
    }
  }
}

void drawQrResultPanel() {
  tft.fillRoundRect(10, 20, 270, 292, 12, COLOR_CARD);
  tft.drawRoundRect(10, 20, 270, 292, 12, COLOR_CARD_EDGE);
  tft.setTextColor(COLOR_TEAL, COLOR_CARD);
  tft.setTextSize(1);
  tft.drawCentreString("ESCANEA PARA PAGAR", 145, 26, 1);
  tft.setTextColor(TFT_WHITE, COLOR_CARD);
  tft.setTextSize(2);
  char amountText[20];
  snprintf(amountText, sizeof(amountText), "$%lu.%02lu",
           static_cast<unsigned long>(qrAmountCents / 100),
           static_cast<unsigned long>(qrAmountCents % 100));
  tft.drawCentreString(amountText, 145, 43, 2);

  if (qrSize == 0) {
    tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_CARD);
    tft.setTextSize(1);
    tft.drawCentreString("QR no disponible", 145, 150, 1);
    return;
  }

  constexpr int16_t QR_AREA_HEIGHT = 222;
  int16_t scale = QR_AREA_HEIGHT / qrSize;
  if (scale < 1) scale = 1;
  int16_t dimension = qrSize * scale;
  int16_t x = 10 + (270 - dimension) / 2;
  int16_t y = 74 + (QR_AREA_HEIGHT - dimension) / 2;
  tft.fillRect(x - 2, y - 2, dimension + 4, dimension + 4, TFT_WHITE);

  for (uint8_t row = 0; row < qrSize; ++row) {
    for (uint8_t column = 0; column < qrSize; ++column) {
      bool dark = (qrMatrix[row][column / 8] & (1U << (7 - column % 8))) != 0;
      if (dark) {
        tft.fillRect(x + column * scale, y + row * scale, scale, scale, COLOR_BACKGROUND);
      }
    }
  }
}

void drawQrLeftPanel() {
  if (currentQrStage == QrStage::RESULT) {
    drawQrResultPanel();
    return;
  }

  drawQrEntryPanel();
  if (currentQrStage == QrStage::GENERATING) {
    tft.fillRoundRect(24, 42, 242, 42, 6, COLOR_TEAL);
    tft.setTextColor(TFT_WHITE, COLOR_TEAL);
    tft.setTextSize(1);
    tft.drawCentreString("GENERANDO QR...", 145, 59, 1);
  }
}

void drawQrScreen(uint8_t actionFrame) {
  drawScreenHeading(Screen::QR);
  drawQrLeftPanel();
  drawQrAvatarPanel();
  drawRobot(0, false, false, Screen::QR, actionFrame);
  drawQrButtons();
}

void drawDetailScreen(Screen screen) {
  if (screen == Screen::QR) {
    tft.fillScreen(COLOR_BACKGROUND);
    drawQrScreen(lastActionFrame == 255 ? 0 : lastActionFrame);
    return;
  }

  if (screen == Screen::HOME) {
    drawHomeScreen();
    return;
  }

  tft.fillScreen(COLOR_BACKGROUND);
  drawScreenHeading(screen);
  tft.fillRoundRect(24, 20, 432, 252, 12, COLOR_CARD);
  tft.drawRoundRect(24, 20, 432, 252, 12, COLOR_CARD_EDGE);

  switch (screen) {
    case Screen::PHONE:
      tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_CARD);
      tft.setTextSize(2);
      tft.setCursor(44, 57);
      tft.print("Numero telefonico");
      tft.setTextColor(TFT_WHITE, COLOR_CARD);
      tft.setTextSize(3);
      tft.setCursor(44, 96);
      tft.print("No configurado");
      tft.setTextColor(COLOR_TEAL, COLOR_CARD);
      tft.setTextSize(1);
      tft.setCursor(44, 149);
      tft.print("Vista de prueba serial");
      break;
    case Screen::HISTORY:
      tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_CARD);
      tft.setTextSize(1);
      tft.setCursor(44, 63);
      tft.print("Operaciones recientes");
      tft.drawFastHLine(44, 91, 242, COLOR_CARD_EDGE);
      tft.setTextColor(TFT_WHITE, COLOR_CARD);
      tft.setCursor(44, 109);
      tft.print("Sin operaciones registradas");
      tft.setTextColor(COLOR_TEAL, COLOR_CARD);
      tft.setTextSize(1);
      tft.setCursor(44, 135);
      tft.print("La navegacion serial funciona.");
      break;
    case Screen::CLIENTS:
      tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_CARD);
      tft.setTextSize(1);
      tft.setCursor(44, 63);
      tft.print("Directorio de clientes");
      tft.drawFastHLine(44, 91, 242, COLOR_CARD_EDGE);
      tft.setTextColor(TFT_WHITE, COLOR_CARD);
      tft.setCursor(44, 109);
      tft.print("Sin contactos de prueba");
      break;
    case Screen::REPORTS:
      tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_CARD);
      tft.setTextSize(1);
      tft.setCursor(44, 51);
      tft.print("Actividad de prueba");
      tft.fillRect(86, 165, 32, 27, COLOR_TEAL);
      tft.fillRect(145, 143, 32, 49, COLOR_BLUE);
      tft.fillRect(204, 119, 32, 73, COLOR_YELLOW);
      tft.drawFastHLine(70, 192, 188, COLOR_STEEL_LIGHT);
      break;
    case Screen::SETTINGS:
      tft.setTextColor(COLOR_STEEL_LIGHT, COLOR_CARD);
      tft.setTextSize(1);
      tft.setCursor(44, 57);
      tft.print("Estado del dispositivo");
      tft.setTextColor(TFT_WHITE, COLOR_CARD);
      tft.setCursor(44, 95);
      tft.print("Serial USB: conectado");
      tft.setTextColor(COLOR_TEAL, COLOR_CARD);
      tft.setCursor(44, 123);
      tft.print("LoRa: pendiente");
      break;
    case Screen::HOME:
      break;
  }

  drawDetailFooter();
}

void showScreen(Screen screen) {
  currentScreen = screen;
  if (screen == Screen::QR) {
    currentQrStage = QrStage::ENTRY;
    qrAmountCents = 0;
    qrSize = 0;
  }
  drawDetailScreen(currentScreen);
  if (avatarReady && currentScreen != Screen::QR) {
    drawRobot(0, false, false, currentScreen, 0);
    lastAvatarFrame = millis();
    lastAvatarScreen = currentScreen;
    lastActionFrame = 0;
    lastBob = 0;
    lastBlink = false;
    lastWave = false;
  } else if (currentScreen == Screen::QR) {
    lastAvatarFrame = millis();
    lastAvatarScreen = currentScreen;
    lastActionFrame = 0;
  }
}

void refreshQrScreen() {
  drawQrLeftPanel();
  drawQrButtons();
}

void sendWifiState() {
  if (!wifiConfigured) {
    Serial.println("STATE:WIFI:CONFIG_MISSING");
  } else if (WiFi.status() == WL_CONNECTED) {
    Serial.println("STATE:WIFI:CONNECTED");
  } else {
    Serial.println("STATE:WIFI:CONNECTING");
  }
}

void logWifiDisconnect(arduino_event_id_t event, arduino_event_info_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    Serial.print("ERR:WIFI_DISCONNECT_REASON:");
    Serial.println(info.wifi_sta_disconnected.reason);
  }
}

void startWifiConnection() {
  if (strlen(WIFI_SSID) == 0 || strlen(WIFI_PASSWORD) == 0) {
    wifiConfigured = false;
    Serial.println("ERR:WIFI_CONFIG_MISSING");
    return;
  }

  wifiConfigured = true;
  WiFi.onEvent(logWifiDisconnect, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("STATE:WIFI:CONNECTING");
}

void updateWifiConnection() {
  if (!wifiConfigured) return;

  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected == wifiConnectedLast) return;

  wifiConnectedLast = connected;
  Serial.println(connected ? "STATE:WIFI:CONNECTED" : "STATE:WIFI:DISCONNECTED");
}

void captureQrMatrix(esp_qrcode_handle_t qrcode) {
  int modules = esp_qrcode_get_size(qrcode);
  uint16_t matrixSize = modules + 8;
  if (modules < 21 || matrixSize > QR_MAX_MODULES) return;

  memset(qrMatrix, 0, sizeof(qrMatrix));
  qrSize = static_cast<uint8_t>(matrixSize);
  for (int row = 0; row < modules; ++row) {
    for (int column = 0; column < modules; ++column) {
      if (esp_qrcode_get_module(qrcode, column, row)) {
        uint8_t qrRow = row + 4;
        uint8_t qrColumn = column + 4;
        qrMatrix[qrRow][qrColumn / 8] |=
            static_cast<uint8_t>(1U << (7 - qrColumn % 8));
      }
    }
  }
}

bool createQrMatrix(const char* payload) {
  qrSize = 0;
  esp_qrcode_config_t config;
  config.display_func = captureQrMatrix;
  config.max_qrcode_version = QR_MAX_VERSION;
  config.qrcode_ecc_level = ESP_QRCODE_ECC_MED;

  return esp_qrcode_generate(&config, payload) == ESP_OK && qrSize > 0;
}

void failQrGeneration(const char* errorCode) {
  currentQrStage = QrStage::ENTRY;
  qrSize = 0;
  refreshQrScreen();
  Serial.println(errorCode);
  sendQrState();
}

void generateQrFromPey() {
  if (!wifiConfigured || WiFi.status() != WL_CONNECTED) {
    failQrGeneration("ERR:WIFI_NOT_CONNECTED");
    return;
  }
  if (strlen(PEY_API_KEY) == 0) {
    failQrGeneration("ERR:PEY_API_KEY_MISSING");
    return;
  }

  WiFiClientSecure secureClient;
  secureClient.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(20000);
  if (!http.begin(secureClient, PEY_API_URL)) {
    failQrGeneration("ERR:PEY_CONNECTION");
    return;
  }

  JsonDocument request;
  request["amount"] = static_cast<double>(qrAmountCents) / 100.0;
  request["concept"] = "Cobro PagoGotchi";
  request["expiration"] = 0;
  char reference[8];
  snprintf(reference, sizeof(reference), "%07lu",
           static_cast<unsigned long>(esp_random() % 10000000UL));
  request["numRef"] = reference;

  String requestBody;
  serializeJson(request, requestBody);
  http.addHeader("Accept", "application/json");
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + PEY_API_KEY);
  int responseCode = http.POST(requestBody);
  if (responseCode < 200 || responseCode >= 300) {
    http.end();
    failQrGeneration("ERR:PEY_HTTP");
    Serial.print("ERR:PEY_STATUS:");
    Serial.println(responseCode);
    return;
  }

  String responseBody = http.getString();
  http.end();
  JsonDocument response;
  DeserializationError parseError = deserializeJson(response, responseBody);
  if (parseError) {
    failQrGeneration("ERR:PEY_RESPONSE_JSON");
    return;
  }

  JsonVariantConst qrValue = response["qrString"];
  if (!qrValue.is<const char*>()) {
    failQrGeneration("ERR:PEY_QR_MISSING");
    return;
  }
  const char* qrPayload = qrValue.as<const char*>();
  if (qrPayload == nullptr || qrPayload[0] == '\0') {
    failQrGeneration("ERR:PEY_QR_MISSING");
    return;
  }
  if (!createQrMatrix(qrPayload)) {
    failQrGeneration("ERR:QR_TOO_LARGE");
    return;
  }

  currentQrStage = QrStage::RESULT;
  refreshQrScreen();
  sendQrState();
}

void handleQrKey(const char* key) {
  if (currentScreen != Screen::QR || currentQrStage != QrStage::ENTRY) {
    Serial.println("ERR:QR_NOT_EDITABLE");
    return;
  }

  if (key[0] >= '0' && key[0] <= '9' && key[1] == '\0') {
    uint8_t digit = static_cast<uint8_t>(key[0] - '0');
    if (qrAmountCents <= (99999999UL - digit) / 10) {
      qrAmountCents = qrAmountCents * 10 + digit;
    }
  } else if (strcmp(key, "CLEAR") == 0) {
    qrAmountCents = 0;
  } else if (strcmp(key, "BACK") == 0) {
    qrAmountCents /= 10;
  } else {
    Serial.println("ERR:QR_INVALID_KEY");
    return;
  }

  drawQrAmount();
  Serial.println("ACK:QR:KEY");
  sendQrState();
}

void handleQrCommand(char* command) {
  if (strncmp(command, "QR:KEY:", 7) == 0) {
    handleQrKey(command + 7);
    return;
  }

  if (strcmp(command, "QR:BACK") == 0) {
    if (currentScreen != Screen::QR) {
      Serial.println("ERR:QR_NOT_ACTIVE");
      return;
    }
    if (currentQrStage == QrStage::ENTRY) {
      showScreen(Screen::HOME);
      Serial.println("ACK:QR:BACK");
      sendScreenState();
    } else {
      currentQrStage = QrStage::ENTRY;
      qrSize = 0;
      refreshQrScreen();
      Serial.println("ACK:QR:BACK");
      sendQrState();
    }
    return;
  }

  if (strcmp(command, "QR:NEW") == 0 || strcmp(command, "QR:CANCEL") == 0) {
    if (currentScreen != Screen::QR) {
      Serial.println("ERR:QR_NOT_ACTIVE");
      return;
    }
    currentQrStage = QrStage::ENTRY;
    qrSize = 0;
    if (strcmp(command, "QR:NEW") == 0) qrAmountCents = 0;
    refreshQrScreen();
    Serial.println("ACK:QR:ENTRY");
    sendQrState();
    return;
  }

  if (strcmp(command, "QR:GENERATE") == 0) {
    if (currentScreen != Screen::QR || currentQrStage != QrStage::ENTRY) {
      Serial.println("ERR:QR_NOT_READY");
      return;
    }
    if (qrAmountCents == 0) {
      Serial.println("ERR:QR_AMOUNT_REQUIRED");
      return;
    }
    currentQrStage = QrStage::GENERATING;
    refreshQrScreen();
    Serial.println("ACK:QR:GENERATING");
    sendQrState();
    generateQrFromPey();
    return;
  }

  Serial.println("ERR:UNKNOWN_QR_COMMAND");
}

void handleSerialCommand(char* command) {
  if (strcmp(command, "SYNC") == 0) {
    sendScreenState();
    return;
  }

  if (strcmp(command, "PING") == 0) {
    Serial.println("PONG");
    return;
  }

  if (strncmp(command, "QR:", 3) == 0) {
    handleQrCommand(command);
    return;
  }

  if (strncmp(command, "SCREEN:", 7) != 0) {
    Serial.println("ERR:UNKNOWN_COMMAND");
    return;
  }

  const char* requestedScreen = command + 7;
  Screen screen;
  if (strcmp(requestedScreen, "HOME") == 0) {
    screen = Screen::HOME;
  } else if (strcmp(requestedScreen, "QR") == 0) {
    screen = Screen::QR;
  } else if (strcmp(requestedScreen, "PHONE") == 0) {
    screen = Screen::PHONE;
  } else if (strcmp(requestedScreen, "HISTORY") == 0) {
    screen = Screen::HISTORY;
  } else if (strcmp(requestedScreen, "CLIENTS") == 0) {
    screen = Screen::CLIENTS;
  } else if (strcmp(requestedScreen, "REPORTS") == 0) {
    screen = Screen::REPORTS;
  } else if (strcmp(requestedScreen, "SETTINGS") == 0) {
    screen = Screen::SETTINGS;
  } else {
    Serial.println("ERR:UNKNOWN_SCREEN");
    return;
  }

  showScreen(screen);
  Serial.print("ACK:SCREEN:");
  Serial.println(requestedScreen);
  sendScreenState();
}

void processSerialInput() {
  while (Serial.available() > 0) {
    char incoming = static_cast<char>(Serial.read());
    if (incoming == '\r') continue;

    if (incoming == '\n') {
      if (serialBufferOverflow) {
        Serial.println("ERR:LINE_TOO_LONG");
      } else {
        serialBuffer[serialBufferLength] = '\0';
        handleSerialCommand(serialBuffer);
      }
      serialBufferLength = 0;
      serialBufferOverflow = false;
      continue;
    }

    if (serialBufferOverflow) continue;
    if (serialBufferLength < SERIAL_BUFFER_SIZE - 1) {
      serialBuffer[serialBufferLength++] = incoming;
    } else {
      serialBufferOverflow = true;
      serialBufferLength = 0;
    }
  }
}

void updateAvatarAnimation() {
  if (!avatarReady) return;

  uint32_t now = millis();
  if (now - lastAvatarFrame < 120) return;
  lastAvatarFrame = now;

  uint8_t phase = (now / 700) % 4;
  const int8_t bobOffsets[] = {0, 1, 2, 1};
  int8_t bob = bobOffsets[phase];
  uint32_t blinkPhase = now % 6400;
  bool blink = blinkPhase >= 6200 && blinkPhase < 6340;
  uint16_t frameInterval = 180;
  switch (currentScreen) {
    case Screen::HOME:
      frameInterval = 600;
      break;
    case Screen::QR:
      frameInterval = 150;
      break;
    case Screen::PHONE:
      frameInterval = 240;
      break;
    case Screen::HISTORY:
      frameInterval = 170;
      break;
    case Screen::CLIENTS:
      frameInterval = 240;
      break;
    case Screen::REPORTS:
      frameInterval = 190;
      break;
    case Screen::SETTINGS:
      frameInterval = 280;
      break;
  }
  uint8_t actionFrame = (now / frameInterval) % 8;
  bool wave = false;
  if (currentScreen == Screen::HOME) {
    uint32_t wavePhase = now % 12000;
    wave = wavePhase < 1800 && ((wavePhase / 300) % 2 == 0);
  } else if (currentScreen == Screen::CLIENTS) {
    wave = actionFrame < 4;
  }
  bool actionFrameChanged = actionFrame != lastActionFrame;

  if (currentScreen != lastAvatarScreen || actionFrameChanged || bob != lastBob ||
      blink != lastBlink || wave != lastWave) {
    drawRobot(bob, blink, wave, currentScreen, actionFrame);
    lastBob = bob;
    lastBlink = blink;
    lastWave = wave;
    lastActionFrame = actionFrame;
    lastAvatarScreen = currentScreen;
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("Iniciando interfaz PagoGotchi...");

  tft.init();
  tft.setRotation(1);
  Serial.printf("Resolucion configurada: %d x %d\n", tft.width(), tft.height());

  drawHomeScreen();
  if (avatar.createSprite(AVATAR_WIDTH, AVATAR_HEIGHT) == nullptr) {
    Serial.println("ERROR: no se pudo reservar memoria para el avatar.");
    return;
  }

  avatarReady = true;
  drawRobot(0, false, false, currentScreen, 0);
  startWifiConnection();
  Serial.println("Interfaz lista; esperando comandos seriales.");
  Serial.println("READY");
  sendScreenState();
}

void loop() {
  processSerialInput();
  updateWifiConnection();
  updateAvatarAnimation();
  delay(20);
}
