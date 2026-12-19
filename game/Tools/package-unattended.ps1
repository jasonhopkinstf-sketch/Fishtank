# Packages Fishtank as a standalone Windows game and zips it for a GitHub release, without the prompts of
# game\package.cmd, for running unattended (for example from a Claude session on this PC). Refuses while the
# Unreal editor is open. Makes no installer, so it needs nothing beyond Unreal itself.
#   game\Packaged\Windows\Fishtank.exe            the game
#   game\Packaged\Fishtank-windows-<version>.zip  what goes on the release (Maijel's Download for Windows)
# Log: game\package-log.txt. Run game\Tools\build-unattended.ps1 first, so the sea's meshes are made.
param([string]$Engine = '')
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
. (Join-Path $PSScriptRoot 'engine.ps1')
if (-not $Engine) { $Engine = Find-FishtankEngine }
if (-not $Engine -or -not (Test-Path "$Engine\Engine\Build\BatchFiles\RunUAT.bat")) { "Unreal Engine $FishtankEngine not found."; exit 1 }
"engine=$Engine"
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { 'The Unreal editor is running; not packaging.'; exit 1 }
if (-not (Test-Path 'Content\Fishtank\Generated')) { 'The sea has not been made yet: run Tools\build-unattended.ps1 first.'; exit 1 }

# 0.2.7: the Fishtank logo on Fishtank.exe. Build\ is not kept in git, so the icon is copied in from Icons\ each time.
New-Item -ItemType Directory -Force 'Build\Windows' | Out-Null
Copy-Item -Force 'Icons\Application.ico' 'Build\Windows\Application.ico'

$version = ((Select-String -Path 'Config\DefaultGame.ini' -Pattern '^ProjectVersion=(.+)$').Matches[0].Groups[1].Value).Trim()
"version=$version"
$out = Join-Path $game 'Packaged'
if (Test-Path "$out\Windows") { Remove-Item -Recurse -Force "$out\Windows" }

cmd /c "`"$Engine\Engine\Build\BatchFiles\RunUAT.bat`" BuildCookRun -project=`"$game\Fishtank.uproject`" -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -prereqs -nodebuginfo -archive -archivedirectory=`"$out`" -nop4 -utf8output -unattended > package-log.txt 2>&1"
$uat = $LASTEXITCODE
"package exit=$uat"
Select-String -Path package-log.txt -Pattern 'Error:|error C|BUILD SUCCESSFUL|BUILD FAILED|AutomationTool exiting' | Select-Object -Last 30 | ForEach-Object { $_.Line }
if ($uat -ne 0 -or -not (Test-Path "$out\Windows\Fishtank.exe")) { 'No packaged game.'; exit 1 }

# Players don't need debug files, and they can hold folder paths from this PC (0.1.8).
Get-ChildItem "$out\Windows" -Recurse -File -Include *.pdb, *.debug -ErrorAction SilentlyContinue | Remove-Item -Force

# Nothing secret goes in the zip: the package holds the game, its content and the engine's runtime only. Check anyway.
$suspect = Get-ChildItem "$out\Windows" -Recurse -File -Include *.env, *.pem, *.key, *.pfx, credentials*, *token* -ErrorAction SilentlyContinue
if ($suspect) { 'Files that look like keys are in the package; not zipping:'; $suspect | ForEach-Object { $_.FullName }; exit 1 }
# And read inside the packed data, which a file-name check can't see (0.2.6).
& (Join-Path $PSScriptRoot 'secret-scan.ps1') -Engine $Engine -Staged (Join-Path $game 'Saved\StagedBuilds\Windows')
if ($LASTEXITCODE -ne 0) { exit 1 }

$zip = Join-Path $out "Fishtank-windows-$version.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
# tar.exe ships with Windows 10 and 11 and is much faster than Compress-Archive; the zip unpacks to a Fishtank folder.
Push-Location $out
Rename-Item 'Windows' 'Fishtank'
tar.exe -a -c -f $zip 'Fishtank'
$tar = $LASTEXITCODE
Rename-Item 'Fishtank' 'Windows'
Pop-Location
if ($tar -ne 0 -or -not (Test-Path $zip)) { 'Zipping failed.'; exit 1 }
$size = (Get-Item $zip).Length
"zip=$zip"
"size_mb={0:N0}" -f ($size / 1MB)
if ($size -ge 2GB) { 'The zip is over GitHub''s 2 GB limit for one release file.'; exit 1 }
"sha256=$((Get-FileHash $zip -Algorithm SHA256).Hash.ToLower())"
exit 0
