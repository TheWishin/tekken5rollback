@echo off
rem build_player.cmd <source folder> <t5ps2|tag1> <build folder> <jobs> [cmake options...]
rem The player's programs for one game, without game code (it comes from game.dll, made on the player's PC):
rem ps2play.exe (window), t5run.exe (headless, same loader) and the build tools eerecomp.exe, vurecomp.exe, t5disc.exe.
rem Below-normal priority; logs configure.log and build.log in the build folder.
rem IRONGS_SDK (variable): the folder with the renderer built by build_renderer.cmd; not set: the shared one.
setlocal
if "%IRONGS_SDK%"=="" set IRONGS_SDK=D:/tekken-ps2/work/sdk_irongs
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set SRC=%~1& set GAME=%~2& set OUT=%~3& set JOBS=%~4
if not "%GAME%"=="t5ps2" if not "%GAME%"=="tag1" (echo game: t5ps2 or tag1 & exit /b 2)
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
cmake -S "%SRC%\host" -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_COMPILER=C:/Program Files/LLVM/bin/clang++.exe" "-DCMAKE_C_COMPILER=C:/Program Files/LLVM/bin/clang.exe" -DT5_GAME_DLL=ON -DPS2PLAY=ON -DT5_PLAY=OFF -DPS2PLAY_GAME=%GAME% -DT5_IRONGS=ON "-DT5_IRONGS_PREBUILT=%IRONGS_SDK%" -DT5_EXTERNAL=D:/tekken-ps2/work/ext %EXTRA% > "%OUT%\configure.log" 2>&1 || exit /b 1
start /b /wait /belownormal cmake --build "%OUT%" -j %JOBS% --target t5run ps2play eerecomp vurecomp t5disc > "%OUT%\build.log" 2>&1
exit /b %errorlevel%
