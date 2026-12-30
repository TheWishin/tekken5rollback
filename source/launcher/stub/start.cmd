@echo off
rem SPDX-License-Identifier: MIT
rem Starts @GAME_NAME@ with the Python that lies in this folder. Nothing gets installed.
rem This is a plain text file: right-click it and choose Edit to read it.
setlocal DisableDelayedExpansion
set "PS2L_GAME=@GAME_ID@"
set "HERE=%~dp0"
if exist "%HERE%.ps2-update\plan.json" goto recover
if not exist "%HERE%python\pythonw.exe" goto missing
if not exist "%HERE%launcher\ps2_launcher.pyw" goto missing
start "" /D "%HERE%." "%HERE%python\pythonw.exe" -I -B "%HERE%launcher\ps2_launcher.pyw" %*
exit /b 0

:recover
rem An update was cut off: the updater that waits there puts everything in order first.
start "" /D "%HERE%." "%HERE%.ps2-update\python\pythonw.exe" -I -B "%HERE%.ps2-update\updater.py" --recover
exit /b 0

:missing
echo.
echo   Could not start @GAME_NAME@.
echo.
echo   This folder must contain python\pythonw.exe and launcher\ps2_launcher.pyw.
echo   Extract the complete zip again to a new folder you can write to.
echo.
pause
exit /b 1
