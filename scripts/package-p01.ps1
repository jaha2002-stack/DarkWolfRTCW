[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration,
    [Parameter(Mandatory)]
    [string]$ShaderManifest,
    [ValidateSet('P01', 'P02')]
    [string]$Stage = 'P01'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$dist = Join-Path $root 'dist'
$main = Join-Path $dist 'main'

$debug = $Configuration -eq 'Debug'
$suffix = if ($debug) { '_d' } else { '' }
$launcher = if ($debug) { 'RUN_P01_DIAGNOSTICS.bat' } else { 'RUN_P01_BASELINE.bat' }
$runner = 'run-p01-windows.ps1'
$guide = 'p01/BASELINE_RU.md'
$profiles = @('p01-common.cfg')
if ($Stage -eq 'P02') {
    $launcher = 'RUN_P02_STABILITY.bat'
    $runner = 'run-p02-windows.ps1'
    $guide = 'p02/STABILITY_RU.md'
    $profiles += @('p02-stability.cfg')
}
elseif ($debug) {
    $profiles += 'p01-diagnostics.cfg'
}
else {
    $profiles += @('p01-record.cfg', 'p01-raster.cfg', 'p01-dxr.cfg')
}

Copy-Item -LiteralPath (Join-Path $PSScriptRoot $launcher), (Join-Path $PSScriptRoot $runner) -Destination $dist
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'collect-p00-windows.ps1') -Destination (Join-Path $dist 'collect-test-windows.ps1')
foreach ($profile in $profiles) {
    Copy-Item -LiteralPath (Join-Path $root "test-cfgs/$profile") -Destination $main
}
Copy-Item -LiteralPath (Join-Path $root 'main/dxr_lab_common.cfg') -Destination $main
Copy-Item -LiteralPath (Join-Path $root "docs/$guide") -Destination $dist

$required = @(
    "WolfSP$suffix.exe"
    "main/cgamex64$suffix.dll"
    "main/qagamex64$suffix.dll"
    "main/uix64$suffix.dll"
    'OpenAL32.dll'
    'dxcompiler.dll'
    'dxil.dll'
    'sl.common.dll'
    'sl.interposer.dll'
    'licenses/streamline/3rd-party-licenses.md'
    'licenses/streamline/license.txt'
    $launcher
    $runner
    'collect-test-windows.ps1'
    'main/dxr_lab_common.cfg'
    (Split-Path -Leaf $guide)
)
$required += @($profiles | ForEach-Object { "main/$_" })
if ($debug) {
    $required += 'WolfSP.pdb'
}

$prefix = $dist.Length + 1
$actual = @(Get-ChildItem -LiteralPath $dist -File -Force -Recurse |
    ForEach-Object { $_.FullName.Substring($prefix).Replace('\', '/') })
$allowed = $required + @('BUILD-MANIFEST.json', 'SHA256SUMS.txt')
$missing = @($required | Where-Object { $_ -notin $actual })
$extra = @($actual | Where-Object { $_ -notin $allowed })
if ($missing.Count -or $extra.Count) {
    throw "Unexpected $Stage $Configuration package contents. Missing: [$($missing -join ', ')]. Extra: [$($extra -join ', ')]."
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
        'src/game/g_active.cpp',
        'src/cgame/cg_view.cpp',
        'src/cgame/cg_predict.cpp',
        'src/server/sv_game.cpp',
        'src/game/dw_p02_static_light.h',
        'src/client/cl_cgame.cpp',
        'src/cgame/cg_light.cpp',
        'src/qcommon/cm_trace.cpp',
        'src/qcommon/common.cpp',
        'src/qcommon/dw_p02_native_profile.h',
        'src/opengl/gl_d3d12profile.h',
        'src/opengl/gl_d3d12raylight.cpp',
        'src/opengl/gl_d3d12shim.cpp',
        'src/opengl/dw_p02_fog_contract.h',
        'src/opengl/dw_def005_blas_arena.h',
        'src/opengl/dw_p02_gloss_mips.h',
        'src/opengl/opengl.h',
        'src/renderer/tr_backend.cpp',
        'src/renderer/tr_bsp.cpp',
        'src/renderer/tr_init.cpp',
        'src/renderer/dw_p02_visual_defect_contract.h',
        'src/cgame/cg_draw.cpp',
        'src/cgame/dw_p02_aim_viewport.h',
        'src/renderer/tr_local.h'
    )
    if ($Stage -eq 'P02') {
        $sourceFiles += @('src/opengl/gl_d3d12fence.h', 'src/opengl/gl_d3d12hang.h', 'src/opengl/gl_d3d12wgl.cpp', 'src/win32/win_main.cpp',
            'src/renderer/tr_animation.cpp', 'src/renderer/tr_animation_mdr.cpp',
            'src/renderer/tr_cmesh.cpp', 'src/renderer/tr_main.cpp', 'src/renderer/tr_mesh.cpp', 'src/renderer/tr_scene.cpp', 'src/renderer/tr_shade.cpp')
    }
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
    stage = $Stage
    base = if ($Stage -eq 'P02') { '4a778383c8faeb51b1f0959e4629fc5499dc136d' } else { '32278d71a69de5b4f232b1edc545d2634a3a4e5d' }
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
Get-ChildItem -LiteralPath $dist -File -Recurse |
    Where-Object { $_.FullName -ne (Join-Path $dist 'SHA256SUMS.txt') } |
    Sort-Object FullName | ForEach-Object {
        '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant(), $_.FullName.Substring($prefix).Replace('\', '/')
    } | Set-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') -Encoding ASCII

Write-Host "Verified $Stage $Configuration package contents."
Get-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') | Write-Host
