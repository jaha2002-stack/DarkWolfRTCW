[CmdletBinding()]
param(
    [string]$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$CompilerPath,
    [string]$ManifestPath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$sourcePath = Join-Path $RepoRoot 'src/opengl/gl_d3d12raylight.cpp'
if (!(Test-Path -LiteralPath $sourcePath)) {
    throw "Source file not found: $sourcePath"
}

$text = [IO.File]::ReadAllText($sourcePath)

$chunkMarker = 'static const char* const g_glRaytracingLightingHlslParts[] ='
$chunkStart = $text.IndexOf($chunkMarker, [StringComparison]::Ordinal)
if ($chunkStart -ge 0) {
    $chunkEndMarker = 'static std::string glRaytracingBuildLightingHlslSource()'
    $chunkEnd = $text.IndexOf($chunkEndMarker, $chunkStart, [StringComparison]::Ordinal)
    if ($chunkEnd -lt 0) { throw 'Embedded HLSL chunk block end marker not found.' }

    $chunkBlock = $text.Substring($chunkStart, $chunkEnd - $chunkStart)
    $chunkMatches = [regex]::Matches($chunkBlock, '(?s)R"DXRHLSL\((.*?)\)DXRHLSL"')
    if ($chunkMatches.Count -eq 0) { throw 'No embedded HLSL chunks were found.' }

    $builder = [Text.StringBuilder]::new()
    foreach ($match in $chunkMatches) {
        $chunk = $match.Groups[1].Value
        $chunkBytes = [Text.Encoding]::UTF8.GetByteCount($chunk)
        if ($chunkBytes -gt 8000) {
            throw "Embedded HLSL chunk is too large for conservative MSVC limits: $chunkBytes bytes."
        }
        [void]$builder.Append($chunk)
    }
    $hlsl = $builder.ToString()
    Write-Host "Extracted $($chunkMatches.Count) MSVC-safe HLSL chunks ($([Text.Encoding]::UTF8.GetByteCount($hlsl)) bytes total)."
}
else {
    # Backward-compatible extraction for older kit snapshots.
    $marker = 'static const char* g_glRaytracingLightingHlsl = R"('
    $start = $text.IndexOf($marker, [StringComparison]::Ordinal)
    if ($start -lt 0) { throw 'Embedded HLSL start marker not found.' }
    $start += $marker.Length
    $end = $text.IndexOf(')";', $start, [StringComparison]::Ordinal)
    if ($end -lt 0) { throw 'Embedded HLSL end marker not found.' }
    $hlsl = $text.Substring($start, $end - $start)
}

$tempRoot = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { [IO.Path]::GetTempPath() }
$hlslPath = Join-Path $tempRoot 'darkwolf_dxr_effects_lab.hlsl'
$dxilPath = Join-Path $tempRoot 'darkwolf_dxr_effects_lab.dxil'
[IO.File]::WriteAllText($hlslPath, $hlsl, [Text.UTF8Encoding]::new($false))

$dxc = if ($CompilerPath) { Get-Command $CompilerPath -ErrorAction Stop } else { Get-Command dxc.exe -ErrorAction SilentlyContinue }
if (!$dxc) {
    $sdkRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    if (Test-Path -LiteralPath $sdkRoot) {
        $candidate = Get-ChildItem -Path $sdkRoot -Recurse -Filter dxc.exe -File -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\dxc\.exe$' } |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($candidate) { $dxc = Get-Command $candidate.FullName -ErrorAction Stop }
    }
}
if (!$dxc) {
    throw 'dxc.exe was not found on the Windows runner; embedded HLSL cannot be validated.'
}

$dxcPath = $dxc.Source
Write-Host "Validating embedded HLSL with: $dxcPath"
& $dxcPath -T lib_6_3 -Zi -Qembed_debug -O3 -all_resources_bound -Fo $dxilPath $hlslPath
$code = $LASTEXITCODE
$global:LASTEXITCODE = 0
if ($code -ne 0) {
    throw "DXC validation failed with exit code $code"
}
if (!(Test-Path -LiteralPath $dxilPath)) {
    throw 'DXC returned success but did not create the expected DXIL output.'
}


# Validate the exact source slices used by the optional HDR compute resolve.
function Get-P02Slice([string]$Begin,[string]$End) {
    $a = $hlsl.IndexOf($Begin,[StringComparison]::Ordinal)
    if ($a -lt 0) { throw "Compute resolve missing start: $Begin" }
    $b = $hlsl.IndexOf($End,$a+1,[StringComparison]::Ordinal)
    if ($b -lt 0) { throw "Compute resolve missing end: $End" }
    return $hlsl.Substring($a,$b-$a)
}
$compute = (Get-P02Slice 'cbuffer LightingCB : register(b0)' 'StructuredBuffer<Light> gLights') +
    "Texture2D<float4> gAlbedoTex : register(t1);`nTexture2D<float> gDepthTex : register(t2);`nTexture2D<float4> gPositionTex : register(t4);`nTexture2D<float4> gRawLightingTex : register(t6);`nTexture2D<float4> gAtmosphereTex : register(t10);`nRWTexture2D<float4> gOutputTex : register(u0);`n" +
    (Get-P02Slice 'float3 ApplyOutputPost(float3 color)' 'bool NeedsResolvePass()') +
    (Get-P02Slice 'float P02EncodeLinear(float x)' 'float P02DecodeCode(float x)') +
    (Get-P02Slice 'float3 P02HDRToSDR(float3 radiance)' 'float centerDepth = gDepthTex.Load') +
    "return float4(0,0,0,0);`n}`n[numthreads(8,8,1)]`nvoid P02ComputeResolve(uint3 tid : SV_DispatchThreadID) {`n  if(tid.x < (uint)gScreenSize.x && tid.y < (uint)gScreenSize.y)`n    gOutputTex[tid.xy] = ResolveLabPixel(tid.xy);`n}`n"
$computePath = Join-Path $tempRoot 'darkwolf_p02b6e1_compute.hlsl'
$computeDxil = Join-Path $tempRoot 'darkwolf_p02b6e1_compute.dxil'
[IO.File]::WriteAllText($computePath,$compute,[Text.UTF8Encoding]::new($false))
& $dxcPath -T cs_6_0 -E P02ComputeResolve -O3 -all_resources_bound -Fo $computeDxil $computePath
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $computeDxil)) { throw 'P02B6E1 compute resolve compilation failed' }
Write-Host "P02B6E1 compute resolve compiled; source SHA256: $((Get-FileHash -LiteralPath $computePath).Hash)"

if ($ManifestPath) {
    [ordered]@{
        target = 'lib_6_3'
        flags = @('-Zi', '-Qembed_debug', '-O3', '-all_resources_bound')
        compilerVersion = ((& $dxcPath --version) | Out-String).Trim()
        compilerSha256 = (Get-FileHash -LiteralPath $dxcPath).Hash.ToLowerInvariant()
        hlslSha256 = (Get-FileHash -LiteralPath $hlslPath).Hash.ToLowerInvariant()
        dxilSha256 = (Get-FileHash -LiteralPath $dxilPath).Hash.ToLowerInvariant()
    } | ConvertTo-Json | Set-Content -LiteralPath $ManifestPath -Encoding UTF8
}

Write-Host "Embedded DXR Effects Lab HLSL validation passed. DXIL size: $((Get-Item $dxilPath).Length) bytes."
exit 0
