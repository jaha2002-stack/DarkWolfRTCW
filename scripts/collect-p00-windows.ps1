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

    [string]$OutputRoot = (Join-Path (Get-Location) 'p00-results'),

    [ValidateSet('WolfSP.exe', 'WolfSP_d.exe')]
    [string]$Executable = 'WolfSP.exe',

    [string]$DemoPath,

    [switch]$CaptureDemo,
    [switch]$Telemetry,
    [switch]$GpuValidation,
    [switch]$Dred,
    [switch]$SoakTelemetry,
    [switch]$HangDiagnostics,
    [switch]$PersistResolution,
    [switch]$AssetInventory,

    [ValidateRange(0, 3600)]
    [int]$TimeoutSeconds = 0,

    [ValidateRange(0, 300)]
    [int]$StopAfterSeconds = 0
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ($env:OS -ne 'Windows_NT') {
    throw 'The P00 runtime collector requires Windows.'
}
if ($StopAfterSeconds -and $TimeoutSeconds) {
    throw 'Choose either a planned stop or a failure timeout.'
}

$root = (Resolve-Path -LiteralPath $GameRoot).Path
$exe = Join-Path $root $Executable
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

$demoDir = Join-Path $homePath 'main/demos'
$demoName = 'p01route.dm_49'
if ($DemoPath) {
    $demo = Get-Item -LiteralPath $DemoPath
    if ($demo.PSIsContainer -or $demo.Extension -ne '.dm_49') {
        throw 'DemoPath must point to an RTCW protocol 49 demo.'
    }
    $null = New-Item -ItemType Directory -Path $demoDir -Force
    Copy-Item -LiteralPath $demo.FullName -Destination (Join-Path $demoDir $demoName)
    '{0}  {1}' -f (Get-FileHash -LiteralPath $demo.FullName -Algorithm SHA256).Hash.ToLowerInvariant(), $demoName |
        Set-Content -LiteralPath (Join-Path $evidence 'DEMO_SHA256.txt') -Encoding utf8
}

$common = Join-Path $main 'dxr_lab_common.cfg'
$files = @(Get-Item -LiteralPath $exe, $cfg, $common) + $pk3 +
    @(Get-ChildItem -LiteralPath $root, $main -Filter '*.dll' -File)
if ($Telemetry -or $CaptureDemo) {
    $p01Common = Join-Path $main 'p01-common.cfg'
    $manifest = Join-Path $root 'BUILD-MANIFEST.json'
    Copy-Item -LiteralPath $common, $p01Common, $manifest -Destination $evidence
    $files += Get-Item -LiteralPath $p01Common, $manifest
}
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

# Metadata-only inventory: never extract or include game assets.
if ($AssetInventory) {
    try {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $rows = @(
            foreach ($pak in $pk3) {
                $archive = [IO.Compression.ZipFile]::OpenRead($pak.FullName)
                try {
                    foreach ($entry in $archive.Entries) {
                        if ($entry.FullName -match '\.(tga|jpg|jpeg|pcx|bmp|png|dds|shader|bsp)$') {
                            [pscustomobject]@{ package=$pak.Name; path=$entry.FullName; bytes=$entry.Length; compressedBytes=$entry.CompressedLength }
                        }
                    }
                } finally { $archive.Dispose() }
            }
        )
        $rows | Export-Csv -LiteralPath (Join-Path $evidence 'pk3-asset-inventory.csv') -NoTypeInformation -Encoding UTF8
        [ordered]@{status='complete';packages=$pk3.Count;entries=$rows.Count} | ConvertTo-Json |
            Set-Content -LiteralPath (Join-Path $evidence 'asset-inventory-status.json') -Encoding UTF8
    } catch {
        [ordered]@{status='failed';message=$_.Exception.Message} | ConvertTo-Json |
            Set-Content -LiteralPath (Join-Path $evidence 'asset-inventory-status.json') -Encoding UTF8
        Write-Warning 'PK3 metadata inventory incomplete; runtime audit will continue.'
    }
}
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
    '+set fs_basepath "{0}" +set fs_homepath "{1}" +exec {2}' -f $basePath, $homePath, $Profile

