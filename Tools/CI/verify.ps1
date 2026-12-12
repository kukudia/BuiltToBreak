# Builds the pinned Editor target and runs the project automation suite.
param(
    [Parameter(Mandatory)][string] $Engine,
    [string] $CommitRange,
    [ValidateRange(60, 7200)][int] $AutomationTimeoutSeconds = 1200
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$engineRoot = (Resolve-Path -LiteralPath $Engine).Path
$version = Get-Content (Join-Path $engineRoot 'Build/Build.version') -Raw | ConvertFrom-Json
if ($version.Changelist -ne 61469031) { throw "Expected UE CL 61469031, got $($version.Changelist)" }
if ($CommitRange) {
    $subjects = git -C $root log --format=%s $CommitRange
    if ($LASTEXITCODE -ne 0) { throw "Could not inspect $CommitRange" }
    $invalid = $subjects | Where-Object { $_ -cnotmatch '^Summary: \S' }
    if ($invalid) { throw "Commit subjects must start with Summary: $($invalid -join ', ')" }
}

$project = Join-Path $root 'BuiltToBreak.uproject'
$build = Join-Path $engineRoot 'Build/BatchFiles/Build.bat'
& $build BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$runId = [guid]::NewGuid()
$log = Join-Path $root ("Saved/Logs/CI-{0}.log" -f $runId)
$testProfile = Join-Path $root ("Saved/Automation/CI-{0}" -f $runId)
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$editor = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
# PIE enters the real menu and reads the default Workshop library. Isolate that library
# and the Editor preferences from the developer's saves and previous automation runs.
# The suite also checks projected HUD hitboxes, cargo visuals and an actual screenshot.
$process = Start-Process -FilePath $editor -ArgumentList @(
    ('"{0}"' -f $project), '-unattended', '-d3d12', '-RenderOffscreen', '-nosplash', '-nosound',
    ('-UserDir="{0}"' -f $testProfile),
    '-ExecCmds="Automation RunTests BTB"', '-TestExit="Automation Test Queue Empty"',
    ('-abslog="{0}"' -f $log)
) -WindowStyle Hidden -PassThru
# A fresh release install may need several minutes to build its first shader cache before PIE starts.
if (!$process.WaitForExit($AutomationTimeoutSeconds * 1000)) {
    Stop-Process -Id $process.Id
    throw "Editor automation timed out. See $log"
}
$results = @(Select-String -LiteralPath $log -Pattern 'Test Completed\. Result=\{([^}]+)\}')
$results | ForEach-Object { Write-Output $_.Line }
if ($process.ExitCode -ne 0 -or $results.Count -eq 0 -or
    ($results | Where-Object { $_.Matches[0].Groups[1].Value -ne 'Success' }) -or
    !(Select-String -LiteralPath $log -SimpleMatch 'Automation Test Queue Empty' | Where-Object Line -Match 'tests? performed')) {
    throw "Editor automation failed or did not complete. See $log"
}
