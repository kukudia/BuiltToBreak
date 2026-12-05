# Runs the P3 siege stage smoke: Meridian-style base, two Finch defenders, one wave, return settlement and defeat.
param(
    [Parameter(Mandatory)][string] $Engine,
    [switch] $LiveCombat,
    [switch] $Render,
    [switch] $CapturePropulsion,
    [switch] $CaptureDiagnostics,
    [switch] $CapturePlayerKill,
    [switch] $CaptureJets,
    [switch] $CapturePartStatus,
    [switch] $CaptureLamps
)

$ErrorActionPreference = 'Stop'
if ($CapturePartStatus) { $CaptureDiagnostics = $true }
if (($CapturePropulsion -or $CaptureDiagnostics -or $CaptureJets -or $CaptureLamps) -and !$Render) { throw 'Capture requires Render' }
if ($CapturePropulsion -and $CaptureDiagnostics) { throw 'Choose one HUD drawer for the focus capture' }
if ($CapturePlayerKill -and (!$Render -or !$LiveCombat)) { throw 'CapturePlayerKill requires Render and LiveCombat' }
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$engineRoot = (Resolve-Path -LiteralPath $Engine).Path
$version = Get-Content (Join-Path $engineRoot 'Build/Build.version') -Raw | ConvertFrom-Json
if ($version.Changelist -ne 60738873) { throw "Expected UE CL 60738873, got $($version.Changelist)" }

$project = Join-Path $root 'BuiltToBreak.uproject'
& (Join-Path $engineRoot 'Build/BatchFiles/Build.bat') BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$editor = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
$report = Join-Path $root ("Saved/BTBSiege/siege-smoke-{0}.json" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $report) | Out-Null
$log = Join-Path $root ("Saved/Logs/P3Siege-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project),
    '"/Game/BTB/Maps/L_MeridianSiege"',
    '-game', '-unattended', '-nosplash', '-nosound', '-BTBSiegeSmoke',
    ('-SiegeReport="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($LiveCombat) { $arguments += '-BTBSiegeLiveCombat' }
if ($CapturePropulsion) { $arguments += '-BTBSiegeCapturePropulsion' }
if ($CaptureDiagnostics) { $arguments += '-BTBSiegeCaptureDiagnostics' }
if ($CapturePlayerKill) { $arguments += '-BTBSiegeCapturePlayerKill' }
if ($CaptureJets) { $arguments += '-BTBSiegeCaptureJets' }
if ($CapturePartStatus) { $arguments += '-BTBSiegeCapturePartStatus' }
if ($CaptureLamps) { $arguments += '-BTBSiegeCaptureLamps' }
if ($Render) {
    $screenshot = [IO.Path]::ChangeExtension($report, '.png')
    $arguments += @('-d3d12', '-RenderOffscreen', '-Windowed', '-ResX=1280', '-ResY=720', '-ForceRes',
        ('-SiegeScreenshot="{0}"' -f $screenshot))
    $hudCaptures = @('Focus', 'Clear', 'Defeat') | ForEach-Object {
        $capture = [IO.Path]::ChangeExtension($report, ".$($_.ToLowerInvariant()).png")
        $arguments += ('-Siege{0}Screenshot="{1}"' -f $_, $capture)
        $capture
    }
    if ($LiveCombat) {
        $combatScreenshot = [IO.Path]::ChangeExtension($report, '.burst.png')
        $arguments += ('-SiegeCombatScreenshot="{0}"' -f $combatScreenshot)
    }
} else {
    $arguments += '-nullrhi'
}
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(300000)) {
    Stop-Process -Id $process.Id
    throw "P3 siege smoke timed out. See $log"
}
if (!(Test-Path $report)) { throw "P3 siege smoke produced no report. See $log" }

$json = Get-Content $report -Raw | ConvertFrom-Json
Write-Output ("passed={0} hangars={1} usable={2} deployed={3} spawned={4} destroyed={5} wave={6} coins={7} settlements={8} baseHealth={9}" -f `
    $json.passed, $json.hangars, $json.usableHangarsBeforeDeploy, $json.deployed, $json.spawnedAttackers,
    $json.destroyedAttackers, $json.wave, $json.coins, $json.returnSettlements, $json.baseHealth)

$result = Select-String -LiteralPath $log -SimpleMatch 'BTBSiegeSmoke: PASS'
$fatal = Select-String -LiteralPath $log -Pattern 'Assertion failed|Fatal error|Ensure condition failed'
if ($process.ExitCode -ne 0 -or !$json.passed -or !$result -or $fatal) {
    throw "P3 siege smoke failed (exit $($process.ExitCode)). See $log and $report"
}
Write-Output $result.Line
Write-Output "report: $report"
Write-Output "log: $log"
if ($Render) {
    if (!(Test-Path -LiteralPath $screenshot -PathType Leaf)) { throw "No screenshot was saved. See $log" }
    Write-Output "screenshot: $screenshot"
    foreach ($capture in $hudCaptures) {
        if (!(Test-Path -LiteralPath $capture -PathType Leaf)) { throw "No screenshot was saved at $capture. See $log" }
        Write-Output "screenshot: $capture"
    }
    if ($LiveCombat) {
        if (!(Test-Path -LiteralPath $combatScreenshot -PathType Leaf)) { throw "No combat screenshot was saved. See $log" }
        Write-Output "combat screenshot: $combatScreenshot"
    }
}
