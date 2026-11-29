# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

TamaCoDi is a portable device that generates CoDi (Mexican bank transfer) payment QR codes in places without internet. Target design: the handheld (Heltec ESP32 LoRa 32 V4 + ILI9488 3.5" SPI TFT, no touch) sends the amount over LoRa to a gateway (a second Heltec board attached to a laptop), which calls the Pey API (`POST https://api.pey.mx/codi/qr`), returns the `qrString` over LoRa, and later forwards the payment-confirmation webhook back to the device.

Development is staged as numbered experiments; [Experiments.md](Experiments.md) is the source of truth for current status and the plan. All docs, UI strings and serial/log messages are in Spanish — keep new ones in Spanish.

## Layout and how the pieces connect

- [arduino_code/tamacodi_first_test/](arduino_code/tamacodi_first_test/) — experiments 1 & 2. Single sketch for an **ESP32-WROOM-32** (not the Heltec) driving the TFT via TFT_eSPI. Draws a 6-icon home menu + an animated pixel-art robot (sprite-based to avoid flicker) on every screen. Has no physical input: it is driven entirely by line-based commands over USB serial (115200). In the QR flow it connects to Wi‑Fi itself, calls Pey over HTTPS, builds the QR matrix on-device (`qrcode.h` from the ESP32 core) and streams the matrix back over serial.
  - Pin/driver config lives in the sketch-local `User_Setup.h` (TFT_eSPI setup), not in the global library folder.
  - Credentials come from `arduino_secrets.h` (git-ignored; copy from `arduino_secrets.h.example`: `WIFI_SSID`, `WIFI_PASSWORD`, `PEY_API_KEY`).
- [web_site/](web_site/) — static vanilla-JS simulator (no build step) that uses **Web Serial** to send commands to the board and mirrors its screens/QR from the `STATE:*` lines it emits. The browser never holds the API token.
- **Serial protocol** between `web_site/app.js` and the first_test sketch is documented in [web_site/README.md](web_site/README.md) (commands like `SCREEN:<name>`, `QR:KEY:<d>`, `QR:GENERATE`, `SYNC`; replies like `STATE:SCREEN:`, `STATE:WIFI:`, `STATE:QR:<stage>:<cents>`, `STATE:QR:DATA:BEGIN/ROW/END`). Changing either side (`handleSerialCommand`/`handleQrCommand` in the `.ino`, `handleSerialLine` in `app.js`) requires updating the other and the README table. Amounts are always integer cents (max 99999999).
- [arduino_code/tamacodi_lora_test/](arduino_code/tamacodi_lora_test/) — experiment 3. Point-to-point SX1262 test for two Heltec V4 boards using Heltec's `LoRaWan_APP.h` radio API (the SX127x `LoRa.h` library does NOT work on these boards). Same sketch flashed on both boards with `DEVICE_ID`/`PEER_ID` swapped (`"TAMA"`/`"GATEWAY"`). Frames: `DATA|from|to|id|payload` and `ACK|from|to|id|rssi|snr`, up to 180 chars, 3 attempts, duplicate `id`s re-ACKed but not re-processed. Serial commands: `send`, `test`, `stop`, `stats`, `reset`. Both nodes must share radio params (915 MHz, BW125, SF9, CR4/5, preamble 8, 10 dBm). Unencrypted test protocol.
- [scripts/create_qr.py](scripts/create_qr.py) — standalone Python CLI equivalent of the Pey QR request (reads `PEY_API_KEY` from env; deps `qrcode`, `requests`; Python 3.13+). Its 121-module matrix cap mirrors the device display limit.
- [hardware/](hardware/) — datasheets/pinout images only.

## Commands

No test suite, linter, or build system exists. Firmware is built with Arduino CLI (or Arduino IDE); replace the COM port.

```powershell
# Experiments 1-2 (ESP32-WROOM-32; libs: TFT_eSPI, ArduinoJson)
arduino-cli compile --fqbn esp32:esp32:esp32 arduino_code/tamacodi_first_test
arduino-cli upload  --fqbn esp32:esp32:esp32 --port COM3 arduino_code/tamacodi_first_test

# Experiment 3 (Heltec V4; requires Heltec ESP32 board package + Heltec ESP32 library)
arduino-cli compile --fqbn Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc arduino_code/tamacodi_lora_test
arduino-cli upload  --fqbn Heltec-esp32:esp32:heltec_wifi_lora_32_V4:CDCOnBoot=cdc --port COM7 arduino_code/tamacodi_lora_test

# Web simulator (open http://127.0.0.1:8000 in Chrome/Edge; close Arduino Serial Monitor first)
py -m http.server 8000 --bind 127.0.0.1 --directory web_site

# Standalone QR script
py scripts/create_qr.py 12.34 --output codi-qr.png
```

Note: the compile commands in `tamacodi_first_test/README.md` point at an old `...\git_repo\hack\...` path; use this repo's path.

## Secrets

`.env` (`PEY-API-KEY`) and `arduino_code/tamacodi_first_test/arduino_secrets.h` are git-ignored and contain real credentials — never read them into output or commit them. Nothing should call the Pey API at compile time or in automated checks; only on an explicit user "Generar QR" action.
