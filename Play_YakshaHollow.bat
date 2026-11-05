@echo off
cd /d "%~dp0"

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

echo =========================================================
echo   YAKSHA HOLLOW  -  a Lankan-mythology action game
echo   Kindle the sun. Cleanse the hollow. Escape the night.
echo =========================================================
echo Launching the game in standalone mode...
start "" "build\HelaEngine.exe" --game assets\scenes\yaksha_hollow.hela
