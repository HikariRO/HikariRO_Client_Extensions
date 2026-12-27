@echo off
setlocal
cd /d "%~dp0"

if defined VSCMD_ARG_TGT_ARCH goto build

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Visual Studio Build Tools were not found.
    echo Install the Desktop development with C++ workload.
    pause
    exit /b 1
)

for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT (
    echo The Visual Studio C++ x86 toolchain was not found.
    pause
    exit /b 1
)

call "%VSROOT%\VC\Auxiliary\Build\vcvarsall.bat" x86
if errorlevel 1 exit /b 1

:build
rc /nologo /fo ddraw_version.res ddraw_version.rc
if errorlevel 1 exit /b 1
cl /nologo /O2 /LD /MT /W3 /guard:cf ddraw.c miniz.c miniz_tdef.c miniz_tinfl.c miniz_zip.c ddraw_version.res /link /GUARD:CF /DYNAMICBASE /NXCOMPAT /DEF:ddraw.def /OUT:"..\ddraw.dll" user32.lib gdi32.lib msimg32.lib ws2_32.lib
if errorlevel 1 (
    echo.
    echo DLL build failed.
    pause
    exit /b 1
)

echo.
echo Created: %~dp0..\ddraw.dll
pause
