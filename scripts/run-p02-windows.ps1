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
$label = 'P02B-9B-GPUSyncFramePacing'
Write-Host 'F1 previous F4 (9A); F2 defer unused AS builds; F3 same-queue raster handoff; F4 both. All modes preserve 9A F4 and full stationary lights. Same Factory combat save, compare motion and FPS. F5 save, F12 capture. No promotion.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label $label -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
