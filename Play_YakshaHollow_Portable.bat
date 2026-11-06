@echo off
REM =========================================================
REM   YAKSHA HOLLOW - portable launcher
REM
REM   Use this when HelaEngine.exe sits NEXT TO the assets\
REM   folder (i.e. a copied/portable build, not the dev tree).
REM   For the dev tree use Play_YakshaHollow.bat instead.
REM =========================================================
cd /d "%~dp0"

if not defined HELA_QUALITY set HELA_QUALITY=medium

set "EXE=HelaEngine.exe"
set "SCENE=assets\scenes\yaksha_hollow.hela"

if not exist "%EXE%" (
    echo.
    echo [ERROR] HelaEngine.exe was not found next to this script.
    echo         Copy HelaEngine.exe and the assets\ folder into the same directory.
    echo.
    pause
    exit /b 1
)

if not exist "%SCENE%" (
    echo.
    echo [ERROR] Missing game scene: %SCENE%
    echo         Copy the whole assets\ folder (it is ~3.5 GB).
    echo.
    pause
    exit /b 1
)

if not exist "assets\models\player\ue5_manny\manny.emm" (
    echo.
    echo [ERROR] Missing player mesh: assets\models\player\ue5_manny\manny.emm
    echo         The assets\ copy is incomplete.
    echo.
    pause
    exit /b 1
)

if not exist "assets\motion\motorica.emp" (
    echo.
    echo [WARN] Missing motion-matching dataset: assets\motion\motorica.emp
    echo        The game will fall back to procedural locomotion.
    echo.
)

echo Launching YAKSHA HOLLOW (HELA_QUALITY=%HELA_QUALITY%)...
start "" "%EXE%" --game "%SCENE%"
