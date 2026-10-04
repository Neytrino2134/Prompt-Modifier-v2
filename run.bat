@echo off
cd /d "%~dp0"
if exist "build-jump\PromptModifier2.exe" (
    start "" "build-jump\PromptModifier2.exe"
    exit /b 0
)
echo Run build.bat first to create the current Operation Jump build.
pause
exit /b 1
