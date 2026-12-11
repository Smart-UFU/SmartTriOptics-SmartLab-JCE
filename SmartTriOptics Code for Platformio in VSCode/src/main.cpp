// =============================================================================
// SMARTTRIOPTICS - Interface Web Embarcada via ESP32 AP + FreeRTOS
// Plataforma: ESP32-S3 Reverse TFT Feather (Adafruit) + Sensor AS7341 (I2C)
// Interface: ESPAsyncWebServer + LittleFS + Server-Sent Events (SSE)
//
// Este arquivo só inicializa o hardware e cria as tasks. O restante está em:
//   core/     configuração, tipos, tabelas e estado compartilhado
//   tasks/    DisplayTask (TFT), SensorTask (AS7341), FsmTask (máquina de estados)
//   server/   servidor web: rotas, SSE e arquivos estáticos
// =============================================================================

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>

#include "core/Config.h"
#include "core/SharedState.h"
#include "core/Types.h"
#include "server/CalibrationRoutes.h"
#include "server/WebServer.h"
#include "tasks/DisplayTask.h"
#include "tasks/FsmTask.h"
#include "tasks/SensorTask.h"

// =============================================================================
// CONFIGURAÇÃO INICIAL (ARDUINO SETUP)
// =============================================================================

void setup() {
  Serial.begin(115200);

  // Inicialização de hardware: energizar pinos críticos
  pinMode(PIN_TFT_I2C_POWER, OUTPUT);
  digitalWrite(PIN_TFT_I2C_POWER, HIGH);

  pinMode(PIN_TFT_BACKLITE, OUTPUT);
  digitalWrite(PIN_TFT_BACKLITE, HIGH);

  // Aguarda estabilização dos trilhos de energia (display e barramento I2C)
  delay(100);

  // Criação das Filas do FreeRTOS
  xQueueSystemEvents    = xQueueCreate(10, sizeof(SystemEvent_t));
  xQueueDisplayCommands = xQueueCreate(10, sizeof(DisplayCommand_t));
  xQueueSensorCommands  = xQueueCreate(5,  sizeof(SensorCommand_t));

  if (!xQueueSystemEvents || !xQueueDisplayCommands || !xQueueSensorCommands) {
    Serial.println("Critical Error: Failed to create FreeRTOS queues!");
    while (1);
  }

  // Inicializar LittleFS para servir os arquivos web (data/) e guardar a calibração.
  // Nunca formata sozinho: uma falha de montagem não pode apagar a calibração salva.
  // Se a partição estiver vazia, grave a interface web com "pio run -t uploadfs".
  if (!LittleFS.begin(false)) {
    Serial.println("Critical Error: LittleFS failed to mount! Run: pio run -t uploadfs");
  } else {
    Serial.println("[FS] LittleFS montado com sucesso");
    recoverCalibrationFiles();  // conclui uma troca de arquivo interrompida por reinício
  }

  // Configurar Access Point Wi-Fi com WPA2
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress apIP = WiFi.softAPIP();
  Serial.printf("[WiFi] AP started — SSID: %s | IP: %s | Password: %s\n",
    AP_SSID, apIP.toString().c_str(), AP_PASS);

  // Configurar e iniciar o servidor web com todas as rotas
  setupWebServer();

  // Enviar comando de boot para o display (mostra splash inicial)
  DisplayCommand_t bootCmd = {};
  bootCmd.type = DISP_CMD_SHOW_BOOT;
  xQueueSend(xQueueDisplayCommands, &bootCmd, portMAX_DELAY);

  // Criação das Tasks com prioridades adequadas e pinning ao Core 1
  xTaskCreatePinnedToCore(vDisplayTask, "DisplayTask", 4096, NULL, 2, NULL, 1);
  xTaskCreatePinnedToCore(vSensorTask,  "SensorTask",  4096, NULL, 2, NULL, 1);
  xTaskCreatePinnedToCore(vFSMTask,     "FSMTask",     4096, NULL, 1, NULL, 1);

  // Exclui a task principal do loop do Arduino para economizar memória
  vTaskDelete(NULL);
}

// O loop do Arduino fica vazio pois a task loopTask foi excluída.
void loop() {}
