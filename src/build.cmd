@echo off
setlocal
cd /d "%~dp0"
if defined VSCMD_ARG_TGT_ARCH if /I "%VSCMD_ARG_TGT_ARCH%"=="x86" goto :ready
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" goto :missing
for /f "usebackq tokens=*" %%a in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "DEV=%%a"
if not defined DEV goto :missing
call "%DEV%\VC\Auxiliary\Build\vcvars32.bat" || exit /b 1
:ready
if not exist "..\build" mkdir "..\build"
cd /d "..\build"
set "C=cl /nologo /std:c++17 /DUNICODE /D_UNICODE /W4 /WX /utf-8 /EHsc /O2 /MT"
%C% /LD ..\src\bridge.cpp user32.lib /link /def:..\src\bridge.def /out:xinput1_3.dll || exit /b 1
%C% /LD ..\src\profiles.cpp /link /out:MojaveSense.dll || exit /b 1
%C% ..\src\tests.cpp || exit /b 1
.\tests.exe || exit /b 1
%C% ..\src\buttons.cpp || exit /b 1
%C% ..\src\banktool.cpp || exit /b 1
exit /b 0
:missing
echo Please install Visual Studio C++ x86 build tools and Windows 10 SDK.
exit /b 1
