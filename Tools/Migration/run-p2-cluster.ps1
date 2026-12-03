# Runs the M10/M11 cluster rebuild probe and prints the native-path decision.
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
$report = Join-Path $root 'Saved/BTBBench/cluster-finch.json'
$log = Join-Path $root ("Saved/Logs/P2Cluster-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project),
    '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBBenchGameMode"',
    '-game', '-nullrhi', '-unattended', '-nosplash', '-nosound', '-BTBBench=cluster',
    '-Fixture="Docs/Migration/Fixtures/Finch.design.json"',
    ('-BenchReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "Cluster probe timed out. See $log"
}
$json = Get-Content $report -Raw | ConvertFrom-Json
Write-Output ("clusters/ship={0} triangles/ship={1} reduction={2:P1} build={3:N3}ms decision={4}" -f `
    $json.clustersPerShip, $json.trianglesPerShip, $json.triangleReduction, $json.buildMs, $json.decision)
if (!$json.passed -or !$json.m10TargetMet) { throw "Cluster probe failed. See $report" }
Write-Output "report: $report"
