@echo off
setlocal
cd /d "%~dp0"
echo [1/2] Configuring CMake...
cmake -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH="D:/Qt/6.8.2/msvc2022_64"
if %errorlevel% neq 0 (
    echo [ERROR] CMake configuration failed.
    pause
    exit /b %errorlevel%
)

echo [2/2] Building Release target...
cmake --build build --config Release
if %errorlevel% neq 0 (
    echo [ERROR] Build failed.
    pause
    exit /b %errorlevel%
)

echo [SUCCESS] Build completed! You can launch the app with run.bat.
pause
