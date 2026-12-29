@echo off
REM Builds with g++ (for example from MSYS2) when CMake is not installed.
REM Run it from the project folder. The programs end up in build\.

setlocal enabledelayedexpansion
set FLAGS=-std=c++20 -O2 -Wall -Wextra -Iinclude -Isrc -Istrategies

set ENGINE=
for %%f in (src\*.cpp strategies\*.cpp) do (
    if /I not "%%~nxf"=="main.cpp" set ENGINE=!ENGINE! %%f
)

if not exist build mkdir build

echo Building build\backtester.exe
g++ %FLAGS% src\main.cpp %ENGINE% -o build\backtester.exe || goto :failed

echo Building build\unit_tests.exe
set TESTS=
for %%f in (tests\*.cpp) do set TESTS=!TESTS! %%f
g++ %FLAGS% -isystem third_party %TESTS% %ENGINE% -o build\unit_tests.exe || goto :failed

echo Done. Try: build\backtester.exe --bar 15m
exit /b 0

:failed
echo Build failed. If g++ was not found, add its bin folder to PATH.
exit /b 1
