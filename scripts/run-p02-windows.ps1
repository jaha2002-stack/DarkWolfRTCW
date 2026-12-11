#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'P02B.7A: F1 accepted HDR/AA/LOD; F2 neutral LOD only; F3 AA off only (diagnostic). F4 toggles DXR; restore it after testing.'
Write-Host 'For each defect view: press F1, observe stationary then move slowly; repeat F2 and F3. Restore F1. F12 captures current native-resolution final image.'
Write-Host 'Keypad Enter: optional seven-phase uncapped LOD benchmark. Hold camera until P02B7A_BENCH_DONE.'
Write-Host 'Escape1 start floor and grille bed, Forest start ground and weapon; keep screenshots and note which mode changes the issue. Do not judge stutter during screenshot readback.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02B-7A-TemporalAliasIsolation -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
