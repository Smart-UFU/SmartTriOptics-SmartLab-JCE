// =============================================================================
// SMARTTRIOPTICS - Configurações de hardware e do Access Point Wi-Fi
// =============================================================================
#pragma once

#include <Arduino.h>

// =============================================================================
// CONFIGURAÇÕES DE HARDWARE & PINOS
// =============================================================================

// Display TFT ST7789 integrado na placa Reverse TFT
constexpr int PIN_TFT_CS        = 42;
constexpr int PIN_TFT_RST       = 41;
constexpr int PIN_TFT_DC        = 40;
constexpr int PIN_TFT_BACKLITE  = 45;
constexpr int PIN_TFT_I2C_POWER = 13; // Liga energia do TFT e do conector I2C QT

// Cor de Destaque (Laranja)
constexpr uint16_t COLOR_ORANGE = 0xFD20;

// =============================================================================
// ACCESS POINT WI-FI
// ATENÇÃO: o SSID e a senha também aparecem no display TFT e no log serial, e a
// API HTTP não tem autenticação. Troque a senha antes de usar o aparelho em um
// ambiente compartilhado (WPA2 exige no mínimo 8 caracteres).
// =============================================================================

constexpr const char* AP_SSID = "SmartTriOptics_Config";
constexpr const char* AP_PASS = "12345678";
