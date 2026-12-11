// =============================================================================
// SMARTTRIOPTICS - Rotas da curva de calibração (/calibration/*)
// =============================================================================

#include "server/CalibrationRoutes.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <math.h>

#include "core/Tables.h"
#include "server/HttpUtil.h"

static const char* CALIB_FILE = "/calibration.csv";
static const char* CALIB_TMP  = "/calibration_tmp.csv";
static const char* UNITS_FILE = "/calib_units.csv";
static const char* UNITS_TMP  = "/calib_units_tmp.csv";

// Troca 'file' pelo conteúdo de 'tmp' (já gravado por completo e fechado)
static bool replaceFile(const char* tmp, const char* file) {
  LittleFS.remove(file);
  return LittleFS.rename(tmp, file);
}

// Se a placa reiniciou no meio de uma troca de arquivo: com 'file' presente o
// 'tmp' é uma cópia incompleta (descarta); sem 'file', o 'tmp' está completo
// (termina a troca).
static void recoverFilePair(const char* file, const char* tmp) {
  if (!LittleFS.exists(tmp)) return;
  if (LittleFS.exists(file)) {
    LittleFS.remove(tmp);
  } else {
    LittleFS.rename(tmp, file);
  }
}

void recoverCalibrationFiles() {
  recoverFilePair(CALIB_FILE, CALIB_TMP);
  recoverFilePair(UNITS_FILE, UNITS_TMP);
}

// Acrescenta uma linha ao arquivo de calibração; false se a gravação falhar
// (memória flash cheia, por exemplo)
static bool appendCalibrationRow(const char* modeStr, int channel, float concentration,
                                 float mean, float stdev, int n) {
  char line[96];
  int len = snprintf(line, sizeof(line), "%s,%d,%.4f,%.6f,%.6f,%d,%lu\n", modeStr, channel,
                     concentration, mean, stdev, n, (unsigned long)millis());
  if (len <= 0 || len >= (int)sizeof(line)) return false;

  File f = LittleFS.open(CALIB_FILE, "a");
  if (!f) return false;
  size_t written = f.write((const uint8_t*)line, (size_t)len);
  f.close();
  return written == (size_t)len;
}

// Envia um arquivo de texto como resposta (vazio se ele ainda não existir)
static void sendTextFile(AsyncWebServerRequest *request, const char* path) {
  if (!LittleFS.exists(path)) {
    request->send(200, "text/plain", "");
    return;
  }
  request->send(LittleFS, path, "text/plain");
}

