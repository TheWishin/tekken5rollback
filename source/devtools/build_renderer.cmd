@echo off
rem build_renderer.cmd <renderer source with host/patches/irongs applied in order> <build folder> <sdk folder> <jobs> [tests]
rem The renderer's four libraries and public headers into the sdk folder (build_player.cmd takes it as IRONGS_SDK).
rem "tests" builds its unit tests as well (run them with ctest in the build folder). Logs: configure.log, build.log.
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set SRC=%~1& set OUT=%~2& set SDK=%~3& set JOBS=%~4& set E=D:/tekken-ps2/work/ext
set "K=C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x64"
set WHAT=--target coregs coregs_gpu coregs_core coregs_shaders& set T=OFF
if "%~5"=="tests" set WHAT=& set T=ON
if not exist "%OUT%" mkdir "%OUT%"
cmake -S "%SRC%" -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_COMPILER=C:/Program Files/LLVM/bin/clang++.exe" "-DCMAKE_C_COMPILER=C:/Program Files/LLVM/bin/clang.exe" -DCOREGS_GLSLANG=%E%/b_glslang/StandAlone/glslangValidator.exe -DCOREGS_GLSLANG_PIN=OFF -DIRONGS_SPIRV_CROSS=%E%/b_spvc/spirv-cross.exe "-DIRONGS_DXC=%K%/dxc.exe" "-DIRONGS_FXC=%K%/fxc.exe" -DIRONGS_VULKAN_HEADERS_DIR=%E%/Vulkan-Headers/include -DCOREGS_BUILD_EXAMPLES=OFF -DCOREGS_BUILD_TESTS=%T% > "%OUT%\configure.log" 2>&1 || exit /b 1
start /b /wait /belownormal cmake --build "%OUT%" -j %JOBS% %WHAT% > "%OUT%\build.log" 2>&1 || exit /b 1
if not exist "%SDK%\lib" mkdir "%SDK%\lib"
xcopy /q /y /e /i "%SRC:/=\%\include" "%SDK:/=\%\include" >nul
for %%l in (src\coregs src\coregs_core src\coregs_gpu src\shaders\coregs_shaders) do copy /y "%OUT:/=\%\%%l.lib" "%SDK:/=\%\lib\" >nul || exit /b 1
exit /b 0
