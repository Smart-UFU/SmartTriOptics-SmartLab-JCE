@echo off
REM =============================================================================
REM install_libraries.bat - Windows
REM -----------------------------------------------------------------------------
REM Downloads the ESP32-S3 toolchain and every library listed in lib_deps of
REM platformio.ini, so that the first "pio run" works offline afterwards.
REM It reads every "[env:...]" section from platformio.ini, so nothing here is
REM hardcoded to a specific environment name.
REM
REM Requirements: PlatformIO Core ("pio") on your PATH.
REM   pip install -U platformio
REM (With the "PlatformIO IDE" extension in VS Code, run this script from VS
REM Code's integrated terminal so that "pio" is on the PATH.)
REM
REM Usage:
REM   install_libraries.bat
REM =============================================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"

where pio >nul 2>nul
if errorlevel 1 (
  echo ERROR: PlatformIO Core "pio" was not found on your PATH.
  echo Install it first:  pip install -U platformio
  echo ^(or install the "PlatformIO IDE" extension in VS Code, then re-open a terminal^)
  exit /b 1
)

if not exist platformio.ini (
  echo ERROR: platformio.ini not found in %cd% - run this script from the project root.
  exit /b 1
)

set COUNT=0
set ENVLIST=
for /f "usebackq delims=" %%L in (`findstr /r "^\[env:" platformio.ini`) do (
  set "LINE=%%L"
  set "LINE=!LINE:[env:=!"
  set "LINE=!LINE:]=!"
  set /a COUNT+=1
  echo   - !LINE!
  set "ENVLIST=!ENVLIST! -e !LINE!"
)

if "!COUNT!"=="0" (
  echo ERROR: no [env:...] sections found in platformio.ini - nothing to install.
  exit /b 1
)

echo.
echo Found !COUNT! environment^(s^) in platformio.ini ^(listed above^).
echo Installing platform toolchain + libraries ^(this can take a few minutes
echo the first time, especially the ESP32-S3 toolchain^)...
echo.

pio pkg install !ENVLIST!
if errorlevel 1 exit /b 1

echo.
echo Done. Libraries are cached under .pio\libdeps\ and the toolchain is
echo installed. Now build and upload:
echo    pio run -t upload      ^(firmware^)
echo    pio run -t uploadfs    ^(web interface: data/ to LittleFS^)
