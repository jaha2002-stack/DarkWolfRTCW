#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
Remove-Item Env:DARKWOLF_P04A -ErrorAction SilentlyContinue
Write-Host 'P05 ULA.05 diagnostics. Start OFF. F1 P04U, F2 native points, F7 Escape1, F8 Factory, F9 Dig, F12 capture. Exit normally for evidence ZIP.'
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile ula05.cfg -Label ULA05 -OutputRoot (Join-Path $root 'ula05-results') -Telemetry -AssetInventory -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }
