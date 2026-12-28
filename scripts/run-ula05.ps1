#Requires -Version 5.1
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
Remove-Item Env:DARKWOLF_DEF005_LEGACY -ErrorAction SilentlyContinue
Remove-Item Env:DARKWOLF_P04A -ErrorAction SilentlyContinue
Write-Host 'P05 ULA.05 diagnostics. Start OFF. F1 P04U, F2 native points, F3 linked lamps, F4 fire, F6 Forest, F7 Assault (start), F8 Factory, F9 Dig. F10 sun direction. Compare F4 and F11 outdoors, F12 each. In F11 walk 20s, throw two grenades 3s apart at a visible surface. F12 capture. Exit normally for evidence ZIP.'
$results=Join-Path $root 'ula05-results'
$prior=@(Get-ChildItem -LiteralPath $results -Filter '*-ULA05.zip' -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
try {
 & (Join-Path $root 'collect-test-windows.ps1') -GameRoot $root -Executable WolfSP.exe -Profile ula05.cfg -Label ULA05 -OutputRoot (Join-Path $root 'ula05-results') -Telemetry -AssetInventory -PersistResolution -HangDiagnostics -Dred -TimeoutSeconds 3600
} catch { Write-Warning $_.Exception.Message; exit 1 }

# Keep the original evidence intact. Split only a newly completed oversized run.
try {
    $fresh=@(Get-ChildItem -LiteralPath $results -Filter '*-ULA05.zip' -File | Where-Object { $_.FullName -notin $prior })
    if ($fresh.Count -eq 1 -and $fresh[0].Length -gt 25MB) {
        $file=$fresh[0]
        $parts=New-Item -ItemType Directory -Path ($file.FullName+'.parts')
        $inputStream=$file.OpenRead()
        try {
            $buffer=New-Object byte[] (1MB)
            $index=0
            while ($inputStream.Position -lt $inputStream.Length) {
                $index++
                $dest=Join-Path $parts.FullName ('{0}.{1:D3}' -f $file.Name,$index)
                $outputStream=[IO.File]::Open($dest,[IO.FileMode]::CreateNew)
                try {
                    while ($outputStream.Length -lt 25MB) {
                        $take=[int][Math]::Min([long]$buffer.Length,[long](25MB-$outputStream.Length))
                        $count=$inputStream.Read($buffer,0,$take)
                        if (!$count) {
                            if ($inputStream.Position -lt $inputStream.Length) { throw 'Unexpected end of evidence' }
                            break
                        }
                        $outputStream.Write($buffer,0,$count)
                    }
                } finally { $outputStream.Dispose() }
            }
        } finally { $inputStream.Dispose() }
        Write-Host "For upload, use all $index numbered files in $($parts.FullName). Original ZIP preserved."
    }
} catch { Write-Warning "Cannot prepare upload parts. Keep the original ZIP. $($_.Exception.Message)" }
