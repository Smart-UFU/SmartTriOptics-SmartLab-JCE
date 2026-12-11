# SmartTriOptics

A portable, low-cost **photometer and fluorimeter** built on an
**ESP32-S3 Reverse TFT Feather** and an **AS7341** 8-channel spectral sensor.
The board creates its own Wi-Fi access point and serves a web interface from
its flash memory, so any phone or laptop can configure the sensor, run
measurements, build calibration curves and export the results — with no
internet connection and no app to install.

## Features

- **Absorbance / turbidity (ABS/TURB)** — `-log10(I / I0)` against a blank
  reference measured first.
- **Fluorescence (FLU)** — raw sensor counts.
- **Single channel or full spectral scan** — one of the 8 AS7341 channels
  (415–680 nm), or all 8 simultaneously.
- **Analyte presets** — Nitrite, Sulfate and Quinine with calibrated
  gain / integration time / wavelength (see table below), or fully manual
  configuration.
- **Averaged measurements** — readings are collected for about 10 seconds and
  averaged (see *How a measurement is timed*), with live progress shown in the
  browser and on the board's TFT screen.
- **Warnings that protect the result** — a reading at the sensor's 16-bit limit
  is flagged as *saturated* (browser, TFT and exported files); a measurement
  the sensor cannot complete is aborted with a clear message instead of
  producing a number.
- **Calibration curve** — manual entry of known concentration + measured
  replicates, mean ± SD error bars, linear regression (slope, intercept, R²),
  editable concentration unit. Stored on the device (LittleFS), with **backup
  and restore** from the browser.
