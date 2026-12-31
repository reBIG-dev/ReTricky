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
cmake --preset windows-msvc-release -DRETRICKY_BUILD_GAME=ON -DRETRICKY_BUILD_LAUNCHER=ON
if errorlevel 1 goto failed

echo.
echo [3/3] Building...
cmake --build --preset windows-msvc-release
if errorlevel 1 goto failed

rem Put a ready-to-copy copy of the game in dist\, with your game-data folder.
rem dist is for your own use only: it is never committed or shared, because
rem game-data comes from your disc. Only changed files are copied again.
if not exist dist mkdir dist
if not exist game-data\default.xbe goto dist_without_game_data
echo.
echo Updating the dist folder (the first time copies all of game-data, about 3 GB)...

rem robocopy reports success with numbers below 8.
robocopy game-data dist\game-data /E /XO /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 (
    echo Copying game-data into dist failed.
    goto failed
)

:dist_without_game_data
rem A program that is open cannot be replaced, so a failed copy stops here
rem instead of leaving the old one in dist.
copy /y build\windows-msvc-release\game\retricky.exe dist\ >nul
if errorlevel 1 (
    echo Could not copy retricky.exe into dist. Is the game still open? Close it and build again.
    goto failed
)

if exist build\windows-msvc-release\game\retricky.pdb copy /y build\windows-msvc-release\game\retricky.pdb dist\ >nul

rem The launcher, its screens, and the licences of the libraries it is built with.
copy /y build\windows-msvc-release\launcher\retricky-launcher.exe dist\ >nul
if errorlevel 1 (
    echo Could not copy retricky-launcher.exe into dist. Is the launcher still open? Close it and build again.
    goto failed
)

if exist build\windows-msvc-release\launcher\retricky-launcher.pdb copy /y build\windows-msvc-release\launcher\retricky-launcher.pdb dist\ >nul
robocopy build\windows-msvc-release\launcher\launcher dist\launcher /E /NFL /NDL /NJH /NJS /NP >nul

rem The pictures of controllers and their buttons. Some can come from your own
rem game discs, so do not share the dist folder (see assets\icons\README.md).
rem The five after /XF are not ReTricky's own and may be in no build.
robocopy assets\icons dist\icons /E /XF ps_dpad_down.png ps_dpad_full.png ps_dpad_left.png ps_dpad_right.png ps_dpad_up.png /NFL /NDL /NJH /NJS /NP >nul

rem ReTricky's own versions of the game's letters (assets\letters\README.md).
robocopy assets\letters dist\mods\ui\letters\ReTricky *.png /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 (
    echo Copying the letters into dist failed.
    goto failed
)
rem Where older builds had them.
if exist dist\pictures\letters rmdir /s /q dist\pictures\letters
if exist dist\pictures rmdir dist\pictures 2>nul

if not exist dist\licences mkdir dist\licences
copy /y build\windows-msvc-release\_deps\rmlui-src\LICENSE.txt dist\licences\RmlUi.txt >nul
copy /y build\windows-msvc-release\_deps\freetype-src\docs\FTL.TXT dist\licences\FreeType.txt >nul
copy /y build\windows-msvc-release\_deps\sdl3-src\LICENSE.txt dist\licences\SDL3.txt >nul
copy /y third_party\smaa\LICENSE.txt dist\licences\SMAA.txt >nul
rem Left by older builds: the launcher no longer shows it.
if exist dist\release-notes.txt del dist\release-notes.txt
> dist\start-retricky.bat echo @echo off
>> dist\start-retricky.bat echo cd /d "%%~dp0"
>> dist\start-retricky.bat echo retricky.exe --game-data game-data
>> dist\start-retricky.bat echo if errorlevel 1 pause

> dist\start-retricky-unlocked.bat echo @echo off
>> dist\start-retricky-unlocked.bat echo cd /d "%%~dp0"
>> dist\start-retricky-unlocked.bat echo retricky.exe --game-data game-data --unlock-everything
>> dist\start-retricky-unlocked.bat echo if errorlevel 1 pause

> dist\start-retricky-16x9.bat echo @echo off
>> dist\start-retricky-16x9.bat echo cd /d "%%~dp0"
>> dist\start-retricky-16x9.bat echo retricky.exe --game-data game-data --unlock-everything --aspect 16:9
>> dist\start-retricky-16x9.bat echo if errorlevel 1 pause

> dist\benchmark.bat echo @echo off
>> dist\benchmark.bat echo cd /d "%%~dp0"
>> dist\benchmark.bat echo echo The benchmark plays the game by itself for about five minutes, then opens
>> dist\benchmark.bat echo echo its report. Leave the mouse, keyboard and controller alone until then.
>> dist\benchmark.bat echo if exist benchmark-report.txt del benchmark-report.txt
>> dist\benchmark.bat echo retricky.exe --game-data game-data --benchmark
>> dist\benchmark.bat echo if errorlevel 1 pause
>> dist\benchmark.bat echo if exist benchmark-report.txt start "" benchmark-report.txt

> dist\save-original-pictures.bat echo @echo off
>> dist\save-original-pictures.bat echo cd /d "%%~dp0"
>> dist\save-original-pictures.bat echo echo Saving the pictures and letters of the game's menus and race HUD...
>> dist\save-original-pictures.bat echo retricky.exe --game-data game-data --save-pictures
>> dist\save-original-pictures.bat echo if errorlevel 1 pause
>> dist\save-original-pictures.bat echo if exist user-data\pictures start "" user-data\pictures

> dist\README.txt echo ReTricky
>> dist\README.txt echo.
>> dist\README.txt echo To play on another PC of yours, copy this whole folder there.
>> dist\README.txt echo game-data comes from your own disc: never share this folder.
>> dist\README.txt echo Start ReTricky with retricky-launcher.exe: change the settings there and press
>> dist\README.txt echo Start Game. The settings are kept in user-data\game.toml.
>> dist\README.txt echo start-retricky.bat starts the game without the launcher. Saves go into
>> dist\README.txt echo user-data, logs into logs.
>> dist\README.txt echo For testing, start-retricky-unlocked.bat starts it with every track, rider, outfit
>> dist\README.txt echo and board unlocked. Your save is not changed.
>> dist\README.txt echo start-retricky-16x9.bat does the same on a 16:9 screen. For another shape,
>> dist\README.txt echo copy it and change 16:9 (21:9 and 32:9 work too).
>> dist\README.txt echo benchmark.bat plays by itself for about five minutes and writes how fast each
>> dist\README.txt echo setting is on this PC to benchmark-report.txt.
>> dist\README.txt echo save-original-pictures.bat saves the pictures and letters of the menus and the
>> dist\README.txt echo race HUD in user-data\pictures\originals, to draw your own from.
>> dist\README.txt echo If Windows says VCRUNTIME140.dll is missing, install the Microsoft Visual C++
>> dist\README.txt echo Redistributable (x64) from Microsoft.

echo.
echo Build finished: build\windows-msvc-release\game\retricky.exe
echo and the launcher, build\windows-msvc-release\launcher\retricky-launcher.exe
echo Ready to copy to another PC of yours: the dist folder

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
