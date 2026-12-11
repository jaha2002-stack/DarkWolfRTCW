#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
Write-Host 'P02B.7C: F1 original geometry; F2 matched coplanar backface suppression (default). F3 automatic A/B/A; wait until P02B7C_COMPARE_DONE.'
Write-Host 'Escape1 bed: compare F1 and F2 while moving slowly beneath and above the bed. Check no holes, no loss of grid and no pattern interference.'
Write-Host 'F4 toggles DXR independently; F12 native-resolution capture. Restore DXR and F2 after testing.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label P02B-7C-CoplanarOwnership -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
