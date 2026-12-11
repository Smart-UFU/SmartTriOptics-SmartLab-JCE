// =============================================================================
// SMARTTRIOPTICS - Sensor Task: único dono do AS7341
// Recebe SensorCommand_t pela fila xQueueSensorCommands, amostra por 10 s e
// devolve a média à FSM como SystemEvent_t.
// =============================================================================
#pragma once

void vSensorTask(void *pvParameters);
