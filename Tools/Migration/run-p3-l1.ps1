# Runs the P3 L1 acceptance load: 40 Finch, 160 turrets, 6s warmup + 60s x3, fixed L1 camera.
[CmdletBinding(DefaultParameterSetName = 'Editor')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Editor')][string] $Engine,
    [Parameter(Mandatory, ParameterSetName = 'Packaged')][string] $PackagedExecutable,
    [ValidateRange(1, 2147483647)][int] $Runs = 3,
    [ValidateRange(1, 20)][int] $ShipsPerTeam = 20,
    [double] $Duration = 60,
    [double] $Warmup = 6,
    [string] $OutputDirectory
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$isEditor = $PSCmdlet.ParameterSetName -eq 'Editor'
$launchPrefix = @()
$fixtureOptions = @()
if ($isEditor) {
    $engineRoot = (Resolve-Path -LiteralPath $Engine).Path
    $version = Get-Content (Join-Path $engineRoot 'Build/Build.version') -Raw | ConvertFrom-Json
    if ($version.Changelist -ne 60738873) { throw "Expected UE CL 60738873, got $($version.Changelist)" }
    $project = Join-Path $root 'BuiltToBreak.uproject'
    & (Join-Path $engineRoot 'Build/BatchFiles/Build.bat') BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
    if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }
    $executable = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
    $launchPrefix = @(('"{0}"' -f $project))
    # Keep the Editor fixture paused through sampling, with the low-memory safeguard active.
    $fixtureOptions = @('-game', '-ForceDPCVars=gc.PauseGCTimeLimitSeconds=0')
} else {
    $executable = (Resolve-Path -LiteralPath $PackagedExecutable).Path
}

if (!$OutputDirectory) {
    $OutputDirectory = Join-Path $root ('Saved/BTBBench/L1-{0}' -f [guid]::NewGuid())
}
# An existing directory could contain reports from a different executable or run.
$output = (New-Item -ItemType Directory -Path $OutputDirectory -ErrorAction Stop).FullName
$revision = git -C $root rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Could not record the checkout revision.' }
Write-Output "L1 evidence: $output"

$results = @()
$failures = @()
for ($run = 1; $run -le $Runs; $run++) {
    $report = Join-Path $output ("L1-{1}-r{0}.json" -f $run, ($ShipsPerTeam * 2))
    $log = Join-Path $output ("P3L1-r{0}.log" -f $run)
    $arguments = $launchPrefix + @(
        '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBFleetEngagementGameMode"',
        '-dx12', '-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720', '-unattended', '-nosplash', '-nosound', '-log',
        ('-BTBShips={0}' -f $ShipsPerTeam), "-Warmup=$Warmup", "-Duration=$Duration",
        '-BTBStrict', '-BTBL1',
        ('-BenchReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
    ) + $fixtureOptions
    $process = Start-Process -FilePath $executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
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
        gcPauseLimitSeconds = $json.gcPauseLimitSeconds
        gcPausedAtFinish = $json.gcPausedAtFinish
        passed = $json.passed
        exitCode = $json.exitCode
        report = $report
        log = $log
    }
    $results += $entry
    $expectedShips = $ShipsPerTeam * 2
    $expectedTurrets = $ShipsPerTeam * 8
    $valid = $json.ships -eq $expectedShips -and $json.turrets -eq $expectedTurrets -and
        $json.requestedSeconds -eq $Duration -and $json.frameIntervalMs.samples -gt 0 -and
        $json.engine -match '^5\.9\.0-60738873\+' -and $json.rhi -eq 'D3D12'
    if ($isEditor) {
        $valid = $valid -and $json.gcPauseLimitSeconds -eq 0 -and $json.gcPausedAtFinish -eq $true
    }
    if (!$json.passed -or $process.ExitCode -ne 0 -or !$valid -or $p95 -gt 16.67 -or $max -gt 33 -or $tail -ge 0.005 -or
        ($vram -gt 0 -and $vram -gt 6500) -or $json.shots -le 0 -or $json.hits -le 0) {
        $entry.passed = $false
        $failures += $run
        Write-Warning "L1 run $run failed: $($json.error). See $report"
    }
    Write-Output ("run {0}: p95={1:N3}ms p99={2:N3}ms max={3:N3}ms tail={4:P3} vram={5:N1}MB shots={6} passed={7}" -f `
        $run, $p95, $p99, $max, $tail, $vram, $json.shots, $entry.passed)
}

$summary = [pscustomobject]@{
    schemaVersion = 1
    tool = 'BTBL1'
    revision = if ($isEditor) { $revision } else { $null }
    launchMode = $PSCmdlet.ParameterSetName
    executableSha256 = (Get-FileHash -LiteralPath $executable).Hash
    passed = $failures.Count -eq 0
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
$summaryPath = Join-Path $output ('L1-{0}-summary.json' -f ($ShipsPerTeam * 2))
$summary | ConvertTo-Json -Depth 6 | Set-Content -Encoding utf8 $summaryPath
Write-Output "summary: $summaryPath"
if ($failures.Count -gt 0) {
    throw "L1 failed in round(s) $($failures -join ', '). See $summaryPath"
}
