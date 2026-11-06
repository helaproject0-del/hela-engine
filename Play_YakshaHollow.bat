@echo off
cd /d "%~dp0"

REM =========================================================
REM   YAKSHA HOLLOW  -  a Lankan-mythology action game
REM   Kindle the sun. Cleanse the hollow. Escape the night.
REM
REM   HELA_QUALITY controls the graphics preset:
REM       low     = fastest (no SSAO/SSR/Bloom/MSAA)
REM       medium  = balanced (SSAO on, SSR off)
REM       high    = full engine quality (default)
REM =========================================================
set HELA_QUALITY=medium

set "EXE="
if exist "HelaEngine.exe" set "EXE=HelaEngine.exe"
if not defined EXE if exist "build\HelaEngine.exe" set "EXE=build\HelaEngine.exe"

if not defined EXE (
    echo.
    echo [ERROR] HelaEngine.exe was not found!
    echo Build it first:
    echo     cmake -S . -B build
    echo     cmake --build build --parallel
    echo.
    pause
    exit /b 1
)

echo Launching Yaksha Hollow (HELA_QUALITY=%HELA_QUALITY%)...
echo (Controls: WASD / Arrows to Move, Space to Jump, Shift to Sprint, C to Crouch/Roll, Tab/Esc for Menu)
start "" "%EXE%" --game assets\scenes\yaksha_hollow.hela
