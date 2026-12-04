#Requires -Version 5.1
[CmdletBinding()]
param([switch]$Diagnostics)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Get-Percentile([double[]]$Sorted, [double]$Fraction) {
    $Sorted[[Math]::Max(0, [int][Math]::Ceiling($Sorted.Count * $Fraction) - 1)]
}

function Read-RunSummary([string]$Evidence, [string]$Mode, [int]$Repeat) {
    $runDir = (Get-ChildItem -LiteralPath $Evidence -Directory | Select-Object -First 1).FullName
    $data = @(Import-Csv -LiteralPath (Join-Path $runDir 'evidence/timings.csv') |
        Where-Object { $_.replay -eq '1' })
    $log = Get-ChildItem -LiteralPath (Join-Path $runDir 'evidence') -Filter '*.log' -File |
        Select-String -Pattern '^\d+ frames,\s+[\d.]+ seconds:\s+[\d.]+ fps'
    $frames = @($data | Where-Object { $_.metric -eq 'frame_ms' })
    if (!$log -or $frames.Count -lt 180) {
        throw "$Mode repeat $Repeat did not complete a timed demo with at least 180 frame samples."
    }

    # Trim the first 60 rendered frames of replay in each repeat.
    [uint64]$start = $frames[60].wall_ms
    $measured = @($data | Where-Object { [uint64]$_.wall_ms -ge $start })
    $metrics = [ordered]@{}
    foreach ($group in ($measured | Group-Object metric)) {
        [double[]]$values = @($group.Group | ForEach-Object {
            [double]::Parse($_.value, [Globalization.CultureInfo]::InvariantCulture)
        } | Sort-Object)
        $metrics[$group.Name] = [ordered]@{
            samples = $values.Count
            median = Get-Percentile $values 0.50
            p95 = Get-Percentile $values 0.95
            p99 = Get-Percentile $values 0.99
            max = $values[-1]
        }
        if ($group.Name -eq 'frame_ms') {
            $tail = [int][Math]::Ceiling($values.Count / 100.0)
            $slowFrameMean = ($values | Select-Object -Last $tail | Measure-Object -Average).Average
            $metrics[$group.Name]['onePercentLowFps'] = 1000.0 / $slowFrameMean
        }
    }
    if (!$metrics.Contains('gpu_frame_queue_ms') -or
        ($Mode -eq 'DXR' -and !$metrics.Contains('gpu_dispatch_ms')) -or
        ($Mode -eq 'Raster' -and $metrics.Contains('gpu_dispatch_ms'))) {
        throw "$Mode repeat $Repeat has unexpected or missing GPU timing records."
    }
    [ordered]@{ mode = $Mode; repeat = $Repeat; warmupFrames = 60; metrics = $metrics }
}

$root = $PSScriptRoot
$results = Join-Path $root 'p01-results'
$stamp = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ')
$session = Join-Path $results "$stamp-P01"
$bundle = Join-Path $session 'evidence'
$null = New-Item -ItemType Directory -Path $bundle -Force
$collector = Join-Path $root 'collect-test-windows.ps1'
$replay = Join-Path $results 'p01route.dm_49'
$summary = @()
$errorText = $null
try {
    if ($Diagnostics) {
        $exe = if (Test-Path -LiteralPath (Join-Path $root 'WolfSP_d.exe')) { 'WolfSP_d.exe' } else { 'WolfSP.exe' }
        & $collector -GameRoot $root -Executable $exe -Profile p01-diagnostics.cfg -Label P01-Diagnostics -OutputRoot (Join-Path $session 'Diagnostics') -Telemetry -GpuValidation
    }
    else {
        if (!(Test-Path -LiteralPath $replay -PathType Leaf)) {
            Write-Host 'In escape1, go to the torch or door scene. Press F8, play for 30-45 seconds, then press F9.'
            $recording = Join-Path $session 'Record'
            & $collector -GameRoot $root -Profile p01-record.cfg -Label P01-Record -OutputRoot $recording -CaptureDemo
            $recordingDir = (Get-ChildItem -LiteralPath $recording -Directory | Select-Object -First 1).FullName
            $demo = Join-Path $recordingDir 'evidence/p01route.dm_49'
            if (!(Test-Path -LiteralPath $demo -PathType Leaf)) {
                throw 'No route was recorded. Press F8 once in the scene and F9 after the route.'
            }
            Copy-Item -LiteralPath $demo -Destination $replay
        }

        for ($repeat = 1; $repeat -le 3; $repeat++) {
            $modes = if ($repeat % 2) { 'Raster', 'DXR' } else { 'DXR', 'Raster' }
            foreach ($mode in $modes) {
                $label = "$mode-$repeat"
                Write-Host "P01 replay $repeat/3 ($mode). The game window closes automatically."
                $output = Join-Path $session $label
                & $collector -GameRoot $root -Profile "p01-$($mode.ToLowerInvariant()).cfg" -Label $label -OutputRoot $output -DemoPath $replay -Telemetry -TimeoutSeconds 180
                $summary += Read-RunSummary $output $mode $repeat
            }
        }
    }
}
catch {
    $errorText = $_.Exception.Message
    Write-Warning $errorText
}
finally {
    $runArchives = @(Get-ChildItem -LiteralPath $session -Filter '*.zip' -File -Recurse |
        Where-Object { $_.DirectoryName -ne $bundle })
    $runArchives | Copy-Item -Destination $bundle
    $comparison = $null
    if ($summary.Count -eq 6) {
        $rasterMedians = @($summary | Where-Object { $_.mode -eq 'Raster' } |
            ForEach-Object { $_.metrics.frame_ms.median } | Sort-Object)
        $dxrMedians = @($summary | Where-Object { $_.mode -eq 'DXR' } |
            ForEach-Object { $_.metrics.frame_ms.median } | Sort-Object)
        $comparison = [ordered]@{
            rasterMedianFrameMs = $rasterMedians[1]
            dxrMedianFrameMs = $dxrMedians[1]
            dxrMinusRasterMs = $dxrMedians[1] - $rasterMedians[1]
        }
    }
    [ordered]@{
        status = if ($errorText) { 'incomplete' } else { 'complete' }
        diagnostics = $Diagnostics.IsPresent
        error = $errorText
        runs = $summary
        comparison = $comparison
    } | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $bundle 'summary.json') -Encoding utf8
    $archive = "$session.zip"
    Compress-Archive -Path (Join-Path $bundle '*') -DestinationPath $archive
    Write-Host "Send this ZIP: $archive"
}

if ($errorText) {
    exit 1
}
