# Runs the P3 salvage smoke: salvage modules on the defender, wreck loot, collection drones, cargo return.
param(
    [Parameter(Mandatory)][string] $Engine,
    [switch] $Render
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
$report = Join-Path $root ("Saved/BTBSiege/salvage-smoke-{0}.json" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $report) | Out-Null
$log = Join-Path $root ("Saved/Logs/P3Salvage-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project),
    '"/Game/BTB/Maps/L_MeridianSiege"',
    '-game', '-unattended', '-nosplash', '-nosound', '-BTBSalvageSmoke',
    ('-SalvageReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($Render) {
    $screenshot = [IO.Path]::ChangeExtension($report, '.png')
    $arguments += @('-d3d12', '-RenderOffscreen', '-Windowed', '-ResX=1280', '-ResY=720', '-ForceRes',
        ('-SiegeScreenshot="{0}"' -f $screenshot))
} else {
    $arguments += '-nullrhi'
}
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "P3 salvage smoke timed out. See $log"
}
if (!(Test-Path $report)) { throw "P3 salvage smoke produced no report. See $log" }

$json = Get-Content $report -Raw | ConvertFrom-Json
Write-Output ("passed={0} holds={1} bots={2} drops={3} special={4} coins={5} deliveries={6} cargoSaved={7}" -f `
    $json.passed, $json.salvageHolds, $json.salvageBots, $json.salvageDrops, $json.salvageSpecialStored,
    $json.salvageCoinsStored, $json.salvageDeliveries, $json.returnCargoSaved)

$result = Select-String -LiteralPath $log -SimpleMatch 'BTBSiegeSmoke: PASS'
$fatal = Select-String -LiteralPath $log -Pattern 'Assertion failed|Fatal error|Ensure condition failed'
if ($process.ExitCode -ne 0 -or !$json.passed -or !$result -or $fatal) {
    throw "P3 salvage smoke failed (exit $($process.ExitCode)). See $log and $report"
}
Write-Output $result.Line
Write-Output "report: $report"
Write-Output "log: $log"
if ($Render) {
    if (!(Test-Path -LiteralPath $screenshot -PathType Leaf)) { throw "No screenshot was saved. See $log" }
    Write-Output "screenshot: $screenshot"
}
