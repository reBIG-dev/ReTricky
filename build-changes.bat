@echo off
rem Builds ReTricky with your latest changes, then commits and pushes them.
rem
rem   build-changes.bat                 commit message chosen automatically
rem   build-changes.bat "Your title"    use this title instead
rem
rem The commit message comes from, in order:
rem   1. the title given on the command line;
rem   2. build\commit-message.txt, if it exists (first line is the title, the rest
rem      the description). It is deleted after a successful commit;
rem   3. otherwise a title and a list of the added, changed and removed files.
rem
rem It stops before committing if the build fails, and it refuses to commit
rem anything taken from the game disc (game data, translated code, ISOs).

setlocal EnableDelayedExpansion
set "SCRIPT_NAME=%~nx0"
cd /d "%~dp0"
set "PREPARED=build\commit-message.txt"
set "AUTOMATIC=build\commit-message-automatic.txt"

rem 1. Build, using the game build script.
call build-game.bat nopause
if errorlevel 1 (
    echo.
    echo Nothing was committed because the build failed.
    goto finished_with_error
)

rem 2. Is there anything to commit?
git add -A
git diff --cached --quiet
if not errorlevel 1 (
    echo.
    echo There are no changes to commit.
    goto finished
)

rem    Never commit files from the game disc or made from it.
git diff --cached --name-only | findstr /r /i "^game-data/ ^game/recomp/ ^build/ ^logs/ ^user-data/ ^mods/ \.iso$ \.xbe$" >nul
if not errorlevel 1 (
    echo.
    echo These files come from the game disc and must never be committed:
    git diff --cached --name-only | findstr /r /i "^game-data/ ^game/recomp/ ^build/ ^logs/ ^user-data/ ^mods/ \.iso$ \.xbe$"
    git reset -q
    echo Nothing was committed. Check .gitignore.
    goto finished_with_error
)

rem 3. Choose the commit message.
if not "%~1"=="" (
    > "%AUTOMATIC%" echo %~1
    set "MESSAGE_FILE=%AUTOMATIC%"
) else if exist "%PREPARED%" (
    set "MESSAGE_FILE=%PREPARED%"
) else (
    call :write_automatic_message
    set "MESSAGE_FILE=%AUTOMATIC%"
)

echo.
echo Commit message:
echo ----------------------------------------
type "!MESSAGE_FILE!"
echo ----------------------------------------
echo.
git diff --cached --stat

rem 4. Commit and push.
git commit -q -F "!MESSAGE_FILE!"
if errorlevel 1 goto finished_with_error
if exist "%PREPARED%" del "%PREPARED%"
if exist "%AUTOMATIC%" del "%AUTOMATIC%"

git push
if errorlevel 1 (
    echo.
    echo The commit was made but the push failed. Run "git push" again once you are online.
    goto finished_with_error
)
echo.
echo Committed and pushed.
goto finished

rem Writes a title counting the added, changed and removed files, then lists them.
:write_automatic_message
set /a ADDED=0, CHANGED=0, REMOVED=0
for /f "tokens=1" %%s in ('git diff --cached --name-status') do (
    set "STATUS=%%s"
    if "!STATUS:~0,1!"=="A" set /a ADDED+=1
    if "!STATUS:~0,1!"=="M" set /a CHANGED+=1
    if "!STATUS:~0,1!"=="R" set /a CHANGED+=1
    if "!STATUS:~0,1!"=="D" set /a REMOVED+=1
)
set "TITLE=Update"
if !ADDED! gtr 0 set "TITLE=!TITLE!: !ADDED! added"
if !CHANGED! gtr 0 (
    if "!TITLE!"=="Update" (set "TITLE=!TITLE!: !CHANGED! changed") else (set "TITLE=!TITLE!, !CHANGED! changed")
)
if !REMOVED! gtr 0 (
    if "!TITLE!"=="Update" (set "TITLE=!TITLE!: !REMOVED! removed") else (set "TITLE=!TITLE!, !REMOVED! removed")
)
> "%AUTOMATIC%" echo !TITLE!
>> "%AUTOMATIC%" echo.
for /f "tokens=1,*" %%s in ('git diff --cached --name-status') do (
    set "STATUS=%%s"
    if "!STATUS:~0,1!"=="A" >> "%AUTOMATIC%" echo Added %%t
    if "!STATUS:~0,1!"=="M" >> "%AUTOMATIC%" echo Changed %%t
    if "!STATUS:~0,1!"=="R" >> "%AUTOMATIC%" echo Renamed %%t
    if "!STATUS:~0,1!"=="D" >> "%AUTOMATIC%" echo Removed %%t
)
exit /b 0

:finished_with_error
call :keep_window_open
exit /b 1

:finished
call :keep_window_open
exit /b 0

rem When started by double-clicking, wait for a key so the window stays readable.
:keep_window_open
echo %cmdcmdline% | find /i "%SCRIPT_NAME%" >nul
if not errorlevel 1 pause
exit /b 0
