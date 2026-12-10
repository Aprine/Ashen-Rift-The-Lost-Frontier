param(
    [string]$EngineRoot = '',
    [ValidateSet('Development','DebugGame','Shipping')][string]$Configuration = 'Development',
    [switch]$Game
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
        if (Test-Path -LiteralPath (Join-Path $candidate 'Engine\Binaries\Win64\UE4Editor.exe')) {
            return $candidate
        }
    }
    throw 'Unreal Engine 4.27.2 not found automatically. Pass -EngineRoot "<path_to_UE_4.27>".'
}
$EngineRoot = Resolve-UE4Root -RequestedRoot $EngineRoot
$projectRoot = Split-Path -Parent $PSScriptRoot
$buildFile = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$projectFile = Join-Path $projectRoot 'AshenRift.uproject'
$targetName = if ($Game) { 'AshenRift' } else { 'AshenRiftEditor' }
if (-not (Test-Path -LiteralPath $buildFile)) { throw "UE4 build tool missing: $buildFile" }
if (-not $Game -and $Configuration -eq 'Shipping') { throw 'Editor does not support Shipping.' }
New-Item -ItemType Directory -Path (Join-Path $projectRoot 'Saved') -Force | Out-Null
& $buildFile $targetName Win64 $Configuration $projectFile -WaitMutex -NoHotReloadFromIDE 2>&1 |
    Tee-Object -FilePath (Join-Path $projectRoot 'Saved\build_cpp.log')
$buildResult = $LASTEXITCODE
if ($buildResult -ne 0) { throw "UE4 compilation failed with exit code $buildResult. See Saved/build_cpp.log." }
