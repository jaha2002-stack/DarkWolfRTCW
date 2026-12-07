#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'P02A V1.3.3 Clean Visual Baseline candidate: accepted fixed offset is default; F2/F3 restore it. F1 is V1.3 reference only. Material-aware specular stays ON. RT shadows remain OFF.'
Write-Host 'V2.1: native opaque mip chains ON. Compare r_dxrTextureMips 0 and 1 followed by vid_restart. Keep the same resolution and texture pack. Known briefing side-bar defect is deferred.'
Write-Host 'If you see an artifact, press F12, toggle DXR with F4, and press F12 again from the same view. Restore DXR with F4.'
Write-Host 'With DXR on, make a few quick turns near a torch or door.'
Write-Host 'F8 saves, F9 reloads, F5 restarts the renderer, F10 switches full-screen mode.'
Write-Host 'F6 loads escape2, F7 returns to escape1. Repeat the map change and continue playing.'
Write-Host 'Release: play 30 to 60 minutes for T10. Quit normally to finish collecting the ZIP.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02A-V21-NativeTextureMips -OutputRoot $output -Telemetry -SoakTelemetry -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
