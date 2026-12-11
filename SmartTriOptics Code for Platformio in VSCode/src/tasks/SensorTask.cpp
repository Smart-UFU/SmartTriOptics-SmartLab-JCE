// =============================================================================
// SMARTTRIOPTICS - Sensor Task: único dono do AS7341
// =============================================================================

#include "tasks/SensorTask.h"

#include <Adafruit_AS7341.h>
#include <math.h>

#include "core/JsonFormat.h"
#include "core/SharedState.h"
#include "core/Tables.h"
#include "core/Types.h"
#include "server/WebServer.h"

// Instância Global do Sensor (Acesso exclusivo pela Sensor Task)
static Adafruit_AS7341 as7341;

// Contagem máxima do ADC de 16 bits do AS7341: uma leitura neste valor está saturada
constexpr float ADC_SATURATION = 65535.0f;

// Configuração do tempo de integração no sensor AS7341
static void configureIntegration(float tint_s) {
  int ATIME = 100;
  float astepCalc = (tint_s / ((ATIME + 1) * 2.78e-6)) - 1.0f;
  uint16_t ASTEP = (uint16_t)astepCalc;

  as7341.setATIME(ATIME);
  as7341.setASTEP(ASTEP);
}

// Lê os canais do sensor (canais baixos e altos = duas integrações) com tempo
// limite. Se o AS7341 sair do barramento I2C no meio da leitura, devolve false
// em vez de esperar para sempre.
static bool readSpectrum(float tint_s) {
  const uint32_t timeoutMs = (uint32_t)(2.0f * tint_s * 1000.0f) + 2000UL;
  const uint32_t t0 = millis();

  as7341.startReading();
  while (!as7341.checkReadingProgress()) {
    if (millis() - t0 > timeoutMs) return false;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  return true;
}

// Avisa a FSM que a medição foi abortada
static void reportFailure(int failCode) {
  SystemEvent_t failEv = {};
  failEv.id = EVENT_MEASUREMENT_FAILED;
  failEv.failCode = failCode;
  xQueueSend(xQueueSystemEvents, &failEv, portMAX_DELAY);
}

// =============================================================================
// TASK: CONTROLE E LEITURA DO SENSOR AS7341 (SENSOR TASK)
// =============================================================================

void vSensorTask(void *pvParameters) {
  // Inicialização do Sensor AS7341 na I2C
  if (!as7341.begin()) {
    Serial.println("Error: AS7341 sensor could not be found!");
    SystemEvent_t errEv = {};
    errEv.id = EVENT_MEASUREMENT_ERROR;
    xQueueSend(xQueueSystemEvents, &errEv, portMAX_DELAY);
    vTaskDelete(NULL); // Encerra a Task se não achar o hardware
  }

  bool needsReinit = false;  // true depois de uma falha de comunicação com o sensor
  SensorCommand_t cmd;
  for (;;) {
    // Aguarda o comando enviado pelo controle global (FSM)
    if (xQueueReceive(xQueueSensorCommands, &cmd, portMAX_DELAY) == pdTRUE) {
      // Depois de uma falha (cabo solto, por exemplo), reinicializa o sensor
      if (needsReinit) {
        if (!as7341.begin()) {
          reportFailure(FAIL_SENSOR_NOT_FOUND);
          continue;
        }
        needsReinit = false;
      }

      // Extração de parâmetros
      as7341_gain_t gain             = gainValues[cmd.gainIdx];
      float timeSeconds              = integrationTimes[cmd.timeIdx];
      bool isAbsMode                 = cmd.absMode;
      bool isRefMeasurement          = (cmd.type == SENSOR_CMD_MEASURE_REF);

      // Em absorbância, a amostra só pode ser calculada com referência positiva
      if (isAbsMode && !isRefMeasurement) {
        bool refOk = false;
        if (cmd.allChannels) {
          for (int i = 0; i < numChannels; i++) {
            if (cmd.refValArr[i] > 0.0f) refOk = true;
          }
        } else {
          refOk = (cmd.refVal > 0.0f);
        }
        if (!refOk) {
          reportFailure(FAIL_REF_ZERO);
          continue;
        }
      }

      // Configuração direta dos registros do Sensor
      as7341.setGain(gain);
      configureIntegration(timeSeconds);
      as7341.enableLED(false); // LED desativado por padrão

      unsigned long startTime = millis();
      int count = 0;
      uint8_t satMask = 0;   // canais que atingiram o limite do ADC
      bool failed = false;

      if (cmd.allChannels) {
        // ─────────────────────────────────────────────────────────────
        // MODO: leitura simultânea dos 8 canais espectrais do AS7341
        // (o AS7341 converte todos os canais em um único ciclo do ADC;
        //  aqui apenas extraímos os 8 valores a cada leitura em vez de 1)
        // ─────────────────────────────────────────────────────────────
        float sums[numChannels] = {0};

        while (millis() - startTime < 10000) {
          if (!readSpectrum(timeSeconds)) {
            failed = true;
            break;
          }

          float values[numChannels];
          for (int i = 0; i < numChannels; i++) {
            float reading = as7341.getChannel(channelValues[i]);
            if (reading >= ADC_SATURATION) satMask |= (uint8_t)(1 << i);

            float value;
            if (isRefMeasurement) {
              value = reading; // Referência: valor bruto, sem cálculo
            } else if (isAbsMode) {
              if (!(cmd.refValArr[i] > 0.0f)) {
                value = NAN;   // canal sem sinal na referência: absorbância indefinida
              } else {
                if (reading <= 0.0f) reading = 1.0f;
                value = -log10f(reading / cmd.refValArr[i]);
              }
            } else {
              value = reading;
            }
            values[i] = value;
            if (!isnan(value)) sums[i] += value;
          }
          count++;

          float elapsedTime = (millis() - startTime) / 1000.0f;
          bool showAsDecimal = isAbsMode && !isRefMeasurement;

          // Progresso no TFT (mostra o canal 415nm como referência rápida de andamento)
          DisplayCommand_t progressCmd = {};
          progressCmd.type = DISP_CMD_UPDATE_MEASURE_PROGRESS;
          progressCmd.progressTime = elapsedTime;
          progressCmd.count = count;
          progressCmd.val = values[0];
          progressCmd.absMode = showAsDecimal;
          xQueueSend(xQueueDisplayCommands, &progressCmd, 0);

          // Progresso via SSE, com os 8 valores instantâneos
          char sseJson[256];
          char num[24];
          int off = snprintf(sseJson, sizeof(sseJson),
            "{\"time\":%.1f,\"count\":%d,\"absMode\":%s,\"values\":[",
            elapsedTime, count, showAsDecimal ? "true" : "false");
          for (int i = 0; i < numChannels; i++) {
            off += snprintf(sseJson + off, sizeof(sseJson) - off, "%s%s",
              i == 0 ? "" : ",", jsonNum(num, sizeof(num), values[i], 4));
          }
          snprintf(sseJson + off, sizeof(sseJson) - off, "]}");
          sendSSE("progress_all", sseJson);

          vTaskDelay(pdMS_TO_TICKS(100));
        }

        if (failed || count == 0) {
          needsReinit = true;
          reportFailure(failed ? FAIL_SENSOR_TIMEOUT : FAIL_NO_READINGS);
          continue;
        }

        float averages[numChannels];
        bool anySignal = false;
        for (int i = 0; i < numChannels; i++) {
          bool undefined = isAbsMode && !isRefMeasurement && !(cmd.refValArr[i] > 0.0f);
          averages[i] = undefined ? NAN : (sums[i] / count);
          if (averages[i] > 0.0f) anySignal = true;
        }

        // Referência sem nenhum sinal em nenhum canal: não serve para calcular absorbância
        if (isRefMeasurement && !anySignal) {
          reportFailure(FAIL_REF_ZERO);
          continue;
        }

        Serial.print("AVERAGE[8ch] = ");
        for (int i = 0; i < numChannels; i++) { Serial.print(averages[i], 4); Serial.print(" "); }
        Serial.println();

        SystemEvent_t doneEv = {};
        doneEv.id = EVENT_MEASUREMENT_DONE;
        doneEv.isAllChannels = true;
        for (int i = 0; i < numChannels; i++) doneEv.measurementResultArr[i] = averages[i];
        doneEv.measurementCount = count;
        doneEv.satMask = satMask;
        xQueueSend(xQueueSystemEvents, &doneEv, portMAX_DELAY);

      } else {
        // ─────────────────────────────────────────────────────────────
        // MODO: leitura de um único canal selecionado
        // ─────────────────────────────────────────────────────────────
        as7341_color_channel_t channel = channelValues[cmd.channelIdx];
        float refValue = cmd.refVal;
        float sum = 0.0f;

        while (millis() - startTime < 10000) {
          if (!readSpectrum(timeSeconds)) {
            failed = true;
            break;
          }

          float reading = as7341.getChannel(channel);
          if (reading >= ADC_SATURATION) satMask |= (uint8_t)(1 << cmd.channelIdx);

          float value = 0.0f;
          bool showAsDecimal = isAbsMode && !isRefMeasurement;

          if (isRefMeasurement) {
            value = reading;
          } else if (isAbsMode) {
            if (reading <= 0.0f) reading = 1.0f;
            value = -log10f(reading / refValue);
          } else {
            value = reading;
          }
          sum += value;
          count++;

          float elapsedTime = (millis() - startTime) / 1000.0f;

          DisplayCommand_t progressCmd = {};
          progressCmd.type = DISP_CMD_UPDATE_MEASURE_PROGRESS;
          progressCmd.progressTime = elapsedTime;
          progressCmd.count = count;
          progressCmd.val = value;
          progressCmd.absMode = showAsDecimal;
          xQueueSend(xQueueDisplayCommands, &progressCmd, 0);

          char sseJson[128];
          char num[24];
          snprintf(sseJson, sizeof(sseJson),
            "{\"time\":%.1f,\"count\":%d,\"value\":%s,\"absMode\":%s}",
            elapsedTime, count, jsonNum(num, sizeof(num), value, 4),
            showAsDecimal ? "true" : "false");
          sendSSE("progress", sseJson);

          vTaskDelay(pdMS_TO_TICKS(100));
        }

        if (failed || count == 0) {
          needsReinit = true;
          reportFailure(failed ? FAIL_SENSOR_TIMEOUT : FAIL_NO_READINGS);
          continue;
        }

        float average = sum / count;

        // Referência sem sinal: não serve para calcular absorbância
        if (isRefMeasurement && !(average > 0.0f)) {
          reportFailure(FAIL_REF_ZERO);
          continue;
        }

        Serial.print("AVERAGE = ");
        Serial.println(average, 4);

        SystemEvent_t doneEv = {};
        doneEv.id = EVENT_MEASUREMENT_DONE;
        doneEv.isAllChannels = false;
        doneEv.measurementResult = average;
        doneEv.measurementCount = count;
        doneEv.satMask = satMask;
        xQueueSend(xQueueSystemEvents, &doneEv, portMAX_DELAY);
      }
    }
  }
}
