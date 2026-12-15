@echo off
cd /d "%~dp0"
start "" WolfSP.exe +set dw_p03BrushOwnership 1 +set logfile 2 +exec p03-geometry.cfg
