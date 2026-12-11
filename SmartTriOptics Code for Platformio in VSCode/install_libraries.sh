#!/usr/bin/env bash
# =============================================================================
# install_libraries.sh — macOS / Linux
# -----------------------------------------------------------------------------
# Downloads the ESP32-S3 toolchain and every library listed in lib_deps of
# platformio.ini, so that the first "pio run" works offline afterwards.
# It reads every "[env:...]" section from platformio.ini, so nothing here is
# hardcoded to a specific environment name.
#
# Requirements: PlatformIO Core ("pio") on your PATH.
#   pip install -U platformio
# (With the "PlatformIO IDE" extension in VS Code, run this script from VS
# Code's integrated terminal so that "pio" is on the PATH.)
#
# Usage:
#   ./install_libraries.sh
# =============================================================================
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

if ! command -v pio >/dev/null 2>&1; then
  echo "ERROR: PlatformIO Core ('pio') was not found on your PATH." >&2
  echo "Install it first:  pip install -U platformio" >&2
  echo "(or install the 'PlatformIO IDE' extension in VS Code, then re-open a terminal)" >&2
  exit 1
fi

if [ ! -f platformio.ini ]; then
  echo "ERROR: platformio.ini not found in $(pwd) — run this script from the project root." >&2
  exit 1
fi

mapfile -t envs < <(grep -oE '^\[env:[A-Za-z0-9_]+\]' platformio.ini | sed -E 's/^\[env:(.+)\]$/\1/')

if [ "${#envs[@]}" -eq 0 ]; then
  echo "ERROR: no [env:...] sections found in platformio.ini — nothing to install." >&2
  exit 1
fi

echo "Found ${#envs[@]} environment(s) in platformio.ini:"
printf '  - %s\n' "${envs[@]}"
echo
echo "Installing platform toolchain + libraries (this can take a few minutes"
echo "the first time, especially the ESP32-S3 toolchain)..."
echo

env_args=()
for env in "${envs[@]}"; do
  env_args+=(-e "$env")
done

pio pkg install "${env_args[@]}"

echo
echo "Done. Libraries are cached under .pio/libdeps/ and the toolchain is"
echo "installed. Now build and upload:"
echo "   pio run -t upload      # firmware"
echo "   pio run -t uploadfs    # web interface (data/ -> LittleFS)"
