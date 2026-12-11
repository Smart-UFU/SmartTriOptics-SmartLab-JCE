// =============================================================================
// SMARTTRIOPTICS - Tabelas de dados (ganhos, tempos, canais, analitos)
// As definições estão em Tables.cpp.
// =============================================================================
#pragma once

#include <Arduino.h>
#include <Adafruit_AS7341.h>

// Ganhos do Sensor
constexpr int numGains = 10;
extern const char* const gainNames[numGains];
extern const as7341_gain_t gainValues[numGains];

// Tempos de Integração (segundos)
constexpr int numTimes = 11;
extern const float integrationTimes[numTimes];

// Canais de Cores do Espectro
constexpr int numChannels = 8;
extern const char* const channelNames[numChannels];
extern const as7341_color_channel_t channelValues[numChannels];

// Predefinições de analitos (valores calibrados; um canal único por analito)
struct AnalytePreset_t {
  const char* id;         // Identificador usado no JSON (ex: "nitrite")
  const char* label;      // Nome legível na interface
  int gainIdx;            // Índice em gainValues[]
  int timeIdx;            // Índice em integrationTimes[]
  int channelIdx;         // Índice em channelValues[]
  bool absMode;           // true = Absorbância/Turbidez, false = Fluorescência
};

constexpr int NUM_ANALYTE_PRESETS = 3;
extern const AnalytePreset_t analytePresets[NUM_ANALYTE_PRESETS];

// Nomes dos estados da FSM (indexados por SystemState_t) para JSON / SSE
extern const char* stateNames[];
