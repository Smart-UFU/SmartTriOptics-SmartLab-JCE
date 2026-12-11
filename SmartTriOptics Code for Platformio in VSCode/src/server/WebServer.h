// =============================================================================
// SMARTTRIOPTICS - Servidor web (ESPAsyncWebServer): rotas, SSE e arquivos estáticos
// =============================================================================
#pragma once

#include <Arduino.h>

// Registra todas as rotas, o canal SSE (/events) e os arquivos do LittleFS, e
// inicia o servidor HTTP na porta 80. Chamar uma vez, depois de LittleFS.begin().
void setupWebServer();

// Envia um evento SSE com JSON a todos os navegadores conectados.
void sendSSE(const char* eventName, const char* jsonData);
