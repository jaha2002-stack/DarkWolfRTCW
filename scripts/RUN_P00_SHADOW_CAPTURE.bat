@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if not exist "WolfSP.exe" goto missing
if not exist "collect-p00-windows.ps1" goto missing
if not exist "main\dxr_lab_common.cfg" goto missing

echo P00 shadow capture. Keep the camera still until the usual view returns.
echo F8: capture the closed door. F9: capture the open door.
echo Optional at torch: F6 mask, F7 blockers, F12 screenshot, F5 normal.
echo Quit the game to save the results.
set "PSEXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
set "DARKWOLF_P00_DRED=1"
"%PSEXE%" -NoProfile -ExecutionPolicy Bypass -File ".\collect-p00-windows.ps1" -GameRoot . -Profile p00-shadow-capture.cfg -Label T03-shadow-capture
set "RUN_RESULT=%ERRORLEVEL%"
echo.
echo Send the newest T03-shadow-capture ZIP from p00-results.
pause
popd
exit /b %RUN_RESULT%

:missing
echo Extract this ZIP into the same Lab folder used for the successful DXR ON run.
pause
popd
exit /b 1
