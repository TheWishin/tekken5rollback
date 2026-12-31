@echo off
rem beta_unit.cmd <source folder> <output folder>
rem Builds and runs the small unit tests that need no game, disc, window or network: netplay wire format and
rem session, match drivers of both games, video mode, pads, bindings, HID reports, the size "Auto" takes. Exit code 0 = all passed.
setlocal
set SRC=%~1
set OUT=%~2
if "%OUT%"=="" (
  echo usage: beta_unit.cmd ^<source folder^> ^<output folder^>
  exit /b 2
)
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 2
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%" || exit /b 2
set CXX="C:\Program Files\LLVM\bin\clang++.exe"
set F=-std=c++20 -O1 -D_CRT_SECURE_NO_WARNINGS -I%SRC%\engine\runtime\include -I%SRC%\host -I%SRC%\src -I%SRC% -I%SRC%\player -I%SRC%\player\pads
set FAILED=
call :one net_test %SRC%\net\wire.cpp %SRC%\net\session.cpp %SRC%\tests\net\net_test.cpp
call :one match_tag1 %SRC%\tests\match_tag1.cpp %SRC%\match\match.cpp %SRC%\match\match_tag1.cpp
call :one match_t5ps2 %SRC%\tests\t5_match_test.cpp %SRC%\match\match.cpp %SRC%\match\match_t5ps2.cpp
call :one video_mode %SRC%\tests\play\runtime_video_test.cpp %SRC%\host\video_mode.cpp
call :one pads %SRC%\player\pads\pads.cpp %SRC%\player\pads\fake.cpp %SRC%\player\pads\pads_test.cpp -ldinput8 -ldxguid -lsetupapi -lhid -luser32
call :one bindings %SRC%\tests\player\bindings_test.cpp
call :one messages %SRC%\tests\player\messages_test.cpp
call :one hid_report %SRC%\tests\player\hid_report_test.cpp
call :one auto_scale %SRC%\tests\player\auto_scale_test.cpp
if defined FAILED (
  echo FAILED:%FAILED%
  exit /b 1
)
echo ALL PASSED
exit /b 0

:one
set NAME=%1
shift
set ARGS=
:more
if "%~1"=="" goto build
set ARGS=%ARGS% %1
shift
goto more
:build
%CXX% %F% %ARGS% -o %NAME%.exe > %NAME%.build.log 2>&1
if errorlevel 1 (
  echo %NAME%: does not build, see %OUT%\%NAME%.build.log
  set FAILED=%FAILED% %NAME%
  exit /b 0
)
start /b /wait /belownormal %NAME%.exe > %NAME%.out 2>&1
if errorlevel 1 (
  echo %NAME%: failed, see %OUT%\%NAME%.out
  set FAILED=%FAILED% %NAME%
  exit /b 0
)
echo %NAME%: passed
exit /b 0