void registerCalibrationRoutes(AsyncWebServer& server) {

  // =============================================================================
  // CURVA DE CALIBRAÇÃO (entrada manual: concentração conhecida x valor medido)
  // Arquivos em LittleFS:
  //   /calibration.csv    -> linhas: mode,channel,concentration,mean,stdev,n,uptime_ms
  //   /calib_units.csv    -> linhas: mode,channel,unit   (rótulo do eixo X, editável)
  // =============================================================================

  // ── POST /calibration/add_point ──
  // Body: { mode: "ABS"|"FLU", channel: int, concentration: float, values: [float,...] }
  // Se mais de um valor for informado para a mesma concentração, o desvio padrão
  // amostral (n-1) é calculado automaticamente e salvo junto com a média.
  server.on("/calibration/add_point", HTTP_POST,
    requireBody,
    NULL,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      char *body;
      size_t bodyLen;
      if (!collectBody(request, data, len, index, total, body, bodyLen)) return;

      JsonDocument doc;
      if (deserializeJson(doc, body, bodyLen)) {
        request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
      }

      const char* modeStr = doc["mode"] | "";
      int channel = doc["channel"] | -1;
      float concentration = doc["concentration"] | -1.0f;

      if (strcmp(modeStr, "ABS") != 0 && strcmp(modeStr, "FLU") != 0) {
        request->send(400, "application/json", "{\"error\":\"mode must be ABS or FLU\"}");
        return;
      }
      if (channel < 0 || channel >= numChannels) {
        request->send(400, "application/json", "{\"error\":\"invalid channel\"}");
        return;
      }
      if (concentration < 0) {
        request->send(400, "application/json", "{\"error\":\"concentration is required and must be >= 0\"}");
        return;
      }
      if (!doc["values"].is<JsonArray>()) {
        request->send(400, "application/json",
          "{\"error\":\"values must be a list with at least 1 measured value\"}");
        return;
      }

      const int maxReplicates = 20;
      float values[maxReplicates];
      int n = 0;
      for (JsonVariant v : doc["values"].as<JsonArray>()) {
        if (n >= maxReplicates) {
          request->send(400, "application/json", "{\"error\":\"at most 20 values per point\"}");
          return;
        }
        if (!v.is<float>() || !isfinite(v.as<float>())) {
          request->send(400, "application/json", "{\"error\":\"values must be numbers\"}");
          return;
        }
        values[n++] = v.as<float>();
      }
      if (n < 1) {
        request->send(400, "application/json", "{\"error\":\"enter at least 1 measured value\"}");
        return;
      }

      double sum = 0;
      for (int i = 0; i < n; i++) sum += values[i];
      double mean = sum / n;

      double sqDiffSum = 0;
      for (int i = 0; i < n; i++) sqDiffSum += (values[i] - mean) * (values[i] - mean);
      // Desvio padrão amostral (n-1); com 1 única leitura não há desvio a calcular
      double stdev = (n >= 2) ? sqrt(sqDiffSum / (n - 1)) : 0.0;

      if (!appendCalibrationRow(modeStr, channel, concentration, (float)mean, (float)stdev, n)) {
        request->send(500, "application/json",
          "{\"error\":\"Could not save the point (storage full or unavailable)\"}");
        return;
      }

      char resp[192];
      snprintf(resp, sizeof(resp),
        "{\"status\":\"ok\",\"mean\":%.6f,\"stdev\":%.6f,\"n\":%d}", mean, stdev, n);
      request->send(200, "application/json", resp);
    }
  );

  // ── GET /calibration/data?channel=X&mode=ABS|FLU ──
  // Agrupa os pontos salvos pela concentração (múltiplas gravações na mesma
  // concentração viram um único ponto com média ± desvio padrão) e ajusta uma
  // regressão linear simples sobre as médias de cada concentração.
  server.on("/calibration/data", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (!request->hasParam("channel") || !request->hasParam("mode")) {
      request->send(400, "application/json", "{\"error\":\"channel and mode parameters are required\"}");
      return;
    }
    int ch = request->getParam("channel")->value().toInt();
    String modeStr = request->getParam("mode")->value();
    if (ch < 0 || ch >= numChannels) {
      request->send(400, "application/json", "{\"error\":\"invalid channel\"}");
      return;
    }

    constexpr int maxCalibGroups = 40;
    float groupConc[maxCalibGroups];
    double groupSum[maxCalibGroups];
    double groupSumSq[maxCalibGroups];
    int groupCount[maxCalibGroups];
    int numGroups = 0;
    bool truncated = false;   // true se houver mais concentrações do que o limite

    File f = LittleFS.open(CALIB_FILE, "r");
    if (f) {
      while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.length() == 0) continue;

        int p1 = line.indexOf(',');
        int p2 = line.indexOf(',', p1 + 1);
        int p3 = line.indexOf(',', p2 + 1);
        int p4 = line.indexOf(',', p3 + 1);
        if (p1 < 0 || p2 < 0 || p3 < 0) continue;

        String lMode = line.substring(0, p1);
        int lCh = line.substring(p1 + 1, p2).toInt();
        float conc = line.substring(p2 + 1, p3).toFloat();
        float value = (p4 > 0) ? line.substring(p3 + 1, p4).toFloat()
                                : line.substring(p3 + 1).toFloat();

        if (lCh != ch || lMode != modeStr) continue;

        int gi = -1;
        for (int g = 0; g < numGroups; g++) {
          float tol = fmaxf(0.0001f, fabsf(groupConc[g]) * 0.0001f);
          if (fabsf(groupConc[g] - conc) <= tol) { gi = g; break; }
        }
        if (gi < 0 && numGroups < maxCalibGroups) {
          gi = numGroups++;
          groupConc[gi] = conc;
          groupSum[gi] = 0; groupSumSq[gi] = 0; groupCount[gi] = 0;
        } else if (gi < 0) {
          truncated = true;
        }
        if (gi >= 0) {
          groupSum[gi]   += value;
          groupSumSq[gi] += (double)value * value;
          groupCount[gi]++;
        }
      }
      f.close();
    }

    JsonDocument doc;
    JsonArray points = doc["points"].to<JsonArray>();
    double sumX = 0, sumY = 0, sumXY = 0, sumX2 = 0, sumY2 = 0;

    for (int g = 0; g < numGroups; g++) {
      double mean = groupSum[g] / groupCount[g];
      double stdev = 0.0;
      if (groupCount[g] >= 2) {
        double variance = (groupSumSq[g] - (groupSum[g] * groupSum[g]) / groupCount[g])
                           / (groupCount[g] - 1);
        stdev = (variance > 0) ? sqrt(variance) : 0.0;
      }

      JsonObject pt = points.add<JsonObject>();
      pt["concentration"] = groupConc[g];
      pt["meanValue"] = mean;
      pt["stdev"] = stdev;
      pt["n"] = groupCount[g];

      sumX += groupConc[g]; sumY += mean;
      sumXY += (double)groupConc[g] * mean;
      sumX2 += (double)groupConc[g] * groupConc[g];
      sumY2 += mean * mean;
    }

    // A reta de calibração é ajustada sobre as MÉDIAS de cada concentração,
    // não sobre as replicatas individuais (evita dar peso extra a
    // concentrações que por acaso tiveram mais replicatas medidas)
    doc["n"] = numGroups;
    doc["truncated"] = truncated;
    if (numGroups >= 2) {
      double denom = (double)numGroups * sumX2 - sumX * sumX;
      if (fabs(denom) > 1e-9) {
        double slope = ((double)numGroups * sumXY - sumX * sumY) / denom;
        double intercept = (sumY - slope * sumX) / numGroups;
        double ssTot = sumY2 - (sumY * sumY) / numGroups;
        double ssRes = sumY2 - intercept * sumY - slope * sumXY;
        double rsq = (ssTot > 1e-9) ? (1.0 - (ssRes / ssTot)) : 0.0;
        doc["slope"] = slope;
        doc["intercept"] = intercept;
        doc["rsq"] = rsq;
      }
    }

    // Rótulo de unidade da concentração (editável pelo usuário, ver /calibration/set_unit)
    String unit = "";
    File uf = LittleFS.open(UNITS_FILE, "r");
    if (uf) {
      while (uf.available()) {
        String line = uf.readStringUntil('\n');
        line.trim();
        if (line.length() == 0) continue;
        int p1 = line.indexOf(',');
        int p2 = line.indexOf(',', p1 + 1);
        if (p1 < 0 || p2 < 0) continue;
        String lMode = line.substring(0, p1);
        int lCh = line.substring(p1 + 1, p2).toInt();
        if (lMode == modeStr && lCh == ch) {
          unit = line.substring(p2 + 1);
          break;
        }
      }
      uf.close();
    }
    doc["unit"] = unit;
    doc["yLabel"] = (modeStr == "ABS") ? "ABS/TURB" : "FLU";

    String out;
    serializeJson(doc, out);
    request->send(200, "application/json", out);
  });

  // ── POST /calibration/set_unit ──
  // Body: { mode: "ABS"|"FLU", channel: int, unit: string }
  // Salva/atualiza o rótulo da unidade de concentração (eixo X) para o par mode+channel.
  server.on("/calibration/set_unit", HTTP_POST,
    requireBody,
    NULL,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      char *body;
      size_t bodyLen;
      if (!collectBody(request, data, len, index, total, body, bodyLen)) return;

      JsonDocument doc;
      if (deserializeJson(doc, body, bodyLen)) {
        request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
      }

      const char* modeStr = doc["mode"] | "";
      int channel = doc["channel"] | -1;
      String unit = doc["unit"] | "";

      if (strcmp(modeStr, "ABS") != 0 && strcmp(modeStr, "FLU") != 0) {
        request->send(400, "application/json", "{\"error\":\"mode must be ABS or FLU\"}");
        return;
      }
      if (channel < 0 || channel >= numChannels) {
        request->send(400, "application/json", "{\"error\":\"invalid channel\"}");
        return;
      }

      // Sanitiza: remove vírgulas e quebras de linha para não corromper o CSV
      unit.replace(",", " ");
      unit.replace("\n", " ");
      unit.replace("\r", " ");
      unit.trim();
      if (unit.length() > 24) unit = unit.substring(0, 24);

      // Reescreve /calib_units.csv substituindo (ou adicionando) a linha do par mode+channel
      File src = LittleFS.open(UNITS_FILE, "r");
      File dst = LittleFS.open(UNITS_TMP, "w");
      if (!dst) {
        if (src) src.close();
        request->send(500, "application/json", "{\"error\":\"Failed to create temporary file\"}");
        return;
      }

      bool writeOk = true;
      bool replaced = false;
      if (src) {
        while (src.available()) {
          String line = src.readStringUntil('\n');
          line.trim();
          if (line.length() == 0) continue;
          int p1 = line.indexOf(',');
          int p2 = line.indexOf(',', p1 + 1);
          if (p1 < 0 || p2 < 0) continue;
          String lMode = line.substring(0, p1);
          int lCh = line.substring(p1 + 1, p2).toInt();
          if (lMode == modeStr && lCh == channel) {
            writeOk &= (dst.printf("%s,%d,%s\n", modeStr, channel, unit.c_str()) > 0);
            replaced = true;
          } else {
            writeOk &= (dst.println(line) > 0);
          }
        }
        src.close();
      }
      if (!replaced) {
        writeOk &= (dst.printf("%s,%d,%s\n", modeStr, channel, unit.c_str()) > 0);
      }
      dst.close();

      // Só troca o arquivo original se a cópia foi gravada por completo
      if (!writeOk) {
        LittleFS.remove(UNITS_TMP);
        request->send(500, "application/json",
          "{\"error\":\"Could not save the unit (storage full or unavailable)\"}");
        return;
      }
      if (!replaceFile(UNITS_TMP, UNITS_FILE)) {
        request->send(500, "application/json", "{\"error\":\"Could not update the unit file\"}");
        return;
      }

      request->send(200, "application/json", "{\"status\":\"ok\"}");
    }
  );

  // ── POST /calibration/remove_point ──
  // Remove todas as linhas (replicatas) de uma única concentração/canal/modo,
  // sem apagar o resto da curva de calibração.
  server.on("/calibration/remove_point", HTTP_POST,
    requireBody,
    NULL,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      char *body;
      size_t bodyLen;
      if (!collectBody(request, data, len, index, total, body, bodyLen)) return;

      JsonDocument doc;
      if (deserializeJson(doc, body, bodyLen)) {
        request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
      }

      const char* modeStr = doc["mode"] | "";
      int ch = doc["channel"] | -1;
      float conc = doc["concentration"] | -1.0f;

      if (strcmp(modeStr, "ABS") != 0 && strcmp(modeStr, "FLU") != 0) {
        request->send(400, "application/json", "{\"error\":\"mode must be ABS or FLU\"}");
        return;
      }
      if (ch < 0 || ch >= numChannels) {
        request->send(400, "application/json", "{\"error\":\"invalid channel\"}");
        return;
      }
      if (conc < 0) {
        request->send(400, "application/json", "{\"error\":\"concentration is required and must be >= 0\"}");
        return;
      }

      File src = LittleFS.open(CALIB_FILE, "r");
      if (!src) {
        request->send(404, "application/json", "{\"error\":\"No calibration saved\"}");
        return;
      }
      File dst = LittleFS.open(CALIB_TMP, "w");
      if (!dst) {
        src.close();
        request->send(500, "application/json", "{\"error\":\"Failed to create temporary file\"}");
        return;
      }

      bool writeOk = true;
      int removedCount = 0;
      while (src.available()) {
        String line = src.readStringUntil('\n');
        line.trim();
        if (line.length() == 0) continue;

        int p1 = line.indexOf(',');
        int p2 = line.indexOf(',', p1 + 1);
        int p3 = line.indexOf(',', p2 + 1);
        if (p1 < 0 || p2 < 0 || p3 < 0) { writeOk &= (dst.println(line) > 0); continue; }

        String lMode = line.substring(0, p1);
        int lCh = line.substring(p1 + 1, p2).toInt();
        float lConc = line.substring(p2 + 1, p3).toFloat();

        float tol = fmaxf(0.0001f, fabsf(conc) * 0.0001f);
        bool matches = (lMode == modeStr) && (lCh == ch) && (fabsf(lConc - conc) <= tol);

        if (matches) {
          removedCount++;
        } else {
          writeOk &= (dst.println(line) > 0);
        }
      }
      src.close();
      dst.close();

      // Só troca o arquivo original se a cópia foi gravada por completo
      if (!writeOk) {
        LittleFS.remove(CALIB_TMP);
        request->send(500, "application/json",
          "{\"error\":\"Could not update the calibration (storage full or unavailable)\"}");
        return;
      }
      if (!replaceFile(CALIB_TMP, CALIB_FILE)) {
        request->send(500, "application/json", "{\"error\":\"Could not update the calibration file\"}");
        return;
      }

      char resp[128];
      snprintf(resp, sizeof(resp), "{\"status\":\"ok\",\"removed\":%d}", removedCount);
      request->send(200, "application/json", resp);
    }
  );

  // ── POST /calibration/clear ──
  // Remove todos os pontos salvos (mantém os rótulos de unidade configurados).
  server.on("/calibration/clear", HTTP_POST, [](AsyncWebServerRequest *request) {
    LittleFS.remove(CALIB_FILE);
    request->send(200, "application/json", "{\"status\":\"ok\"}");
  });

  // ── BACKUP E RESTAURAÇÃO ──
  // A calibração fica na mesma partição da interface web: regravar a interface
  // com "pio run -t uploadfs" apaga os pontos salvos. O backup é feito pelo
  // navegador (botões "Export" / "Import" da seção de calibração).
  //
  // GET /calibration/export_points  -> conteúdo bruto de /calibration.csv
  // GET /calibration/export_units   -> conteúdo bruto de /calib_units.csv
  server.on("/calibration/export_points", HTTP_GET, [](AsyncWebServerRequest *request) {
    sendTextFile(request, CALIB_FILE);
  });
  server.on("/calibration/export_units", HTTP_GET, [](AsyncWebServerRequest *request) {
    sendTextFile(request, UNITS_FILE);
  });

  // ── POST /calibration/import_point ──
  // Body: { mode, channel, concentration, mean, stdev, n }  (uma linha do backup)
  server.on("/calibration/import_point", HTTP_POST,
    requireBody,
    NULL,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      char *body;
      size_t bodyLen;
      if (!collectBody(request, data, len, index, total, body, bodyLen)) return;

      JsonDocument doc;
      if (deserializeJson(doc, body, bodyLen)) {
        request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
      }

      const char* modeStr = doc["mode"] | "";
      int channel = doc["channel"] | -1;
      bool numbersOk = doc["concentration"].is<float>() && doc["mean"].is<float>();
      float concentration = doc["concentration"] | -1.0f;
      float mean  = doc["mean"]  | 0.0f;
      float stdev = doc["stdev"] | 0.0f;
      int n = doc["n"] | 1;

      if (strcmp(modeStr, "ABS") != 0 && strcmp(modeStr, "FLU") != 0) {
        request->send(400, "application/json", "{\"error\":\"mode must be ABS or FLU\"}");
        return;
      }
      if (channel < 0 || channel >= numChannels) {
        request->send(400, "application/json", "{\"error\":\"invalid channel\"}");
        return;
      }
      if (!numbersOk || !isfinite(concentration) || !isfinite(mean) || !isfinite(stdev) ||
          concentration < 0 || stdev < 0 || n < 1) {
        request->send(400, "application/json", "{\"error\":\"invalid point values\"}");
        return;
      }

      if (!appendCalibrationRow(modeStr, channel, concentration, mean, stdev, n)) {
        request->send(500, "application/json",
          "{\"error\":\"Could not save the point (storage full or unavailable)\"}");
        return;
      }
      request->send(200, "application/json", "{\"status\":\"ok\"}");
    }
  );
}
