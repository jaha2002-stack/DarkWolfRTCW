#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
Remove-Item Env:DARKWOLF_P04A -ErrorAction SilentlyContinue
Write-Host 'ULA.01 Factory F2 snapshot. F1 legacy. F4 stationary 48s A/B including final 12s uncapped VSync off, restores 75. F2 stops. F9 Dig. Exit for ZIP.'
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile ula01.cfg -Label ULA01 -OutputRoot (Join-Path $root 'ula-results') -Telemetry -AssetInventory -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }
