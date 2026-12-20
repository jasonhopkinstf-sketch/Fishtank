# Compiles the editor build and makes the sea without the prompts of game\build.cmd, for running
# unattended (for example from a Claude session on this PC). Refuses while the Unreal editor is open.
# Logs: game\build-log.txt and game\assets-log.txt.
param([string]$Engine = '')
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
. (Join-Path $PSScriptRoot 'engine.ps1')
if (-not $Engine) { $Engine = Find-FishtankEngine }
if (-not $Engine -or -not (Test-Path "$Engine\Engine\Build\BatchFiles\Build.bat")) { "Unreal Engine $FishtankEngine not found."; exit 1 }
"engine=$Engine"
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { 'The Unreal editor is running; not building.'; exit 1 }
cmd /c "`"$Engine\Engine\Build\BatchFiles\Build.bat`" FishtankEditor Win64 Development -Project=`"$game\Fishtank.uproject`" -WaitMutex > build-log.txt 2>&1"
$build = $LASTEXITCODE
"build exit=$build"
Select-String -Path build-log.txt -Pattern 'error|warning C|Result:|Total execution' | Select-Object -First 60 | ForEach-Object { $_.Line }
if ($build -ne 0) { exit 1 }
# Start the generated assets from empty, so pieces made by another branch's build can't be packed into this one
# (0.2.7's release first packed the test fish's leftover assets this way).
$gen = Join-Path $game 'Content\Fishtank\Generated'
if (Test-Path $gen) { Remove-Item -Recurse -Force $gen; 'cleared Content\Fishtank\Generated' }
& "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$game\Fishtank.uproject" -run=FishtankAssets -unattended -nopause -nosplash -stdout > assets-log.txt 2>&1
$assets = $LASTEXITCODE
"assets exit=$assets"
Select-String -Path assets-log.txt -Pattern 'Fishtank|Error|error:' | Select-Object -First 40 | ForEach-Object { $_.Line }
if ($assets -ne 0) { exit 1 }
exit 0
