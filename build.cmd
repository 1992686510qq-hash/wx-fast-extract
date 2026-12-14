@echo off
setlocal EnableDelayedExpansion

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VCVARS="

if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
    )
)

if not defined VCVARS (
    for %%p in (
        "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
        "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
        "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
        "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
    ) do (
        if not defined VCVARS if exist %%p set "VCVARS=%%~p"
    )
)

if not defined VCVARS (
    echo [ERROR] Could not locate Visual Studio x64 Build Tools ^(vcvars64.bat^).
    exit /b 1
)

call "%VCVARS%" >nul
cl /nologo /O2 /arch:AVX2 /std:c++20 /EHsc /utf-8 /MT /W3 /D_CRT_SECURE_NO_WARNINGS "%~dp0wx_core.cpp" /Fe:"%~dp0wx_core.exe"
if errorlevel 1 exit /b %errorlevel%
del /q "%~dp0wx_core.obj" 2>nul
echo [OK] Built %~dp0wx_core.exe
