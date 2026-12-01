@echo off
rem Builds relief.exe (the server) and tests.exe with MinGW gcc.
cd /d "%~dp0"

where gcc >nul 2>nul
if errorlevel 1 (
  echo gcc was not found on this computer.
  echo.
  echo Install it once, then open a NEW terminal and run build.bat again:
  echo     winget install BrechtSanders.WinLibs.POSIX.UCRT
  echo.
  echo If you already use Dev-C++ or Code::Blocks, run this from its MinGW terminal instead.
  pause
  exit /b 1
)

echo Compiling relief.exe ...
gcc -O2 -Wall -Wextra -o relief.exe src\main.c src\algos.c -lws2_32 -lm
if errorlevel 1 (
  echo.
  echo Build failed. Copy the error lines above and ask for help.
  pause
  exit /b 1
)

echo Compiling tests.exe ...
gcc -O2 -Wall -Wextra -o tests.exe src\tests.c src\algos.c -lm
if errorlevel 1 (
  echo Tests failed to compile.
  pause
  exit /b 1
)

echo.
echo Built relief.exe and tests.exe.
echo Run tests.exe to check the algorithms, or run.bat to start the dashboard.
