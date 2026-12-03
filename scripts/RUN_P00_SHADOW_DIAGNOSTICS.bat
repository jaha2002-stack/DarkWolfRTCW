@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
echo P00 shadows - F5 composite, F6 mask, F7 blocker types, F8 pre-blend RT, F12 screenshot.
set "PSEXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
"%PSEXE%" -NoProfile -ExecutionPolicy Bypass -File ".\collect-p00-windows.ps1" -GameRoot . -Profile p00-shadows.cfg -Label P00-shadows
set "RUN_RESULT=%ERRORLEVEL%"
echo.
echo Send the newest P00-shadows ZIP from p00-results.
pause
popd
exit /b %RUN_RESULT%
