param(
    [string]$EngineRoot = '',
    [int]$Seed = 9,
    [ValidateSet(1, 2, 3)][int[]]$Tier = @(1, 2, 3),
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Label = 'current',
    [switch]$AltarComparison,
    [switch]$TreatmentComparison,
    [switch]$WardenComparison,
    [switch]$WalkLoot,
    [switch]$HoldPotionsForTreatment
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
if ($HoldPotionsForTreatment -and !$TreatmentComparison) {
    throw '-HoldPotionsForTreatment requires -TreatmentComparison.'
}
if (@($AltarComparison, $TreatmentComparison, $WardenComparison).Where({ $_.IsPresent }).Count -gt 1) {
    throw 'Choose one comparison mode per run.'
}
$EngineRoot = Resolve-UE4Root -RequestedRoot $EngineRoot
$projectRoot = Split-Path -Parent $PSScriptRoot
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UE4Editor-Cmd.exe'
if (-not (Test-Path -LiteralPath $editor)) { throw "UE4 editor commandlet not found: $editor" }
$project = Join-Path $projectRoot 'AshenRift.uproject'
$outputDir = Join-Path $projectRoot "Saved\RuinsBalance_$Label"
New-Item -ItemType Directory -Path $outputDir -Force | Out-Null

$routes = if ($AltarComparison) { @('Blue', 'Altar') }
    elseif ($TreatmentComparison) { @('Blue', 'Treatment') }
    elseif ($WardenComparison) { @('Blue', 'GoldWarden') }
    else { @('Blue', 'Gold') }
$cases = foreach ($level in $Tier) {
    foreach ($role in @('Warrior', 'Mage')) {
        foreach ($route in $routes) {
            $filePrefix = "$Seed-$level-$role-$route"
            $log = Join-Path $outputDir "$filePrefix.log"
            $reportDir = Join-Path $outputDir $filePrefix
            $arguments = @(
                $project, '/Game/AshenRift/Maps/Map_Hub', '-game', '-ARTestProfile',
                "-ARExpeditionSeed=$Seed", "-ARBalanceTier=$level", '-UseFixedTimeStep', '-FPS=30',
                '-unattended', '-nop4', '-nosplash', '-nullrhi', '-stdout', '-FullStdOutLogOutput',
                '-ExecCmds=Automation RunTests AshenRift.Balance.Ruins',
                '-TestExit=Automation Test Queue Empty', "-ReportExportPath=$reportDir"
            )
            if ($role -eq 'Mage') { $arguments += '-ARBalanceMage' }
            if ($route -eq 'Gold') { $arguments += '-ARBalanceGold' }
            if ($route -eq 'GoldWarden') { $arguments += '-ARBalanceWarden' }
            if ($WardenComparison) { $arguments += '-ARBalanceWardenComparison' }
            if ($route -eq 'Altar') { $arguments += '-ARBalanceAltar' }
            if ($route -eq 'Treatment') {
                $arguments += '-ARBalanceTreatment'
                if ($HoldPotionsForTreatment) { $arguments += '-ARBalanceHoldPotions' }
            }
            if ($WalkLoot -or $WardenComparison) { $arguments += '-ARBalanceWalkLoot' }

            $startedAt = Get-Date
            & $editor @arguments *> $log
            $exitCode = $LASTEXITCODE
            $reportFile = Join-Path $reportDir 'index.json'
            if ($exitCode -ne 0 -or -not (Test-Path -LiteralPath $reportFile) -or
                (Get-Item -LiteralPath $reportFile).LastWriteTime -lt $startedAt.AddSeconds(-2)) {
                throw "The engine did not write a new report for $filePrefix. See $log"
            }
            $report = Get-Content -LiteralPath $reportFile -Raw | ConvertFrom-Json
            $sample = @(Select-String -LiteralPath $log -Pattern 'LogTemp: Display: AR_RUINS_SAMPLE (.+)$')
            if ($report.succeeded -ne 1 -or $report.failed -ne 0 -or $report.notRun -ne 0 -or $sample.Count -ne 1) {
                throw "Missing or invalid sample for $filePrefix. See $log"
            }
            Write-Host $sample[0].Matches[0].Value
            $fields = [ordered]@{}
            foreach ($field in $sample[0].Matches[0].Groups[1].Value.Split(' ')) {
                $key, $value = $field.Split('=', 2)
                $fields[$key] = $value
            }
            if ($fields.seed -ne "$Seed" -or $fields.class -ne $role -or $fields.tier -ne "$level" -or $fields.route -ne $route) {
                throw "Sample identifiers do not match $filePrefix."
            }
            [pscustomobject]$fields
        }
    }
}

$csv = Join-Path $outputDir "samples-$Seed-$($Tier -join '-').csv"
$cases | Export-Csv -LiteralPath $csv -NoTypeInformation -Encoding UTF8
Write-Output $csv
