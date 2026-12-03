# Runs the P2 large-ship load benchmark (1,129-part HeavyFinch graybox design).
param(
    [Parameter(Mandatory)][string] $Engine,
    [string] $Fixture = 'Docs/Migration/Fixtures/HeavyFinch.design.json'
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
$fixturePath = if ([System.IO.Path]::IsPathRooted($Fixture)) { $Fixture } else { Join-Path $root $Fixture }
$report = Join-Path $root 'Saved/BTBBench/load-heavy-finch.json'
$log = Join-Path $root ("Saved/Logs/P2Load-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project),
    '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBBenchGameMode"',
    '-game', '-nullrhi', '-unattended', '-nosplash', '-nosound', '-BTBBench=load',
    ('-Fixture="{0}"' -f $fixturePath), ('-BenchReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "Load test timed out. See $log"
}
if (!(Test-Path $report)) { throw "Load test produced no report. See $log" }
$json = Get-Content $report -Raw | ConvertFrom-Json
Write-Output ("parts={0} parse={1:N2}ms initialize={2:N2}ms total={3:N2}ms budget={4}ms passed={5}" -f `
    $json.parts, $json.fixtureReadParseConvertMs, $json.vehicleInitializeMs, $json.totalLoadMs,
    $json.loadBudgetMs, $json.passed)
if (!$json.passed -or $json.totalLoadMs -gt 10000) { throw "Large-ship load budget failed. See $report" }
Write-Output "report: $report"
