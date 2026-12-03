@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
echo P00 shadow comparison. F8: closed door. F9: open door. Keep the camera still during capture.
set "PSEXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
"%PSEXE%" -NoProfile -ExecutionPolicy Bypass -File ".\collect-p00-windows.ps1" -GameRoot . -Profile p00-shadow-composite.cfg -Label P00-shadow-composite
set "RUN_RESULT=%ERRORLEVEL%"
echo.
echo Send the newest P00-shadow-composite ZIP from p00-results.
pause
popd
exit /b %RUN_RESULT%
