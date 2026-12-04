[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration,
    [Parameter(Mandatory)]
    [string]$ShaderManifest
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$dist = Join-Path $root 'dist'
$main = Join-Path $dist 'main'

foreach ($name in @('collect-p00-windows.ps1', 'run-p01-windows.ps1', 'RUN_P01_BASELINE.bat', 'RUN_P01_DIAGNOSTICS.bat')) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $dist
}
Copy-Item -Path (Join-Path $root 'test-cfgs/p01-*.cfg') -Destination $main
Copy-Item -LiteralPath (Join-Path $root 'main/dxr_lab_common.cfg') -Destination $main
Copy-Item -LiteralPath (Join-Path $root 'docs/p01/BASELINE_RU.md') -Destination $dist

foreach ($name in @('OpenAL32.dll', 'dxcompiler.dll', 'dxil.dll', 'sl.common.dll', 'sl.interposer.dll')) {
    if (!(Test-Path -LiteralPath (Join-Path $dist $name) -PathType Leaf)) {
        throw "Missing runtime dependency: $name"
    }
}
if (Get-ChildItem -LiteralPath $dist -Filter '*.pk3' -File -Recurse) {
    throw 'P01 packages require RTCW data from the owner installation.'
}

Push-Location $root
try {
    $properties = & msbuild.exe src/wolf.vcxproj -nologo "/p:Configuration=$Configuration" /p:Platform=x64 -getProperty:PlatformToolset,VCToolsVersion,WindowsTargetPlatformVersion
    if ($LASTEXITCODE -ne 0) { throw 'Could not query the active MSVC and SDK versions.' }
    $toolchain = ($properties -join [Environment]::NewLine | ConvertFrom-Json).Properties
    $sourceCommit = & git rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Could not identify the source commit.' }
    $sourceFiles = @(& git diff --name-only HEAD -- src)
    if ($LASTEXITCODE -ne 0) { throw 'Could not enumerate materialized sources.' }
    $sourceFiles += @(
        'src/botlib/be_aas_route.cpp',
        'src/client/cl_main.cpp',
        'src/opengl/gl_d3d12profile.h',
        'src/opengl/gl_d3d12raylight.cpp',
        'src/opengl/gl_d3d12shim.cpp',
        'src/opengl/opengl.h',
        'src/renderer/tr_backend.cpp',
        'src/renderer/tr_bsp.cpp',
        'src/renderer/tr_init.cpp',
        'src/renderer/tr_local.h'
    )
    $sources = [ordered]@{}
    foreach ($source in ($sourceFiles | Sort-Object -Unique)) {
        if (Test-Path -LiteralPath $source -PathType Leaf) {
            $sources[$source] = (Get-FileHash -LiteralPath $source).Hash.ToLowerInvariant()
        }
    }
}
finally { Pop-Location }

$manifest = [ordered]@{
    schema = 1
    base = '32278d71a69de5b4f232b1edc545d2634a3a4e5d'
    commit = $sourceCommit
    configuration = $Configuration
    architecture = 'x64'
    toolchain = $toolchain
    msbuild = ((& msbuild.exe -version -nologo) | Select-Object -Last 1)
    hlsl = Get-Content -LiteralPath $ShaderManifest -Raw | ConvertFrom-Json
    materializedSources = $sources
    runtimeDxcVersion = (Get-Item -LiteralPath (Join-Path $dist 'dxcompiler.dll')).VersionInfo.FileVersion
}
$manifest | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $dist 'BUILD-MANIFEST.json') -Encoding UTF8
$prefix = $dist.Length + 1
$packagedLaunchers = @(Get-ChildItem -LiteralPath $dist -Filter '*.bat' -File)
if ($packagedLaunchers.Count -ne 2) { throw 'Expected only the baseline and diagnostics launchers.' }
Get-ChildItem -LiteralPath $dist -File -Recurse | Sort-Object FullName | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant(), $_.FullName.Substring($prefix).Replace('\', '/')
} | Set-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') -Encoding ASCII
