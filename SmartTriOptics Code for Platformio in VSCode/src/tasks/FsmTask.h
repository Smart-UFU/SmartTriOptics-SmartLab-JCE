// =============================================================================
// SMARTTRIOPTICS - FSM Task: máquina de estados global
// idle -> measuring_ref / measuring -> idle. Recebe SystemEvent_t pela fila
// xQueueSystemEvents (comandos web, resultado/erro do sensor).
// =============================================================================
#pragma once

void vFSMTask(void *pvParameters);
