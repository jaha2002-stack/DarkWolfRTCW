#Requires -Version 5.1
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = $PSScriptRoot
$output = Join-Path $root 'p02-results'
$exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
$validation = $exe -eq 'WolfSP_d.exe'
$legacy = $env:DARKWOLF_DEF005_LEGACY -eq '1'
$label = if ($legacy) { 'DEF005-Legacy' } else { 'DEF005-Pooled' }
Write-Host "DEF005 BLAS mode: $label"
Write-Host 'Escape1 automatic/F7, F6 SFM, F8 Norway. Repeat identical map loading sequence in both modes. F12 captures. Quit to collect archive.'
try {
    & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable $exe `
        -Profile p02-stability.cfg -Label $label -OutputRoot $output -Telemetry -PersistResolution -HangDiagnostics -Dred -GpuValidation:$validation -TimeoutSeconds 3600
}
catch {
    Write-Warning $_.Exception.Message
    exit 1
}
