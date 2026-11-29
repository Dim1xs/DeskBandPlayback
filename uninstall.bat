@echo off
setlocal
cd /d "%~dp0"

set "DLL_NAME=DeskBandPlayback.dll"
set "DLL_PATH="

if exist "build\x64\Debug\%DLL_NAME%" (
    set "DLL_PATH=build\x64\Debug\%DLL_NAME%"
)
if "%DLL_PATH%"=="" (
    if exist "build\x64\Release\%DLL_NAME%" (
        set "DLL_PATH=build\x64\Release\%DLL_NAME%"
    )
)

if "%DLL_PATH%"=="" (
    echo [ERROR] %DLL_NAME% not found.
    pause
    exit /b 1
)

echo Unregistering %DLL_PATH% ...
regsvr32 /s /u "%DLL_PATH%"
if %errorlevel% neq 0 (
    echo [ERROR] Unregistration failed.
    pause
    exit /b 1
)

echo [OK] Unregistered.
echo.
set /p "RESTART=Restart Explorer? [y/n]: "
if /i "%RESTART%"=="y" (
    taskkill /f /im explorer.exe >nul 2>&1
    timeout /t 1 /nobreak >nul
    start "" explorer.exe
    echo [OK] Explorer restarted.
)

pause
exit /b 0