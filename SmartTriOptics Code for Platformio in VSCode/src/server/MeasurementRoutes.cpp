// =============================================================================
// SMARTTRIOPTICS - Rotas de configuração e medição
//   POST /configure, POST /start_measure, GET /status
// =============================================================================

#include "server/MeasurementRoutes.h"

#include <ArduinoJson.h>

#include "core/SharedState.h"
#include "core/Tables.h"
#include "core/Types.h"
#include "server/HttpUtil.h"
#include "server/WebServer.h"

void registerMeasurementRoutes(AsyncWebServer& server) {

  // ── Endpoint: POST /configure ──
  // Recebe configuração do sensor via JSON.
  // Se analyte != "none", aplica preset. Caso contrário, usa valores manuais.
  // Recusada (409) enquanto houver medição em andamento ou pendente.
  server.on("/configure", HTTP_POST,
    requireBody,  // Se não houver corpo, responde 400 (o corpo é processado no onBody)
    NULL,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      char *body;
      size_t bodyLen;
      if (!collectBody(request, data, len, index, total, body, bodyLen)) return;

      JsonDocument doc;
      DeserializationError error = deserializeJson(doc, body, bodyLen);
      if (error) {
        request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
      }

      // A configuração não pode mudar com uma medição em curso (ou prestes a começar)
      portENTER_CRITICAL(&muxState);
      bool busy = (currentState != STATE_IDLE) || startPending;
      portEXIT_CRITICAL(&muxState);
      if (busy) {
        request->send(409, "application/json",
          "{\"error\":\"A measurement is in progress. Wait for it to finish before changing the configuration.\"}");
        return;
      }

      const char* analyte = doc["analyte"] | "none";

      SensorConfig_t newConfig;
      newConfig.configured = true;

      // Verificar se é um analito predefinido
      bool presetFound = false;
      if (strcmp(analyte, "none") != 0) {
        for (int i = 0; i < NUM_ANALYTE_PRESETS; i++) {
          if (strcmp(analyte, analytePresets[i].id) == 0) {
            newConfig.gainIdx    = analytePresets[i].gainIdx;
            newConfig.timeIdx    = analytePresets[i].timeIdx;
            newConfig.channelIdx = analytePresets[i].channelIdx;
            newConfig.absMode    = analytePresets[i].absMode;
            newConfig.allChannels = false; // Presets sempre usam um único canal calibrado
            presetFound = true;
            break;
          }
        }
        if (!presetFound) {
          request->send(400, "application/json", "{\"error\":\"Unknown analyte\"}");
          return;
        }
      } else {
        // Configuração manual customizada
        newConfig.gainIdx      = doc["gain"]    | 0;
        newConfig.timeIdx      = doc["time"]    | 0;
        newConfig.channelIdx   = doc["channel"] | 0;
        newConfig.allChannels  = doc["allChannels"] | false;
        const char* mode       = doc["mode"]    | "ABS";
        newConfig.absMode      = (strcmp(mode, "ABS") == 0);

        // Validação de limites dos índices recebidos
        if (newConfig.gainIdx < 0 || newConfig.gainIdx >= numGains ||
            newConfig.timeIdx < 0 || newConfig.timeIdx >= numTimes ||
            newConfig.channelIdx < 0 || newConfig.channelIdx >= numChannels) {
          request->send(400, "application/json", "{\"error\":\"Indices out of range\"}");
          return;
        }
      }

      // Aplicar configuração (thread-safe)
      portENTER_CRITICAL(&muxConfig);
      currentConfig = newConfig;
      portEXIT_CRITICAL(&muxConfig);

      // A referência (branco) só vale para o ganho/tempo/canal com que foi medida:
      // uma nova configuração a descarta (em modo ABS, medir o branco de novo).
      referenceValid    = false;
      referenceArrValid = false;

      // Montar resposta com a configuração aplicada
      JsonDocument resp;
      resp["status"]               = "ok";
      resp["config"]["gain"]       = gainNames[newConfig.gainIdx];
      resp["config"]["gainIdx"]    = newConfig.gainIdx;
      resp["config"]["time"]       = integrationTimes[newConfig.timeIdx];
      resp["config"]["timeIdx"]    = newConfig.timeIdx;
      resp["config"]["channel"]    = newConfig.allChannels ? "ALL" : channelNames[newConfig.channelIdx];
      resp["config"]["channelIdx"] = newConfig.channelIdx;
      resp["config"]["mode"]       = newConfig.absMode ? "ABS" : "FLU";
      resp["config"]["allChannels"] = newConfig.allChannels;

      String respStr;
      serializeJson(resp, respStr);
      request->send(200, "application/json", respStr);

      // Notificar via SSE todos os clientes conectados
      sendSSE("configured", respStr.c_str());

      Serial.printf("[Web] Config applied: %s %s %.3fs %s\n",
        gainNames[newConfig.gainIdx],
        newConfig.allChannels ? "ALL" : channelNames[newConfig.channelIdx],
        integrationTimes[newConfig.timeIdx],
        newConfig.absMode ? "ABS" : "FLU");
    }
  );

  // ── Endpoint: POST /start_measure ──
  // Dispara medição de referência ou amostra.
  // JSON esperado: {"phase":"ref"} ou {"phase":"sample"}
  server.on("/start_measure", HTTP_POST,
    requireBody,
    NULL,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      char *body;
      size_t bodyLen;
      if (!collectBody(request, data, len, index, total, body, bodyLen)) return;

      // O AS7341 não foi encontrado na inicialização: não há como medir
      if (sensorError) {
        request->send(503, "application/json",
          "{\"error\":\"AS7341 sensor not found. Check the I2C wiring and restart the board.\"}");
        return;
      }

      // Verificar se o sensor já foi configurado
      portENTER_CRITICAL(&muxConfig);
      bool isConfigured = currentConfig.configured;
      bool isAbs        = currentConfig.absMode;
      bool isAllCh       = currentConfig.allChannels;
      portEXIT_CRITICAL(&muxConfig);

      if (!isConfigured) {
        request->send(400, "application/json",
          "{\"error\":\"Sensor not configured. Apply a configuration first.\"}");
        return;
      }

      // Parsear fase da medição
      JsonDocument doc;
      DeserializationError error = deserializeJson(doc, body, bodyLen);
      if (error) {
        request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
      }

      const char* phase = doc["phase"] | "sample";
      bool isRefPhase = (strcmp(phase, "ref") == 0);
      if (!isRefPhase && strcmp(phase, "sample") != 0) {
        request->send(400, "application/json",
          "{\"error\":\"Invalid phase. Use ref or sample.\"}");
        return;
      }

      // Verificar se já existe uma medição em andamento (ou pedida e ainda não iniciada)
      portENTER_CRITICAL(&muxState);
      bool busyNow = (currentState != STATE_IDLE) || startPending;
      portEXIT_CRITICAL(&muxState);
      if (busyNow) {
        request->send(409, "application/json",
          "{\"error\":\"Measurement already in progress. Please wait for it to finish.\"}");
        return;
      }

      // Validação: no modo ABS, a referência deve ser medida antes da amostra
      bool refOk = isAllCh ? referenceArrValid : referenceValid;
      if (!isRefPhase && isAbs && !refOk) {
        request->send(400, "application/json",
          "{\"error\":\"Measure the reference before the sample in ABS mode.\"}");
        return;
      }

      // Reserva o início da medição de forma atômica: enquanto a FSM não consumir
      // este pedido, novos Start e novas configurações são recusados (409).
      portENTER_CRITICAL(&muxState);
      bool reserved = (currentState == STATE_IDLE) && !startPending;
      if (reserved) startPending = true;
      portEXIT_CRITICAL(&muxState);
      if (!reserved) {
        request->send(409, "application/json",
          "{\"error\":\"Measurement already in progress. Please wait for it to finish.\"}");
        return;
      }

      // Injetar evento na fila da FSM
      SystemEvent_t ev = {};
      ev.id = isRefPhase ? EVENT_WEB_START_REF : EVENT_WEB_START_SAMPLE;

      if (xQueueSend(xQueueSystemEvents, &ev, 0) == pdTRUE) {
        request->send(200, "application/json", "{\"status\":\"ok\"}");
        sendSSE("status", "{\"state\":\"starting\"}");
      } else {
        startPending = false;  // pedido não entrou na fila: libera a reserva
        request->send(500, "application/json", "{\"error\":\"Event queue full\"}");
      }
    }
  );

  // ── Endpoint: GET /status ──
  // Retorna o estado completo do sistema (FSM, config, último resultado)
  server.on("/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    JsonDocument doc;

    // Estado da FSM
    portENTER_CRITICAL(&muxState);
    SystemState_t state = currentState;
    portEXIT_CRITICAL(&muxState);
    doc["state"] = stateNames[state];

    // Configuração atual
    portENTER_CRITICAL(&muxConfig);
    SensorConfig_t cfg = currentConfig;
    portEXIT_CRITICAL(&muxConfig);
    doc["configured"] = cfg.configured;
    doc["sensorError"] = (bool)sensorError;
    doc["startPending"] = (bool)startPending;

    if (cfg.configured) {
      doc["config"]["gain"]    = gainNames[cfg.gainIdx];
      doc["config"]["time"]    = integrationTimes[cfg.timeIdx];
      doc["config"]["channel"] = cfg.allChannels ? "ALL" : channelNames[cfg.channelIdx];
      doc["config"]["mode"]    = cfg.absMode ? "ABS" : "FLU";
      doc["config"]["allChannels"] = cfg.allChannels;
    }

    // Referência
    doc["refValid"] = (bool)referenceValid;
    doc["refValue"] = (float)currentReference;
    doc["refArrValid"] = (bool)referenceArrValid;

    // Último resultado
    portENTER_CRITICAL(&muxMeasurement);
    LastMeasurement_t meas = lastMeasurement;
    portEXIT_CRITICAL(&muxMeasurement);

    if (meas.valid) {
      doc["lastResult"]["seq"]     = meas.seq;
      doc["lastResult"]["satMask"] = meas.satMask;
      doc["lastResult"]["count"]   = meas.count;
      doc["lastResult"]["gain"]    = gainNames[meas.gainIdx];
      doc["lastResult"]["time"]    = integrationTimes[meas.timeIdx];
      doc["lastResult"]["mode"]    = meas.absMode ? "ABS" : "FLU";
      doc["lastResult"]["allChannels"] = meas.allChannels;
      if (meas.allChannels) {
        JsonArray arr = doc["lastResult"]["values"].to<JsonArray>();
        for (int i = 0; i < numChannels; i++) arr.add(meas.valueArr[i]);
      } else {
        doc["lastResult"]["value"]   = meas.value;
        doc["lastResult"]["channel"] = channelNames[meas.channelIdx];
      }
    }

    String respStr;
    serializeJson(doc, respStr);
    request->send(200, "application/json", respStr);
  });
}
