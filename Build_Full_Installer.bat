@echo off
setlocal
cd /d "%~dp0"
title Building HELA Engine Official Setup Installer

echo ========================================================
echo   HELA ENGINE - Full Official Suite Installer Builder
echo   Compiler: Inno Setup 6 (ISCC)
echo ========================================================
echo.

set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=C:\Program Files\Inno Setup 6\ISCC.exe"

if not exist "%ISCC%" (
    echo [ERROR] Inno Setup 6 compiler (ISCC.exe) not found!
    echo         Please install Inno Setup 6.
    pause
    exit /b 1
)

echo [1/2] Verifying engine binaries and documentation...
if not exist "HelaEngine.exe" (
    echo [ERROR] HelaEngine.exe missing in root directory!
    pause
    exit /b 1
)

if not exist "dist" mkdir dist

echo [2/2] Compiling Full HELA Engine Setup (all 3D models, shaders, templates, manual)...
echo       Please wait, compressing high-fidelity assets...
echo.
"%ISCC%" "installer\HelaEngineSetup.iss"

if %ERRORLEVEL% equ 0 (
    echo.
    echo ========================================================
    echo   [SUCCESS] Full HELA Engine Setup compiled successfully!
    echo   Installer Location: dist\HelaEngine_Setup_v0.4.0.exe
    echo ========================================================
) else (
    echo.
    echo [ERROR] Installer compilation failed! Check errors above.
)

echo.
pause
