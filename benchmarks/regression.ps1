param([string]$Cli = "$PSScriptRoot\..\build-perf\flashcopy-cli.exe",[string]$Baseline = "$PSScriptRoot\..\build-perf\baseline.exe",[switch]$SizeOnly)
$ErrorActionPreference = 'Stop'
$Cli = (Resolve-Path -LiteralPath $Cli).Path
$base = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$root = Join-Path $base ("FlashCopy-Bench-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
try {
    $source = Join-Path $root 'source'
    New-Item -ItemType Directory -Path $source | Out-Null
    $random = [Random]::new(42)
    $hashes = @{}
    foreach ($i in 0..512) {
        $size = if ($i -eq 0) { 1MB } else { 4KB }
        $bytes = [byte[]]::new($size)
        $random.NextBytes($bytes)
        $file = Join-Path $source "$i.bin"
        [IO.File]::WriteAllBytes($file, $bytes)
        $hashes[$i] = (Get-FileHash -LiteralPath $file).Hash
    }
    foreach ($trial in 1..6) {
        $order = if ($trial % 2) { 'FlashCopy','Baseline' } else { 'Baseline','FlashCopy' }
        foreach ($tool in $order) {
            $output = Join-Path $root "$tool-$trial"
            New-Item -ItemType Directory -Path $output | Out-Null
            $tree = Join-Path $output 'source'
            $timer = [Diagnostics.Stopwatch]::StartNew()
            $exe = if ($tool -eq 'FlashCopy') { $Cli } else { $Baseline }
            [string[]]$extra = if ($SizeOnly) { @('--size-only') } else { @() }
            & $exe copy $source $output --workers 4 @extra > $null
            $code = $LASTEXITCODE
            $timer.Stop()
            if ($code -ne 0) { throw "$tool exit $code" }
            foreach ($i in 0..512) {
                if ((Get-FileHash -LiteralPath (Join-Path $tree "$i.bin")).Hash -ne $hashes[$i]) {
                    throw "$tool failed verification at $i.bin"
                }
            }
            [pscustomobject]@{ Trial=$trial; Tool=$tool; Milliseconds=[Math]::Round($timer.Elapsed.TotalMilliseconds,2) }
        }
    }
} finally {
    $resolved = (Resolve-Path -LiteralPath $root).Path
    if ($resolved -eq $root -and ([IO.Path]::GetFileName($resolved) -match '^FlashCopy-Bench-[a-f0-9]{32}$')) {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}
