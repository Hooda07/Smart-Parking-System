@echo off
cd /d "%~dp0"
echo Building CampusPark...
gcc -std=c11 -Wall -Wextra campuspark.c -o CampusPark.exe -lws2_32 -lshell32
if errorlevel 1 (
    echo.
    echo Build failed. Please check that GCC is installed.
    pause
    exit /b 1
)
echo.
echo Starting CampusPark...
CampusPark.exe
pause
