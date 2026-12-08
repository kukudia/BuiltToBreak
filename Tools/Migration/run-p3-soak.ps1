# Runs the P3 soak: continuous fleet engagement with BTBMemProbe and a trend summary.
param(
    [Parameter(Mandatory)][string] $Engine,
    [int] $Minutes = 15,
    [int] $ShipsPerTeam = 10,
    [string] $ExistingMemCsv = '',
    [string] $ExistingReport = '',
    [switch] $Quick
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$engineRoot = (Resolve-Path -LiteralPath $Engine).Path
$version = Get-Content (Join-Path $engineRoot 'Build/Build.version') -Raw | ConvertFrom-Json
if ($version.Changelist -ne 60738873) { throw "Expected UE CL 60738873, got $($version.Changelist)" }

$seconds = $Minutes * 60
$project = Join-Path $root 'BuiltToBreak.uproject'
$report = if ($ExistingReport) { (Resolve-Path -LiteralPath $ExistingReport).Path }
          else { Join-Path $root 'Saved/BTBBench/soak-engagement.json' }
$memCsv = if ($ExistingMemCsv) { (Resolve-Path -LiteralPath $ExistingMemCsv).Path }
          else { Join-Path $root 'Saved/BTBBench/soak-mem.csv' }
$log = ''

if (!$ExistingMemCsv) {
    & (Join-Path $engineRoot 'Build/BatchFiles/Build.bat') BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
    if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

    $editor = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
    $log = Join-Path $root ("Saved/Logs/P3Soak-{0}.log" -f [guid]::NewGuid())
    New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
    Remove-Item $memCsv -ErrorAction SilentlyContinue

    $arguments = @(
        ('"{0}"' -f $project),
        '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBFleetEngagementGameMode"',
        '-game', '-dx12', '-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720', '-unattended', '-nosplash',
        '-nosound', "-BTBShips=$ShipsPerTeam", '-Warmup=10', "-Duration=$seconds", '-BTBSoak',
        '-BTBMemProbe', ('-BTBMemProbePath="{0}"' -f $memCsv),
        ('-BenchReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
    )
    $process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $timeout = ($seconds + 240) * 1000
    if (!$process.WaitForExit($timeout)) {
        Stop-Process -Id $process.Id
        throw "Soak timed out. See $log"
    }
}
if (!(Test-Path $report)) { throw "Soak produced no engagement report. See $log" }
if (!(Test-Path $memCsv)) { throw "Soak produced no memory CSV. See $log" }

$json = Get-Content $report -Raw | ConvertFrom-Json
$rows = @(Import-Csv $memCsv)
if ($rows.Count -lt 10) { throw "Soak memory samples are insufficient ($($rows.Count))." }
# Exclude load-in and teardown: only the steady engagement window feeds the leak trend.
$steadyStart = 10.0
$steadyEnd = [Math]::Max($steadyStart + 1.0, $seconds - 10.0)
$steadyRows = @($rows | Where-Object {
    [double]$_.timeSeconds -ge $steadyStart -and [double]$_.timeSeconds -le $steadyEnd
})
if ($steadyRows.Count -lt 10) { throw "Soak steady-window samples are insufficient ($($steadyRows.Count))." }

function Get-SlopePerMinute([object[]] $samples, [string] $field) {
    $n = $samples.Count
    $sumX = 0.0; $sumY = 0.0; $sumXY = 0.0; $sumXX = 0.0
    foreach ($sample in $samples) {
        $x = [double]$sample.timeSeconds
        $y = [double]$sample.$field
        $sumX += $x; $sumY += $y; $sumXY += $x * $y; $sumXX += $x * $x
    }
    $denominator = $n * $sumXX - $sumX * $sumX
    if ($denominator -eq 0) { return 0.0 }
    return (($n * $sumXY - $sumX * $sumY) / $denominator) * 60.0
}

$first = $steadyRows[0]
$last = $steadyRows[$steadyRows.Count - 1]
$physicalStart = [double]$first.physicalUsedMB
$physicalEnd = [double]$last.physicalUsedMB
$physicalMax = ($steadyRows | Measure-Object -Property physicalUsedMB -Maximum).Maximum
$vramStart = [double]$first.vramMB
$vramEnd = [double]$last.vramMB
$vramMax = ($steadyRows | Measure-Object -Property vramMB -Maximum).Maximum
$objectsStart = [double]$first.objectCount
$objectsEnd = [double]$last.objectCount
$objectsMax = ($steadyRows | Measure-Object -Property objectCount -Maximum).Maximum
$physicalSlope = Get-SlopePerMinute $steadyRows 'physicalUsedMB'
$vramSlope = Get-SlopePerMinute $steadyRows 'vramMB'
$objectsSlope = Get-SlopePerMinute $steadyRows 'objectCount'
$duration = [double]$last.timeSeconds - [double]$first.timeSeconds

$physicalGrowth = $physicalEnd - $physicalStart
$vramGrowth = $vramEnd - $vramStart
$objectsGrowth = $objectsEnd - $objectsStart
$physicalLimit = [Math]::Max(100.0, $physicalStart * 0.05)
$objectLimit = [Math]::Max(1000.0, $objectsStart * 0.10)
$vramLimit = [Math]::Max(200.0, $vramStart * 0.10)

$passed = $duration -ge ($seconds * 0.9) -and $physicalGrowth -le $physicalLimit -and
    $objectsGrowth -le $objectLimit -and ($vramEnd -le 0 -or $vramGrowth -le $vramLimit) -and
    $json.passed -and $json.shots -gt 0 -and $json.hits -gt 0

$summary = [pscustomobject]@{
    schemaVersion = 1
    tool = 'BTBSoak'
    minutes = $Minutes
    ships = $json.ships
    turrets = $json.turrets
    scheduledSeconds = $seconds
    measuredSeconds = [Math]::Round($duration, 2)
    memorySamples = $steadyRows.Count
    physical = [pscustomobject]@{
        startMB = [Math]::Round($physicalStart, 2)
        endMB = [Math]::Round($physicalEnd, 2)
        peakMB = [Math]::Round($physicalMax, 2)
        growthMB = [Math]::Round($physicalGrowth, 2)
        limitMB = [Math]::Round($physicalLimit, 2)
        slopeMBPerMinute = [Math]::Round($physicalSlope, 3)
    }
    vram = [pscustomobject]@{
        startMB = [Math]::Round($vramStart, 2)
        endMB = [Math]::Round($vramEnd, 2)
        peakMB = [Math]::Round($vramMax, 2)
        growthMB = [Math]::Round($vramGrowth, 2)
        limitMB = [Math]::Round($vramLimit, 2)
        slopeMBPerMinute = [Math]::Round($vramSlope, 3)
    }
    objects = [pscustomobject]@{
        start = [Math]::Round($objectsStart, 0)
        end = [Math]::Round($objectsEnd, 0)
        peak = [Math]::Round($objectsMax, 0)
        growth = [Math]::Round($objectsGrowth, 0)
        limit = [Math]::Round($objectLimit, 0)
        slopePerMinute = [Math]::Round($objectsSlope, 2)
    }
    shots = $json.shots
    hits = $json.hits
    report = $report
    memCsv = $memCsv
    log = $log
    passed = [bool]$passed
}
$summaryPath = Join-Path $root 'Saved/BTBBench/soak.json'
$summary | ConvertTo-Json -Depth 6 | Set-Content -Encoding utf8 $summaryPath
Write-Output ("passed={0} seconds={1:N1} physical={2:N1}->{3:N1}MB vram={4:N1}->{5:N1}MB objects={6}->{7}" -f `
    $summary.passed, $summary.measuredSeconds, $summary.physical.startMB, $summary.physical.endMB,
    $summary.vram.startMB, $summary.vram.endMB, $summary.objects.start, $summary.objects.end)
Write-Output "summary: $summaryPath"
if (!$passed) { throw "Soak trend failed. See $summaryPath" }
