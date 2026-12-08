# Runs the P3 audio audit: sustained combat SFX, voice peak and limiter drop rate.
param(
    [Parameter(Mandatory)][string] $Engine,
    [double] $Seconds = 60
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
$report = Join-Path $root ("Saved/BTBAudio/audio-audit-{0}.json" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $report) | Out-Null
$log = Join-Path $root ("Saved/Logs/P3Audio-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project),
    '"/Game/BTB/Maps/L_FinchPreview?game=/Script/BuiltToBreak.BTBAudioAuditGameMode"',
    '-game', '-dx12', '-RenderOffscreen', '-windowed', '-ResX=320', '-ResY=180', '-unattended', '-nosplash',
    '-BTBAudioAudit', "-AudioDuration=$Seconds", ('-AudioReport="{0}"' -f $report),
    ('-abslog="{0}"' -f $log)
)
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "P3 audio audit timed out. See $log"
}
if (!(Test-Path $report)) { throw "P3 audio audit produced no report. See $log" }
$json = Get-Content $report -Raw | ConvertFrom-Json
Write-Output ("passed={0} peakVoices={1} virtualPeak={2} requests={3} hardDrop={4:P2} maxSubmission={5:N3}ms" -f `
    $json.passed, $json.peakActiveVoices, $json.peakVirtualVoices, $json.requests, $json.hardDropRate,
    $json.gameThreadMaxMs)
$threadOk = $json.audioThreadMeasured -and $json.audioThreadMsPerCallback -le 1.5 -and $json.audioThreadName -match 'Render|Device'
$result = Select-String -LiteralPath $log -SimpleMatch 'BTBAudioAudit: PASS'
$fatal = Select-String -LiteralPath $log -Pattern 'Assertion failed|Fatal error|Ensure condition failed'
if ($process.ExitCode -ne 0 -or !$json.passed -or !$threadOk -or !$result -or $fatal) {
    throw "P3 audio audit failed (exit $($process.ExitCode)). See $log and $report"
}
Write-Output $result.Line
Write-Output "report: $report"
Write-Output "log: $log"
