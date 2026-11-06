@echo off
setlocal
cd /d "%~dp0"
title HELA Studio - 3D Game & Simulation Engine

echo ========================================================
echo   HELA STUDIO - Next-Gen 3D Simulation & Game Engine
echo   Designed & Directed by Risindu Sanuthaka
echo ========================================================
echo.

set "EXE="
if exist "HelaEngine.exe" set "EXE=HelaEngine.exe"
if not defined EXE if exist "build\HelaEngine.exe" set "EXE=build\HelaEngine.exe"

if not defined EXE (
    echo [ERROR] HelaEngine.exe not found!
    echo         Please build the engine or place HelaEngine.exe in this directory.
    echo.
    pause
    exit /b 1
)

if not exist "assets\" (
    echo [ERROR] assets\ directory not found!
    echo         Ensure the assets folder sits next to the executable.
    echo.
    pause
    exit /b 1
)

echo [OK] Executable found: %EXE%
echo [OK] Assets verified.
echo.
echo Launching HELA Studio Editor...
echo (Tip: Press Tab or F5 to toggle Play/Edit, WASD/Arrows to move, Space to Jump)
echo.

start "" "%EXE%" assets\scenes\third_person_starter.hela
exit /b 0
