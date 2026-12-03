# Runs the P3 L1 acceptance load: 40 Finch, 160 turrets, 6s warmup + 60s x3, fixed L1 camera.
param(
    [Parameter(Mandatory)][string] $Engine,
    [int] $Runs = 3,
    [int] $ShipsPerTeam = 20,
    [double] $Duration = 60,
    [double] $Warmup = 6
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$engineRoot = (Resolve-Path -LiteralPath $Engine).Path
$version = Get-Content (Join-Path $engineRoot 'Build/Build.version') -Raw | ConvertFrom-Json
if ($version.Changelist -ne 60738873) { throw "Expected UE CL 60738873, got $($version.Changelist)" }

$project = Join-Path $root 'BuiltToBreak.uproject'
& (Join-Path $engineRoot 'Build/BatchFiles/Build.bat') BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$editor = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
$results = @()
for ($run = 1; $run -le $Runs; $run++) {
    $report = Join-Path $root ("Saved/BTBBench/L1-{1}-r{0}.json" -f $run, ($ShipsPerTeam * 2))
    $log = Join-Path $root ("Saved/Logs/P3L1-r{0}-{1}.log" -f $run, [guid]::NewGuid())
    New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
    $arguments = @(
        ('"{0}"' -f $project),
        '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBFleetEngagementGameMode"',
        '-game', '-dx12', '-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720', '-unattended', '-nosplash', '-nosound',
        ('-BTBShips={0}' -f $ShipsPerTeam), "-Warmup=$Warmup", "-Duration=$Duration",
        '-BTBStrict', '-BTBL1',
        ('-BenchReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
    )
    $process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(900000)) {
        Stop-Process -Id $process.Id
        throw "L1 run $run timed out. See $log"
    }
    if (!(Test-Path $report)) { throw "L1 run $run produced no report. See $log" }
    $json = Get-Content $report -Raw | ConvertFrom-Json
    $p95 = [double]$json.frameIntervalMs.p95
    $p99 = [double]$json.frameIntervalMs.p99
    $max = [double]$json.worstFrameMs
    $tail = [double]$json.overBudgetFraction
    $vram = [double]$json.vramMB
    $entry = [pscustomobject]@{
        run = $run
        ships = $json.ships
        turrets = $json.turrets
        seconds = $json.requestedSeconds
        p95Ms = $p95
        p99Ms = $p99
        maxMs = $max
        tailFraction = $tail
        vramMB = $vram
        shots = $json.shots
        hits = $json.hits
        averageFps = $json.averageFps
        passed = $json.passed
        exitCode = $json.exitCode
        report = $report
        log = $log
    }
    $results += $entry
    Write-Output ("run {0}: p95={1:N3}ms p99={2:N3}ms max={3:N3}ms tail={4:P3} vram={5:N1}MB shots={6} passed={7}" -f `
        $run, $p95, $p99, $max, $tail, $vram, $json.shots, $json.passed)

    $expectedShips = $ShipsPerTeam * 2
    $expectedTurrets = $ShipsPerTeam * 8
    $valid = $json.ships -eq $expectedShips -and $json.turrets -eq $expectedTurrets -and
        $json.requestedSeconds -eq $Duration
    if (!$json.passed -or !$valid -or $p95 -gt 16.67 -or $max -gt 33 -or $tail -ge 0.005 -or
        ($vram -gt 0 -and $vram -gt 6500) -or $json.shots -le 0 -or $json.hits -le 0) {
        throw "L1 run $run failed: $($json.error). See $report"
    }
}

$summary = [pscustomobject]@{
    schemaVersion = 1
    tool = 'BTBL1'
    ships = $ShipsPerTeam * 2
    shipsPerTeam = $ShipsPerTeam
    turrets = $ShipsPerTeam * 8
    runs = $Runs
    warmupSeconds = $Warmup
    sampleSeconds = $Duration
    seed = 4721
    camera = '-15500,0,10400 -> 0,0,2000 (FOV 96)'
    p95GateMs = 16.67
    maxGateMs = 33.0
    tailGateFraction = 0.005
    vramGateMB = 6500
    results = $results
}
$summaryPath = Join-Path $root ('Saved/BTBBench/L1-{0}-summary.json' -f ($ShipsPerTeam * 2))
$summary | ConvertTo-Json -Depth 6 | Set-Content -Encoding utf8 $summaryPath
Write-Output "summary: $summaryPath"
