@echo off
rem Builds and runs the algorithm self-tests.
cd /d "%~dp0"
if not exist tests.exe call build.bat
if not exist tests.exe exit /b 1
tests.exe
pause
