# Runs the P3 fracture burst: fixed simultaneous hull breaks, frame cost and object settle.
param(
    [Parameter(Mandatory)][string] $Engine,
    [int] $Ships = 16,
    [switch] $Trace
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
$report = Join-Path $root ("Saved/BTBFracture/fracture-burst-{0}.json" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $report) | Out-Null
$log = Join-Path $root ("Saved/Logs/P3Fracture-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$map = '/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBFractureBurstGameMode'
$arguments = @(
    ('"{0}"' -f $project),
    ('"{0}"' -f $map),
    '-game', '-nullrhi', '-unattended', '-nosplash', '-nosound', '-BTBFractureBurst',
    "-FractureShips=$Ships",
    ('-FractureReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($Trace) {
    $traceFile = [IO.Path]::ChangeExtension($report, '.utrace')
    $arguments += @('-trace=cpu,frame', ('-tracefile="{0}"' -f $traceFile))
}
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "P3 fracture burst timed out. See $log"
}
if (!(Test-Path $report)) { throw "P3 fracture burst produced no report. See $log" }
$json = Get-Content $report -Raw | ConvertFrom-Json
Write-Output ("passed={0} ships={1} fractured={2} fragments={3} retained={4} burst={5:N3}ms objectsDelta={6}" -f `
    $json.passed, $json.ships, $json.fractured, $json.fragments, $json.retainedParts, $json.burstMs,
    $json.objectDeltaAfterSettle)
$result = Select-String -LiteralPath $log -SimpleMatch 'BTBFractureBurst: PASS'
$fatal = Select-String -LiteralPath $log -Pattern 'Assertion failed|Fatal error|Ensure condition failed'
if ($process.ExitCode -ne 0 -or !$json.passed -or !$result -or $fatal) {
    throw "P3 fracture burst failed (exit $($process.ExitCode)). See $log and $report"
}
Write-Output $result.Line
Write-Output "report: $report"
Write-Output "log: $log"
if ($Trace) {
    if (!(Test-Path -LiteralPath $traceFile -PathType Leaf)) { throw "No CPU trace was saved. See $log" }
    Write-Output "trace: $traceFile"
}
