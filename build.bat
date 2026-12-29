@echo off
setlocal

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo ERROR: vswhere.exe not found.
    exit /b 1
)

for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VSINSTALL=%%I"
)

if not defined VSINSTALL (
    echo ERROR: Visual Studio with C++ x86/x64 tools not found.
    exit /b 1
)

call "%VSINSTALL%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 (
    echo ERROR: Failed to initialize vcvars32.bat.
    exit /b 1
)

pushd "%~dp0"
cl /nologo /O2 /W4 /GS /Brepro /MT /LD version.c /link /DEF:version.def /OUT:version.dll /Brepro /SAFESEH /DYNAMICBASE /NXCOMPAT kernel32.lib user32.lib
set "ERR=%ERRORLEVEL%"

if "%ERR%"=="0" (
    del /q version.obj version.exp version.lib 2>nul
    echo.
    echo Build succeeded: %~dp0version.dll
)

popd
exit /b %ERR%
