@echo off
setlocal
set "PYTHONUTF8=1"
set "PYTHON=%~dp0.venv\Scripts\python.exe"
if not exist "%PYTHON%" set "PYTHON=python"
"%PYTHON%" "%~dp0tools\sim\duo.py" %*
if errorlevel 1 (
    if "%~1"=="" pause
    exit /b 1
)
