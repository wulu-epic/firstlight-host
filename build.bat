@echo off
rem First Light Host: configure + build + test (Windows, Ninja + MSVC).
rem Usage: build.bat [extra cmake configure args, e.g. -DCMAKE_CXX_COMPILER=clang-cl]
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSPATH="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSPATH=%%i"
if "%VSPATH%"=="" (echo ERROR: Visual Studio not found. Install VS with C++ workload. & exit /b 1)
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cmake -B build -G Ninja -S . %* || exit /b 1
cmake --build build -j || exit /b 1
ctest --test-dir build --output-on-failure || exit /b 1
echo.
echo === BUILD + ALL TESTS OK ===
