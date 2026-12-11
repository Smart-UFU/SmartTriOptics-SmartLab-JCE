// =============================================================================
// SMARTTRIOPTICS - Formatação segura de números para JSON
// NaN e infinito não existem em JSON: viram "null", e o navegador continua
// conseguindo interpretar a mensagem.
// =============================================================================
#pragma once

#include <Arduino.h>
#include <math.h>

// Escreve v em tmp com 'decimals' casas (ou "null" se não for finito) e devolve tmp.
inline const char* jsonNum(char* tmp, size_t size, float v, int decimals) {
  if (isfinite(v)) {
    snprintf(tmp, size, "%.*f", decimals, (double)v);
  } else {
    snprintf(tmp, size, "null");
  }
  return tmp;
}
