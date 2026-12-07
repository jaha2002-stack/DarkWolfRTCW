$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$dist = Join-Path $root 'dist'
$zip = Join-Path $env:RUNNER_TEMP 'p02a-pinned.zip'
$expected = '555780d0671b46bb2a12f939805e8e2fd3350046194342baf3bc0b745a32865f'
$dl = Start-Process gh.exe -ArgumentList @('api','repos/jaha2002-stack/DarkWolfRTCW/actions/artifacts/16031019321/zip') -RedirectStandardOutput $zip -Wait -PassThru
if ($dl.ExitCode -ne 0) { throw 'Pinned artifact download failed' }
if ((Get-FileHash -LiteralPath $zip).Hash.ToLowerInvariant() -ne $expected) { throw 'Pinned artifact ZIP hash mismatch' }
if (Test-Path $dist) { throw 'Unexpected preexisting dist directory' }
Expand-Archive -LiteralPath $zip -DestinationPath $dist
$manifest = Get-Content -LiteralPath (Join-Path $dist 'BUILD-MANIFEST.json') -Raw | ConvertFrom-Json
if ($manifest.commit -ne '22a7dbb6e2da39e841ba754cf932dd6dbd9af2d5' -or $manifest.configuration -ne 'Release' -or $manifest.architecture -ne 'x64') { throw 'Pinned runtime manifest mismatch' }
$hashes = @{}
foreach ($line in Get-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt')) {
    if ($line -notmatch '^([a-fA-F0-9]{64})  (.+)$') { throw 'Malformed original checksum' }
    $hash = $Matches[1].ToLowerInvariant()
    $rel = $Matches[2]
    $f = Join-Path $dist $rel
    if ((Get-FileHash -LiteralPath $f).Hash.ToLowerInvariant() -ne $hash) { throw "Original file hash mismatch: $rel" }
    $hashes[$rel] = $hash
}
if (!$hashes.ContainsKey('WolfSP.exe') -or !$hashes.ContainsKey('main/p02-stability.cfg')) { throw 'Missing original checksums' }
Copy-Item -LiteralPath (Join-Path $root 'test-cfgs/p02-stability.cfg') -Destination (Join-Path $dist 'main/p02-stability.cfg') -Force
Copy-Item -LiteralPath (Join-Path $root 'test-cfgs/p02a_visual_foundation.cfg') -Destination (Join-Path $dist 'main/p02a_visual_foundation.cfg')
Copy-Item -LiteralPath (Join-Path $root 'docs/p02/P02A_CLEAN_VISUAL_BASELINE.md') -Destination (Join-Path $dist 'P02A_CLEAN_VISUAL_BASELINE.md')
foreach ($rel in $hashes.Keys) {
    if ($rel -eq 'main/p02-stability.cfg') { continue }
    if ((Get-FileHash -LiteralPath (Join-Path $dist $rel)).Hash.ToLowerInvariant() -ne $hashes[$rel]) { throw "Unexpected original file modification: $rel" }
}
[ordered]@{ schema=1; stage='P02A'; status='PENDING_OWNER_CONFIRMATION'; sourceRun=47755654222; sourceCommit='22a7dbb6e2da39e841ba754cf932dd6dbd9af2d5'; sourceArtifact=16031019321; sourceZipSha256=$expected; packagingCommit=$env:GITHUB_SHA; rendererRebuilt=$false; profile='main/p02a_visual_foundation.cfg'; startupProfile='main/p02-stability.cfg'; wolfExeSha256=$hashes['WolfSP.exe'] } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $dist 'P02A-PACKAGE-MANIFEST.json') -Encoding utf8
$prefix=$dist.Length+1
Get-ChildItem -LiteralPath $dist -File -Recurse | Where-Object { $_.FullName -ne (Join-Path $dist 'SHA256SUMS.txt') } | Sort-Object FullName | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant(), $_.FullName.Substring($prefix).Replace('\','/')
} | Set-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') -Encoding ascii
Write-Host 'Pinned P02A candidate packaged; all original files except startup CFG and checksum list preserved.'
