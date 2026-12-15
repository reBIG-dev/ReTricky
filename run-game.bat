@echo off
rem Starts ReTricky (build it first with build-game.bat).
rem Logs and crash reports go into the logs folder.

setlocal
cd /d "%~dp0"

if not exist "build\windows-msvc-release\game\retricky.exe" (
    echo ReTricky is not built yet. Run build-game.bat first.
    pause
    exit /b 1
)

build\windows-msvc-release\game\retricky.exe --game-data game-data %*
if errorlevel 1 (
    echo.
    echo ReTricky stopped with an error. See the logs folder for details.
    pause
)
