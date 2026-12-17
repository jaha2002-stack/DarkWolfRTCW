#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
Write-Host 'P03D.2.3 F2 adaptive RT budget (default), F6 preliminary Clean P03D.2.2, F1 P03C. F3 pink NPC blockers, F4 normal. F5 save unchanged. F7 Escape1, F8 Factory, F9 Forest. Exit normally for evidence ZIP.'
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile p03-geometry.cfg -Label P03D23-Adaptive-Budget -OutputRoot (Join-Path $root 'p03-results') -Telemetry -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }
