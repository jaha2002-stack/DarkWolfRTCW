#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
Write-Host 'P03D.1.1: F1 protected P03C; F6 legacy P03D.1 raw BSP budget; F2 optimized RT budget. F3 orange = supplemental RT blocker in F2. Accepted F11 smoke active from launch; F10 reference only. Each restarts renderer automatically. F3 diagnostic, F4 normal, F5 save unchanged, F7 Escape1, F8 Factory, F9 Forest, F12 screenshot. Exit normally for evidence ZIP.'
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile p03-geometry.cfg -Label P03D11-Brush-Budget-Optimization -OutputRoot (Join-Path $root 'p03-results') -Telemetry -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }
