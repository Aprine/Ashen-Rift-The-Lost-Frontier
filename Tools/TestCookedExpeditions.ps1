param(
    [Parameter(Mandatory)]
    [string]$StagedBuildRoot
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = (Resolve-Path -LiteralPath $StagedBuildRoot).Path
$game = Join-Path $buildRoot 'AshenRift/Binaries/Win64/AshenRift.exe'
$project = Join-Path $buildRoot 'AshenRift/AshenRift.uproject'
if (!(Test-Path -LiteralPath $game -PathType Leaf) -or !(Test-Path -LiteralPath $project -PathType Leaf)) {
    throw 'Expected a staged Windows Development build with AshenRift.exe and AshenRift.uproject.'
}

$runId = '{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), [guid]::NewGuid().ToString('N').Substring(0, 8)
$runRoot = Join-Path $projectRoot "Saved/CookedExpeditionTests/$runId"
foreach ($suite in 'Expeditions', 'RouteExpeditions', 'FirstRuinsGuide', 'RuinsTreatment', 'BranchWing', 'DungeonSight', 'Dodge') {
    $run = Join-Path $runRoot $suite
    New-Item -ItemType Directory -Path $run | Out-Null
    $log = Join-Path $run 'Game.log'
    $reportDir = Join-Path $run 'Report'
    $test = "AshenRift.Integration.$suite"
    $seed = if ($suite -eq 'DungeonSight') { 7869 } else { 9 }

    $start = [Diagnostics.ProcessStartInfo]::new($game)
    $start.WorkingDirectory = Split-Path -Parent $game
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.Arguments = @(
        ('"{0}"' -f $project),
        '/Game/AshenRift/Maps/Map_Hub', '-nullrhi', '-RenderOffscreen', '-unattended', '-nop4', '-nosplash', '-nosound',
        '-ARTestProfile', "-ARExpeditionSeed=$seed",
        ('-UserDir="{0}/"' -f $run.Replace('\', '/')),
        ('-abslog="{0}"' -f $log),
        ('-ReportExportPath="{0}"' -f $reportDir),
        ('-ExecCmds="Automation RunTests {0}"' -f $test),
        '-TestExit="Automation Test Queue Empty"'
    ) -join ' '

    $process = [Diagnostics.Process]::Start($start)
    try {
        $elapsed = [Diagnostics.Stopwatch]::StartNew()
        while (!$process.WaitForExit(200)) {
            $process.Refresh()
            if ($process.MainWindowHandle -ne [IntPtr]::Zero) { throw "Cooked game unexpectedly opened a window. See $log" }
            if ($elapsed.Elapsed.TotalSeconds -ge 120) { throw "Cooked test timed out. See $log" }
        }
        if ($process.ExitCode -ne 0) { throw "Cooked game exited with code $($process.ExitCode). See $log" }
    } finally {
        if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
        $process.Dispose()
    }

    $reportFile = Join-Path $reportDir 'index.json'
    if (!(Test-Path -LiteralPath $reportFile -PathType Leaf)) { throw "Cooked test report missing. See $log" }
    $report = Get-Content -LiteralPath $reportFile -Raw | ConvertFrom-Json
    if ($report.failed -ne 0 -or $report.notRun -ne 0 -or $report.succeeded -ne 1 -or
        $report.tests[0].fullTestPath -ne $test) {
        throw "$test failed in the staged build. See $reportFile"
    }
    Write-Output "$test passed in the staged build. Logs: $run"
}
