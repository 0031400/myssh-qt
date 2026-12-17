@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem ---------------------------------------------------------------------------
rem Portable build script for MySsh (Qt Widgets + libssh)
rem
rem   build.bat       : Release build, no Sonde        -> build\MySsh.exe
rem   build.bat mcp   : Debug build with Sonde MCP    -> build-debug\MySsh.exe
rem
rem Local machine paths are NOT stored in this file. Provide them in an
rem untracked build.local.bat next to this script, or as environment variables:
rem
rem   set "QT_DIR=D:\path\to\Qt\6.x\msvc2022_64"
rem   set "VCPKG_DIR=D:\path\to\vcpkg\installed\x64-windows"
rem   set "VCVARS64=D:\path\to\VS\VC\Auxiliary\Build\vcvars64.bat"
rem
rem QT_DIR / VCPKG_DIR are optional if CMake can already find Qt6 and libssh
rem (e.g. CMAKE_PREFIX_PATH, vcpkg toolchain file, or PATH).
rem ---------------------------------------------------------------------------

if exist "%~dp0build.local.bat" call "%~dp0build.local.bat"

rem --- MSVC environment ------------------------------------------------------
if not defined VCVARS64 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "!VSWHERE!" (
        for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_PATH=%%i"
        if defined VS_PATH set "VCVARS64=!VS_PATH!\VC\Auxiliary\Build\vcvars64.bat"
    )
)
if defined VCVARS64 (
    call "!VCVARS64!" >nul
    if errorlevel 1 (
        echo [build] failed to initialize MSVC environment: !VCVARS64!
        exit /b 1
    )
) else (
    where cl >nul 2>nul
    if errorlevel 1 (
        echo [build] cl.exe not found. Run from a VS developer prompt, or set VCVARS64 in build.local.bat.
        exit /b 1
    )
)

rem --- configure target --------------------------------------------------------
if /i "%~1"=="mcp" (
    set "BUILD_DIR=%~dp0build-debug"
    set "BUILD_TYPE=Debug"
    set "EXTRA=-DENABLE_MCP=ON"
) else (
    set "BUILD_DIR=%~dp0build"
    set "BUILD_TYPE=Release"
    set "EXTRA="
)

if exist "%~dp0third_party\sonde\CMakeLists.txt" goto have_sonde
if /i "%~1"=="mcp" (
    echo [build] third_party/sonde is missing. Fetch it first:
    echo         git clone --depth 1 --branch v1.18.0 https://github.com/asgeir/sonde.git third_party/sonde
    exit /b 1
)
:have_sonde

cmake -S "%~dp0." -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=%BUILD_TYPE% %EXTRA%
if errorlevel 1 exit /b 1
cmake --build "%BUILD_DIR%"
if errorlevel 1 exit /b 1

echo.
echo Built: %BUILD_DIR%\MySsh.exe
if defined QT_DIR (
    echo Run with Qt on PATH:
    echo   set PATH=!QT_DIR!\bin;%%PATH%% ^&^& "%BUILD_DIR%\MySsh.exe"
) else (
    echo Add your Qt bin directory to PATH, then run "%BUILD_DIR%\MySsh.exe".
)
