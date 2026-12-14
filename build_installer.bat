@echo off
setlocal

set "ISCC="
where ISCC >nul 2>&1
if not errorlevel 1 set "ISCC=ISCC"

if not defined ISCC if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"

if not defined ISCC (
    echo [ERROR] Inno Setup 6 was not found.
    echo Install Inno Setup 6, then run this script again.
    exit /b 1
)

"%ISCC%" "%~dp0installer\BanglaVoiceTyping.iss"
if errorlevel 1 (
    echo [ERROR] Installer build failed.
    exit /b 1
)

echo.
echo Installer created in dist\
exit /b 0
