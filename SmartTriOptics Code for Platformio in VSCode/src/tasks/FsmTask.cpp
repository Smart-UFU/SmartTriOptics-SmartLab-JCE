// =============================================================================
// SMARTTRIOPTICS - FSM Task: máquina de estados global
// =============================================================================

#include "tasks/FsmTask.h"

#include <WiFi.h>

#include "core/JsonFormat.h"
#include "core/SharedState.h"
#include "core/Tables.h"
#include "core/Types.h"
#include "server/WebServer.h"

// Textos de uma medição abortada: mensagem completa (web) e motivo curto (TFT)
static void failureText(int failCode, const char *&message, const char *&shortText) {
  switch (failCode) {
    case FAIL_SENSOR_TIMEOUT:
      message   = "The AS7341 stopped responding during the measurement. Check the sensor connection and try again.";
      shortText = "No sensor data";
      break;
    case FAIL_SENSOR_NOT_FOUND:
      message   = "AS7341 sensor not found. Check the I2C wiring and try again.";
      shortText = "Sensor not found";
      break;
    case FAIL_REF_ZERO:
      message   = "The reference reading is zero. Check the light source and the sample holder, then measure the reference again.";
      shortText = "Zero reference";
      break;
    default:
      message   = "No valid readings were obtained. Try again.";
      shortText = "No readings";
      break;
  }
}

// =============================================================================
// TASK: MÁQUINA DE ESTADOS GLOBAL (FSM TASK)
// =============================================================================

