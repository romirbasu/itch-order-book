# Runs every measurement the same way, so before/after numbers are comparable.
#   .\scripts\bench.ps1 -Label baseline
# Results land in results\<Label>\. Uses the release build and pins to two P-cores
# (CPUs 2 and 4 on an i9-14900HX; change -Cpus for your machine).
param(
    [Parameter(Mandatory = $true)][string]$Label,
    [string]$Data = "data\synthetic_20m.itch",
    [int[]]$Cpus = @(2, 4),
    [int]$Repetitions = 5,
    # Keep the paced rate below what the slowest version sustains, or the paced run measures
    # nothing but backlog.
    [int]$Rate = 500000,
    [int]$Runs = 3
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "build\release"
$out = Join-Path $root "results\$Label"
New-Item -ItemType Directory -Force $out | Out-Null

function Invoke-Pinned([int[]]$cpus, [string]$exe, [string]$arguments, [string]$file) {
    $mask = 0
    foreach ($c in $cpus) { $mask = $mask -bor (1 -shl $c) }
    # cmd's start /affinity takes a hex mask and runs the program on just those CPUs.
    # stderr is merged inside cmd, because Google Benchmark prints its context there and
    # PowerShell would otherwise treat that as an error.
    cmd /c "start /b /wait /high /affinity $('{0:X}' -f $mask) `"`" `"$exe`" $arguments 2>&1" |
        Tee-Object -FilePath (Join-Path $out $file)
}

$common = "--benchmark_repetitions=$Repetitions --benchmark_report_aggregates_only=true"
Invoke-Pinned @($Cpus[0]) "$bin\bench\bench_book.exe" $common "bench_book.txt"
Invoke-Pinned $Cpus "$bin\bench\bench_queue.exe" $common "bench_queue.txt"
# A laptop's clocks wander (power plan, temperature), so run replay several times and
# compare medians, not single runs.
foreach ($i in 1..$Runs) {
    Invoke-Pinned $Cpus "$bin\replay.exe" "$Data S0 $($Cpus[0]) $($Cpus[1])" "replay_unpaced_$i.txt"
    Invoke-Pinned $Cpus "$bin\replay.exe" "$Data S0 $($Cpus[0]) $($Cpus[1]) $Rate" "replay_paced_$i.txt"
}
