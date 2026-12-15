#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
Write-Host 'P03B.2: F1 P02; F6 P03B.1; F2 P03B.2. F10 original smoke; F11 extended black smoke. Each restarts renderer automatically. F3 diagnostic, F4 normal, F5 save unchanged, F7 Escape1, F8 Factory, F9 Forest, F12 screenshot. Exit normally for evidence ZIP.'
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile p03-geometry.cfg -Label P03B2-Coverage-Smoke -OutputRoot (Join-Path $root 'p03-results') -Telemetry -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }
