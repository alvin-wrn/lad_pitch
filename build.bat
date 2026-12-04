@echo off
setlocal enabledelayedexpansion

cd /d "%~dp0"

set "GCC=gcc"
if exist "..\Rigby\toolchain\w64devkit\bin\gcc.exe" (
    set "GCC=..\Rigby\toolchain\w64devkit\bin\gcc.exe"
) else if exist "toolchain\w64devkit\bin\gcc.exe" (
    set "GCC=toolchain\w64devkit\bin\gcc.exe"
)

echo [LAD Pitch] Using compiler: %GCC%
set "OUT_DIR=bin\LAD Pitch.vst3\Contents\x86_64-win"
if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

echo [LAD Pitch] Building %OUT_DIR%\LAD Pitch.vst3...
"%GCC%" -std=c99 -O2 -Wall -Wextra -shared -DUNICODE -D_UNICODE -I src ^
    src\vst3\lad_pitch_vst3.c ^
    src\vst3\lad_pitch.def ^
    src\ui\lad_pitch_ui.c ^
    src\dsp\lad_pitch.c ^
    -o "%OUT_DIR%\LAD Pitch.vst3" ^
    -lm -luser32 -lgdi32
if errorlevel 1 (
    echo [ERROR] Failed to build LAD Pitch.vst3
    exit /b 1
)

echo [LAD Pitch] Build succeeded: %OUT_DIR%\LAD Pitch.vst3
endlocal
