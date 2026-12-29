@echo off
setlocal
chcp 65001 >nul
rem Build StarBase / StarDumper / StarVerifyAbi (MSVC x64 + CMake)

set "VS_VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VS_VCVARS%" (
    set "VS_VCVARS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
)
if not exist "%VS_VCVARS%" (
    echo [ERROR] vcvars64.bat not found. Check Visual Studio installation.
    exit /b 1
)

call "%VS_VCVARS%" >nul 2>&1
if errorlevel 1 (
    echo [ERROR] Failed to initialize x64 MSVC environment.
    exit /b 1
)

pushd "%~dp0"
set "CMAKE_EXE=cmake"
where cmake >nul 2>&1
if errorlevel 1 (
    set "CMAKE_EXE=C:\Program Files\Microsoft Visual Studio\2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
)
set "NINJA_EXE=C:\Program Files\Microsoft Visual Studio\2022\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"

if exist "%NINJA_EXE%" (
    "%CMAKE_EXE%" -S . -B build -G Ninja -DCMAKE_MAKE_PROGRAM="%NINJA_EXE%" -DCMAKE_BUILD_TYPE=Release
) else (
    "%CMAKE_EXE%" -S . -B build -DCMAKE_CONFIGURATION_TYPES="Release;Debug"
)
if errorlevel 1 (
    popd
    exit /b 1
)

"%CMAKE_EXE%" --build build --config Release --parallel
if errorlevel 1 (
    popd
    exit /b 1
)

popd
echo [OK] Build succeeded:
echo   build\bin\StarBase.exe
echo   build\bin\StarDumper.exe
echo   build\bin\StarVerifyAbi.exe
