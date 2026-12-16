@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "DARKWOLF_DEF005_LEGACY="
set "DARKWOLF_P01_TELEMETRY="
set "DARKWOLF_P01_REPLAY="
set "DARKWOLF_P02_SOAK="
set "DARKWOLF_P02_HANG_LOG="
set "DARKWOLF_P00_DRED="
set "DARKWOLF_P01_GPU_VALIDATION="
"%CD%\WolfSP.exe" +set fs_basepath "%CD%\." +set fs_homepath "%CD%\DarkWolf_P03D11_Home" +set dw_p03Offscreen 2 +set developer 0 +set logfile 0 +set cg_dwSmokeTrace 0
exit /b %errorlevel%
