# Changelog

All notable changes to SmartTriOptics. Newest first.

## v6.6

- Source code organised into modules: `core/` (configuration, types, tables,
  shared state), `tasks/` (display, sensor, state machine) and `server/` (web
  server, measurement routes, calibration routes). `main.cpp` only initialises
  the hardware and creates the tasks.
- Libraries are fetched by PlatformIO through version-pinned `lib_deps`
  instead of being bundled in the repository; `install_libraries.sh` /
  `install_libraries.bat` download everything in advance.
- Saturation warning: readings at the sensor's 16-bit limit are flagged on the
  web page, on the TFT and in the CSV / Excel export (new *Saturated* column).
- Measurements the sensor cannot complete are aborted with a message
  (`measurement_error` event); the next measurement re-initialises the sensor.
- Calibration backup and restore (**Export Backup** / **Import Backup**).
- The web page re-synchronises with the device when the connection comes back,
  and a result carries a sequence number.
- `/status` reports `sensorError` and `startPending`.
- Added `README.md`, MIT `LICENSE`, `.gitignore`, `.gitattributes` and the
  install scripts.

## v6.5

- Real wavelength colour swatches replace the emoji dots in both channel
  selectors (`enhanceColorSelect()` in `script.js`; the native `<select>` stays
  in the DOM so `.value`, `.disabled` and `change` keep working). Channel
  colours: 415 `#7F00FF`, 445 `#0000FF`, 480 `#00BFFF`, 515 `#00C000`,
  555 `#ADFF2F`, 590 `#FFA500`, 630 `#FF0000`, 680 `#8B0000`.

## Before v6.5

Earlier work, newest first.

### English interface and compact layout

- Whole interface translated to English (web page, JSON errors, TFT text).
- Page-wide font reduction and tighter spacing; smaller result number and
  calibration canvas, so the full device fits in a single phone screenshot.
  Pinch-zoom is allowed again.
- Channel names are shown with a colour dot (`channelDotHTML()`) in the result
  tag, the spectrum grid and the history table.

### Mobile header fix

- The SmartLab logo overlapped the title on 375–430 px wide screens. Logo
  (34 px) and title (1.32 rem) sizes are now the mobile-first default, with
  breakpoints at ≤360 px and ≥520 px, plus `max-width` / ellipsis protection.

### Calibration curve

Manual workflow: the user types a known concentration and the measured
value(s).

- Channel selector (the curve is specific to a wavelength); the Y axis is
  taken automatically from the configured mode (ABS/TURB or FLU).
- Editable concentration unit, stored per channel + mode.
- Replicates: several values per concentration; sample standard deviation
  (n−1) is computed on the device and shown as error bars and "mean ± SD".
- Linear regression (slope, intercept, R²) fitted on the **mean of each
  concentration**; needs at least 2 distinct concentrations.
- `<canvas>` chart without external dependencies.
- New routes: `POST /calibration/add_point`, `GET /calibration/data`,
  `POST /calibration/set_unit`, `POST /calibration/remove_point`,
  `POST /calibration/clear`. New LittleFS files: `/calibration.csv`
  (`mode,channel,concentration,mean,stdev,n,timestamp`) and
  `/calib_units.csv` (`mode,channel,unit`).

### Visual identity

- Light theme in black / blue / white (`--blue: #1D68DE`) replaces the dark
  orange theme; UFU logo on the left, SmartLab logo on the right, new footer.

### Export, 8-channel scan and Quinine preset

- **History & Export:** each finished measurement is added to a table in the
  browser; download as CSV or Excel (SheetJS bundled locally, works offline),
  with a custom, sanitised file name.
- **8-channel simultaneous scan** (checkbox in the manual panel): the sensor
  task now extracts all 8 channels on every read, with per-channel averages
  and per-channel references. Single-channel mode and the presets are
  unchanged.
- **Quinine preset** updated to 1.5 s / 480 nm / 512X.
