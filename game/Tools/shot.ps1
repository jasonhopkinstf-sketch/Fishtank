# Takes one screenshot of the cove from a set spot, for checking how it looks without playing.
#   Tools\shot.ps1 -Out shots\reef.png -At "0,-60,-3" -Yaw 90 -Pitch -5
# Positions are in metres as in sea.json (x across the bay, y out to sea, z up from the surface).
# The game holds still, takes the picture after 8 seconds and closes itself.
# -Hud (0.2.0) keeps the controls and map in the picture. -Off fog,sky (0.1.9) switches parts of the water's look off for a test shot; see Tools\colour-check.ps1.
param([string]$Out = 'shots\cove.png', [string]$At = '0,-60,-3', [double]$Yaw = 90, [double]$Pitch = -5, [string]$Engine = '', [string]$Off = '', [switch]$Hud)
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
if (-not $Engine) {
    $dat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) {
        $Engine = (Get-Content $dat -Raw | ConvertFrom-Json).InstallationList | Where-Object { $_.AppName -like 'UE_*' } |
            Sort-Object { [version]($_.AppName -replace 'UE_', '') } | Select-Object -Last 1 -ExpandProperty InstallLocation
    }
}
$outPath = [System.IO.Path]::GetFullPath((Join-Path $game $Out))
New-Item -ItemType Directory -Force -Path (Split-Path $outPath) | Out-Null
& "$Engine\Engine\Binaries\Win64\UnrealEditor.exe" "$game\Fishtank.uproject" -game -windowed -ResX=1600 -ResY=900 -ForceRes "-FTShot=$outPath" "-FTCam=$At,$Yaw,$Pitch" "-FTOff=$Off" $(if ($Hud) { '-FTHud' }) | Out-Null
if (Test-Path $outPath) { "saved $outPath" } else { 'No screenshot was saved; see game\Saved\Logs\Fishtank.log'; exit 1 }
