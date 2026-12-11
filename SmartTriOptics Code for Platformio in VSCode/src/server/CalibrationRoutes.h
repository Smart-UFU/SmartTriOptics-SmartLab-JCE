// =============================================================================
// SMARTTRIOPTICS - Rotas da curva de calibração (/calibration/*)
// =============================================================================
#pragma once

#include <ESPAsyncWebServer.h>

void registerCalibrationRoutes(AsyncWebServer& server);

// Chamar uma vez depois de montar o LittleFS: conclui (ou descarta) uma troca de
// arquivo que tenha sido interrompida por um reinício da placa.
void recoverCalibrationFiles();
