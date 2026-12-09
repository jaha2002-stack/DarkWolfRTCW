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
Write-Host 'V2.8.6: F1 OFF, F2 unchanged Edge Span AA. F3 runs seven automatic uncapped blocks A/B/A/B/A/B/A, with final TGA captures and restores 75 FPS. Stay still until BENCH_DONE. KP_PLUS switches to 1080p fullscreen; KP_MINUS to 720p. Repeat F3 at same view after restart.'
Write-Host 'If you see an artifact, press F12, toggle DXR with F4, and press F12 again from the same view. Restore DXR with F4.'
Write-Host 'With DXR on, make a few quick turns near a torch or door.'
Write-Host 'F8 saves, F9 reloads, F5 restarts the renderer, F10 switches full-screen mode.'
Write-Host 'F6 loads escape2, F7 returns to escape1. Repeat the map change and continue playing.'
Write-Host 'Short comparison only. No soak required. Quit normally after both resolutions to collect one ZIP.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02A-V286-AAResolutionBenchmark -OutputRoot $output -Telemetry -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
