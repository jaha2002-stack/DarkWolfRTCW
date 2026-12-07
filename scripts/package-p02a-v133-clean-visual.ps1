$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$dist = Join-Path $root 'dist'
$zip = Join-Path $env:RUNNER_TEMP 'p02a-pinned.zip'
$expected = '899fa067fd86988b4c5e81f341288e3a4020f4b3bda88b2474fefa304297f9bc'
$dl = Start-Process gh.exe -ArgumentList @('api','repos/jaha2002-stack/DarkWolfRTCW/actions/artifacts/16040294796/zip') -RedirectStandardOutput $zip -Wait -PassThru
if ($dl.ExitCode -ne 0) { throw 'Pinned artifact download failed' }
if ((Get-FileHash -LiteralPath $zip).Hash.ToLowerInvariant() -ne $expected) { throw 'Pinned artifact ZIP hash mismatch' }
if (Test-Path $dist) { throw 'Unexpected preexisting dist directory' }
Expand-Archive -LiteralPath $zip -DestinationPath $dist
$manifest = Get-Content -LiteralPath (Join-Path $dist 'BUILD-MANIFEST.json') -Raw | ConvertFrom-Json
if ($manifest.commit -ne 'f789e03c719e25addaaf2c2dea970b8cc80794f9' -or $manifest.configuration -ne 'Release' -or $manifest.architecture -ne 'x64') { throw 'Pinned runtime manifest mismatch' }
$hashes = @{}
foreach ($line in Get-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt')) {
    if ($line -notmatch '^([a-fA-F0-9]{64})  (.+)$') { throw 'Malformed original checksum' }
    $hash = $Matches[1].ToLowerInvariant()
    $rel = $Matches[2]
    $f = Join-Path $dist $rel
    if ((Get-FileHash -LiteralPath $f).Hash.ToLowerInvariant() -ne $hash) { throw "Original file hash mismatch: $rel" }
    $hashes[$rel] = $hash
}
if (!$hashes.ContainsKey('WolfSP.exe') -or !$hashes.ContainsKey('main/p02-stability.cfg') -or !$hashes.ContainsKey('run-p02-windows.ps1')) { throw 'Missing original checksums' }
Copy-Item -LiteralPath (Join-Path $root 'test-cfgs/p02-stability.cfg') -Destination (Join-Path $dist 'main/p02-stability.cfg') -Force
Copy-Item -LiteralPath (Join-Path $root 'scripts/run-p02-windows.ps1') -Destination (Join-Path $dist 'run-p02-windows.ps1') -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/p02/P02A_V133_CLEAN_VISUAL_BASELINE.md') -Destination (Join-Path $dist 'P02A_V133_CLEAN_VISUAL_BASELINE.md')
foreach ($rel in $hashes.Keys) {
    if ($rel -in @('main/p02-stability.cfg','run-p02-windows.ps1')) { continue }
    if ((Get-FileHash -LiteralPath (Join-Path $dist $rel)).Hash.ToLowerInvariant() -ne $hashes[$rel]) { throw "Unexpected original file modification: $rel" }
}
[ordered]@{ schema=1; stage='P02A'; status='PENDING_OWNER_CONFIRMATION'; sourceRun=47779274497; sourceCommit='f789e03c719e25addaaf2c2dea970b8cc80794f9'; sourceArtifact=16040294796; sourceZipSha256=$expected; packagingCommit=$env:GITHUB_SHA; rendererRebuilt=$false; profile='main/p02-stability.cfg'; fillTransition=3; materialAwareSpecular=$true; startupProfile='main/p02-stability.cfg'; wolfExeSha256=$hashes['WolfSP.exe'] } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $dist 'P02A-PACKAGE-MANIFEST.json') -Encoding utf8
$prefix=$dist.Length+1
Get-ChildItem -LiteralPath $dist -File -Recurse | Where-Object { $_.FullName -ne (Join-Path $dist 'SHA256SUMS.txt') } | Sort-Object FullName | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant(), $_.FullName.Substring($prefix).Replace('\','/')
} | Set-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') -Encoding ascii
Write-Host 'Pinned P02A candidate packaged; all original files except startup CFG, launcher instructions and checksum list preserved.'
