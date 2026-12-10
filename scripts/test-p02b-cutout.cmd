@echo off
setlocal
set "VSROOT="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /O2 scripts\test-p02b-cutout.cpp /Fo"%TEMP%\dw-cutout-test.obj" /Fe"%TEMP%\dw-cutout-test.exe"
if errorlevel 1 exit /b 1
"%TEMP%\dw-cutout-test.exe"
exit /b %errorlevel%
