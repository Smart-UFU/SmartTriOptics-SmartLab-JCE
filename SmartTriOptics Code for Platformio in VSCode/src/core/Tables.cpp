// =============================================================================
// SMARTTRIOPTICS - Tabelas de dados (ganhos, tempos, canais, analitos)
// Para ajustar ou adicionar um analito, edite analytePresets[] e aumente
// NUM_ANALYTE_PRESETS em Tables.h. (A interface web também lista os analitos
// em data/index.html.)
// =============================================================================

#include "core/Tables.h"

const char* const gainNames[numGains] = {
  "1X", "2X", "4X", "8X", "16X", "32X", "64X", "128X", "256X", "512X"
};
const as7341_gain_t gainValues[numGains] = {
  AS7341_GAIN_1X,   AS7341_GAIN_2X,   AS7341_GAIN_4X,   AS7341_GAIN_8X,
  AS7341_GAIN_16X,  AS7341_GAIN_32X,  AS7341_GAIN_64X,  AS7341_GAIN_128X,
  AS7341_GAIN_256X, AS7341_GAIN_512X
};

const float integrationTimes[numTimes] = {
  0.281, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 4.5, 5.0
};

const char* const channelNames[numChannels] = {
  "415nm", "445nm", "480nm", "515nm", "555nm", "590nm", "630nm", "680nm"
};
const as7341_color_channel_t channelValues[numChannels] = {
  AS7341_CHANNEL_415nm_F1, AS7341_CHANNEL_445nm_F2, AS7341_CHANNEL_480nm_F3,
  AS7341_CHANNEL_515nm_F4, AS7341_CHANNEL_555nm_F5, AS7341_CHANNEL_590nm_F6,
  AS7341_CHANNEL_630nm_F7, AS7341_CHANNEL_680nm_F8
};

// =============================================================================
// PREDEFINIÇÕES DE ANALITOS (valores calibrados; um canal único por analito)
// =============================================================================

const AnalytePreset_t analytePresets[NUM_ANALYTE_PRESETS] = {
  // ── VALORES CALIBRADOS ──
  { "nitrite", "Nitrite",  4,  0,  4, true  },  // 16X,   0.281s, 555nm, ABS
  { "sulfate", "Sulfate",  2,  0,  0, true  },  // 4X,    0.281s, 415nm, ABS
  { "quinine", "Quinine",  9,  3,  2, false },  // 512X,  1.5s,   480nm, FLU
};

// Nomes dos estados para serialização JSON / SSE
const char* stateNames[] = { "idle", "measuring_ref", "measuring" };
