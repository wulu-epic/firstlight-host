@echo off
rem First Light Host: configure + build + test with clang-cl (REQUIRED for
rem Phase 2+ game-facing stubs — SysV ABI, ADR-003). Usage: build-clang.bat
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSPATH="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSPATH=%%i"
if "%VSPATH%"=="" (echo ERROR: Visual Studio not found. & exit /b 1)
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
rem Fresh shells may not see LLVM's PATH entry yet — probe the default location.
if exist "%ProgramFiles%\LLVM\bin\clang-cl.exe" set "PATH=%ProgramFiles%\LLVM\bin;%PATH%"
where clang-cl >nul 2>&1 || (echo ERROR: clang-cl not on PATH. Install LLVM or the VS Clang component. & exit /b 1)
cmake -B build-clang -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -S . %* || exit /b 1
cmake --build build-clang -j || exit /b 1
ctest --test-dir build-clang --output-on-failure || exit /b 1
echo.
echo === CLANG-CL BUILD + ALL TESTS OK ===
