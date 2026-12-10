param(
    [string]$EngineRoot = '',
    [ValidateSet('/Game/AshenRift/Maps/L_FrontierDungeon', '/Game/AshenRift/Maps/L_RandomDungeon')]
    [string]$DungeonMap = '/Game/AshenRift/Maps/L_FrontierDungeon',
    [ValidateSet('Core', 'Integration.RunLoop', 'Integration.Progression', 'Integration.RandomDungeon', 'Integration.Camp', 'Integration.EnemyVariants', 'Integration.UserInterface', 'Integration.CombatFeedback', 'Integration.TeamMap', 'Integration.Expeditions', 'Integration.RouteExpeditions', 'Integration.BranchWing', 'Integration.RandomRuins', 'Integration.Dodge', 'Integration.FirstRuinsGuide', 'Integration.RegressionEdges', 'Integration.RuinsAltar', 'Integration.RuinsTreatment', 'Integration.MageEffects', 'Integration.HexerWarning', 'Integration.WardenTiming', 'Integration.TownSupplyShop', 'Integration.AmbienceAudio', 'Integration.WardenAudio', 'Integration.SaveSlots', 'Integration.DungeonSight')]
    [string[]]$Only = @(),
    [switch]$RecordWardenMix
)
$ErrorActionPreference = 'Stop'
function Resolve-UE4Root {
    param([string]$RequestedRoot)
    if (-not [string]::IsNullOrWhiteSpace($RequestedRoot)) { return $RequestedRoot }
    $regPath = 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\4.27'
    if (Test-Path -LiteralPath $regPath) {
        $installed = (Get-ItemProperty -LiteralPath $regPath -ErrorAction SilentlyContinue).InstalledDirectory
        if (-not [string]::IsNullOrWhiteSpace($installed) -and (Test-Path -LiteralPath $installed)) {
            return $installed
        }
    }
    $candidates = @(
        'C:\Program Files\Epic Games\UE_4.27',
        'D:\Epic Games\UE_4.27',
        'E:\Epic Games\UE_4.27',
        'D:\Program Files\Epic Games\UE_4.27'
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath (Join-Path $candidate 'Engine\Binaries\Win64\UE4Editor-Cmd.exe')) {
            return $candidate
        }
    }
    throw 'Unreal Engine 4.27.2 not found automatically. Pass -EngineRoot "<path_to_UE_4.27>".'
}
$EngineRoot = Resolve-UE4Root -RequestedRoot $EngineRoot
$projectRoot = Split-Path -Parent $PSScriptRoot
$editorFile = Join-Path $EngineRoot 'Engine\Binaries\Win64\UE4Editor-Cmd.exe'
if (-not (Test-Path -LiteralPath $editorFile)) { throw "UE4 editor commandlet not found: $editorFile" }
$projectFile = Join-Path $projectRoot 'AshenRift.uproject'
$suites = @('Core', 'Integration.RunLoop', 'Integration.Progression', 'Integration.RandomDungeon', 'Integration.Camp', 'Integration.EnemyVariants', 'Integration.UserInterface', 'Integration.CombatFeedback')
if ($DungeonMap -like '*/L_FrontierDungeon') { $suites += @('Integration.TeamMap', 'Integration.Expeditions', 'Integration.RouteExpeditions', 'Integration.BranchWing', 'Integration.RandomRuins', 'Integration.Dodge', 'Integration.FirstRuinsGuide', 'Integration.RegressionEdges', 'Integration.RuinsAltar', 'Integration.RuinsTreatment', 'Integration.MageEffects', 'Integration.HexerWarning', 'Integration.WardenTiming', 'Integration.TownSupplyShop', 'Integration.AmbienceAudio', 'Integration.WardenAudio', 'Integration.SaveSlots', 'Integration.DungeonSight') }
if ($Only.Count -gt 0) {
    foreach ($selectedSuite in $Only) { if ($selectedSuite -notin $suites) { throw "Suite $selectedSuite is not supported on $DungeonMap" } }
    $suites = $Only
}
$mapName = Split-Path -Leaf $DungeonMap
foreach ($suite in $suites) {
    $reportDir = Join-Path $projectRoot ('Saved\TestReport_' + $mapName + '_' + $suite.Replace('.', '_'))
    $logFile = Join-Path $projectRoot ('Saved\Test_' + $mapName + '_' + $suite.Replace('.', '_') + '.log')
    $testArgs = @($projectFile)
    if ($suite -eq 'Integration.RunLoop') { $testArgs += @('/Game/AshenRift/Maps/L_FirstPlayable', '-game', '-ARTestProfile') }
    if ($suite -eq 'Integration.Progression') { $testArgs += @('/Game/AshenRift/Maps/L_Progression', '-game', '-ARTestProfile') }
    if ($suite -in @('Integration.Expeditions', 'Integration.RouteExpeditions', 'Integration.BranchWing', 'Integration.RandomRuins', 'Integration.Dodge', 'Integration.FirstRuinsGuide', 'Integration.RegressionEdges', 'Integration.RuinsAltar', 'Integration.RuinsTreatment', 'Integration.MageEffects', 'Integration.HexerWarning', 'Integration.WardenTiming', 'Integration.TownSupplyShop', 'Integration.AmbienceAudio', 'Integration.WardenAudio', 'Integration.SaveSlots', 'Integration.DungeonSight')) {
        $testArgs += @('/Game/AshenRift/Maps/Map_Hub', '-game', '-ARTestProfile')
    }
    if ($suite -in @('Integration.RouteExpeditions', 'Integration.BranchWing', 'Integration.RandomRuins', 'Integration.Dodge', 'Integration.FirstRuinsGuide', 'Integration.RegressionEdges', 'Integration.RuinsTreatment', 'Integration.MageEffects', 'Integration.HexerWarning', 'Integration.WardenTiming', 'Integration.TownSupplyShop', 'Integration.AmbienceAudio', 'Integration.WardenAudio')) { $testArgs += @('-ARExpeditionSeed=9') }
    if ($suite -in @('Integration.MageEffects', 'Integration.HexerWarning', 'Integration.WardenTiming', 'Integration.TownSupplyShop', 'Integration.AmbienceAudio', 'Integration.WardenAudio')) { $testArgs += @('-UseFixedTimeStep', '-FPS=60') }
    if ($suite -eq 'Integration.AmbienceAudio') { $testArgs += @('-ARAudioSettingsTest', '-nosound') }
    if ($suite -eq 'Integration.DungeonSight') { $testArgs += '-ARExpeditionSeed=7869' }
    if ($suite -eq 'Integration.SaveSlots') { $testArgs += @('-ARSaveSlotsTest', '-nosound') }
    if ($suite -eq 'Integration.WardenAudio') {
        $testArgs += @('-DeterministicAudio', '-ARAudioSettingsTest', '-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0')
        if ($RecordWardenMix) { $testArgs += '-ARCaptureWardenMix' }
    }
    if ($suite -eq 'Integration.RuinsAltar') { $testArgs += @('-ARExpeditionSeed=2', '-UseFixedTimeStep', '-FPS=60') }
    if ($suite -in @('Integration.RandomDungeon', 'Integration.Camp', 'Integration.EnemyVariants', 'Integration.UserInterface', 'Integration.CombatFeedback', 'Integration.TeamMap')) {
        $testArgs += @($DungeonMap, '-game', '-ARTestProfile')
    }
    # These original fixtures assert damage or mana in the same frame as the input.
    # CombatFeedback and EnemyVariants validate the current animation-driven combat.
    if ($suite -in @('Integration.RunLoop', 'Integration.Progression', 'Integration.RandomDungeon', 'Integration.Camp', 'Integration.UserInterface')) {
        $testArgs += '-ARLegacyCombatTest'
    }
    $testArgs += @('-unattended', '-nop4', '-nosplash', '-nullrhi', "-ExecCmds=Automation RunTests AshenRift.$suite", '-TestExit=Automation Test Queue Empty', "-ReportExportPath=$reportDir", '-stdout', '-FullStdOutLogOutput')
    $startedAt = Get-Date
    & $editorFile @testArgs 1> $logFile 2>&1
    $testExitCode = $LASTEXITCODE
    $reportFile = Join-Path $reportDir 'index.json'
    if ($testExitCode -ne 0 -or -not (Test-Path -LiteralPath $reportFile)) { throw "Test process failed: $suite. See $logFile" }
    if ((Get-Item -LiteralPath $reportFile).LastWriteTime -lt $startedAt.AddSeconds(-2)) { throw "Stale test report: $suite" }
    if ($suite -eq 'Integration.WardenAudio' -and $RecordWardenMix) {
        $recording = Get-Item -LiteralPath (Join-Path $projectRoot 'Saved/AudioCaptures/Warden035_CombatMix.wav')
        if ($recording.LastWriteTime -lt $startedAt.AddSeconds(-2) -or $recording.Length -le 44) { throw 'Missing fresh Warden mix recording.' }
    }
    $report = Get-Content -LiteralPath $reportFile -Raw | ConvertFrom-Json
    $expected = if ($suite -eq 'Core') { 4 } else { 1 }
    if ($report.failed -ne 0 -or $report.notRun -ne 0 -or $report.succeeded -ne $expected) { throw "Test assertions failed: $suite. See $reportFile" }
    Write-Output "$suite passed ($expected tests)."
}
