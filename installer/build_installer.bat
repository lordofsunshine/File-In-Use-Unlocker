@echo off
setlocal
set "ISCC=%ProgramFiles(x86)%\Inno Setup 7\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%LOCALAPPDATA%\Programs\InnoSetup7\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
    echo Inno Setup was not found. Install Inno Setup 7 from https://jrsoftware.org/isdl.php
    exit /b 1
)
if not exist "%~dp0..\dist\FileUnlockRetry.exe" (
    echo Build the program first: dist\FileUnlockRetry.exe is missing.
    exit /b 1
)
"%ISCC%" "%~dp0FileUnlockRetry.iss"
if errorlevel 1 exit /b 1
echo.
echo Installer: %~dp0FileUnlockRetrySetup.exe
