# Exercises BTBMemProbe and BTBPerfCapture on a short live engagement and verifies their outputs.
param(
    [Parameter(Mandatory)][string] $Engine
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$engineRoot = (Resolve-Path -LiteralPath $Engine).Path
$project = Join-Path $root 'BuiltToBreak.uproject'
& (Join-Path $engineRoot 'Build/BatchFiles/Build.bat') BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$editor = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
$report = Join-Path $root 'Saved/BTBBench/tools-smoke.json'
$log = Join-Path $root ("Saved/Logs/P2Tools-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project),
    '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBFleetEngagementGameMode"',
    '-game', '-dx12', '-windowed', '-ResX=1280', '-ResY=720', '-unattended', '-nosplash', '-nosound',
    '-BTBShips=2', '-Warmup=1', '-Duration=8', '-BTBMemProbe', '-BTBPerfCapture',
    '-BTBPerfCaptureThresholdMs=5', ('-BenchReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "Tool smoke timed out. See $log"
}

$memCsv = Join-Path $root 'Saved/BTBTools/mem.csv'
$perfCsv = Join-Path $root 'Saved/BTBTools/PerfCapture/perf.csv'
$trace = Get-ChildItem (Join-Path $root 'Saved/BTBTools/PerfCapture') -Filter '*.utrace' -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (!(Test-Path $memCsv) -or !(Test-Path $perfCsv) -or !$trace) {
    throw "Tool outputs missing. See $log"
}
$memLines = @(Get-Content $memCsv)
$perfLines = @(Get-Content $perfCsv)
if ($memLines.Count -lt 2 -or $perfLines.Count -lt 2) { throw "Tool CSVs have no samples. See $log" }
Write-Output "mem.csv samples=$($memLines.Count - 1)"
Write-Output "perf.csv frames=$($perfLines.Count - 1)"
Write-Output "trace=$($trace.FullName) size=$($trace.Length)"
Write-Output "log=$log"