if ($DemoPath) {
    # Apply the resolution and mode before first renderer initialization.
    $dxr = if ($Profile -eq 'p01-dxr.cfg') { 1 } else { 0 }
    $launch.Arguments += " +set r_mode -1 +set r_customwidth 1280 +set r_customheight 720 +set r_fullscreen 0 +set r_smp 0 +set r_dxr $dxr"
    $launch.EnvironmentVariables['DARKWOLF_P01_REPLAY'] = '1'
}


function Test-P02DisplayChoice($Choice) {
    foreach ($key in @('r_mode','r_customwidth','r_customheight','r_fullscreen')) {
        if (!$Choice.Contains($key) -or [string]$Choice[$key] -notmatch '^-?\d{1,5}$') { return $false }
    }
    return ([int]$Choice['r_mode'] -in @(-1,0,1) -and
        [int]$Choice['r_fullscreen'] -in @(0,1) -and
        [int]$Choice['r_customwidth'] -ge 320 -and [int]$Choice['r_customwidth'] -le 16384 -and
        [int]$Choice['r_customheight'] -ge 200 -and [int]$Choice['r_customheight'] -le 16384)
}
if ($PersistResolution) {
    if ($DemoPath -or $CaptureDemo) { throw 'Display persistence requires interactive P02.' }
    $displayPath = Join-Path $root 'p02-display.json'
    $displayChoice = [ordered]@{r_mode=-1;r_customwidth=1920;r_customheight=1080;r_fullscreen=1}
    if (Test-Path -LiteralPath $displayPath -PathType Leaf) {
        try {
            $loaded = Get-Content -LiteralPath $displayPath -Raw | ConvertFrom-Json
            $candidate = [ordered]@{}
            foreach ($key in @('r_mode','r_customwidth','r_customheight','r_fullscreen')) {
                $property = $loaded.PSObject.Properties[$key]
                if ($null -ne $property) { $candidate[$key] = $property.Value }
            }
            if (!(Test-P02DisplayChoice $candidate)) { throw 'Invalid display choice' }
            $displayChoice = $candidate
        } catch { Write-Warning 'Invalid p02-display.json; using default 1080p fullscreen.' }
    }
    $displayChoice | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'display-start.json') -Encoding utf8
    foreach ($key in @('r_mode','r_customwidth','r_customheight','r_fullscreen')) {
        $launch.Arguments += (' +set {0} {1}' -f $key, [int]$displayChoice[$key])
    }
}

if ($AssetInventory) { $launch.Arguments += ' +set fs_p02AssetAudit 1' }
$telemetryPath = Join-Path $evidence 'timings.csv'
if ($Telemetry) {
    $launch.EnvironmentVariables['DARKWOLF_P01_TELEMETRY'] = $telemetryPath
}
if ($SoakTelemetry) {
    $launch.EnvironmentVariables['DARKWOLF_P02_SOAK'] = '1'
}
if ($HangDiagnostics) {
    $launch.EnvironmentVariables['DARKWOLF_P02_HANG_LOG'] = Join-Path $evidence 'hang-progress.log'
}
if ($Dred -or $GpuValidation) {
    $launch.EnvironmentVariables['DARKWOLF_P00_DRED'] = '1'
}
if ($GpuValidation) {
    $launch.EnvironmentVariables['DARKWOLF_P01_GPU_VALIDATION'] = '1'
}
if (!$Telemetry -and !$CaptureDemo) {
    $launch.Arguments += ' +set developer 1 +set logfile 2'
}

