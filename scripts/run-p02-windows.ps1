#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'Normal mode keeps AF16, detail LOD -0.25, independent lighting mode 3, universal clean UV and accepted cutout mips.'
Write-Host 'P02B Preliminary Clean Production: F2 HDR with atmosphere is default; F1/F3 reference. F12 current mode; console r_dwP02IndependentAlbedo 2 isolates shoulder (diagnostic clip).'
Write-Host 'If you see an artifact, press F12, toggle DXR with F4, and press F12 again from the same view. Restore DXR with F4.'
Write-Host 'With DXR on, make a few quick turns near a torch or door.'
Write-Host 'F8 saves, F9 reloads, F5 restarts the renderer, F10 switches full-screen mode.'
Write-Host 'F6 loads escape2, F7 returns to escape1. Repeat the map change and continue playing.'
Write-Host 'Capture stone, snow, metal, wood, NPC and foliage. No visual A/B switch. Capture stalls are diagnostic; evaluate normal play separately.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02B-Preliminary-CleanProduction -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
