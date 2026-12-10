param([string]$EngineRoot = '', [switch]$Classic)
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
$editorFile = Join-Path $EngineRoot 'Engine\Binaries\Win64\UE4Editor.exe'
$projectFile = Join-Path $projectRoot 'AshenRift.uproject'
if (-not (Test-Path -LiteralPath $editorFile)) { throw "UE4 editor not found: $editorFile" }
if (-not (Test-Path -LiteralPath (Join-Path $projectRoot 'Binaries\Win64\UE4Editor-AshenRift.dll'))) {
    throw 'Build the editor module with Tools/BuildProject.ps1 first.'
}
# This is an interactive game window using the local UE4 installation.
$map = if ($Classic) { '/Game/AshenRift/Maps/L_FrontierDungeon' } else { '/Game/AshenRift/Maps/Map_Hub' }
$previewArgs = '"{0}" {1} -game -windowed -ResX=1280 -ResY=720' -f $projectFile, $map
Start-Process -FilePath $editorFile -ArgumentList $previewArgs
