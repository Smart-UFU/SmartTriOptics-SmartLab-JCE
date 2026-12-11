// =============================================================================
// SMARTTRIOPTICS - Estado compartilhado entre tasks (protegido por spinlocks)
// e handles das filas do FreeRTOS. Definições em SharedState.cpp.
//
// Regra: quem escreve toma o spinlock correspondente (muxConfig, muxState,
// muxMeasurement) em volta da escrita; quem lê copia a struct dentro dele.
// =============================================================================
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "core/Types.h"

// Configuração atual do sensor (definida pelo web, lida pela FSM)
extern SensorConfig_t currentConfig;
extern portMUX_TYPE muxConfig;

// Estado atual da FSM (escrito pela FSM, lido pelo web server)
extern volatile SystemState_t currentState;
extern portMUX_TYPE muxState;

// Último resultado de medição (escrito pela FSM, lido pelo web/SSE)
extern LastMeasurement_t lastMeasurement;
extern portMUX_TYPE muxMeasurement;

// Início de medição já aceito pela web mas ainda não consumido pela FSM.
// Junto com currentState, define se o aparelho está ocupado (protegido por muxState).
extern volatile bool startPending;

// AS7341 não encontrado na inicialização (erro permanente até reiniciar a placa)
extern volatile bool sensorError;

// Referência (branco) atual — escrita pela FSM, descartada pelo /configure
extern volatile float currentReference;      // modo canal único
extern volatile bool referenceValid;
extern float currentReferenceArr[8];         // modo 8 canais simultâneos
extern volatile bool referenceArrValid;

// Handles das filas do FreeRTOS (criadas em setup())
extern QueueHandle_t xQueueSystemEvents;
extern QueueHandle_t xQueueDisplayCommands;
extern QueueHandle_t xQueueSensorCommands;
