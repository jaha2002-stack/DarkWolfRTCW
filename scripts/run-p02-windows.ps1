#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
$label = 'P02B-7J-GlossSamplingStability'
Write-Host 'F1 reference, F2 base+environment, F3 base only, F4 environment only. AA always 1. F5 save. F12 capture; quit for ZIP.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label $label -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
