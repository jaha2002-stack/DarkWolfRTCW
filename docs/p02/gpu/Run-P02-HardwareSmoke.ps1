#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$BuildZip,
    [string]$GameDataRoot,
    [string]$OutputRoot = (Join-Path (Get-Location) 'p02-hardware-results'),
    [switch]$VerifyOnly
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ($env:OS -ne 'Windows_NT' -or ![Environment]::Is64BitProcess) {
    throw 'Run this kit in a 64-bit PowerShell session on Windows.'
}

$commit = '86e81253d39b36cce4ac54b6777fa86a476516e8'
$expectedHash = '6d3edc46aa0d466d3611bc4446a29fd32f86daf48d8d50c64eec4cd245a26c9a'
$null = New-Item -ItemType Directory -Path $OutputRoot -Force
$run = Join-Path (Resolve-Path -LiteralPath $OutputRoot).Path ([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ') + '-P02-HardwareSmoke')
$evidence = Join-Path $run 'evidence'
$game = Join-Path $run 'build'
$runtimeResults = Join-Path $run 'runtime'
$null = New-Item -ItemType Directory -Path $evidence

$report = [ordered]@{
    commit = $commit
    runId = '47627382800'
    artifactId = '15978317613'
    verifyOnly = $VerifyOnly.IsPresent
    package = 'NOT RUN'
    hardwarePreflight = 'NOT RUN'
    dispatch = 'NOT RUN'
    automaticCollection = 'NOT RUN'
    t01Visual = 'NOT RUN'
    t07 = 'NOT RUN'
    t08 = 'NOT RUN'
    t10 = 'NOT RUN'
    error = $null
}

try {
    $report.package = 'FAIL'
    $hash = (Get-FileHash -LiteralPath $BuildZip -Algorithm SHA256).Hash.ToLowerInvariant()
    $report.buildZipSha256 = $hash
    if ($hash -ne $expectedHash) { throw "Unexpected SHA-256 for the original Release ZIP: $hash" }
    Expand-Archive -LiteralPath $BuildZip -DestinationPath $game

    $manifestPath = Join-Path $game 'BUILD-MANIFEST.json'
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    if ($manifest.commit -ne $commit -or $manifest.stage -ne 'P02' -or
        $manifest.architecture -ne 'x64' -or $manifest.configuration -ne 'Release') {
        throw 'Unexpected build manifest for Windows x64 Release.'
    }
    $checksums = Join-Path $game 'SHA256SUMS.txt'
    foreach ($line in Get-Content -LiteralPath $checksums) {
        if ($line -notmatch '^([a-f0-9]{64})  (.+)$') { throw 'Invalid build checksum entry.' }
        $relative = $Matches[2]
        if ([IO.Path]::IsPathRooted($relative) -or $relative -match '(^|[/\\])\.\.([/\\]|$)') {
            throw "Invalid package path: $relative"
        }
        if ((Get-FileHash -LiteralPath (Join-Path $game $relative)).Hash -ne $Matches[1]) {
            throw "Package file failed SHA-256 verification: $relative"
        }
    }
    Copy-Item -LiteralPath $manifestPath, $checksums -Destination $evidence
    $report.package = 'PASS'

    if (!$VerifyOnly) {
        $report.hardwarePreflight = 'FAIL'
        $probe = Join-Path $PSScriptRoot 'dxr-probe.exe'
        $adaptersPath = Join-Path $evidence 'dxgi-adapters.csv'
        & $probe | Set-Content -LiteralPath $adaptersPath -Encoding ascii
        if ($LASTEXITCODE -ne 0) { throw "DXGI probe failed with exit code $LASTEXITCODE." }

        $adapters = @(Import-Csv -LiteralPath $adaptersPath | Where-Object {
            $_.software -eq '0' -and $_.vendorId -ne '1414' -and $_.deviceHr -eq '00000000' -and
            $_.featureHr -eq '00000000' -and [int]$_.dxrTier -ge 10
        })
        Get-CimInstance Win32_VideoController | Select-Object Name, PNPDeviceID, DriverVersion, Status |
            ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $evidence 'video-controllers.json') -Encoding utf8
        if (!$adapters.Count) { throw 'This Windows session exposes no non-software DXR Tier 1.0+ adapter.' }
        $report.hardwarePreflight = 'PASS'
        if (!$GameDataRoot) { throw 'Specify the directory containing the original RTCW PK3 files.' }
        $data = @(Get-ChildItem -LiteralPath $GameDataRoot -Filter '*.pk3' -File)
        if (!$data.Count) { throw 'The original RTCW PK3 files were not found.' }
        Copy-Item -LiteralPath $data.FullName -Destination (Join-Path $game 'main')

        $report.dispatch = 'FAIL'
        $report.automaticCollection = 'FAIL'
        $collectorError = $null
        try {
            & (Join-Path $PSScriptRoot 'collect-p00-windows.ps1') -GameRoot $game `
                -Executable WolfSP.exe -Profile p02-stability.cfg -Label P02-Smoke -OutputRoot $runtimeResults `
                -Telemetry -SoakTelemetry -HangDiagnostics -Dred -StopAfterSeconds 90
        }
        catch { $collectorError = $_.Exception.Message }

        $runtimeZip = @(Get-ChildItem -LiteralPath $runtimeResults -Filter '*.zip' -File -ErrorAction SilentlyContinue)
        if ($runtimeZip.Count -ne 1) { throw "The collector did not emit one evidence ZIP. $collectorError" }
        $runtimeEvidence = Join-Path $evidence 'runtime'
        Expand-Archive -LiteralPath $runtimeZip[0].FullName -DestinationPath $runtimeEvidence
        $summary = Get-Content -LiteralPath (Join-Path $runtimeEvidence 'run.json') -Raw | ConvertFrom-Json
        $report.runtime = $summary
        if ($collectorError -or $summary.exitCode -ne 0 -or $summary.timedOut -or !$summary.plannedStop -or !$summary.engineLogs) {
            throw "The scripted game exit or collection did not complete. $collectorError"
        }
        $report.automaticCollection = 'PASS'

        $logs = Get-ChildItem -LiteralPath $runtimeEvidence -Filter '*console*.log' -File
        $log = ($logs | Get-Content -Raw) -join "`n"
        $submissions = [regex]::Matches($log, '(?im)^P02_DXR_SUBMIT frame=\d+ fence=[1-9]\d* adapter=([a-f0-9]{8}:[a-f0-9]{8})')
        if (!$submissions.Count -or $log -notmatch '(?m)^P00 DXR first dispatch: [1-9]\d*x[1-9]\d*' -or
            $log -notmatch '(?m)^P01_FRAME .* hresult=0x00000000') {
            throw 'First dispatch, DXR submission, or successful Present is missing.'
        }
        $luids = @($submissions | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
        $report.dispatchLuids = $luids
        foreach ($luid in $luids) {
            if ($luid -notin $adapters.luid) { throw "Submission used an unverified adapter: $luid" }
        }

        $timings = Join-Path $runtimeEvidence 'timings.csv'
        $counts = @{ gpu_dispatch_ms = 0; frame_ms = 0 }
        Import-Csv -LiteralPath $timings | ForEach-Object {
            if ($counts.ContainsKey($_.metric) -and [double]::Parse($_.value, [Globalization.CultureInfo]::InvariantCulture) -gt 0) {
                $counts[$_.metric]++
            }
        }
        $report.timingSamples = $counts
        if (!$counts.gpu_dispatch_ms -or !$counts.frame_ms) { throw 'No completed GPU dispatch and frame timing samples.' }

        $start = [DateTimeOffset]::Parse($summary.startUtc).LocalDateTime
        $finish = [DateTimeOffset]::Parse($summary.finishUtc).LocalDateTime
        $displayEvents = @(Get-WinEvent -FilterHashtable @{
            LogName = 'System'; ProviderName = 'Display'; Id = 4101; StartTime = $start; EndTime = $finish
        } -ErrorAction SilentlyContinue | Select-Object TimeCreated, Id, ProviderName, Message)
        ConvertTo-Json -InputObject $displayEvents -Depth 3 |
            Set-Content -LiteralPath (Join-Path $evidence 'display-reset-events.json') -Encoding utf8

        if ($displayEvents.Count -or $log -match '(?im)^P01_FALLBACK\b|^P01_FRAME .*hresult=0x887A000[567]|0x887A000[567]|QD3D12 Fatal') {
            throw 'The run reported a renderer fallback, driver reset, or device error.'
        }
        $report.dispatch = 'PASS'
    }
}
catch {
    $report.error = $_.Exception.Message
    Write-Warning $report.error
}
finally {
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $evidence 'status.json') -Encoding utf8
    Compress-Archive -Path (Join-Path $evidence '*') -DestinationPath "$run.zip"
    Write-Output "Evidence: $run.zip"
}

if ($report.error) { exit 1 }
