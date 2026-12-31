@echo off
rem build.cmd <source folder> <t5|tag1> <build folder> <jobs> [cmake options...] : configures and builds t5run at below-normal priority (logs in the build folder)
rem IRONGS_SDK (variable): the folder with the renderer built by build_renderer.cmd; not set: the shared one.
setlocal
if "%IRONGS_SDK%"=="" set IRONGS_SDK=D:/tekken-ps2/work/sdk_irongs
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set SRC=%~1& set GAME=%~2& set OUT=%~3& set JOBS=%~4
if "%GAME%"=="t5" (set PRIV=D:/tekken-ps2/work/t5usa/private) else (set PRIV=D:/tekken-ps2/work/tag1usa/private)
if not exist "%OUT%" mkdir "%OUT%"
shift & shift & shift & shift
set EXTRA=
:more
if "%~1"=="" goto configure
set "OPT=%~1"
rem cmd splits an unquoted -DNAME=VALUE at the equals sign: put it together again
echo "%OPT%"| find "=" >nul && goto whole
set "OPT=%OPT%=%~2"
shift
:whole
set EXTRA=%EXTRA% "%OPT%"
shift
goto more
:configure
cmake -S "%SRC%\host" -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_COMPILER=C:/Program Files/LLVM/bin/clang++.exe" "-DCMAKE_C_COMPILER=C:/Program Files/LLVM/bin/clang.exe" -DPS2_GENERATED=%PRIV%/gen/ee -DT5_VU1_GENERATED=%PRIV%/gen/vu1 -DT5_IRONGS=ON "-DT5_IRONGS_PREBUILT=%IRONGS_SDK%" -DT5_PLAY=OFF -DT5_ISA_VARIANTS=OFF %EXTRA% > "%OUT%\configure.log" 2>&1 || exit /b 1
start /b /wait /belownormal cmake --build "%OUT%" -j %JOBS% --target t5run > "%OUT%\build.log" 2>&1
exit /b %errorlevel%
