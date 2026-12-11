// =============================================================================
// SMARTTRIOPTICS - Display Task: único dono do TFT ST7789
// =============================================================================

#include "tasks/DisplayTask.h"

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include <math.h>

#include "core/Config.h"
#include "core/SharedState.h"
#include "core/Tables.h"
#include "core/Types.h"

// Instância Global do Display (Acesso exclusivo pela Display Task)
static Adafruit_ST7789 tft = Adafruit_ST7789(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

// Auxiliar para centralizar texto na tela ST7789
static void drawCenteredText(const String& text, int y, int size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);

  int16_t x1, y1;
  uint16_t w, h;

  tft.getTextBounds(text, 0, y, &x1, &y1, &w, &h);
  int x = (240 - w) / 2;
  tft.setCursor(x, y);
  tft.print(text);
}

// =============================================================================
// TASK: GERENCIAMENTO DE ATUALIZAÇÃO DO DISPLAY (DISPLAY TASK)
// =============================================================================

void vDisplayTask(void *pvParameters) {
  // Inicialização do ST7789 integrada na Task dedicada
  tft.init(135, 240);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);

  // Splash screen inicial
  drawCenteredText("SmartTriOptics", 40, 2, COLOR_ORANGE);
  drawCenteredText("Starting...", 80, 2, ST77XX_WHITE);

  // Buffer de comparação local para detectar mudanças e evitar flicker
  float lastTime = -1.0f;
  int lastN = -1;
  float lastVal = -999999.0f;

  DisplayCommand_t cmd;
  for (;;) {
    // Fica bloqueado até que uma nova mensagem de desenho seja recebida
    if (xQueueReceive(xQueueDisplayCommands, &cmd, portMAX_DELAY) == pdTRUE) {
      switch (cmd.type) {

        case DISP_CMD_SHOW_BOOT:
          tft.fillScreen(ST77XX_BLACK);
          drawCenteredText("SmartTriOptics", 30, 2, COLOR_ORANGE);
          drawCenteredText("Starting AP...", 70, 2, ST77XX_WHITE);
          break;

        case DISP_CMD_SHOW_AP_STATUS:
          tft.fillScreen(ST77XX_BLACK);
          drawCenteredText("SmartTriOptics", 8, 2, COLOR_ORANGE);
          tft.drawFastHLine(20, 28, 200, COLOR_ORANGE);

          drawCenteredText("Wi-Fi AP Active", 36, 1, ST77XX_WHITE);

          tft.setTextSize(1);
          tft.setTextColor(ST77XX_WHITE);
          tft.setCursor(10, 55);
          tft.print("SSID:  ");
          tft.setTextColor(COLOR_ORANGE);
          tft.print(AP_SSID);

          tft.setTextColor(ST77XX_WHITE);
          tft.setCursor(10, 70);
          tft.print("IP:    ");
          tft.setTextColor(COLOR_ORANGE);
          tft.print(cmd.value);

          tft.setTextColor(ST77XX_WHITE);
          tft.setCursor(10, 85);
          tft.print("Password: ");
          tft.setTextColor(COLOR_ORANGE);
          tft.print(AP_PASS);

          tft.drawFastHLine(20, 102, 200, COLOR_ORANGE);
          drawCenteredText("Open your browser", 110, 1, ST77XX_WHITE);
          drawCenteredText("and go to the IP above", 122, 1, ST77XX_WHITE);
          break;

        case DISP_CMD_SHOW_READY:
          tft.fillScreen(ST77XX_BLACK);
          drawCenteredText("READY", 35, 3, COLOR_ORANGE);
          tft.drawFastHLine(40, 60, 160, COLOR_ORANGE);
          drawCenteredText("Waiting for", 75, 2, ST77XX_WHITE);
          drawCenteredText("web command", 100, 2, ST77XX_WHITE);
          break;

        case DISP_CMD_START_MEASURE_LAYOUT:
          tft.fillScreen(ST77XX_BLACK);
          drawCenteredText(cmd.title, 10, 2, ST77XX_WHITE);
          tft.setTextColor(ST77XX_WHITE);
          tft.setTextSize(2);
          tft.setCursor(10, 80);
          tft.print("N:");
          tft.setCursor(10, 105);
          tft.print("Last:");

          // Reseta caches de progresso para a nova medição
          lastTime = -1.0f;
          lastN = -1;
          lastVal = -999999.0f;
          break;

        case DISP_CMD_UPDATE_MEASURE_PROGRESS:
          // Atualiza o tempo somente se ele mudou (Precisão de 0.1s)
          if (cmd.progressTime != lastTime) {
            tft.fillRect(40, 40, 160, 30, ST77XX_BLACK);
            char tempoText[12];
            dtostrf(cmd.progressTime, 4, 1, tempoText);
            drawCenteredText(String(tempoText) + " s", 40, 3, COLOR_ORANGE);
            lastTime = cmd.progressTime;
          }

          // Atualiza o N (contador de amostras válidas lidas)
          if (cmd.count != lastN) {
            tft.fillRect(60, 80, 100, 20, ST77XX_BLACK);
            tft.setCursor(60, 80);
            tft.setTextColor(ST77XX_WHITE);
            tft.setTextSize(2);
            tft.print(cmd.count);
            lastN = cmd.count;
          }

          // Atualiza a última leitura dinâmica no rodapé da tela
          if (cmd.val != lastVal) {
            tft.fillRect(10, 125, 220, 20, ST77XX_BLACK);
            tft.setCursor(10, 125);
            tft.setTextColor(ST77XX_WHITE);
            tft.setTextSize(2);
            if (isnan(cmd.val)) {
              tft.print("---");
            } else if (cmd.absMode) {
              tft.print(cmd.val, 3);
            } else {
              tft.print(cmd.val, 0);
            }
            lastVal = cmd.val;
          }
          break;

        case DISP_CMD_SHOW_REF_SAVED:
          tft.fillScreen(ST77XX_BLACK);
          drawCenteredText("REFERENCE", 25, 2, COLOR_ORANGE);
          drawCenteredText("SAVED", 55, 3, COLOR_ORANGE);
          {
            char refText[16];
            dtostrf(cmd.val, 6, 1, refText);
            drawCenteredText(String(refText), 95, 2, ST77XX_WHITE);
          }
          if (cmd.satMask) drawCenteredText("! SATURATED", 122, 1, ST77XX_RED);
          break;

        case DISP_CMD_SHOW_RESULT: {
          tft.fillScreen(ST77XX_BLACK);

          // Rótulos do Cabeçalho superior
          tft.setTextColor(ST77XX_WHITE);
          tft.setTextSize(2);
          tft.setCursor(10, 5);
          tft.print(cmd.absMode ? "ABS/TURB" : "FLU");
          tft.print(" | ");
          tft.print(channelNames[cmd.channelIdx]);

          tft.setCursor(10, 25);
          tft.print(gainNames[cmd.gainIdx]);
          tft.print(" | ");
          tft.print(integrationTimes[cmd.timeIdx], 2);
          tft.print(" s");

          // Média de Medição calculada (Destaque Central)
          char valueText[24];
          if (cmd.absMode) {
            dtostrf(cmd.val, 6, 3, valueText);
          } else {
            dtostrf(cmd.val, 8, 0, valueText);
          }
          drawCenteredText(String(valueText), 55, 4, COLOR_ORANGE);

          // Rodapé informativo
          tft.setTextSize(2);
          tft.setTextColor(ST77XX_WHITE);
          tft.setCursor(10, 105);
          tft.print("N = ");
          tft.print(cmd.count);
          if (cmd.satMask) drawCenteredText("! SATURATED", 124, 1, ST77XX_RED);
          break;
        }

        case DISP_CMD_SHOW_RESULT_ALL: {
          tft.fillScreen(ST77XX_BLACK);
          tft.setTextColor(ST77XX_WHITE);
          tft.setTextSize(2);
          tft.setCursor(10, 5);
          tft.print(cmd.absMode ? "ABS/TURB" : "FLU");

          drawCenteredText("SCAN", 40, 3, COLOR_ORANGE);
          drawCenteredText("8 CHANNELS", 70, 2, ST77XX_WHITE);

          tft.setTextSize(2);
          tft.setTextColor(ST77XX_WHITE);
          tft.setCursor(10, 105);
          tft.print("N = ");
          tft.print(cmd.count);
          if (cmd.satMask) drawCenteredText("! SATURATED", 124, 1, ST77XX_RED);
          break;
        }

        case DISP_CMD_SHOW_MEASURE_FAILED:
          tft.fillScreen(ST77XX_BLACK);
          drawCenteredText("MEASUREMENT", 25, 2, ST77XX_RED);
          drawCenteredText("FAILED", 50, 3, ST77XX_RED);
          drawCenteredText(cmd.title, 95, 2, ST77XX_WHITE);
          break;

        case DISP_CMD_SHOW_SENSOR_ERROR:
          tft.fillScreen(ST77XX_BLACK);
          drawCenteredText("AS7341", 40, 2, ST77XX_RED);
          drawCenteredText("NOT FOUND", 70, 2, ST77XX_RED);
          drawCenteredText("Check I2C wiring", 105, 1, ST77XX_WHITE);
          break;
      }
    }
  }
}
