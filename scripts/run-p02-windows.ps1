#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'P02B.7D: accepted 7C, AA, HDR compute and VSync ON in every profile.'
Write-Host 'F1 cap75/build2; F2 VSync only/build2; F3 cap75/build1; F4 VSync only/build1. F6 Forest, F7 Escape1.'
Write-Host 'On each map in each profile: stand still 10s then walk/turn 10s. No captures during timing. F12 optional afterward. Return F1 before exit.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02B-7D-FramePacing -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
