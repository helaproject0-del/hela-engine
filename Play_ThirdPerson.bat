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

echo Launching HELA Third-Person Starter with UE5 Manny + Motion Matching...
start "" "build\HelaEngine.exe"
