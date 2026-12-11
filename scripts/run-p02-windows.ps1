#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'P02B.7E: F1 reference; F2 local clock only; F3 diagnostic bob/idle off; F4 raster; F5 AA off. Accepted 7C always ON.'
Write-Host 'F6 Forest, F7 Escape1. For each mode stand still 5s and walk/turn 5s. Compare world and weapon independently. F5 optional if F1-F4 unchanged.'
Write-Host 'F12 optional capture; return F1 before quit. F3-F5 are diagnostic, not production visual changes.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02B-7E-CameraClockMotion -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
