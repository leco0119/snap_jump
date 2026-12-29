@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0tools\sim\play.ps1" -Stop %*
if errorlevel 1 (
    if "%~1"=="" pause
    exit /b 1
)
