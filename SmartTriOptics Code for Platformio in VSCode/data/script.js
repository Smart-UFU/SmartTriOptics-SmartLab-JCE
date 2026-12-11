// =============================================================================
// SmartTriOptics — Embedded Web Interface (JavaScript)
// Communication: REST (POST /configure, POST /start_measure, GET /status)
//                SSE  (EventSource /events)
// =============================================================================

(function () {
  'use strict';

  // ═══ DOM References ═══
  const analyteSelect     = document.getElementById('analyte');
  const manualPanel       = document.getElementById('manual-panel');
  const gainSelect        = document.getElementById('gain');
  const channelSelect     = document.getElementById('channel');
  const timeSelect        = document.getElementById('time');
  const modeSelect        = document.getElementById('mode');
  const allChannelsCheck  = document.getElementById('all-channels');
  const btnApply          = document.getElementById('btn-apply');
  const btnRef            = document.getElementById('btn-ref');
  const btnMeasure        = document.getElementById('btn-measure');
  const statusBadge       = document.getElementById('status-badge');
  const progressArea      = document.getElementById('progress-area');
  const progressText      = document.getElementById('progress-text');
  const progressTime      = document.getElementById('progress-time');
  const progressCount     = document.getElementById('progress-count');
  const progressValue     = document.getElementById('progress-value');
  const progressBar       = document.getElementById('progress-bar');
  const resultArea        = document.getElementById('result-area');
  const refStatus         = document.getElementById('ref-status');

  // History / Export
  const exportFilename    = document.getElementById('export-filename');
  const resultsBody       = document.getElementById('results-body');
  const btnDownloadCsv    = document.getElementById('btn-download-csv');
  const btnDownloadXlsx   = document.getElementById('btn-download-xlsx');
  const btnClearHistory   = document.getElementById('btn-clear-history');
  const btnExportCalibration   = document.getElementById('btn-export-calibration');
  const btnImportCalibration   = document.getElementById('btn-import-calibration');
  const inputImportCalibration = document.getElementById('input-import-calibration');

  // Calibration Curve
  const calibChannelSelect      = document.getElementById('calib-channel-select');
  const calibModeLabel          = document.getElementById('calib-mode-label');
  const calibUnitInput          = document.getElementById('calib-unit-input');
  const calibConcentrationInput = document.getElementById('calib-concentration-input');
  const calibValueInputsWrap    = document.getElementById('calib-value-inputs-container');
  const btnAddCalibValue        = document.getElementById('btn-add-calib-value');
  const btnSaveCalibrationPoint = document.getElementById('btn-save-calibration-point');
  const calibrationChartCanvas  = document.getElementById('calibration-chart');
  const calibrationChartEmpty   = document.getElementById('calibration-chart-empty');
  const calibAxisNote           = document.getElementById('calib-axis-note');
  const calibrationEquation     = document.getElementById('calibration-equation');
  const calibrationPointsList   = document.getElementById('calibration-points-list');
  const btnClearCalibration     = document.getElementById('btn-clear-calibration');

  // Names of the 8 AS7341 spectral channels (same order as the firmware)
  const CHANNEL_NAMES = ['415nm', '445nm', '480nm', '515nm', '555nm', '590nm', '630nm', '680nm'];
  // Cores reais de cada canal (mesma paleta do projeto "Sensor tutorial", AS7341)
  const CHANNEL_COLORS = ['#7F00FF', '#0000FF', '#00BFFF', '#00C000', '#ADFF2F', '#FFA500', '#FF0000', '#8B0000'];

  /** Returns "<colored dot> XXXnm" as HTML for a given channel name (e.g. "590nm").
   *  Used everywhere a channel name is displayed, so the wavelength color is always visible. */
  function channelDotHTML(name) {
    var idx = CHANNEL_NAMES.indexOf(name);
    if (idx < 0) return name;
    return '<span class="channel-dot" style="background:' + CHANNEL_COLORS[idx] + '"></span>' + name;
  }

  // ═══ Seletor de canal com amostra de cor (substitui os emojis coloridos) ═══
  // Mantém o <select> nativo escondido (id, .value, .disabled e o evento "change"
  // continuam funcionando) e desenha por cima um dropdown com a bolinha de cor real.
  function enhanceColorSelect(sel) {
    var wrap = document.createElement('div');
    wrap.className = 'color-select';
    sel.parentNode.insertBefore(wrap, sel);
    wrap.appendChild(sel);
    sel.classList.add('color-select-native');
    sel.tabIndex = -1;
    sel.setAttribute('aria-hidden', 'true');

    var btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'color-select-btn';
    btn.setAttribute('aria-haspopup', 'listbox');
    btn.setAttribute('aria-expanded', 'false');
    wrap.appendChild(btn);

    var list = document.createElement('ul');
    list.className = 'color-select-list';
    list.setAttribute('role', 'listbox');
    list.hidden = true;
    wrap.appendChild(list);

    var items = [];
    var activeIdx = -1;

    Array.prototype.forEach.call(sel.options, function (opt, i) {
      var li = document.createElement('li');
      li.className = 'color-select-option';
      li.setAttribute('role', 'option');
      li.innerHTML = '<span class="channel-swatch" style="background:' + CHANNEL_COLORS[i] + '"></span>' +
                     '<span>' + opt.textContent + '</span>';
      li.addEventListener('click', function () { choose(i); });
      list.appendChild(li);
      items.push(li);
    });

    function refresh() {
      var i = sel.selectedIndex;
      btn.innerHTML = i >= 0
        ? '<span class="channel-swatch" style="background:' + CHANNEL_COLORS[i] + '"></span>' +
          '<span>' + sel.options[i].textContent + '</span>'
        : '';
      items.forEach(function (li, k) { li.setAttribute('aria-selected', k === i ? 'true' : 'false'); });
      btn.disabled = sel.disabled;
      if (sel.disabled) close();
    }

    function setActive(i) {
      activeIdx = Math.max(0, Math.min(items.length - 1, i));
      items.forEach(function (li, k) { li.classList.toggle('active', k === activeIdx); });
    }
    function open() {
      if (sel.disabled) return;
      list.hidden = false;
      wrap.classList.add('open');
      btn.setAttribute('aria-expanded', 'true');
      setActive(sel.selectedIndex);
    }
    function close() {
      list.hidden = true;
      wrap.classList.remove('open');
      btn.setAttribute('aria-expanded', 'false');
    }
    function choose(i) {
      sel.value = sel.options[i].value;               // dispara refresh() via setter abaixo
      sel.dispatchEvent(new Event('change', { bubbles: true }));
      close();
      btn.focus();
    }

    btn.addEventListener('click', function () { list.hidden ? open() : close(); });
    btn.addEventListener('keydown', function (e) {
      var isOpen = !list.hidden;
      if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
        e.preventDefault();
        if (!isOpen) open(); else setActive(activeIdx + (e.key === 'ArrowDown' ? 1 : -1));
      } else if ((e.key === 'Enter' || e.key === ' ') && isOpen) {
        e.preventDefault();
        choose(activeIdx);
      } else if (e.key === 'Escape' && isOpen) {
        e.preventDefault();
        close();
      }
    });
    document.addEventListener('click', function (e) { if (!wrap.contains(e.target)) close(); });
    sel.addEventListener('focus', function () { btn.focus(); });   // clique no <label for=...>

    // Atribuições feitas pelo resto do código (sel.value = ..., sel.disabled = ...)
    // também atualizam o visual.
    ['value', 'disabled'].forEach(function (prop) {
      var d = Object.getOwnPropertyDescriptor(HTMLSelectElement.prototype, prop);
      Object.defineProperty(sel, prop, {
        configurable: true,
        get: function () { return d.get.call(this); },
        set: function (v) { d.set.call(this, v); refresh(); }
      });
    });

    refresh();
  }

  Array.prototype.forEach.call(document.querySelectorAll('select[data-color-select]'), enhanceColorSelect);

  // ═══ Local State ═══
  let currentMode      = 'ABS';
  let isAllChannels    = false;
  let isMeasuring      = false;
  let isConfigured     = false;
  let sseSource        = null;
  let sensorFault      = false;  // AS7341 not found at start-up
  let lastSeenSeq      = null;   // number of the last result this browser received

  // This session's measurement history (accumulated in the browser for export)
  let results         = [];
  let resultIdCounter = 1;
  let analyteLabel    = 'Manual';

  // ═══ Number / saturation helpers ═══

  /** Formats a number; missing values (null / NaN) are shown as a dash */
  function fmtNum(v, digits) {
    if (v === null || v === undefined || !isFinite(v)) return '—';
    return v.toFixed(digits);
  }

  /** Names of the channels flagged in a saturation bit mask (bit i = channel i) */
  function satNames(mask) {
    var names = [];
    for (var i = 0; i < CHANNEL_NAMES.length; i++) {
      if (mask & (1 << i)) names.push(CHANNEL_NAMES[i]);
    }
    return names;
  }

  /** Result tag shown when any channel reached the sensor's limit */
  function satTagHTML(mask) {
    if (!mask) return '';
    return '<span class="result-tag warn">⚠ Saturated: ' + satNames(mask).join(', ') + '</span>';
  }

  /** Toast warning for a saturated measurement or reference */
  function warnSaturation(mask, what) {
    if (!mask) return;
    showToast(what + ' saturated (' + satNames(mask).join(', ') +
      '). Lower the gain or the integration time.', 'warning', 6000);
  }

  // ═══ Toggle Manual Configuration Panel ═══
  analyteSelect.addEventListener('change', function () {
    var opt = analyteSelect.options[analyteSelect.selectedIndex];
    analyteLabel = (analyteSelect.value === 'none') ? 'Manual' : opt.textContent;

    if (this.value === 'none') {
      manualPanel.classList.add('visible');
      currentMode = modeSelect.value;
      isAllChannels = allChannelsCheck.checked;
    } else {
      manualPanel.classList.remove('visible');
      isAllChannels = false; // Presets always use a single calibrated channel
    }
    updateRefButtonVisibility();
  });

  // ═══ Update Mode When Dropdown Changes ═══
  modeSelect.addEventListener('change', function () {
    currentMode = this.value;
    updateRefButtonVisibility();
  });

  // ═══ Toggle "Measure all channels simultaneously" ═══
  allChannelsCheck.addEventListener('change', function () {
    channelSelect.disabled = this.checked;
  });

  /** Shows/hides the reference button depending on the mode, and syncs the Calibration Curve */
  function updateRefButtonVisibility() {
    btnRef.style.display = (currentMode === 'ABS') ? 'block' : 'none';
    syncCalibrationMode();
  }

  /** Updates the enabled/disabled state of the measurement buttons */
  function updateMeasureButtons() {
    if (isMeasuring) {
      btnApply.disabled   = true;
      btnRef.disabled     = true;
      btnMeasure.disabled = true;
    } else {
      btnApply.disabled   = false;
      btnRef.disabled     = !isConfigured || sensorFault;
      btnMeasure.disabled = !isConfigured || sensorFault;
    }
  }

  // ═══ Apply Configuration ═══
  btnApply.addEventListener('click', async function () {
    var payload = { analyte: analyteSelect.value };

    if (analyteSelect.value === 'none') {
      payload.gain        = parseInt(gainSelect.value, 10);
      payload.time        = parseInt(timeSelect.value, 10);
      payload.channel     = parseInt(channelSelect.value, 10);
      payload.mode        = modeSelect.value;
      payload.allChannels = allChannelsCheck.checked;
    }

    btnApply.disabled    = true;
    btnApply.textContent = 'Applying...';

    try {
      var resp = await fetch('/configure', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload)
      });

      var data = await resp.json();

      if (resp.ok) {
        showToast('Configuration applied!', 'success');
        isConfigured = true;

        // Update mode/scan flag from the server response
        if (data.config) {
          if (data.config.mode) currentMode = data.config.mode;
          isAllChannels = !!data.config.allChannels;
          updateRefButtonVisibility();
        }

        // Reset reference when configuration changes
        refStatus.classList.add('hidden');

        setStatusBadge('configured', 'Configured');
      } else {
        showToast(data.error || 'Error applying configuration', 'error');
      }
    } catch (e) {
      showToast('Connection error with the device', 'error');
    }

    btnApply.disabled    = false;
    btnApply.textContent = 'Apply Configuration';
    updateMeasureButtons();
  });

  // ═══ Measure Reference ═══
  btnRef.addEventListener('click', function () {
    startMeasurement('ref');
  });

  // ═══ Measure Sample ═══
  btnMeasure.addEventListener('click', function () {
    startMeasurement('sample');
  });

  /** Sends the measurement command to the ESP32 */
  async function startMeasurement(phase) {
    if (isMeasuring) return;

    try {
      var resp = await fetch('/start_measure', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ phase: phase })
      });

      var data = await resp.json();

      if (resp.ok) {
        setMeasuringState(true, phase);
      } else {
        showToast(data.error || 'Error starting measurement', 'error');
      }
    } catch (e) {
      showToast('Connection error with the device', 'error');
    }
  }

  /** Toggles the "measuring" visual state of the interface */
  function setMeasuringState(measuring, phase) {
    isMeasuring = measuring;
    updateMeasureButtons();

    if (measuring) {
      progressArea.classList.remove('hidden');
      progressText.textContent = (phase === 'ref')
        ? 'Measuring reference...'
        : 'Measuring sample...';
      progressTime.textContent  = '0.0 s';
      progressCount.textContent = 'N: 0';
      progressValue.textContent = '—';
      progressBar.style.width   = '0%';

      setStatusBadge('measuring', phase === 'ref' ? 'Measuring Ref.' : 'Measuring');
    } else {
      progressArea.classList.add('hidden');
    }
  }

  // ═══ Server-Sent Events (SSE) ═══
  function connectSSE() {
    if (sseSource) {
      sseSource.close();
    }

    sseSource = new EventSource('/events');

    // ── Event: status (FSM state changes) ──
    sseSource.addEventListener('status', function (e) {
      try {
        var data = JSON.parse(e.data);

        if (data.state === 'idle') {
          if (isMeasuring) {
            setMeasuringState(false, null);
          }
          if (isConfigured) {
            setStatusBadge('configured', 'Ready');
          } else {
            setStatusBadge('connected', 'Connected');
          }
        } else if (data.state === 'measuring_ref' || data.state === 'measuring') {
          // Measurement started from another device: lock this page too
          if (!isMeasuring) {
            setMeasuringState(true, data.state === 'measuring_ref' ? 'ref' : 'sample');
          }
        } else if (data.state === 'connected') {
          setStatusBadge('connected', 'Connected');
        }
      } catch (err) { /* ignore parse errors */ }
    });

    // ── Event: progress (real-time measurement progress — single channel) ──
    sseSource.addEventListener('progress', function (e) {
      try {
        var data = JSON.parse(e.data);

        progressTime.textContent  = data.time.toFixed(1) + ' s';
        progressCount.textContent = 'N: ' + data.count;

        // Format the value according to the mode
        if (data.value === null) {
          progressValue.textContent = '—';
        } else if (data.absMode) {
          progressValue.textContent = data.value.toFixed(3);
        } else {
          progressValue.textContent = Math.round(data.value).toString();
        }

        // Progress bar (measurement lasts 10 seconds)
        var pct = Math.min((data.time / 10.0) * 100, 100);
        progressBar.style.width = pct + '%';
      } catch (err) { /* ignore */ }
    });

    // ── Event: progress_all (progress — 8-channel scan) ──
    sseSource.addEventListener('progress_all', function (e) {
      try {
        var data = JSON.parse(e.data);

        progressTime.textContent  = data.time.toFixed(1) + ' s';
        progressCount.textContent = 'N: ' + data.count;
        progressValue.textContent = '8 channels';

        var pct = Math.min((data.time / 10.0) * 100, 100);
        progressBar.style.width = pct + '%';
      } catch (err) { /* ignore */ }
    });

    // ── Event: result (final measurement result — single channel) ──
    sseSource.addEventListener('result', function (e) {
      try {
        var data = JSON.parse(e.data);
        setMeasuringState(false, null);
        setStatusBadge('configured', 'Ready');
        if (data.seq !== undefined && data.seq === lastSeenSeq) return;  // already received (page re-sync)
        if (data.seq !== undefined) lastSeenSeq = data.seq;
        displayResult(data);
        addResultToHistory(data, false);
        warnSaturation(data.satMask, 'Measurement');
      } catch (err) {
        setMeasuringState(false, null);
        showToast('Could not read the measurement result', 'error');
      }
    });

    // ── Event: result_all (final result — 8 simultaneous channels) ──
    sseSource.addEventListener('result_all', function (e) {
      try {
        var data = JSON.parse(e.data);
        setMeasuringState(false, null);
        setStatusBadge('configured', 'Ready');
        if (data.seq !== undefined && data.seq === lastSeenSeq) return;  // already received (page re-sync)
        if (data.seq !== undefined) lastSeenSeq = data.seq;
        displayResultAll(data);
        addResultToHistory(data, true);
        warnSaturation(data.satMask, 'Measurement');
      } catch (err) {
        setMeasuringState(false, null);
        showToast('Could not read the measurement result', 'error');
      }
    });

    // ── Event: ref_saved (reference saved successfully — single channel) ──
    sseSource.addEventListener('ref_saved', function (e) {
      try {
        var data = JSON.parse(e.data);
        refStatus.classList.remove('hidden');
        refStatus.classList.add('saved');
        refStatus.textContent = '✓ Reference saved: ' + data.value.toFixed(4);
        setMeasuringState(false, null);
        setStatusBadge('configured', 'Ready');
        showToast('Reference saved successfully!', 'success');
        warnSaturation(data.satMask, 'Reference');
      } catch (err) { /* ignore */ }
    });

    // ── Event: ref_saved_all (reference saved — 8 channels) ──
    sseSource.addEventListener('ref_saved_all', function (e) {
      try {
        var data = JSON.parse(e.data);
        refStatus.classList.remove('hidden');
        refStatus.classList.add('saved');
        refStatus.textContent = '✓ Reference saved (8 channels)';
        setMeasuringState(false, null);
        setStatusBadge('configured', 'Ready');
        showToast('Reference (8 channels) saved successfully!', 'success');
        warnSaturation(data.satMask, 'Reference');
      } catch (err) { /* ignore */ }
    });

    // ── Event: configured (configuration applied — via another SSE client) ──
    sseSource.addEventListener('configured', function (e) {
      try {
        var data = JSON.parse(e.data);
        if (data.config && data.config.mode) {
          currentMode = data.config.mode;
          isAllChannels = !!data.config.allChannels;
          isConfigured = true;
          // The firmware invalidates the stored reference on every new configuration
          refStatus.classList.add('hidden');
          updateRefButtonVisibility();
          updateMeasureButtons();
        }
      } catch (err) { /* ignore */ }
    });

    // ── Event: measurement_error (the device aborted this measurement) ──
    sseSource.addEventListener('measurement_error', function (e) {
      var message = 'The measurement was aborted';
      try { message = JSON.parse(e.data).error || message; } catch (err) { /* keep default */ }
      setMeasuringState(false, null);
      setStatusBadge(isConfigured ? 'configured' : 'connected', isConfigured ? 'Ready' : 'Connected');
      showToast(message, 'error', 6000);
    });

    // ── Event: sensor_error (fatal AS7341 sensor error) ──
    sseSource.addEventListener('sensor_error', function (e) {
      sensorFault = true;
      try {
        var data = JSON.parse(e.data);
        showToast(data.error || 'Critical sensor error', 'error');
      } catch (err) {
        showToast('Critical sensor error', 'error');
      }
      setStatusBadge('error', 'Sensor Error');
      setMeasuringState(false, null);
    });

    // ── SSE connection error handling ──
    sseSource.onerror = function () {
      setStatusBadge('', 'Disconnected');

      // Automatically reconnect after 3 seconds
      setTimeout(function () {
        if (!sseSource || sseSource.readyState === EventSource.CLOSED) {
          connectSSE();
        }
      }, 3000);
    };

    sseSource.onopen = function () {
      if (isConfigured) {
        setStatusBadge('configured', 'Connected');
      } else {
        setStatusBadge('connected', 'Connected');
      }
      // Events sent while the connection was down are lost: ask the device
      syncFromStatus();
    };
  }

  // ═══ Display Result — Single Channel ═══
  function displayResult(data) {
    var isAbs     = (data.mode === 'ABS');
    var precision = isAbs ? 3 : 0;
    var unitLabel = isAbs ? 'Absorbance / Turbidity' : 'Fluorescence (RFU)';

    resultArea.innerHTML =
      '<div class="result-value">' + fmtNum(data.value, precision) + '</div>' +
      '<div class="result-label">' + unitLabel + '</div>' +
      '<div class="result-meta">' +
        '<span class="result-tag highlight">' + (isAbs ? 'ABS/TURB' : 'FLU') + '</span>' +
        '<span class="result-tag">' + channelDotHTML(data.channel) + '</span>' +
        '<span class="result-tag">' + data.gain + '</span>' +
        '<span class="result-tag">' + data.time.toFixed(3) + 's</span>' +
        '<span class="result-tag">N=' + data.count + '</span>' +
        satTagHTML(data.satMask) +
      '</div>';
  }

  // ═══ Display Result — 8 Simultaneous Channels ═══
  function displayResultAll(data) {
    var isAbs     = (data.mode === 'ABS');
    var precision = isAbs ? 3 : 0;
    var unitLabel = isAbs ? 'Absorbance / Turbidity (per channel)' : 'Fluorescence (RFU, per channel)';

    var rows = data.values.map(function (v, i) {
      return '<div class="spectrum-row">' +
        '<span class="spectrum-ch">' + channelDotHTML(CHANNEL_NAMES[i]) + '</span>' +
        '<span class="spectrum-val">' + fmtNum(v, precision) + '</span>' +
      '</div>';
    }).join('');

    resultArea.innerHTML =
      '<div class="result-label">' + unitLabel + '</div>' +
      '<div class="spectrum-grid">' + rows + '</div>' +
      '<div class="result-meta">' +
        '<span class="result-tag highlight">' + (isAbs ? 'ABS/TURB' : 'FLU') + '</span>' +
        '<span class="result-tag">ALL CHANNELS</span>' +
        '<span class="result-tag">' + data.gain + '</span>' +
        '<span class="result-tag">' + data.time.toFixed(3) + 's</span>' +
        '<span class="result-tag">N=' + data.count + '</span>' +
        satTagHTML(data.satMask) +
      '</div>';
  }

  // ═══ Status Badge Helper ═══
  function setStatusBadge(className, text) {
    statusBadge.className = className;
    statusBadge.textContent = text;
  }

  // ═══ Toast Notifications ═══
  function showToast(message, type, durationMs) {
    // Remove any existing toast
    var existing = document.querySelector('.toast');
    if (existing) existing.remove();

    var toast = document.createElement('div');
    toast.className = 'toast ' + type;
    toast.textContent = message;
    document.body.appendChild(toast);

    // Force reflow before adding the visibility class
    void toast.offsetWidth;
    toast.classList.add('visible');

    setTimeout(function () {
      toast.classList.remove('visible');
      setTimeout(function () { toast.remove(); }, 400);
    }, durationMs || 3000);
  }

  // =============================================================================
  // MEASUREMENT HISTORY / EXPORT (CSV & Excel)
  // =============================================================================

  /** Adds a completed measurement to the local history (accumulated for this session) */
  function addResultToHistory(data, allCh) {
    var entry = {
      id: resultIdCounter++,
      label: analyteLabel,
      mode: data.mode,
      gain: data.gain,
      timeSec: data.time,
      count: data.count,
      sat: data.satMask || 0,
      allChannels: !!allCh
    };
    if (allCh) {
      entry.values = data.values.slice();
    } else {
      entry.channel = data.channel;
      entry.value = data.value;
    }
    results.push(entry);
    renderResultsTable();
  }

  function formatValue(v, isAbs) {
    if (v === null || v === undefined || !isFinite(v)) return '—';
    return isAbs ? v.toFixed(3) : Math.round(v).toString();
  }

  /** Number for the export files; missing values become an empty cell */
  function exportNum(v) {
    if (v === null || v === undefined || !isFinite(v)) return '';
    return Number(v.toFixed(4));
  }

  function renderResultsTable() {
    if (results.length === 0) {
      resultsBody.innerHTML = '<tr><td colspan="6" class="empty-row">No measurements in history yet</td></tr>';
      return;
    }

    resultsBody.innerHTML = results.map(function (r) {
      var isAbs = (r.mode === 'ABS');
      var channelText, valueText;

      if (r.allChannels) {
        channelText = 'All 8 channels (415–680nm)';
        valueText = r.values.map(function (v) { return formatValue(v, isAbs); }).join(' / ');
      } else {
        channelText = channelDotHTML(r.channel);
        valueText = formatValue(r.value, isAbs);
      }
      if (r.sat) valueText += ' ⚠';

      return '<tr>' +
        '<td>' + r.id + '</td>' +
        '<td>' + r.label + ' (' + r.mode + ')</td>' +
        '<td>' + r.gain + '</td>' +
        '<td>' + r.timeSec.toFixed(3) + '</td>' +
        '<td>' + channelText + '</td>' +
        '<td>' + valueText + '</td>' +
      '</tr>';
    }).join('');
  }

  btnClearHistory.addEventListener('click', function () {
    if (results.length === 0) return;
    results = [];
    renderResultsTable();
    showToast('History cleared', 'success');
  });

  /** Builds the row matrix (header + data) used for both CSV and Excel */
  function buildResultRows() {
    var header = ['#', 'Analyte/Mode', 'Gain', 'Time (s)', 'Channel'].concat(CHANNEL_NAMES, ['Saturated']);
    var rows = [header];

    results.forEach(function (r) {
      var row = [r.id, r.label + ' (' + r.mode + ')', r.gain, Number(r.timeSec.toFixed(3))];

      if (r.allChannels) {
        row.push('ALL');
        r.values.forEach(function (v) { row.push(exportNum(v)); });
      } else {
        row.push(r.channel);
        var chIdx = CHANNEL_NAMES.indexOf(r.channel);
        for (var i = 0; i < CHANNEL_NAMES.length; i++) {
          row.push(i === chIdx ? exportNum(r.value) : '');
        }
      }
      row.push(satNames(r.sat || 0).join(' '));
      rows.push(row);
    });

    return rows;
  }

  /** Sanitizes the file name typed by the user and returns a safe name */
  function resolveFilename(defaultPrefix) {
    var raw = (exportFilename.value || '').trim();
    if (!raw) {
      return defaultPrefix + '_' + Date.now();
    }
    // Remove characters invalid in file names and slashes/dots
    return raw.replace(/[\\/:*?"<>|]+/g, '_').replace(/\.+$/, '');
  }

  btnDownloadCsv.addEventListener('click', function () {
    if (results.length === 0) { showToast('No measurements to export', 'error'); return; }

    var lines = buildResultRows().map(function (row) { return row.join(','); });
    var blob = new Blob(['\uFEFF' + lines.join('\n')], { type: 'text/csv;charset=utf-8;' });
    var url = URL.createObjectURL(blob);
    var a = document.createElement('a');
    a.href = url;
    a.download = resolveFilename('smarttrioptics_measurements') + '.csv';
    document.body.appendChild(a);
    a.click();
    a.remove();
    URL.revokeObjectURL(url);
    showToast('CSV downloaded!', 'success');
  });

  btnDownloadXlsx.addEventListener('click', function () {
    if (results.length === 0) { showToast('No measurements to export', 'error'); return; }
    if (typeof XLSX === 'undefined') { showToast('Excel library failed to load', 'error'); return; }

    var worksheet = XLSX.utils.aoa_to_sheet(buildResultRows());
    var workbook  = XLSX.utils.book_new();
    XLSX.utils.book_append_sheet(workbook, worksheet, 'Measurements');
    XLSX.writeFile(workbook, resolveFilename('smarttrioptics_measurements') + '.xlsx');
    showToast('Excel downloaded!', 'success');
  });

  // =============================================================================
  // CALIBRATION CURVE (known concentration x measured value, per channel)
  // =============================================================================

  // Stores the mode/channel of the last loaded curve (to know which
  // [mode, channel] pair to run point removal/refresh against)
  let lastLoadedMode    = null;
  let lastLoadedChannel = null;
  let lastLoadedPoints  = [];   // points of the last loaded curve (used by "Clear")
  let suppressUnitSave  = false; // avoids re-saving the unit when it's only being displayed (not typed)

  /** Simple helper for JSON requests (GET/POST) with error handling */
  async function calibFetchJSON(url, options) {
    var resp = await fetch(url, options);
    var data = await resp.json();
    if (!resp.ok) {
      throw new Error(data.error || 'Request error');
    }
    return data;
  }

  /** Updates the mode label (Y axis) shown in the calibration section and reloads the curve */
  function syncCalibrationMode() {
    calibModeLabel.textContent = (currentMode === 'ABS') ? 'ABS/TURB' : 'FLU';
    loadCalibrationCurve();
  }

  // ═══ Channel Selection ═══
  calibChannelSelect.addEventListener('change', function () {
    loadCalibrationCurve();
  });

  // ═══ Measured Value Fields (replicates) — add more fields dynamically ═══
  btnAddCalibValue.addEventListener('click', function () {
    var count = calibValueInputsWrap.querySelectorAll('.calib-value-input').length;
    var input = document.createElement('input');
    input.type = 'number';
    input.step = 'any';
    input.className = 'calib-value-input';
    input.placeholder = 'Value ' + (count + 1);
    calibValueInputsWrap.appendChild(input);
  });

  // ═══ Concentration Unit (editable, persisted on the device) ═══
  calibUnitInput.addEventListener('change', async function () {
    if (suppressUnitSave) return;
    var channel = parseInt(calibChannelSelect.value, 10);
    try {
      await calibFetchJSON('/calibration/set_unit', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ mode: currentMode, channel: channel, unit: calibUnitInput.value })
      });
      updateAxisNote();
      showToast('Unit saved', 'success');
    } catch (err) {
      showToast(err.message, 'error');
    }
  });

  /** Updates the text below the chart with the current unit and Y-axis label */
  function updateAxisNote() {
    var unit = (calibUnitInput.value || '').trim();
    var xLabel = unit ? ('Concentration (' + unit + ')') : 'Concentration';
    var yLabel = (currentMode === 'ABS') ? 'ABS/TURB' : 'FLU';
    calibAxisNote.textContent = 'X axis: ' + xLabel + ' | Y axis: ' + yLabel + ', mean ± SD';
  }

  // ═══ Save Calibration Point (manual entry) ═══
  btnSaveCalibrationPoint.addEventListener('click', async function () {
    var channel = parseInt(calibChannelSelect.value, 10);
    var concentration = parseFloat(calibConcentrationInput.value);

    if (isNaN(concentration) || concentration < 0) {
      showToast('Enter a valid concentration (>= 0)', 'error');
      return;
    }

    var values = [];
    calibValueInputsWrap.querySelectorAll('.calib-value-input').forEach(function (input) {
      var v = parseFloat(input.value);
      if (!isNaN(v)) values.push(v);
    });

    if (values.length === 0) {
      showToast('Enter at least one measured value', 'error');
      return;
    }

    try {
      var data = await calibFetchJSON('/calibration/add_point', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          mode: currentMode,
          channel: channel,
          concentration: concentration,
          values: values
        })
      });

      var msg = 'Point saved: mean ' + data.mean.toFixed(4) +
        (data.n > 1 ? ' ± ' + data.stdev.toFixed(4) : '') + ' (n=' + data.n + ')';
      showToast(msg, 'success');

      // Clear fields for the next point
      calibConcentrationInput.value = '';
      calibValueInputsWrap.querySelectorAll('.calib-value-input').forEach(function (input) {
        input.value = '';
      });

      // Ensure the selected channel matches the point that was just saved
      calibChannelSelect.value = String(channel);
      loadCalibrationCurve();
    } catch (err) {
      showToast(err.message, 'error');
    }
  });

  // ═══ Load and Draw the Calibration Curve ═══
  async function loadCalibrationCurve() {
    var channel = parseInt(calibChannelSelect.value, 10);
    var mode = currentMode;
    lastLoadedMode = mode;
    lastLoadedChannel = channel;

    try {
      var data = await calibFetchJSON('/calibration/data?channel=' + channel + '&mode=' + mode);
      lastLoadedPoints = data.points || [];
      if (data.truncated) {
        showToast('Only the first 40 concentrations are used for this curve.', 'warning', 5000);
      }

      // Fill the unit field with the value saved on the device (without triggering a new save)
      suppressUnitSave = true;
      calibUnitInput.value = data.unit || '';
      suppressUnitSave = false;

      updateAxisNote();
      drawCalibrationChart(data, channel);
      renderCalibrationPointsList(data, mode, channel);
    } catch (err) {
      showToast(err.message, 'error');
    }
  }

  function drawCalibrationChart(data, channel) {
    var ctx = calibrationChartCanvas.getContext('2d');
    var W = calibrationChartCanvas.width;
    var H = calibrationChartCanvas.height;
    ctx.clearRect(0, 0, W, H);

    var points = data.points || [];
    if (points.length === 0) {
      calibrationChartEmpty.classList.remove('hidden');
      calibrationEquation.textContent = '';
      return;
    }
    calibrationChartEmpty.classList.add('hidden');

    var pad = { left: 50, right: 16, top: 16, bottom: 30 };
    var plotW = W - pad.left - pad.right;
    var plotH = H - pad.top - pad.bottom;

    var minX = 0, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
    points.forEach(function (p) {
      if (p.concentration > maxX) maxX = p.concentration;
      var lo = p.meanValue - p.stdev, hi = p.meanValue + p.stdev;
      if (lo < minY) minY = lo;
      if (hi > maxY) maxY = hi;
    });
    if (maxX <= 0) maxX = 1;
    if (minY === maxY) { minY -= 1; maxY += 1; }
    var yMargin = (maxY - minY) * 0.12;
    minY -= yMargin; maxY += yMargin;
    maxX *= 1.1;

    function xPix(x) { return pad.left + (x / maxX) * plotW; }
    function yPix(y) { return pad.top + plotH - ((y - minY) / (maxY - minY)) * plotH; }

    ctx.strokeStyle = '#E3E8F0';
    ctx.fillStyle = '#8A93A3';
    ctx.font = '10px system-ui, sans-serif';
    ctx.lineWidth = 1;

    for (var i = 0; i <= 4; i++) {
      var y = pad.top + (plotH / 4) * i;
      ctx.beginPath();
      ctx.moveTo(pad.left, y);
      ctx.lineTo(W - pad.right, y);
      ctx.stroke();
      var val = maxY - ((maxY - minY) / 4) * i;
      ctx.fillText(val.toFixed(3), 4, y + 3);
    }
    for (var j = 0; j <= 4; j++) {
      var x = (maxX / 4) * j;
      ctx.fillText(x.toFixed(1), xPix(x) - 10, H - 8);
    }

    // Fitted line (if there are at least 2 distinct concentrations)
    if (typeof data.slope === 'number' && typeof data.intercept === 'number') {
      ctx.strokeStyle = CHANNEL_COLORS[channel] || '#1D68DE';
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(xPix(0), yPix(data.intercept));
      ctx.lineTo(xPix(maxX), yPix(data.slope * maxX + data.intercept));
      ctx.stroke();
    }

    // Points with error bars (mean ± standard deviation)
    points.forEach(function (p) {
      var x = xPix(p.concentration);
      var yMean = yPix(p.meanValue);
      var yLo = yPix(p.meanValue - p.stdev);
      var yHi = yPix(p.meanValue + p.stdev);

      ctx.strokeStyle = '#1A1D29';
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.moveTo(x, yLo);
      ctx.lineTo(x, yHi);
      ctx.moveTo(x - 4, yLo);
      ctx.lineTo(x + 4, yLo);
      ctx.moveTo(x - 4, yHi);
      ctx.lineTo(x + 4, yHi);
      ctx.stroke();

      ctx.fillStyle = CHANNEL_COLORS[channel] || '#1D68DE';
      ctx.beginPath();
      ctx.arc(x, yMean, 4, 0, Math.PI * 2);
      ctx.fill();
    });

    var unit = (data.unit || '').trim();
    var xUnitSuffix = unit ? (' ' + unit) : '';
    var yLbl = data.yLabel || (currentMode === 'ABS' ? 'ABS/TURB' : 'FLU');

    if (typeof data.slope === 'number') {
      calibrationEquation.textContent =
        yLbl + ' = ' + data.slope.toFixed(5) + ' × [Concentration' + xUnitSuffix + '] + (' +
        data.intercept.toFixed(4) + ')  |  R² = ' + data.rsq.toFixed(4) + '  |  n = ' + data.n;
    } else {
      calibrationEquation.textContent =
        'At least 2 different concentrations are needed to fit the line (n = ' + data.n + ')';
    }
  }

  // Renders the list of saved points (one per concentration/group), each
  // with a "×" button to remove only that point via /calibration/remove_point
  function renderCalibrationPointsList(data, mode, channel) {
    calibrationPointsList.innerHTML = '';

    var points = data.points || [];
    var unit = (data.unit || '').trim();

    if (points.length === 0) {
      var empty = document.createElement('p');
      empty.className = 'calibration-points-empty';
      empty.textContent = 'No points saved for this channel/mode yet.';
      calibrationPointsList.appendChild(empty);
      return;
    }

    var sortedPoints = points.slice().sort(function (a, b) {
      return a.concentration - b.concentration;
    });

    sortedPoints.forEach(function (p) {
      var row = document.createElement('div');
      row.className = 'calibration-point-row';

      var info = document.createElement('div');
      info.className = 'calibration-point-info';

      var concEl = document.createElement('span');
      concEl.className = 'calibration-point-conc';
      concEl.textContent = p.concentration + (unit ? (' ' + unit) : '');

      var metaEl = document.createElement('span');
      metaEl.className = 'calibration-point-meta';
      metaEl.textContent = 'value ' + p.meanValue.toFixed(4) +
        (p.n > 1 ? ' ± ' + p.stdev.toFixed(4) : '') +
        '  (n=' + p.n + ')';

      info.appendChild(concEl);
      info.appendChild(metaEl);

      var btnRemove = document.createElement('button');
      btnRemove.type = 'button';
      btnRemove.className = 'btn-remove-point';
      btnRemove.setAttribute('aria-label', 'Remove this calibration point');
      btnRemove.textContent = '\u00D7';
      btnRemove.addEventListener('click', function () {
        removeCalibrationPoint(mode, channel, p.concentration);
      });

      row.appendChild(info);
      row.appendChild(btnRemove);
      calibrationPointsList.appendChild(row);
    });
  }

  async function removeCalibrationPoint(mode, channel, concentration) {
    if (!window.confirm('Remove the calibration point at ' + concentration + '?')) return;

    try {
      await calibFetchJSON('/calibration/remove_point', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ mode: mode, channel: channel, concentration: concentration })
      });
      showToast('Point removed', 'success');
      if (lastLoadedMode === mode && lastLoadedChannel === channel) {
        loadCalibrationCurve();
      }
    } catch (err) {
      showToast(err.message, 'error');
    }
  }

  // ═══ Clear all points for the currently displayed channel/mode ═══
  btnClearCalibration.addEventListener('click', async function () {
    if (lastLoadedPoints.length === 0) {
      showToast('There are no points to clear for this channel/mode', 'error');
      return;
    }
    if (!window.confirm('This will permanently delete all calibration points for this channel/mode. Continue?')) return;

    try {
      // Remove point by point, preserving the calibration of other channels/modes
      for (var i = 0; i < lastLoadedPoints.length; i++) {
        await calibFetchJSON('/calibration/remove_point', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({
            mode: lastLoadedMode,
            channel: lastLoadedChannel,
            concentration: lastLoadedPoints[i].concentration
          })
        });
      }
      showToast('Calibration points removed', 'success');
      loadCalibrationCurve();
    } catch (err) {
      showToast(err.message, 'error');
    }
  });

  // ═══ Initialization ═══
  updateRefButtonVisibility();
  updateMeasureButtons();
  // =============================================================================
  // CALIBRATION BACKUP (the calibration lives in the same flash partition as the
  // web interface, so re-uploading the interface erases it)
  // =============================================================================

  // <backup-helpers>
  var BACKUP_FORMAT = 'smarttrioptics-calibration';

  /** Non-empty, trimmed lines of a CSV text */
  function csvLines(text) {
    return String(text || '').split('\n').map(function (l) { return l.trim(); })
      .filter(function (l) { return l.length > 0; });
  }

  /** Builds the backup object from the device's two calibration files */
  function buildCalibrationBackup(pointsText, unitsText) {
    return {
      format: BACKUP_FORMAT,
      version: 1,
      created: new Date().toISOString(),
      points: csvLines(pointsText),
      units: csvLines(unitsText)
    };
  }

  /** Validates a backup object and converts its lines to API payloads */
  function readCalibrationBackup(obj) {
    if (!obj || obj.format !== BACKUP_FORMAT || !Array.isArray(obj.points) || !Array.isArray(obj.units)) {
      throw new Error('Not a SmartTriOptics calibration backup');
    }
    var points = [], units = [], skipped = 0;

    obj.points.forEach(function (line) {
      var f = String(line).split(',');   // mode,channel,concentration,mean,stdev,n,uptime
      var p = {
        mode: f[0],
        channel: parseInt(f[1], 10),
        concentration: parseFloat(f[2]),
        mean: parseFloat(f[3]),
        stdev: parseFloat(f[4]),
        n: parseInt(f[5], 10)
      };
      var ok = (p.mode === 'ABS' || p.mode === 'FLU') &&
        p.channel >= 0 && p.channel < 8 &&
        isFinite(p.concentration) && p.concentration >= 0 &&
        isFinite(p.mean) && isFinite(p.stdev) && p.stdev >= 0 && p.n >= 1;
      if (ok) { points.push(p); } else { skipped++; }
    });

    obj.units.forEach(function (line) {
      var f = String(line).split(',');   // mode,channel,unit
      var u = { mode: f[0], channel: parseInt(f[1], 10), unit: f.slice(2).join(',') };
      var ok = (u.mode === 'ABS' || u.mode === 'FLU') && u.channel >= 0 && u.channel < 8;
      if (ok) { units.push(u); } else { skipped++; }
    });

    return { points: points, units: units, skipped: skipped };
  }
  // </backup-helpers>

  async function fetchText(url) {
    var resp = await fetch(url);
    if (!resp.ok) throw new Error('Request failed: ' + url);
    return resp.text();
  }

  async function postJson(url, payload) {
    var resp = await fetch(url, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload)
    });
    if (!resp.ok) {
      var msg = 'Request failed';
      try { msg = (await resp.json()).error || msg; } catch (err) { /* keep default */ }
      throw new Error(msg);
    }
  }

  btnExportCalibration.addEventListener('click', async function () {
    try {
      var pointsText = await fetchText('/calibration/export_points');
      var unitsText  = await fetchText('/calibration/export_units');
      var backup = buildCalibrationBackup(pointsText, unitsText);
      if (backup.points.length === 0 && backup.units.length === 0) {
        showToast('No calibration data to export', 'error');
        return;
      }

      var blob = new Blob([JSON.stringify(backup, null, 2)], { type: 'application/json' });
      var url = URL.createObjectURL(blob);
      var a = document.createElement('a');
      a.href = url;
      a.download = 'smarttrioptics_calibration_' + new Date().toISOString().slice(0, 10) + '.json';
      document.body.appendChild(a);
      a.click();
      a.remove();
      URL.revokeObjectURL(url);
      showToast('Calibration backup downloaded (' + backup.points.length + ' points)', 'success');
    } catch (err) {
      showToast('Could not read the calibration from the device', 'error');
    }
  });

  btnImportCalibration.addEventListener('click', function () {
    inputImportCalibration.click();
  });

  inputImportCalibration.addEventListener('change', async function () {
    var file = inputImportCalibration.files[0];
    inputImportCalibration.value = '';
    if (!file) return;

    var backup;
    try {
      backup = readCalibrationBackup(JSON.parse(await file.text()));
    } catch (err) {
      showToast('This file is not a valid calibration backup', 'error');
      return;
    }

    if (!window.confirm('Import ' + backup.points.length + ' points and ' + backup.units.length +
        ' unit labels? They are added to the calibration already stored on the device.')) {
      return;
    }

    btnImportCalibration.disabled = true;
    btnExportCalibration.disabled = true;
    var okPoints = 0, failed = 0, lastError = '';
    for (var i = 0; i < backup.points.length; i++) {
      try { await postJson('/calibration/import_point', backup.points[i]); okPoints++; }
      catch (err) { failed++; lastError = err.message; }
    }
    for (var j = 0; j < backup.units.length; j++) {
      try { await postJson('/calibration/set_unit', backup.units[j]); }
      catch (err) { failed++; lastError = err.message; }
    }
    btnImportCalibration.disabled = false;
    btnExportCalibration.disabled = false;

    if (failed > 0) {
      showToast('Imported ' + okPoints + ' points; ' + failed + ' failed (' + lastError + ')', 'error', 6000);
    } else {
      showToast('Imported ' + okPoints + ' calibration points', 'success');
    }
    loadCalibrationCurve();
  });

  // =============================================================================
  // INITIAL STATE / RE-SYNC WITH THE DEVICE
  // =============================================================================

  /**
   * Reads /status and brings the page in line with the device. Runs when the page
   * loads, whenever the event stream (re)connects and when the tab becomes visible
   * again: events sent while the connection was down (a phone screen turning off,
   * a Wi-Fi drop) are not delivered later.
   */
  function syncFromStatus() {
    return fetch('/status')
      .then(function (r) { return r.json(); })
      .then(function (data) {
        sensorFault = !!data.sensorError;

        // Configuration
        if (data.configured) {
          isConfigured = true;
          if (data.config) {
            if (data.config.mode) currentMode = data.config.mode;
            isAllChannels = !!data.config.allChannels;
            updateRefButtonVisibility();
          }
        }

        // Reference
        if (data.refValid || data.refArrValid) {
          refStatus.classList.remove('hidden');
          refStatus.classList.add('saved');
          refStatus.textContent = data.refArrValid
            ? '✓ Reference saved (8 channels)'
            : '✓ Reference saved: ' + fmtNum(data.refValue, 4);
        } else {
          refStatus.classList.add('hidden');
          refStatus.classList.remove('saved');
        }

        // Last result. A higher sequence number than the last one this page received
        // means a result event was missed: show it and add it to the history.
        if (data.lastResult) {
          var lr = data.lastResult;
          var hasSeq = (typeof lr.seq === 'number');
          var missed = hasSeq && lastSeenSeq !== null && lr.seq > lastSeenSeq;
          var shown;

          if (lr.allChannels) {
            shown = { values: lr.values, count: lr.count, gain: lr.gain, time: lr.time,
                      mode: lr.mode, satMask: lr.satMask };
            displayResultAll(shown);
          } else {
            shown = { value: lr.value, count: lr.count, gain: lr.gain, time: lr.time,
                      channel: lr.channel, mode: lr.mode, satMask: lr.satMask };
            displayResult(shown);
          }
          if (missed) addResultToHistory(shown, !!lr.allChannels);
          if (hasSeq) lastSeenSeq = lr.seq;   // a board restart makes it start over
        }

        // Measurement state
        if (data.state === 'measuring_ref') {
          if (!isMeasuring) setMeasuringState(true, 'ref');
        } else if (data.state === 'measuring') {
          if (!isMeasuring) setMeasuringState(true, 'sample');
        } else if (isMeasuring && !data.startPending) {
          setMeasuringState(false, null);   // finished while this page was disconnected
        }

        if (sensorFault) {
          setStatusBadge('error', 'Sensor Error');
        } else if (!isMeasuring) {
          setStatusBadge(isConfigured ? 'configured' : 'connected', isConfigured ? 'Ready' : 'Connected');
        }
        updateMeasureButtons();
      })
      .catch(function () {
        /* Device not reachable yet — the event stream retries on its own */
      });
  }

  document.addEventListener('visibilitychange', function () {
    if (!document.hidden) syncFromStatus();
  });

  renderResultsTable();
  connectSSE();
  syncFromStatus();

})();
