@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if not exist "WolfSP.exe" (
    echo Run this launcher from the extracted Lab Release folder.
    pause
    popd
    exit /b 1
)
set "DARKWOLF_P00_DRED=1"
echo P00 DXR ON diagnostics. If an error dialog appears, close it to finish collection.
set "PSEXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
"%PSEXE%" -NoProfile -ExecutionPolicy Bypass -File ".\collect-p00-windows.ps1" -GameRoot . -Profile p00-dxr.cfg -Label T01-on-dred
set "RUN_RESULT=%ERRORLEVEL%"
echo.
echo Send the newest T01-on-dred ZIP from p00-results.
pause
popd
exit /b %RUN_RESULT%
