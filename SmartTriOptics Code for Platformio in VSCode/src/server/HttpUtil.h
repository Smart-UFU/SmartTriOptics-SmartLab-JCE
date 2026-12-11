// =============================================================================
// SMARTTRIOPTICS - Utilitários para rotas POST com corpo JSON
// =============================================================================
#pragma once

#include <ESPAsyncWebServer.h>

// Tamanho máximo aceito para o corpo de uma requisição
constexpr size_t MAX_BODY_BYTES = 2048;

// Handler de "requisição completa" das rotas POST com corpo: se o cliente não
// enviou corpo algum, o handler do corpo nunca é chamado e ninguém responderia.
inline void requireBody(AsyncWebServerRequest *request) {
  if (request->contentLength() == 0) {
    request->send(400, "application/json", "{\"error\":\"Empty request body\"}");
  }
}

// Junta os pedaços do corpo HTTP (o corpo pode chegar dividido em vários).
// Devolve true quando o corpo está completo; nesse caso body/bodyLen apontam
// para ele. Em caso de erro, a resposta já foi enviada e devolve false.
inline bool collectBody(AsyncWebServerRequest *request, uint8_t *data, size_t len,
                        size_t index, size_t total, char *&body, size_t &bodyLen) {
  if (total > MAX_BODY_BYTES) {
    if (index == 0) {
      request->send(413, "application/json", "{\"error\":\"Request body too large\"}");
    }
    return false;
  }

  // Caso comum: o corpo inteiro chegou em um único pedaço (sem cópia)
  if (index == 0 && len == total) {
    body = (char *)data;
    bodyLen = len;
    return true;
  }

  // Corpo dividido: acumula em um buffer liberado junto com a requisição
  if (index == 0) {
    request->_tempObject = malloc(total + 1);
    if (!request->_tempObject) {
      request->send(500, "application/json", "{\"error\":\"Out of memory\"}");
      return false;
    }
  }
  if (!request->_tempObject) return false;

  memcpy((uint8_t *)request->_tempObject + index, data, len);
  if (index + len < total) return false;  // ainda faltam pedaços

  body = (char *)request->_tempObject;
  bodyLen = total;
  return true;
}
