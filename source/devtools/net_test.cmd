@rem SPDX-License-Identifier: GPL-3.0-or-later
@echo off
rem net_test.cmd <source folder> <out folder> [build] : pass build to run the exe later under a test slot.
setlocal
if not exist "%~2" mkdir "%~2"
"C:\Program Files\LLVM\bin\clang++.exe" -std=c++20 -O1 -g -Wall -Wextra -D_CRT_SECURE_NO_WARNINGS "%~1\net\wire.cpp" "%~1\net\session.cpp" "%~1\tests\net\net_test.cpp" -o "%~2\net_test.exe" > "%~2\net_test_build.log" 2>&1 || (type "%~2\net_test_build.log" & exit /b 1)
if /i "%~3"=="build" exit /b 0
start /b /wait /belownormal "" "%~2\net_test.exe"
exit /b %errorlevel%
