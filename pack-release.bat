@echo off
rem Builds a ReTricky release and packs it into one zip to publish:
rem   build\release\ReTricky-<version>-windows-x64.zip
rem
rem The zip holds nothing from the game disc: players build that part from
rem their own disc image, in the launcher. For playing and testing your own
rem copy, use build-game.bat instead.
rem
rem   pack-release.bat          pack, then wait for a key
rem   pack-release.bat nopause  pack without waiting for a key at the end
rem
rem You need Visual Studio Build Tools, Python and Git. The first run downloads
rem about 210 MB (see docs\building\releases.md).

setlocal
cd /d "%~dp0"

rem Load the Visual Studio build tools (cmake, the compiler) into this window.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Could not find Visual Studio Build Tools. Install them first.
    goto failed
)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSPATH=%%i"
call "%VSPATH%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 goto failed

echo.
echo [1/3] Configuring...
cmake --preset windows-release
if errorlevel 1 goto failed

echo.
echo [2/3] Building the programs...
cmake --build --preset windows-release
if errorlevel 1 goto failed

echo.
echo [3/3] Packing...
python tools\release\pack_release.py --build build\windows-release
if errorlevel 1 goto failed

if /i not "%~1"=="nopause" pause
exit /b 0

:failed
echo.
echo Nothing was packed because of an error. The messages above say what went wrong.
if /i not "%~1"=="nopause" pause
exit /b 1
