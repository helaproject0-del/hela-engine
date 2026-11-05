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
set HELA_QUALITY=low

if not exist "build\HelaEngine.exe" (
    echo.
    echo HelaEngine.exe was not found in .\build
    echo Build it first:
    echo     cmake -S . -B build
    echo     cmake --build build --parallel
    echo.
    pause
    exit /b 1
)

echo Launching the game (HELA_QUALITY=%HELA_QUALITY%)...
start "" "build\HelaEngine.exe" --game assets\scenes\yaksha_hollow.hela
