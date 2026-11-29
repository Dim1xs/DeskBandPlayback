@echo off
setlocal
cd /d "%~dp0"

echo ==========================================
echo  [1/3] Closing Explorer to release DLL lock...
echo ==========================================
taskkill /f /im explorer.exe >nul 2>&1
:: Даём системе пару секунд, чтобы гарантированно освободить файловые хендлы
timeout /t 2 /nobreak >nul

echo.
echo ==========================================
echo  [2/3] Building project...
echo ==========================================
cmake --build build/x64 --config Debug

if %errorlevel% neq 0 (
    echo.
    echo [ERROR] Build failed!
    echo Restarting Explorer so you don't lose your taskbar...
    start "" explorer.exe
    pause
    exit /b 1
)

echo.
echo ==========================================
echo  [3/3] Starting Explorer with new DLL...
echo ==========================================
start "" explorer.exe

echo.
echo ==========================================
echo  [OK] Rebuild complete!
echo ==========================================
pause