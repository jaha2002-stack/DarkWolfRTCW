@echo off
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /O2 scripts\test-p02b-upload-audit.cpp /Fo"%TEMP%\dw-upload-audit.obj" /Fe"%TEMP%\dw-upload-audit.exe"
if errorlevel 1 exit /b 1
"%TEMP%\dw-upload-audit.exe"
exit /b %errorlevel%
