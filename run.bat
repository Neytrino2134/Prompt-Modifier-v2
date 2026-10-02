@echo off
setlocal
cd /d "%~dp0"
if exist "build\Release\PromptModifier2.exe" (
    start "" "build\Release\PromptModifier2.exe"
) else if exist "build\Release\PromptModifier.exe" (
    start "" "build\Release\PromptModifier.exe"
) else (
    echo [ERROR] Application binary not found. Please build the project first.
    pause
)
