# Prints one summary line per results\<label> folder: benchmark medians and the median of the
# replay runs.   .\scripts\summarize.ps1 baseline pool index levels
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Labels)
$root = Split-Path -Parent $PSScriptRoot

function Get-Median([double[]]$xs) {
    if (-not $xs) { return [double]::NaN }
    $s = $xs | Sort-Object
    return $s[[int][math]::Floor(($s.Count - 1) / 2)]
}
function Get-BenchNs([string]$file, [string]$name) {
    $line = Select-String -Path $file -Pattern "^$([regex]::Escape($name))_median\s+([\d.]+) ns" | Select-Object -First 1
    if ($line) { [double]$line.Matches[0].Groups[1].Value } else { [double]::NaN }
}
function Get-Replay([string]$dir, [string]$kind) {
    $rate = @(); $p50 = @(); $p99 = @(); $p999 = @()
    foreach ($f in Get-ChildItem $dir -Filter "replay_${kind}_*.txt") {
        $t = Get-Content $f.FullName
        $m = $t | Select-String "\(([\d.]+) M msg/s\)" | Select-Object -First 1
        if ($m) { $rate += [double]$m.Matches[0].Groups[1].Value }
        # end-to-end block is the second histogram in the file
        $e2e = $false
        foreach ($l in $t) {
            if ($l -match "^end to end") { $e2e = $true }
            if ($e2e -and $l -match "^\s+p50\s+(\d+)") { $p50 += [double]$Matches[1] }
            if ($e2e -and $l -match "^\s+p99\s+(\d+)") { $p99 += [double]$Matches[1] }
            if ($e2e -and $l -match "^\s+p99\.9\s+(\d+)") { $p999 += [double]$Matches[1] }
        }
    }
    [pscustomobject]@{ Rate = Get-Median $rate; P50 = Get-Median $p50; P99 = Get-Median $p99; P999 = Get-Median $p999 }
}

foreach ($label in $Labels) {
    $dir = Join-Path $root "results\$label"
    $u = Get-Replay $dir "unpaced"
    $p = Get-Replay $dir "paced"
    [pscustomobject]@{
        Label            = $label
        'AddRemove100k'  = Get-BenchNs "$dir\bench_book.txt" "BM_BookAddRemove/100000"
        'EngineFlow'     = Get-BenchNs "$dir\bench_book.txt" "BM_EngineRandomFlow"
        'QPadded'        = Get-BenchNs "$dir\bench_queue.txt" "SpscThroughput/padded/real_time"
        'QUnpadded'      = Get-BenchNs "$dir\bench_queue.txt" "SpscThroughput/unpadded/real_time"
        'ReplayMmsg/s'   = $u.Rate
        'PacedP50ns'     = $p.P50
        'PacedP99ns'     = $p.P99
        'PacedP99.9ns'   = $p.P999
    }
}