- **History and export** — every measurement is added to a table in the
  browser; download as **CSV** or **Excel (.xlsx)** with a custom file name
  (the last column lists any saturated channel).
  The Excel writer ([SheetJS](https://sheetjs.com/)) is bundled, so it works
  fully offline.

## Hardware

| Part | Notes |
|---|---|
| Adafruit ESP32-S3 Reverse TFT Feather | PlatformIO board `adafruit_feather_esp32s3_reversetft`; built-in 240×135 ST7789 display |
| Adafruit AS7341 11-channel spectral sensor breakout | Connected over I2C (STEMMA QT / Qwiic or SDA/SCL) |

The TFT and the I2C connector are powered through pin 13, which the firmware
switches on at start-up. The display pins (CS 42, RST 41, DC 40, backlight 45)
are the board's own and need no wiring. The AS7341's onboard LED is **switched
off** during measurements; light sources are external to this firmware.

## How to run it

1. **First time only — download the toolchain and all libraries:**
   ```bash
   ./install_libraries.sh        # macOS / Linux
   install_libraries.bat         # Windows
   ```
   Requires PlatformIO Core (`pip install -U platformio`) on your PATH, or the
   "PlatformIO IDE" extension in VS Code (run the script from its terminal).
   The script reads the `[env:...]` sections of `platformio.ini` and runs
   `pio pkg install`; it is safe to re-run.
2. **Upload the firmware**, then **the web interface** (two separate steps —
   the web files live in `data/` and go to the LittleFS partition):
   ```bash
   pio run -t upload
   pio run -t uploadfs
   ```
   Check the `uploadfs` log: `data/` is ~680 KB and the default partition
   table leaves roughly 1.4 MB for LittleFS.

   > **`uploadfs` erases the saved calibration** (it lives in the same
   > partition). Use **Export Backup** in the calibration section before
   > updating the web interface and **Import Backup** afterwards. The firmware
   > never formats the partition on its own.
3. **Connect.** The board's screen shows the access point details:

   | | |
   |---|---|
   | Wi-Fi SSID | `SmartTriOptics_Config` |
   | Password | `12345678` |
   | Address | shown on the TFT (ESP32 default: `192.168.4.1`) |

4. Open the address in a browser, choose an analyte (or *Custom*), press
   **Apply Configuration**, then:
   - in **ABS/TURB** mode: **Measure Reference (Blank)** first, then
     **Start Measurement**;
   - in **FLU** mode: **Start Measurement** directly.

   > **The reference is tied to the configuration.** Applying a new
   > configuration (gain, time, channel, mode, analyte) discards the stored
   > reference — measure the blank again after every change.

Serial monitor: `pio device monitor` (115200 baud).

## How a measurement is timed

A measurement keeps reading the sensor until 10 seconds have elapsed and then
averages all the readings. Each reading reads the 8 spectral channels, which the
AS7341 does in two integration cycles, so **one reading takes about twice the
integration time**, followed by a 100 ms pause. The integration time therefore
sets how many readings (N) are averaged and how long the measurement really
lasts:

| Integration time | Readings (N), approx. | Duration, approx. |
|---|---|---|
| 0.281 s | 16 | 10 s |
| 0.5 s | 10 | 11 s |
| 1.0 s | 5 | 10 s |
| 1.5 s | 4 | 12 s |
| 2.0 s | 3 | 12 s |
| 3.0 s | 2 | 12 s |
| 4.0 s | 2 | 16 s |
| 5.0 s | 1 | 10 s |

The last reading is never cut short, so with long integration times a
measurement can last noticeably more than 10 s, and with 5 s it is a single
reading. The values are estimates from this timing rule; the *N* shown with
every result is the real number of readings. The progress bar in the web page
assumes 10 s and stays full while the last reading finishes.

## Analyte presets

| Preset | Mode | Wavelength | Gain | Integration time |
|---|---|---|---|---|
| Nitrite | ABS/TURB | 555 nm | 16X | 0.281 s |
| Sulfate | ABS/TURB | 415 nm | 4X | 0.281 s |
| Quinine | FLU | 480 nm | 512X | 1.5 s |

Presets live in `analytePresets[]` in `src/core/Tables.cpp` (the analyte list
in the web page, `data/index.html`, must match). Manual mode
offers gains 1X–512X, integration times 0.281–5.0 s and the 8 channels
(415, 445, 480, 515, 555, 590, 630, 680 nm).

## Architecture

```
src/
├── main.cpp                 setup() / loop(): hardware init, queues, task creation
├── core/
│   ├── Config.h             pins, colours, Wi-Fi access point SSID / password
│   ├── JsonFormat.h         number → JSON text (NaN / infinity become null)
│   ├── Types.h              FSM states, events, queue commands, config / result structs
│   ├── Tables.h / .cpp      gains, integration times, channels, analyte presets
│   └── SharedState.h / .cpp shared variables + spinlocks + FreeRTOS queue handles
├── tasks/
│   ├── DisplayTask.*        owns the TFT (ST7789)
│   ├── SensorTask.*         owns the AS7341
│   └── FsmTask.*            global state machine
└── server/
    ├── WebServer.*          server, SSE channel, static files, sendSSE()
    ├── HttpUtil.h           POST helpers: body reassembly, empty-body answer
    ├── MeasurementRoutes.*  /configure, /start_measure, /status
    └── CalibrationRoutes.*  /calibration/*
data/                        web interface, copied to LittleFS with `pio run -t uploadfs`
├── index.html / style.css / script.js
├── xlsx.core.min.js + xlsx.LICENSE.txt   vendored SheetJS (offline .xlsx export)
└── ufu_logo.png, smart_logo.png
platformio.ini               one environment; all libraries come from lib_deps
```

Each task owns its hardware exclusively (`tft` lives only in `DisplayTask.cpp`,
`as7341` only in `SensorTask.cpp`); everything else talks through the shared
state and the queues declared in `core/SharedState.h`.

Firmware design (FreeRTOS, all tasks pinned to core 1):

| Task | Role |
|---|---|
| `FSMTask` | Global state machine: `idle → measuring_ref / measuring → idle`. Receives web commands and sensor results through a queue. |
| `SensorTask` | Owns the AS7341. Reads repeatedly for about 10 s and averages (see *How a measurement is timed*). |
| `DisplayTask` | Owns the TFT. Draws only what changes, to avoid flicker. |

Shared state is protected with spinlocks (`portMUX_TYPE`); tasks talk through
FreeRTOS queues. The browser gets live updates over **Server-Sent Events**.

## HTTP / SSE API

| Route | Purpose |
|---|---|
| `POST /configure` | `{"analyte":"none\|nitrite\|sulfate\|quinine","gain":0-9,"time":0-10,"channel":0-7,"mode":"ABS\|FLU","allChannels":bool}` (indices into the tables above; manual fields only used with `"none"`). Discards the stored reference. Answers `409` while a measurement is running or about to start. |
| `POST /start_measure` | `{"phase":"ref"\|"sample"}`. `400` unknown phase or missing reference (ABS), `409` busy, `503` AS7341 not found at boot |
| `GET /status` | State, `startPending`, `sensorError`, configuration, reference flags, last result (with `seq` and `satMask`) |
| `GET /events` | SSE stream: `status`, `progress`, `progress_all`, `result`, `result_all`, `ref_saved`, `ref_saved_all`, `configured`, `measurement_error`, `sensor_error` |
| `POST /calibration/add_point` | `{mode, channel, concentration, values:[...]}` — 1 to 20 numbers; mean and sample SD (n−1) computed on the device |
| `GET /calibration/data?channel=&mode=` | Points grouped by concentration + regression + unit (`truncated` is true if there are more than 40 concentrations) |
| `POST /calibration/set_unit` | `{mode, channel, unit}` |
| `POST /calibration/remove_point` | `{mode, channel, concentration}` |
| `POST /calibration/clear` | Deletes `/calibration.csv` (all channels and modes) |
| `GET /calibration/export_points`, `GET /calibration/export_units` | Raw contents of the two calibration files (used by **Export Backup**) |
| `POST /calibration/import_point` | `{mode, channel, concentration, mean, stdev, n}` — one backed-up row (used by **Import Backup**) |

Result events carry `satMask` (bit *i* set = channel *i* reached the sensor's
16-bit limit) and, for final results, a sequence number `seq` that lets the page
notice a result it missed while the connection was down. Values that cannot be
computed are sent as `null`.

Calibration data is stored as `/calibration.csv` and `/calib_units.csv` on
LittleFS. The regression is fitted on the **mean of each concentration**, not
on individual replicates.

## Usage notes

- **No authentication.** The access point password is set in
  `src/core/Config.h` (`AP_PASS`) and is also shown on the TFT and in the
  serial log. Anyone connected to the access point can use the whole API,
  including deleting calibration data, so change the password before using the
  device in a shared environment.
- **The reference is tied to the configuration.** In ABS mode, applying any new
  configuration discards the stored blank; and the configuration cannot be
  changed while a measurement is running.
- **Saturation.** A reading at 65535 counts means the sensor is saturated: the
  result is flagged ⚠. Lower the gain or the integration time and measure the
  reference again.
- **Channels without light in the blank.** In the 8-channel scan, a channel
  whose reference is zero (for example 415 nm under a red LED) has no
  absorbance and is shown as “—” (empty cell in the exports).
- **Aborted measurements.** If the AS7341 stops answering mid-measurement, or
  the reference reads zero, the measurement is aborted with a message and the
  device returns to idle; no number is stored. The next measurement
  re-initialises the sensor, so it works again as soon as the sensor is back.
- **Measurement history lives only in the browser** and is lost when the page
  is reloaded — export it (CSV / Excel) before closing the tab. If the
  connection drops during a measurement (for example the phone screen turns
  off), the page recovers the last result from the device when it reconnects.
- **Calibration lives in the same flash partition as the web interface.**
  Re-uploading the interface (`pio run -t uploadfs`) erases it; use **Export
  Backup / Import Backup** around the update. Importing *adds* the backup's
  points to what is already stored.
- **Calibration points do not store the gain / integration time** they were
  measured with; keep one configuration per curve.
- Calibration limits: up to 40 distinct concentrations per channel/mode (the
  page warns if there are more) and 20 replicates per saved point.
- If the AS7341 is not detected at start-up, the board shows an error and
  measurements are refused; fix the wiring and restart it.

## Third-party components and licenses

This project is released under the [MIT License](LICENSE). It downloads or
bundles:

| Component | License |
|---|---|
| Adafruit AS7341, Adafruit GFX Library | BSD |
| Adafruit BusIO, Adafruit ST7735 and ST7789 Library, ArduinoJson | MIT |
| AsyncTCP, ESPAsyncWebServer | LGPL-3.0 (linked as unmodified libraries) |
| SheetJS (`data/xlsx.core.min.js`) | Apache-2.0 — see `data/xlsx.LICENSE.txt` |

The UFU and SmartLab logos in `data/` are institutional marks and are **not**
covered by the MIT license.

## Related project

The colour/photodiode sensor tutorial series (same measurement concepts over
USB / Web Serial for 11 sensors) lives in its own repository.

See [CHANGELOG.md](CHANGELOG.md) for the version history.

## About

SmartTriOptics was developed for an article published in the *Journal of
Chemical Education* by the Smart group at the Federal University of Uberlândia
(UFU).
