#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$GameRoot,

    [Parameter(Mandatory)]
    [ValidatePattern('^[a-zA-Z0-9_][a-zA-Z0-9_.-]*\.cfg$')]
    [string]$Profile,

    [Parameter(Mandatory)]
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9_-]*$')]
    [string]$Label,

    [string]$SavePath,

    [string]$OutputRoot = (Join-Path (Get-Location) 'p00-results')
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ($env:OS -ne 'Windows_NT') {
    throw 'The P00 runtime collector requires Windows.'
}

$root = (Resolve-Path -LiteralPath $GameRoot).Path
$exe = Join-Path $root 'WolfSP.exe'
$main = Join-Path $root 'main'
$cfg = Join-Path $main $Profile
foreach ($path in @($exe, $cfg)) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Required file not found: $path"
    }
}
$pk3 = @(Get-ChildItem -LiteralPath $main -Filter '*.pk3' -File)
if ($pk3.Count -eq 0) {
    throw "No RTCW PK3 files in $main. Supply the data from your own installation."
}

# OpenAL and Streamline use the shared Microsoft Visual C++ runtime.
$system32 = Join-Path $env:windir 'System32'
$missingRuntime = @(
    foreach ($dll in @('MSVCP140.dll', 'MSVCP140_ATOMIC_WAIT.dll', 'VCRUNTIME140.dll', 'VCRUNTIME140_1.dll')) {
        if (!(Test-Path -LiteralPath (Join-Path $root $dll) -PathType Leaf) -and
            !(Test-Path -LiteralPath (Join-Path $system32 $dll) -PathType Leaf)) {
            $dll
        }
    }
)
if ($missingRuntime.Count -gt 0) {
    throw "Microsoft Visual C++ x64 runtime is missing ($($missingRuntime -join ', ')). Install it from https://aka.ms/vc14/vc_redist.x64.exe and rerun."
}
if ($SavePath) {
    $save = Get-Item -LiteralPath $SavePath
    if ($save.PSIsContainer -or $save.Extension -ne '.svg') {
        throw 'SavePath must point to an RTCW .svg save file.'
    }
}

$null = New-Item -ItemType Directory -Path $OutputRoot -Force
$stamp = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ')
$run = Join-Path (Resolve-Path -LiteralPath $OutputRoot).Path "$stamp-$Label"
$homePath = Join-Path $run 'game-home'
$evidence = Join-Path $run 'evidence'
$null = New-Item -ItemType Directory -Path $homePath, $evidence
Copy-Item -LiteralPath $cfg -Destination $evidence
if ($SavePath) {
    $saveDir = Join-Path $homePath 'main/save'
    $null = New-Item -ItemType Directory -Path $saveDir -Force
    Copy-Item -LiteralPath $save.FullName -Destination (Join-Path $saveDir 'p00start.svg')
    '{0}  p00start.svg' -f (Get-FileHash -LiteralPath $save.FullName -Algorithm SHA256).Hash.ToLowerInvariant() |
        Set-Content -LiteralPath (Join-Path $evidence 'SAVE_SHA256.txt') -Encoding utf8
}

$common = Join-Path $main 'dxr_lab_common.cfg'
$files = @(Get-Item -LiteralPath $exe, $cfg, $common) + $pk3 +
    @(Get-ChildItem -LiteralPath $root, $main -Filter '*.dll' -File)
if ($Profile -eq 'p00-shadows.cfg') {
    $baseline = Join-Path $main 'p00-dxr.cfg'
    Copy-Item -LiteralPath $baseline -Destination $evidence
    $files += Get-Item -LiteralPath $baseline
}
$rootPrefixLength = $root.TrimEnd([IO.Path]::DirectorySeparatorChar).Length + 1
$files | Sort-Object FullName | ForEach-Object {
    $relative = $_.FullName.Substring($rootPrefixLength)
    '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant(), $relative
} | Set-Content -LiteralPath (Join-Path $evidence 'SHA256SUMS.txt') -Encoding utf8

$hardware = [ordered]@{
    os = Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version, BuildNumber
    cpu = Get-CimInstance Win32_Processor | Select-Object Name, NumberOfCores, NumberOfLogicalProcessors
    ramBytes = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
    videoControllers = @(Get-CimInstance Win32_VideoController |
        Select-Object Name, DriverVersion, AdapterRAM, CurrentHorizontalResolution, CurrentVerticalResolution)
    powerPlan = (& powercfg.exe /getactivescheme | Out-String).Trim()
}
$hardware | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $evidence 'machine.json') -Encoding utf8

$launch = [Diagnostics.ProcessStartInfo]::new()
$launch.FileName = $exe
$launch.WorkingDirectory = $root
$launch.UseShellExecute = $false
# A fresh home directory prevents archived cvars and prior logs leaking between runs.
# WolfSP reads the raw WinMain command line. Avoid a backslash before a closing quote.
$basePath = Join-Path $root '.'
$launch.Arguments =
    '+set fs_basepath "{0}" +set fs_homepath "{1}" +exec {2} +set developer 1 +set logfile 2' -f $basePath, $homePath, $Profile

$started = [DateTime]::UtcNow
$exitCode = $null
try {
    $game = [Diagnostics.Process]::Start($launch)
    try {
        $game.WaitForExit()
        $exitCode = $game.ExitCode
    }
    finally {
        $game.Dispose()
    }
}
finally {
    $logFolders = @($homePath, (Join-Path $homePath 'main'), $root, $main)
    $copied = 0
    foreach ($folder in $logFolders) {
        if (!(Test-Path -LiteralPath $folder -PathType Container)) { continue }
        foreach ($file in Get-ChildItem -LiteralPath $folder -File |
            Where-Object { $_.Name -match '^(qconsole|rtcwconsole).*\.log$' -and $_.LastWriteTimeUtc -ge $started }) {
            $copied += 1
            Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $evidence "$copied-$($file.Name)")
        }
    }

    $screenshots = Join-Path $homePath 'main/screenshots'
    if (Test-Path -LiteralPath $screenshots -PathType Container) {
        Copy-Item -LiteralPath $screenshots -Destination $evidence -Recurse
    }

    [ordered]@{
        label = $Label
        profile = $Profile
        startUtc = $started.ToString('o')
        finishUtc = [DateTime]::UtcNow.ToString('o')
        exitCode = $exitCode
        engineLogs = $copied
    } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'run.json') -Encoding utf8

    $zip = "$run.zip"
    Compress-Archive -Path (Join-Path $evidence '*') -DestinationPath $zip
    Write-Output "Evidence: $zip"
}

if ($null -eq $exitCode -or $exitCode -ne 0 -or $copied -eq 0) {
    if ($exitCode -eq -1073741515) {
        throw "Windows loader failed (0xC0000135, DLL not found). Send $zip."
    }
    throw "Incomplete run: engine exit=$exitCode, current engine logs=$copied. Inspect $zip."
}