void vFSMTask(void *pvParameters) {
  // Aguarda 2 segundos iniciais para o usuário ver o Splash Screen
  vTaskDelay(pdMS_TO_TICKS(2000));

  // Exibir informações do AP no display
  DisplayCommand_t apCmd = {};
  apCmd.type = DISP_CMD_SHOW_AP_STATUS;
  snprintf(apCmd.value, sizeof(apCmd.value), "%s", WiFi.softAPIP().toString().c_str());
  xQueueSend(xQueueDisplayCommands, &apCmd, portMAX_DELAY);

  // Aguarda para o usuário ler as informações de conexão
  vTaskDelay(pdMS_TO_TICKS(4000));

  // Transicionar para estado "Pronto"
  DisplayCommand_t readyCmd = {};
  readyCmd.type = DISP_CMD_SHOW_READY;
  xQueueSend(xQueueDisplayCommands, &readyCmd, portMAX_DELAY);

  // Variáveis internas de configuração
  float referencia = 1.0f;
  float referenciaArr[8] = {1, 1, 1, 1, 1, 1, 1, 1};
  SensorConfig_t localConfig = {0, 0, 0, false, false, false};

  SystemEvent_t ev;
  for (;;) {
    // Wakes up on event arrival (web command, measurement done, or error)
    if (xQueueReceive(xQueueSystemEvents, &ev, portMAX_DELAY) == pdTRUE) {

      // Se ocorreu algum erro físico com o sensor, interrompe a FSM
      if (ev.id == EVENT_MEASUREMENT_ERROR) {
        sensorError = true;  // a web passa a recusar medições e informa o erro em /status
        DisplayCommand_t errCmd = {};
        errCmd.type = DISP_CMD_SHOW_SENSOR_ERROR;
        xQueueSend(xQueueDisplayCommands, &errCmd, portMAX_DELAY);
        sendSSE("sensor_error", "{\"error\":\"AS7341 sensor not found\"}");
        for (;;) {
          vTaskDelay(portMAX_DELAY); // Trava FSM Task
        }
      }

      // Ler estado atual
      portENTER_CRITICAL(&muxState);
      SystemState_t state = currentState;
      portEXIT_CRITICAL(&muxState);

      // Medição abortada pela Sensor Task: volta para IDLE e avisa o usuário
      if (ev.id == EVENT_MEASUREMENT_FAILED && state != STATE_IDLE) {
        const char *message;
        const char *shortText;
        failureText(ev.failCode, message, shortText);

        DisplayCommand_t failCmd = {};
        failCmd.type = DISP_CMD_SHOW_MEASURE_FAILED;
        snprintf(failCmd.title, sizeof(failCmd.title), "%s", shortText);
        xQueueSend(xQueueDisplayCommands, &failCmd, portMAX_DELAY);

        char failJson[192];
        snprintf(failJson, sizeof(failJson), "{\"error\":\"%s\"}", message);
        sendSSE("measurement_error", failJson);

        // Exibe o motivo por 3 segundos
        vTaskDelay(pdMS_TO_TICKS(3000));

        portENTER_CRITICAL(&muxState);
        currentState = STATE_IDLE;
        portEXIT_CRITICAL(&muxState);

        DisplayCommand_t readyAfterFail = {};
        readyAfterFail.type = DISP_CMD_SHOW_READY;
        xQueueSend(xQueueDisplayCommands, &readyAfterFail, portMAX_DELAY);

        sendSSE("status", "{\"state\":\"idle\"}");
        continue;
      }

      // Processamento da Máquina de Estados
      switch (state) {

        case STATE_IDLE:
          if (ev.id == EVENT_WEB_START_REF || ev.id == EVENT_WEB_START_SAMPLE) {
            // Copiar configuração atual (thread-safe)
            portENTER_CRITICAL(&muxConfig);
            localConfig = currentConfig;
            portEXIT_CRITICAL(&muxConfig);

            bool isRef = (ev.id == EVENT_WEB_START_REF);

            // Atualizar estado da FSM
            SystemState_t newState = isRef ? STATE_MEASURE_REF : STATE_MEASURE_ACTIVE;
            portENTER_CRITICAL(&muxState);
            currentState = newState;
            startPending = false;   // o pedido da web foi consumido
            portEXIT_CRITICAL(&muxState);

            // Atualizar display com layout de medição
            DisplayCommand_t layoutCmd = {};
            layoutCmd.type = DISP_CMD_START_MEASURE_LAYOUT;
            strcpy(layoutCmd.title, isRef ? "MEASURING REF" : "MEASURING");
            xQueueSend(xQueueDisplayCommands, &layoutCmd, portMAX_DELAY);

            // Notificar interface web via SSE
            sendSSE("status", isRef ?
              "{\"state\":\"measuring_ref\"}" :
              "{\"state\":\"measuring\"}");

            // Disparar Sensor Task
            SensorCommand_t sensorCmd;
            sensorCmd.type        = isRef ? SENSOR_CMD_MEASURE_REF : SENSOR_CMD_MEASURE_SAMPLE;
            sensorCmd.gainIdx     = localConfig.gainIdx;
            sensorCmd.timeIdx     = localConfig.timeIdx;
            sensorCmd.channelIdx  = localConfig.channelIdx;
            sensorCmd.absMode     = localConfig.absMode;
            sensorCmd.allChannels = localConfig.allChannels;
            sensorCmd.refVal      = referencia;
            for (int i = 0; i < numChannels; i++) sensorCmd.refValArr[i] = referenciaArr[i];
            xQueueSend(xQueueSensorCommands, &sensorCmd, portMAX_DELAY);
          }
          break;

        case STATE_MEASURE_REF:
          if (ev.id == EVENT_MEASUREMENT_DONE) {
            char sseJson[192];

            if (ev.isAllChannels) {
              for (int i = 0; i < numChannels; i++) referenciaArr[i] = ev.measurementResultArr[i];
              for (int i = 0; i < numChannels; i++) currentReferenceArr[i] = referenciaArr[i];
              referenceArrValid = true;

              DisplayCommand_t savedCmd = {};
              savedCmd.type = DISP_CMD_SHOW_REF_SAVED;
              savedCmd.val  = referenciaArr[0];
              savedCmd.satMask = ev.satMask;
              xQueueSend(xQueueDisplayCommands, &savedCmd, portMAX_DELAY);

              // Notificar interface web via SSE (array de 8 referências)
              char num[24];
              int off = snprintf(sseJson, sizeof(sseJson), "{\"values\":[");
              for (int i = 0; i < numChannels; i++) {
                off += snprintf(sseJson + off, sizeof(sseJson) - off, "%s%s",
                  i == 0 ? "" : ",", jsonNum(num, sizeof(num), referenciaArr[i], 4));
              }
              snprintf(sseJson + off, sizeof(sseJson) - off, "],\"satMask\":%u}", (unsigned)ev.satMask);
              sendSSE("ref_saved_all", sseJson);
            } else {
              referencia = ev.measurementResult;
              currentReference = referencia;
              referenceValid = true;

              // Exibe confirmação "REFERÊNCIA SALVA" no TFT
              DisplayCommand_t savedCmd = {};
              savedCmd.type = DISP_CMD_SHOW_REF_SAVED;
              savedCmd.val  = referencia;
              savedCmd.satMask = ev.satMask;
              xQueueSend(xQueueDisplayCommands, &savedCmd, portMAX_DELAY);

              // Notificar interface web via SSE
              char num[24];
              snprintf(sseJson, sizeof(sseJson), "{\"value\":%s,\"satMask\":%u}",
                jsonNum(num, sizeof(num), referencia, 4), (unsigned)ev.satMask);
              sendSSE("ref_saved", sseJson);
            }

            // Exibe por 2 segundos para feedback visual
            vTaskDelay(pdMS_TO_TICKS(2000));

            // Voltar para estado IDLE
            portENTER_CRITICAL(&muxState);
            currentState = STATE_IDLE;
            portEXIT_CRITICAL(&muxState);

            DisplayCommand_t readyCmd2 = {};
            readyCmd2.type = DISP_CMD_SHOW_READY;
            xQueueSend(xQueueDisplayCommands, &readyCmd2, portMAX_DELAY);

            sendSSE("status", "{\"state\":\"idle\"}");
          }
          break;

        case STATE_MEASURE_ACTIVE:
          if (ev.id == EVENT_MEASUREMENT_DONE) {
            // Salvar resultado de forma thread-safe
            portENTER_CRITICAL(&muxMeasurement);
            uint32_t resultSeq = ++lastMeasurement.seq;
            lastMeasurement.satMask     = ev.satMask;
            lastMeasurement.count       = ev.measurementCount;
            lastMeasurement.gainIdx     = localConfig.gainIdx;
            lastMeasurement.timeIdx     = localConfig.timeIdx;
            lastMeasurement.channelIdx  = localConfig.channelIdx;
            lastMeasurement.absMode     = localConfig.absMode;
            lastMeasurement.allChannels = ev.isAllChannels;
            if (ev.isAllChannels) {
              for (int i = 0; i < numChannels; i++) lastMeasurement.valueArr[i] = ev.measurementResultArr[i];
            } else {
              lastMeasurement.value = ev.measurementResult;
            }
            lastMeasurement.valid = true;
            portEXIT_CRITICAL(&muxMeasurement);

            if (ev.isAllChannels) {
              // Exibir resultado final (varredura) no TFT
              DisplayCommand_t resCmd = {};
              resCmd.type  = DISP_CMD_SHOW_RESULT_ALL;
              resCmd.count = ev.measurementCount;
              resCmd.absMode = localConfig.absMode;
              resCmd.satMask = ev.satMask;
              xQueueSend(xQueueDisplayCommands, &resCmd, portMAX_DELAY);

              // Enviar resultado via SSE para a interface web (8 canais)
              char sseJson[384];
              char num[24];
              int off = snprintf(sseJson, sizeof(sseJson),
                "{\"values\":[");
              for (int i = 0; i < numChannels; i++) {
                off += snprintf(sseJson + off, sizeof(sseJson) - off, "%s%s",
                  i == 0 ? "" : ",", jsonNum(num, sizeof(num), ev.measurementResultArr[i], 4));
              }
              off += snprintf(sseJson + off, sizeof(sseJson) - off,
                "],\"count\":%d,\"gain\":\"%s\",\"time\":%.3f,\"mode\":\"%s\",\"satMask\":%u,\"seq\":%lu}",
                ev.measurementCount,
                gainNames[localConfig.gainIdx],
                integrationTimes[localConfig.timeIdx],
                localConfig.absMode ? "ABS" : "FLU",
                (unsigned)ev.satMask, (unsigned long)resultSeq);
              sendSSE("result_all", sseJson);
            } else {
              // Exibir resultado final no TFT
              DisplayCommand_t resCmd = {};
              resCmd.type       = DISP_CMD_SHOW_RESULT;
              resCmd.val        = ev.measurementResult;
              resCmd.count      = ev.measurementCount;
              resCmd.gainIdx    = localConfig.gainIdx;
              resCmd.timeIdx    = localConfig.timeIdx;
              resCmd.channelIdx = localConfig.channelIdx;
              resCmd.absMode    = localConfig.absMode;
              resCmd.satMask    = ev.satMask;
              xQueueSend(xQueueDisplayCommands, &resCmd, portMAX_DELAY);

              // Enviar resultado via SSE para a interface web
              char sseJson[256];
              char num[24];
              snprintf(sseJson, sizeof(sseJson),
                "{\"value\":%s,\"count\":%d,\"gain\":\"%s\",\"time\":%.3f,\"channel\":\"%s\",\"mode\":\"%s\",\"satMask\":%u,\"seq\":%lu}",
                jsonNum(num, sizeof(num), ev.measurementResult, 4), ev.measurementCount,
                gainNames[localConfig.gainIdx],
                integrationTimes[localConfig.timeIdx],
                channelNames[localConfig.channelIdx],
                localConfig.absMode ? "ABS" : "FLU",
                (unsigned)ev.satMask, (unsigned long)resultSeq);
              sendSSE("result", sseJson);
            }

            // Voltar para IDLE (TFT mantém o resultado até próximo comando)
            portENTER_CRITICAL(&muxState);
            currentState = STATE_IDLE;
            portEXIT_CRITICAL(&muxState);

            sendSSE("status", "{\"state\":\"idle\"}");
          }
          break;
      }
    }
  }
}
