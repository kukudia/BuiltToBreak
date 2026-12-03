# Records the P2 one-ship demo, then encodes the captured frames to MP4 when ffmpeg is available.
param(
    [Parameter(Mandatory)][string] $Engine,
    [double] $Seconds = 30,
    [string] $Ffmpeg = ''
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$engineRoot = (Resolve-Path -LiteralPath $Engine).Path
$project = Join-Path $root 'BuiltToBreak.uproject'
& (Join-Path $engineRoot 'Build/BatchFiles/Build.bat') BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$editor = Join-Path $engineRoot 'Binaries/Win64/UnrealEditor-Cmd.exe'
$log = Join-Path $root ("Saved/Logs/P2Demo-{0}.log" -f [guid]::NewGuid())
$artifactRoot = Join-Path $root 'LocalArtifacts/P2/Demo'
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$arguments = @(
    ('"{0}"' -f $project), '-game', '-dx12', '-windowed', '-ResX=1280', '-ResY=720',
    '-unattended', '-nosplash', '-nosound', '-BTBDemo', "-DemoSeconds=$Seconds",
    ('-abslog="{0}"' -f $log)
)
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(600000)) {
    Stop-Process -Id $process.Id
    throw "Demo recording timed out. See $log"
}
$done = Select-String -LiteralPath $log -Pattern 'BTBDemo: stopped at \d+ frames in (.+)$' | Select-Object -Last 1
$fatal = Select-String -LiteralPath $log -Pattern 'Assertion failed|Fatal error|Ensure condition failed'
if ($process.ExitCode -ne 0 -or !$done -or $fatal) { throw "Demo did not finish. See $log" }
$directory = Get-Item -LiteralPath $done.Matches[0].Groups[1].Value
$frames = @(Get-ChildItem $directory.FullName -Filter 'Demo-*.png')
if ($frames.Count -eq 0) { throw "No demo frames in $($directory.FullName). See $log" }

$ffmpegPath = $Ffmpeg
if (!$ffmpegPath) {
    $command = Get-Command ffmpeg -ErrorAction SilentlyContinue
    if ($command) { $ffmpegPath = $command.Source }
    elseif (Test-Path 'C:\Users\12046\.codex\bin\ffmpeg.exe') { $ffmpegPath = 'C:\Users\12046\.codex\bin\ffmpeg.exe' }
}
$fps = [math]::Max(1.0, [math]::Round($frames.Count / $Seconds, 3))
$video = Join-Path $artifactRoot 'P2-Demo.mp4'
if ($ffmpegPath -and (Test-Path $ffmpegPath)) {
    $ffmpegLog = Join-Path $directory.FullName 'ffmpeg.log'
    $ffmpegArgs = @(
        '-y', '-framerate', $fps, '-i', (Join-Path $directory.FullName 'Demo-%04d.png'),
        '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-crf', '20', '-movflags', '+faststart', $video
    )
    $ffmpegProcess = Start-Process -FilePath $ffmpegPath -ArgumentList $ffmpegArgs -WindowStyle Hidden -Wait `
        -PassThru -RedirectStandardOutput $ffmpegLog -RedirectStandardError "$ffmpegLog.err"
    if ($ffmpegProcess.ExitCode -ne 0) {
        throw "ffmpeg failed with exit $($ffmpegProcess.ExitCode). See $ffmpegLog.err"
    }
    Write-Output "video: $video"
} else {
    Write-Output "ffmpeg not found; frames remain at $($directory.FullName)"
}
Write-Output "frames=$($frames.Count) fps=$fps source=$($directory.FullName)"
