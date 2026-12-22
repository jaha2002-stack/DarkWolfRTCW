#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
Remove-Item Env:DARKWOLF_P04A -ErrorAction SilentlyContinue
Write-Host 'ULA.03D. F2 bounded world visibility and guarded HDR. Initial VFS scan at map load. F2 clustered, F3 validation + markers, F4 full loop, F6 arm Panzerfaust, F8 Factory, F9 Dig, F12 screenshot. Exit for ZIP.'
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile ula03d.cfg -Label ULA03D -OutputRoot (Join-Path $root 'ula03d-results') -Telemetry -AssetInventory -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }
