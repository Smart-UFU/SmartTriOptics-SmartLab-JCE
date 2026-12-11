// =============================================================================
// SMARTTRIOPTICS - Tipos compartilhados entre as tasks e o servidor web
// (estados da FSM, eventos, comandos de fila, configuração, último resultado)
// =============================================================================
#pragma once

#include <Arduino.h>

// =============================================================================
// DEFINIÇÃO DA MÁQUINA DE ESTADOS GLOBAL (FSM)
// =============================================================================

enum SystemState_t {
  STATE_IDLE,             // Aguardando configuração/comandos via web
  STATE_MEASURE_REF,      // Medindo referência (modo ABS)
  STATE_MEASURE_ACTIVE    // Medindo amostra
};

// =============================================================================
// ESTRUTURAS DE COMUNICAÇÃO DE DADOS (FILAS / IPC)
// =============================================================================

// Tipos de Evento recebidos pela FSM
enum SystemEventId_t {
  EVENT_WEB_START_REF,      // Comando web: iniciar medição de referência
  EVENT_WEB_START_SAMPLE,   // Comando web: iniciar medição de amostra
  EVENT_MEASUREMENT_DONE,   // Sensor Task concluiu medição
  EVENT_MEASUREMENT_FAILED, // Sensor Task abortou a medição (ver MeasureFailure_t)
  EVENT_MEASUREMENT_ERROR   // Sensor Task: AS7341 não encontrado na inicialização
};

// Motivos pelos quais uma medição pode ser abortada
enum MeasureFailure_t {
  FAIL_NONE = 0,
  FAIL_SENSOR_TIMEOUT,      // O AS7341 parou de responder durante a leitura
  FAIL_SENSOR_NOT_FOUND,    // O AS7341 não respondeu ao ser reinicializado
  FAIL_REF_ZERO,            // Referência (branco) sem sinal: não dá para calcular absorbância
  FAIL_NO_READINGS          // Nenhuma leitura válida foi obtida
};

struct SystemEvent_t {
  SystemEventId_t id;
  float measurementResult;
  float measurementResultArr[8];  // Usado quando isAllChannels = true (varredura espectral)
  bool isAllChannels;
  int measurementCount;
  uint8_t satMask;                // Bit i = canal i atingiu o limite do ADC (saturado)
  int failCode;                   // MeasureFailure_t (só em EVENT_MEASUREMENT_FAILED)
};

// Comandos para a Sensor Task
enum SensorCmdType_t {
  SENSOR_CMD_MEASURE_REF,
  SENSOR_CMD_MEASURE_SAMPLE
};

struct SensorCommand_t {
  SensorCmdType_t type;
  int gainIdx;
  int timeIdx;
  int channelIdx;
  bool absMode;
  float refVal;
  bool allChannels;       // true = varredura simultânea dos 8 canais
  float refValArr[8];     // referência por canal (usado quando allChannels = true)
};

// Comandos para a Display Task (desenho na tela TFT)
enum DisplayCmdType_t {
  DISP_CMD_SHOW_BOOT,               // Splash screen de inicialização
  DISP_CMD_SHOW_AP_STATUS,          // Mostra SSID, IP e senha do AP
  DISP_CMD_SHOW_READY,              // "Ready — Waiting for web command"
  DISP_CMD_START_MEASURE_LAYOUT,    // Layout de medição em andamento
  DISP_CMD_UPDATE_MEASURE_PROGRESS, // Atualiza tempo/N/valor na medição
  DISP_CMD_SHOW_REF_SAVED,          // Confirmação de referência salva
  DISP_CMD_SHOW_RESULT,             // Resultado final da medição (canal único)
  DISP_CMD_SHOW_RESULT_ALL,         // Resultado final da medição (8 canais simultâneos)
  DISP_CMD_SHOW_SENSOR_ERROR,       // Erro crítico do sensor AS7341
  DISP_CMD_SHOW_MEASURE_FAILED      // Medição abortada (motivo curto em title)
};

struct DisplayCommand_t {
  DisplayCmdType_t type;
  char title[24];
  char value[24];
  float val;            // Valor lido/calculado atual
  float progressTime;   // Tempo decorrido (segundos)
  int count;            // Número N de medidas feitas
  int gainIdx;          // Índice do ganho
  int timeIdx;          // Índice do tempo de integração
  int channelIdx;       // Índice do canal selecionado
  bool absMode;         // Se está no modo absorbância
  uint8_t satMask;      // Canais saturados (bit i = canal i)
};

// Configuração atual do sensor (definida pelo web, lida pela FSM)
struct SensorConfig_t {
  int gainIdx;
  int timeIdx;
  int channelIdx;
  bool absMode;
  bool allChannels; // true = medir os 8 canais do AS7341 simultaneamente
  bool configured;  // Indica se já foi configurado pelo menos uma vez
};

// Último resultado de medição (escrito pela FSM, lido pelo web/SSE)
struct LastMeasurement_t {
  float value;
  float valueArr[8];   // Usado quando allChannels = true
  int count;
  int gainIdx;
  int timeIdx;
  int channelIdx;
  bool absMode;
  bool allChannels;
  bool valid;  // Indica se há um resultado disponível
  uint8_t satMask;   // Canais saturados na medição (bit i = canal i)
  uint32_t seq;      // Contador de resultados; permite ao navegador detectar um resultado perdido
};
