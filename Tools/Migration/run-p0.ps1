
# Runs a single P0 probe and requires a fresh, passing JSON report.
param(
    [Parameter(Mandatory)][string] $Executable,
    [ValidateSet('query','chaos-sparse','chaos-dense','static-hism','root-ism','root-hism','batch-ism','assembly')]
    [string] $Scenario = 'query',
    [ValidateRange(2,40)][int] $Ships = 2,
    [ValidateRange(0,120)][double] $Warmup = 6,
    [ValidateRange(0.001,120)][double] $Duration = 22,
    [ValidateRange(1,40)][int] $SplitShips,
    [ValidateSet('v0','v1')][string] $QueryVersion,
    [string] $Fixture,
    [string] $Report,
    [switch] $NullRhi
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$exe = (Resolve-Path -LiteralPath $Executable).Path
$project = Join-Path $root 'BuiltToBreak.uproject'
if (!$Fixture) { $Fixture = Join-Path $root 'Docs/Migration/Fixtures/Finch.design.json' }
if ($QueryVersion -and ($Scenario -ne 'query' -or $Ships -ne 40)) {
    throw 'QueryVersion requires the query scenario and 40 ships.'
}
if (!$Report) {
    $stem = if ($QueryVersion) { "query-40-$QueryVersion" } else { "$Scenario-$Ships" }
    $Report = Join-Path $root "Saved/BTBBench/$stem.json"
}
$fixturePath = (Resolve-Path -LiteralPath $Fixture).Path
$reportPath = [IO.Path]::GetFullPath($Report)
$format = [Globalization.CultureInfo]::InvariantCulture
$arguments = @(
    '/Engine/Maps/Entry?game=/Script/BuiltToBreak.BTBBenchGameMode'
    '-game', '-unattended', '-nosplash', '-nosound', '-windowed', '-ResX=1280', '-ResY=720'
    "-BTBBench=$Scenario", "-Ships=$Ships", '-Seed=4721'
    "-Warmup=$($Warmup.ToString($format))", "-Duration=$($Duration.ToString($format))"
    ('-Fixture="{0}"' -f $fixturePath), ('-BenchReport="{0}"' -f $reportPath)
    ('-abslog="{0}.log"' -f $reportPath)
)
if ([IO.Path]::GetFileName($exe) -match '^UnrealEditor(-Cmd)?\.exe$') {
    $arguments = @('"{0}"' -f $project) + $arguments
}
if ($PSBoundParameters.ContainsKey('SplitShips')) {
    if ($Scenario -notlike 'chaos-*' -or $SplitShips -gt $Ships) {
        throw 'SplitShips requires a Chaos scenario and must not exceed Ships.'
    }
    $arguments += "-SplitShips=$SplitShips"
}
$arguments += $(if ($NullRhi) { '-nullrhi' } else { '-dx12' })
if ($QueryVersion) { $arguments += "-QueryVersion=$QueryVersion" }
New-Item -ItemType Directory -Force ([IO.Path]::GetDirectoryName($reportPath)) | Out-Null
if (Test-Path -LiteralPath $reportPath) {
    throw "Report already exists. Choose a new -Report path: $reportPath"
}
$process = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -Wait -WindowStyle Hidden
if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $reportPath)) {
    throw "BTBBench exit $($process.ExitCode). See $reportPath.log"
}
$result = Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 | ConvertFrom-Json
if (!$result.passed) { throw "BTBBench failed: $($result.error)" }
Write-Output $reportPath
