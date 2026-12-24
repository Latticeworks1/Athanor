@echo off
rem Copies Athanor.vst3 from this folder into the shared VST3 folder.
setlocal
net session >nul 2>&1
if errorlevel 1 (
    echo Right-click this file and choose "Run as administrator".
    pause
    exit /b 1
)
set "SRC=%~dp0Athanor.vst3"
set "DEST=%CommonProgramFiles%\VST3\Athanor.vst3"
if not exist "%SRC%" (
    echo Athanor.vst3 was not found next to this script. Extract the whole zip first.
    pause
    exit /b 1
)
robocopy "%SRC%" "%DEST%" /E /NFL /NDL /NJH /NJS >nul
if errorlevel 8 (
    echo Copy failed. Close your DAW and try again.
    pause
    exit /b 1
)
echo Athanor is installed. Rescan plugins in your DAW.
pause
exit /b 0
