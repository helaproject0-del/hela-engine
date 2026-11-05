@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install.ps1"
if errorlevel 1 (
    echo.
    echo HELA Engine installation failed. See the message above.
    pause
    exit /b 1
)
echo.
echo HELA Engine is ready. Press any key to close this window.
pause >nul
