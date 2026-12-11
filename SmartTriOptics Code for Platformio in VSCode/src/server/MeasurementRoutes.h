// =============================================================================
// SMARTTRIOPTICS - Rotas de configuração e medição
//   POST /configure, POST /start_measure, GET /status
// =============================================================================
#pragma once

#include <ESPAsyncWebServer.h>

void registerMeasurementRoutes(AsyncWebServer& server);
