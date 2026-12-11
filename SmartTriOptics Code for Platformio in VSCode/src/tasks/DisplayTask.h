// =============================================================================
// SMARTTRIOPTICS - Display Task: único dono do TFT ST7789
// Recebe DisplayCommand_t pela fila xQueueDisplayCommands e desenha na tela.
// =============================================================================
#pragma once

void vDisplayTask(void *pvParameters);
