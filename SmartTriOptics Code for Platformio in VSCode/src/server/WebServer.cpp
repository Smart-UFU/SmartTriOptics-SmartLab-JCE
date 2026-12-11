// =============================================================================
// SMARTTRIOPTICS - Servidor web (ESPAsyncWebServer): rotas, SSE e arquivos estáticos
//
// As rotas ficam em módulos separados:
//   MeasurementRoutes.cpp  /configure, /start_measure, /status
//   CalibrationRoutes.cpp  /calibration/*
// =============================================================================

#include "server/WebServer.h"

#include <ESPAsyncWebServer.h>
#include <LittleFS.h>

#include "server/MeasurementRoutes.h"
#include "server/CalibrationRoutes.h"

AsyncWebServer server(80);
AsyncEventSource sseEvents("/events");

// Envia evento SSE com JSON (thread-safe — AsyncEventSource é internamente protegido)
void sendSSE(const char* eventName, const char* jsonData) {
  sseEvents.send(jsonData, eventName, millis());
}

void setupWebServer() {
  registerMeasurementRoutes(server);
  registerCalibrationRoutes(server);

  // ── Configurar Server-Sent Events (SSE) ──
  sseEvents.onConnect([](AsyncEventSourceClient *client) {
    if (client->lastId()) {
      Serial.printf("[SSE] Cliente reconectado, ultimo ID: %u\n", client->lastId());
    }
    client->send("{\"state\":\"connected\"}", "status", millis());
  });
  server.addHandler(&sseEvents);

  // ── Servir arquivos estáticos do LittleFS (catch-all, registrado por último) ──
  server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

  // Iniciar servidor HTTP
  server.begin();
  Serial.println("[Web] Servidor HTTP iniciado na porta 80");
}
