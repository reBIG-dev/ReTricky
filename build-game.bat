@echo off
rem Builds ReTricky and the game code translated from your disc, in one go.
rem
rem   build-game.bat          build only
rem   build-game.bat run      build, then start the game
rem   build-game.bat nopause  build without waiting for a key at the end
rem                           (used by build-changes.bat)
rem
rem Run it from anywhere; it works in the folder it is in. You need Visual
rem Studio Build Tools, Python and Git, and game-data\ extracted from your disc
rem (see docs\building\README.md).

setlocal
set "SCRIPT_NAME=%~nx0"
cd /d "%~dp0"

if not exist "game-data\default.xbe" (
    echo game-data\default.xbe is missing. Extract your disc first:
    echo   build\windows-msvc\tools\rtinstall\rtinstall.exe extract "ISO Files\your-disc.iso" game-data
    exit /b 1
)

rem Load the Visual Studio build tools (cmake, the compiler) into this window.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Could not find Visual Studio Build Tools. Install them first.
    exit /b 1
)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSPATH=%%i"
call "%VSPATH%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 goto failed

echo.
echo [1/3] Translating the game code (only redone when something changed)...
python tools\lifter\lift.py --xbe game-data\default.xbe --work build\lift
if errorlevel 1 goto failed

echo.
echo [2/3] Configuring...
cmake --preset windows-msvc-release -DRETRICKY_BUILD_GAME=ON
if errorlevel 1 goto failed

echo.
echo [3/3] Building...
cmake --build --preset windows-msvc-release
if errorlevel 1 goto failed

echo.
echo Build finished: build\windows-msvc-release\game\retricky.exe

if /i "%~1"=="run" (
    echo.
    echo Starting the game...
    build\windows-msvc-release\game\retricky.exe --game-data game-data
)
call :keep_window_open %1
exit /b 0

:failed
echo.
echo The build stopped because of an error. The messages above say what went wrong.
call :keep_window_open %1
exit /b 1

rem When started by double-clicking, wait for a key so the window stays readable.
:keep_window_open
rem (Its argument is the one given to this script.)
if /i "%~1"=="nopause" exit /b 0
echo %cmdcmdline% | find /i "%SCRIPT_NAME%" >nul
if not errorlevel 1 pause
exit /b 0
