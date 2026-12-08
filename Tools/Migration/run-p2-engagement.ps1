# Runs the P2 20-ship full-engagement benchmark (AI + 80 turrets) and writes a summary.
param(
    [Parameter(Mandatory)][string] $Engine,
    [int] $ShipsPerTeam = 10,
    [double] $Duration = 60,
    [double] $Warmup = 6,
    [int] $Runs = 3,
    [switch] $NoStrict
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
    $report = Join-Path $root ("Saved/BTBBench/engagement-{0}-r{1}.json" -f ($ShipsPerTeam * 2), $run)
    $log = Join-Path $root ("Saved/Logs/P2Engagement-{0}-r{1}-{2}.log" -f ($ShipsPerTeam * 2), $run, [guid]::NewGuid())
    New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
    $arguments = @(
        ('"{0}"' -f $project),
        '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBFleetEngagementGameMode"',
        '-game', '-dx12', '-windowed', '-ResX=1280', '-ResY=720', '-unattended', '-nosplash',
        "-BTBShips=$ShipsPerTeam", "-Warmup=$Warmup", "-Duration=$Duration",
        ('-BenchReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
    )
    if (!$NoStrict) { $arguments += @('-BTBStrict', '-BudgetFrameMs=12') }
    $process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(600000)) {
        Stop-Process -Id $process.Id
        throw "Engagement run $run timed out. See $log"
    }
    if (!(Test-Path $report)) { throw "Engagement run $run produced no report. See $log" }
    $json = Get-Content $report -Raw | ConvertFrom-Json
    $entry = [pscustomobject]@{
        run = $run
        ships = $json.ships
        turrets = $json.turrets
        duration = $json.requestedSeconds
        p95Ms = $json.frameIntervalMs.p95
        p99Ms = $json.frameIntervalMs.p99
        maxMs = $json.worstFrameMs
        gpuMs = $json.gpuFrameMs
        vramMB = $json.vramMB
        shots = $json.shots
        hits = $json.hits
        overBudgetFraction = $json.overBudgetFraction
        passed = $json.passed
        exitCode = $json.exitCode
        report = $report
        log = $log
    }
    $results += $entry
    Write-Output ("run {0}: p95={1:N3}ms max={2:N3}ms gpu={3:N3}ms shots={4} passed={5}" -f `
        $run, $entry.p95Ms, $entry.maxMs, $entry.gpuMs, $entry.shots, $entry.passed)
    if (!$entry.passed) { throw "Engagement run $run failed: $($json.error). See $report" }
}

$summary = [pscustomobject]@{
    schemaVersion = 1
    tool = 'BTBEngagement'
    ships = $ShipsPerTeam * 2
    shipsPerTeam = $ShipsPerTeam
    runs = $Runs
    strict = !$NoStrict
    budgetP95Ms = 12.0
    results = $results
}
$summaryPath = Join-Path $root ("Saved/BTBBench/engagement-{0}-summary.json" -f ($ShipsPerTeam * 2))
$summary | ConvertTo-Json -Depth 6 | Set-Content -Encoding utf8 $summaryPath
Write-Output "summary: $summaryPath"
