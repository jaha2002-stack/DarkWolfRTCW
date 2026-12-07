#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'Both modes keep AF16, detail LOD -0.25, independent lighting mode 3 (accepted V2.3.2 F2) and RT shadows OFF.'
Write-Host 'V2.5: F2 accepted universal clean sampling is default. Texture audit records actual TGA/JPEG decode, upload format and resident GPU format. No visual algorithm changes. Inspect posters and play escape1/escape2, quit normally and return logs. F1 remains world-only comparison.'
Write-Host 'If you see an artifact, press F12, toggle DXR with F4, and press F12 again from the same view. Restore DXR with F4.'
Write-Host 'With DXR on, make a few quick turns near a torch or door.'
Write-Host 'F8 saves, F9 reloads, F5 restarts the renderer, F10 switches full-screen mode.'
Write-Host 'F6 loads escape2, F7 returns to escape1. Repeat the map change and continue playing.'
Write-Host 'Release: play 30 to 60 minutes for T10. Quit normally to finish collecting the ZIP.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02A-V25-FormatAudit -OutputRoot $output -Telemetry -SoakTelemetry -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
