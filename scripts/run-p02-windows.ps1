#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'P02B.7B: F1 accepted reference; F2 cutout-only AF16; F3 isolated cutout depth bias. All keep original HDR/AA/opaque LOD.'
Write-Host 'Under Escape1 bed compare F1/F2/F3 with slow camera motion. F4 DXR off/on is an independent test; restore DXR.'
Write-Host 'Forest: stand still 10 seconds without captures, then walk and turn. Record whether motion affects world/weapon and whether DXR off changes it.'
Write-Host 'F12 full-size image. KP_ENTER optional AF benchmark. Wait until P02B7B_BENCH_DONE.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02B-7B-CutoutDepthStability -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
