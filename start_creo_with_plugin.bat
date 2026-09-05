@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0"
if not exist "%~dp0start_creo_local.bat" (
    echo Run setup.bat first to configure this computer.
    pause
    exit /b 1
)
"%~dp0start_creo_local.bat"
