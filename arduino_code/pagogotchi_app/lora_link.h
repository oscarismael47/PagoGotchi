// Radio LoRa: envia y recibe tramas PagoGotchi version 3 sin interpretarlas.
// Este archivo y lora_link.cpp deben ser IDENTICOS en pagogotchi_app y en
// pagogotchi_gateway. El formato esta en servidor_pagogotchi/PROTOCOLO.md.
#pragma once

#include <Arduino.h>

constexpr size_t FRAME_MAX = 220;
constexpr size_t FRAME_MIN = 21;  // cabecera, un byte y la firma
constexpr uint8_t FRAME_MAGIC = 0x54;  // 'T'
constexpr uint8_t FRAME_VERSION = 3;
constexpr size_t FRAME_DIRECTION = 3;  // byte del sentido
constexpr uint8_t FRAME_UP = 0;        // PagoGotchi -> servidor
constexpr uint8_t FRAME_DOWN = 1;      // servidor -> PagoGotchi

struct LinkFrame {
  uint8_t length;
  uint8_t data[FRAME_MAX];
  int16_t rssi;  // solo en tramas recibidas
  int8_t snr;
};

enum class RadioState : uint8_t { STARTING, READY };

// Comprueba la forma de una trama, no su firma.
bool isFrame(const uint8_t* data, size_t length);

// La radio corre en su propia tarea para responder a tiempo aunque el
// programa este dibujando o esperando a la red.
void linkBegin();
RadioState linkRadioState();
bool linkSend(const LinkFrame& frame);  // se puede llamar desde cualquier tarea
bool linkReceive(LinkFrame& frame);
uint32_t linkRandom();  // nunca devuelve 0
