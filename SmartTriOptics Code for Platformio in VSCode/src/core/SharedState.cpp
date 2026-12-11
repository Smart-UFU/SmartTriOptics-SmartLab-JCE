// =============================================================================
// SMARTTRIOPTICS - Estado compartilhado entre tasks (ver SharedState.h)
// =============================================================================

#include "core/SharedState.h"

// Configuração atual do sensor (definida pelo web, lida pela FSM)
SensorConfig_t currentConfig = {0, 0, 0, false, false, false};
portMUX_TYPE muxConfig = portMUX_INITIALIZER_UNLOCKED;

// Estado atual da FSM (escrito pela FSM, lido pelo web server)
volatile SystemState_t currentState = STATE_IDLE;
portMUX_TYPE muxState = portMUX_INITIALIZER_UNLOCKED;

// Início de medição aceito e ainda não consumido pela FSM
volatile bool startPending = false;

// AS7341 não encontrado na inicialização
volatile bool sensorError = false;

// Último resultado de medição (escrito pela FSM, lido pelo web/SSE)
LastMeasurement_t lastMeasurement = {0, {0}, 0, 0, 0, 0, false, false, false};
portMUX_TYPE muxMeasurement = portMUX_INITIALIZER_UNLOCKED;

// Valor de referência atual (escrito pela FSM) — modo canal único
volatile float currentReference = 1.0f;
volatile bool referenceValid = false;

// Referência por canal (escrito pela FSM) — modo 8 canais simultâneos
float currentReferenceArr[8] = {1, 1, 1, 1, 1, 1, 1, 1};
volatile bool referenceArrValid = false;

// Handles das filas do FreeRTOS
QueueHandle_t xQueueSystemEvents    = nullptr;
QueueHandle_t xQueueDisplayCommands = nullptr;
QueueHandle_t xQueueSensorCommands  = nullptr;
