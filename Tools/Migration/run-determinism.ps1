# Runs BTBDeterminism: two identical Finch simulations from the same state and input timeline.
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
$log = Join-Path $root ("Saved/Logs/P2Determinism-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project), '-unattended', '-nullrhi', '-nosplash', '-nosound',
    '-ExecCmds="Automation RunTests BTB.Diag.VehicleDeterminism"',
    '-TestExit="Automation Test Queue Empty"', ('-abslog="{0}"' -f $log)
)
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(600000)) {
    Stop-Process -Id $process.Id
    throw "Determinism run timed out. See $log"
}
$success = Select-String -LiteralPath $log -Pattern 'Result=\{Success\} Name=\{VehicleDeterminism\}'
$failure = Select-String -LiteralPath $log -Pattern 'Result=\{Fail\}'
$detail = Select-String -LiteralPath $log -Pattern 'Vehicle determinism:' | Select-Object -First 1
if (!$success -or $failure) { throw "Determinism failed. See $log" }

$toolDirectory = Join-Path $root 'Saved/BTBTools'
New-Item -ItemType Directory -Force $toolDirectory | Out-Null
$summary = [pscustomobject]@{
    schemaVersion = 1
    tool = 'BTBDeterminism'
    mode = 'two-identical-simulations'
    detail = if ($detail) { $detail.Line } else { '' }
    passed = $true
    log = $log
}
$summaryPath = Join-Path $toolDirectory 'determinism.json'
$summary | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 $summaryPath
Write-Output $summary.detail
Write-Output "summary: $summaryPath"
