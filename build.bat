@echo off
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build-native.ps1 -BuildDirectory build-jump -Test
if errorlevel 1 exit /b 1
echo Build and consolidated tests passed. Launch with run.bat.
