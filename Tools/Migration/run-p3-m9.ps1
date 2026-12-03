# Runs the P3 M9 world smoke: a real far patrol abstracts while offscreen and resumes when approached.
param(
    [Parameter(Mandatory)][string] $Engine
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
$report = Join-Path $root ("Saved/BTBM9/m9-world-{0}.json" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $report) | Out-Null
$log = Join-Path $root ("Saved/Logs/P3M9-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$map = '/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBWorldGameMode'
$arguments = @(
    ('"{0}"' -f $project),
    ('"{0}"' -f $map),
    '-game', '-nullrhi', '-unattended', '-nosplash', '-nosound', '-BTBM9Smoke',
    ('-M9Report="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "P3 M9 smoke timed out. See $log"
}
if (!(Test-Path $report)) { throw "P3 M9 smoke produced no report. See $log" }
$json = Get-Content $report -Raw | ConvertFrom-Json
Write-Output ("passed={0} patrol={1} abstractedAtStart={2} resumed={3} steps={4} travel={5:N0}cm" -f `
    $json.passed, $json.m9Patrol, $json.m9AbstractedAtStart, $json.m9Resumed, $json.m9Steps, $json.m9TravelCm)
$result = Select-String -LiteralPath $log -SimpleMatch 'BTBWorldSmoke: PASS'
$fatal = Select-String -LiteralPath $log -Pattern 'Assertion failed|Fatal error|Ensure condition failed'
$valid = $json.m9Patrol -ge 4 -and $json.m9AbstractedAtStart -and $json.m9Resumed -and
    $json.m9Steps -gt 0 -and $json.m9TravelCm -gt 500
if ($process.ExitCode -ne 0 -or !$json.passed -or !$valid -or !$result -or $fatal) {
    throw "P3 M9 smoke failed (exit $($process.ExitCode)). See $log and $report"
}
Write-Output $result.Line
Write-Output "report: $report"
Write-Output "log: $log"
