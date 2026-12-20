# Takes one screenshot of the cove from a set spot, for checking how it looks without playing.
#   Tools\shot.ps1 -Out shots\reef.png -At "0,-60,-3" -Yaw 90 -Pitch -5
# Positions are in metres as in sea.json (x across the bay, y out to sea, z up from the surface).
# The game holds still, takes the picture after 8 seconds and closes itself.
# -Hud (0.2.0) keeps the controls and map in the picture. -Off fog,sky (0.1.9) switches parts of the water's look off for a test shot; see Tools\colour-check.ps1.
# 0.3.0: -View 0..3 starts in that camera view (0.3.3: three-quarter, close up, side-on, slow orbit), -Boat starts aboard the
# glass-bottom boat, and -MapGo "x,y" (metres) starts a trip there from -At, as if picked on the big map.
# 0.3.1: -Map starts with the big map open (it turns on -Hud, since the map is part of the HUD).
# 0.3.2: -Drag "dx,dy" swims from -At as if a finger were held dragged that far on a phone (screen heights, x right,
# y down; "0,-0.08" swims ahead and climbs). Add -Phone to run with the phone's choices (-FTPhone) as well.
# 0.3.3: -Quality 0..2 runs at that quality level (-FTQuality; 2 is a PC's own, 0 a phone's, which -Phone also picks).
# 0.3.3: with dy 0 the fish holds its depth, so -Drag "0.06,0" shows it turning gently right at one depth (the test
# shot for steering; a climb, as in "0,-0.08", ends at the surface). -DragFor 3 lets the drag go after 3 seconds.
param([string]$Out = 'shots\cove.png', [string]$At = '0,-60,-3', [double]$Yaw = 90, [double]$Pitch = -5, [string]$Engine = '', [string]$Off = '', [switch]$Hud,
	[int]$View = -1, [switch]$Boat, [string]$MapGo = '', [switch]$Map, [string]$Drag = '', [double]$DragFor = 0, [switch]$Phone, [int]$Quality = -1)
if ($Map) { $Hud = $true }
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
. (Join-Path $PSScriptRoot 'engine.ps1')
if (-not $Engine) { $Engine = Find-FishtankEngine }
$outPath = [System.IO.Path]::GetFullPath((Join-Path $game $Out))
New-Item -ItemType Directory -Force -Path (Split-Path $outPath) | Out-Null
& "$Engine\Engine\Binaries\Win64\UnrealEditor.exe" "$game\Fishtank.uproject" -game -windowed -ResX=1600 -ResY=900 -ForceRes "-FTShot=$outPath" "-FTCam=$At,$Yaw,$Pitch" $(if ($Off) { "-FTOff=$Off" }) $(if ($Hud) { '-FTHud' }) $(if ($View -ge 0) { "-FTView=$View" }) $(if ($Boat) { '-FTBoat' }) $(if ($MapGo) { "-FTMapGo=$MapGo" }) $(if ($Map) { '-FTMap' }) $(if ($Drag) { "-FTDrag=$Drag" }) $(if ($DragFor -gt 0) { "-FTDragFor=$DragFor" }) $(if ($Phone) { '-FTPhone' }) $(if ($Quality -ge 0) { "-FTQuality=$Quality" }) | Out-Null
if (Test-Path $outPath) { "saved $outPath" } else { 'No screenshot was saved; see game\Saved\Logs\Fishtank.log'; exit 1 }
