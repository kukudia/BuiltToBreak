# Builds the pinned Editor target and plays the trial through a real UE game world.
param(
    [Parameter(Mandatory)][string] $Engine,
    [switch] $Rendered
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$engineRoot = (Resolve-Path -LiteralPath $Engine).Path
$version = Get-Content (Join-Path $engineRoot 'Build/Build.version') -Raw | ConvertFrom-Json
if ($version.Changelist -ne 60738873) { throw "Expected UE CL 60738873, got $($version.Changelist)" }

$project = Join-Path $root 'BuiltToBreak.uproject'
$build = Join-Path $engineRoot 'Build/BatchFiles/Build.bat'
& $build BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$editor = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
$log = Join-Path $root ("Saved/Logs/P2Trial-{0}.log" -f [guid]::NewGuid())
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$runtime = if ($Rendered) {
    @('-dx12', '-windowed', '-ResX=1280', '-ResY=720', '-BTBTrialCapture')
} else {
    @('-nullrhi', '-nosound')
}
$process = Start-Process -FilePath $editor -ArgumentList (@(
    ('"{0}"' -f $project), '-game', '-unattended', '-nosplash', '-BTBTrialSmoke',
    ('-abslog="{0}"' -f $log)
) + $runtime) -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(120000)) {
    Stop-Process -Id $process.Id
    throw "P2 trial smoke timed out. See $log"
}

$result = Select-String -LiteralPath $log -SimpleMatch 'BTBTrialSmoke: PASS pause between waves, win, restart, loss, restart'
$fatal = Select-String -LiteralPath $log -Pattern 'Assertion failed|Fatal error|Ensure condition failed'
if ($process.ExitCode -ne 0 -or !$result -or $fatal) {
    throw "P2 trial smoke failed (exit $($process.ExitCode)). See $log"
}
if ($Rendered) {
    foreach ($line in @('LogD3D12RHI:', 'LogAudioMixer: Display: Using Audio Hardware Device',
        'LogBTBAudio: Display: Played Fire', 'LogBTBAudio: Display: Played Hit', 'LogBTBAudio: Display: Played Explosion')) {
        if (!(Select-String -LiteralPath $log -SimpleMatch $line -Quiet)) {
            throw "P2 rendered trial missing '$line'. See $log"
        }
    }
}
Write-Output $result.Line
Write-Output "Log: $log"
