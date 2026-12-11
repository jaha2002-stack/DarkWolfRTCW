#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'P02B.7F: F1 previous server box; F2 original RTCW capsule (default). Same client prediction, HDR, AA, DXR and accepted 7C in both.'
Write-Host 'Escape1: stand at the same problematic floor position, F1 10s, F2 10s without touching controls. Then walk/turn in F2.'
Write-Host 'If F2 removes jitter, F6 Forest: confirm stand/walk and normal collisions. Return F2. Send complete archive.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02B-7F-PlayerCollisionParity -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
