# Takes the same screenshot as Tools\shot.ps1, but from the packaged game in Packaged\Windows (0.1.8; -Off since 0.1.9),
# so the packaged look can be compared with the editor's. A settings note (.txt) is written beside each picture.
#   Tools\shot-packaged.ps1 -Out shots\packaged-start.png -At "0,-60,-3" -Yaw 90 -Pitch -5
# 0.3.3: -Quality 0..2 runs at that quality level (-FTQuality; 2 is a PC's own, 0 a phone's).
param([string]$Out = 'shots\packaged-start.png', [string]$At = '0,-60,-3', [double]$Yaw = 90, [double]$Pitch = -5, [string]$Off = '', [string]$Cvars = '', [string]$SunAngle = '', [int]$Quality = -1)
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
$exe = Get-ChildItem 'Packaged\Windows' -Recurse -Filter 'Fishtank-Win64-Shipping.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $exe) { 'No packaged game: run Tools\package-unattended.ps1 first.'; exit 1 }
$outPath = [System.IO.Path]::GetFullPath((Join-Path $game $Out))
New-Item -ItemType Directory -Force -Path (Split-Path $outPath) | Out-Null
if (Test-Path $outPath) { Remove-Item -Force $outPath }
$p = Start-Process -FilePath $exe.FullName -ArgumentList (@('-windowed', '-ResX=1600', '-ResY=900', '-ForceRes', "-FTShot=$outPath", "-FTCam=$At,$Yaw,$Pitch") + @(if ($Off) { "-FTOff=$Off" }) + @(if ($Cvars) { "-FTCvars=$Cvars" }) + @(if ($SunAngle) { "-FTSunAngle=$SunAngle" }) + @(if ($Quality -ge 0) { "-FTQuality=$Quality" })) -PassThru
if (-not $p.WaitForExit(120000)) { $p.Kill(); 'The packaged game did not close within 2 minutes; stopped it.' }
if (Test-Path $outPath) { "saved $outPath" } else { 'No screenshot was saved.'; exit 1 }
