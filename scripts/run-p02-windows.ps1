#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'Accepted fixed-offset lighting and material-aware specular remain ON; RT shadows OFF. F1/F2/F3 now compare texture LOD only.'
Write-Host 'V2.3: clean UV and AF16 in every mode. F1 accepted reference bias 0 (default), F2 detail -0.25, F3 stability +0.25. Compare identical near/far/oblique views and repeated snow route; no restart needed. Geometry edge AA and briefing defect deferred.'
Write-Host 'If you see an artifact, press F12, toggle DXR with F4, and press F12 again from the same view. Restore DXR with F4.'
Write-Host 'With DXR on, make a few quick turns near a torch or door.'
Write-Host 'F8 saves, F9 reloads, F5 restarts the renderer, F10 switches full-screen mode.'
Write-Host 'F6 loads escape2, F7 returns to escape1. Repeat the map change and continue playing.'
Write-Host 'Release: play 30 to 60 minutes for T10. Quit normally to finish collecting the ZIP.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02A-V23-TextureLOD -OutputRoot $output -Telemetry -SoakTelemetry -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
