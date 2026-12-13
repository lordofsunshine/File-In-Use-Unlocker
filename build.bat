@echo off
setlocal
where cmake >nul 2>nul
if errorlevel 1 (
    echo CMake was not found in PATH.
    exit /b 1
)
cmake -S "%~dp0." -B "%~dp0build" -A x64 -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build "%~dp0build" --config Release --parallel
if errorlevel 1 exit /b 1
echo.
echo Build finished: %~dp0build\bin\Release
