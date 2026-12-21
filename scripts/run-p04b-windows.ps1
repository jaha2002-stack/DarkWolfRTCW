#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
$env:DARKWOLF_P04A='1'
Write-Host 'P04F.1 F2 normal + audit (default), F1 normal without sampling, F3 materials, F4 material IDs + channels, water, lighting and timed shadow probes, F2 back to normal. F7 Escape1 F8 Factory F9 Dig F6 Chateau F10 Forest F12 screenshot. Exit normally for p04-results ZIP.'
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile p04b.cfg -Label P04F1-Coverage -OutputRoot (Join-Path $root 'p04-results') -Telemetry -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }
