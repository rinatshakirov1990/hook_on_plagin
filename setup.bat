@echo off
setlocal DisableDelayedExpansion
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\setup_local.ps1" %*
if errorlevel 1 (
    echo Setup failed. See docs\WORK_COMPUTER_RU.md for manual registration.
    pause
    exit /b 1
)
echo Setup complete.
pause
