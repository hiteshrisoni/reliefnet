@echo off
rem Starts ReliefNet and opens the dashboard in your browser.
cd /d "%~dp0"

if not exist relief.exe call build.bat
if not exist relief.exe exit /b 1

rem open the browser a moment after the server starts
start "" /min cmd /c "timeout /t 2 /nobreak >nul & start http://localhost:8080"
relief.exe
pause
