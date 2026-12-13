@echo off
setlocal EnableExtensions DisableDelayedExpansion
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0run-p01-windows.ps1" -Diagnostics
set "RUN_RESULT=%ERRORLEVEL%"
pause
exit /b %RUN_RESULT%