$started = [DateTime]::UtcNow
$timedOut = $false
$plannedStop = $false
$exitCode = $null
$processId = $null
try {
    $game = [Diagnostics.Process]::Start($launch)
    try {
        $processId = $game.Id
        $limit = if ($StopAfterSeconds) { $StopAfterSeconds } else { $TimeoutSeconds }
        if ($limit -and !$game.WaitForExit(1000 * $limit)) {
            $game.Refresh()
            $closeSent = $game.CloseMainWindow()
            $plannedStop = [bool]($StopAfterSeconds -and $closeSent)
            $timedOut = !$plannedStop
            if (!$game.WaitForExit(10000)) {
                $timedOut = $true
                $game.Kill()
            }
        }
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

    if (($DemoPath -or $Dred) -and $null -ne $exitCode -and $exitCode -ne 0) {
        # Event 1000 describes a crash. Event 1002 can record an unresponsive process.
        $eventIds = if ($HangDiagnostics) { @(1000, 1002) } else { @(1000) }
        $faults = Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = $eventIds; StartTime = $started.ToLocalTime() } -ErrorAction SilentlyContinue
        $foundCrash = $false
        $foundHang = $false
        foreach ($fault in $faults) {
            $fields = @{}
            $xml = [xml]$fault.ToXml()
            foreach ($field in $xml.GetElementsByTagName('Data')) {
                if ($field -is [Xml.XmlElement] -and $field.HasAttribute('Name')) {
                    $fields[$field.GetAttribute('Name')] = $field.InnerText
                }
            }
            $processIds = @([string]$processId, ('0x{0:x}' -f $processId), ('{0:x}' -f $processId))
            if ($fields['AppName'] -ne $Executable -or $fields['ProcessId'] -notin $processIds) { continue }

            if ($fault.Id -eq 1000 -and !$foundCrash) {
                [ordered]@{
                    app = $fields['AppName']
                    module = $fields['ModuleName']
                    moduleVersion = $fields['ModuleVersion']
                    exceptionCode = $fields['ExceptionCode']
                    faultingOffset = $fields['FaultingOffset']
                } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'crash.json') -Encoding utf8
                $foundCrash = $true
            }
            if ($fault.Id -eq 1002 -and !$foundHang) {
                [ordered]@{
                    app = $fields['AppName']
                    hangType = $fields['HangType']
                    timeUtc = $fault.TimeCreated.ToUniversalTime().ToString('o')
                } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'hang-event.json') -Encoding utf8
                $foundHang = $true
            }
        }
    }

    if ($HangDiagnostics) {
        $testSave = Join-Path $homePath 'main/save/p02check.svg'
        if (Test-Path -LiteralPath $testSave -PathType Leaf) {
            Copy-Item -LiteralPath $testSave -Destination $evidence
        }
    }

    if ($PersistResolution) {
        $savedChoice = [ordered]@{}
        $config = Join-Path $homePath 'main/wolfconfig.cfg'
        if (Test-Path -LiteralPath $config -PathType Leaf) {
            foreach ($line in Get-Content -LiteralPath $config) {
                if ($line -match '^\s*seta\s+(r_mode|r_customwidth|r_customheight|r_fullscreen)\s+"(-?\d{1,5})"\s*$') {
                    $savedChoice[$Matches[1].ToLowerInvariant()] = [int]$Matches[2]
                }
            }
        }
        $validChoice = Test-P02DisplayChoice $savedChoice
        $persisted = $false
        if ($validChoice -and $null -ne $exitCode -and $exitCode -eq 0 -and !$timedOut) {
            try {
                $savedChoice | ConvertTo-Json | Set-Content -LiteralPath $displayPath -Encoding utf8
                $persisted = $true
            } catch { Write-Warning "Could not persist display selection: $_" }
        }
        [ordered]@{choice=$savedChoice;valid=$validChoice;persisted=$persisted} |
            ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $evidence 'display-end.json') -Encoding utf8
    }
    $screenshots = Join-Path $homePath 'main/screenshots'
    if (Test-Path -LiteralPath $screenshots -PathType Container) {
        Copy-Item -LiteralPath $screenshots -Destination $evidence -Recurse
    }

    $demoFile = Join-Path $demoDir $demoName
    if ($CaptureDemo -and (Test-Path -LiteralPath $demoFile -PathType Leaf)) {
        Copy-Item -LiteralPath $demoFile -Destination $evidence
    }

    [ordered]@{
        label = $Label
        profile = $Profile
        startUtc = $started.ToString('o')
        finishUtc = [DateTime]::UtcNow.ToString('o')
        exitCode = $exitCode
        engineLogs = $copied
        timedOut = $timedOut
        plannedStop = $plannedStop
    } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'run.json') -Encoding utf8

    $zip = "$run.zip"
    Compress-Archive -Path (Join-Path $evidence '*') -DestinationPath $zip
    Write-Output "Evidence: $zip"
}

if ($timedOut -or $null -eq $exitCode -or $exitCode -ne 0 -or $copied -eq 0) {
    if ($exitCode -eq -1073741515) {
        throw "Windows loader failed (0xC0000135, DLL not found). Send $zip."
    }
    throw "Incomplete run: engine exit=$exitCode, current engine logs=$copied. Inspect $zip."
}

if ($Telemetry -and !(Test-Path -LiteralPath $telemetryPath -PathType Leaf)) {
    throw "No P01 telemetry. Send $zip."
}
