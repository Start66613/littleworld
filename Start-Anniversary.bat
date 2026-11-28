@echo off
setlocal
cd /d "%~dp0"
if "%~1"=="--sample" set "LW_RESOURCE_ROOT=%CD%\dist\littleworld-v5-sd\littleworld"
if not defined LW_RESOURCE_ROOT if exist "private\card\littleworld\content.lwcx" set "LW_RESOURCE_ROOT=%CD%\private\card\littleworld"
if exist "build\host\LittleWorldAnniversary.exe" (
    start "" "build\host\LittleWorldAnniversary.exe" --window
    exit /b 0
)
pwsh -NoProfile -ExecutionPolicy Bypass -File tools\build_demo.ps1 -Run
