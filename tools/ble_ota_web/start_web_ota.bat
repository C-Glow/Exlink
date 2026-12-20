@echo off
setlocal
cd /d "%~dp0"

set "PY_CMD="
py -3 --version >nul 2>nul
if not errorlevel 1 set "PY_CMD=py -3"
if not defined PY_CMD (
    python --version >nul 2>nul
    if not errorlevel 1 set "PY_CMD=python"
)
if not defined PY_CMD (
    echo [ERROR] Python 3 was not found. Please install Python 3 and try again.
    pause
    exit /b 1
)

title Exlink Web OTA
%PY_CMD% "%~dp0serve_ota.py" %*
if errorlevel 1 pause
endlocal
