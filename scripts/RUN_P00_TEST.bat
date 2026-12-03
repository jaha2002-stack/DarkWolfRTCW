@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if not exist "WolfSP.exe" (
    echo Extract this test pack into the Lab Release folder containing WolfSP.exe.
    goto failed
)
if not exist "main\dxr_lab_common.cfg" (
    echo Lab Release profiles are missing from the main folder.
    goto failed
)
for %%D in (OpenAL32.dll dxcompiler.dll dxil.dll sl.interposer.dll sl.common.dll) do (
    if not exist "%%D" (
        echo Missing %%D. Extract the Windows Lab Release and the updated P00 pack together.
        goto failed
    )
)

set "PSEXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
echo Test 1 of 2: DXR OFF. Press F12 in the game to capture your reference view.
echo Quit the game when finished.
"%PSEXE%" -NoProfile -ExecutionPolicy Bypass -File ".\collect-p00-windows.ps1" -GameRoot . -Profile p00-raster.cfg -Label T01-off
if errorlevel 1 goto failed

echo.
echo Test 2 of 2: DXR ON. Press F12 from the same view and check a moving shadow.
echo Press any key to start the second run.
pause >nul
"%PSEXE%" -NoProfile -ExecutionPolicy Bypass -File ".\collect-p00-windows.ps1" -GameRoot . -Profile p00-dxr.cfg -Label T01-on
if errorlevel 1 goto failed

echo.
echo Done. Send the two newest ZIP files from p00-results. They include F12 screenshots.
pause
popd
exit /b 0

:failed
echo.
echo A run did not finish cleanly. Send any new ZIP files from p00-results.
pause
popd
exit /b 1
