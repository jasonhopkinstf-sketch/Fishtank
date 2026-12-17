# Compiles the editor build and makes the sea without the prompts of game\build.cmd, for running
# unattended (for example from a Claude session on this PC). Refuses while the Unreal editor is open.
# Logs: game\build-log.txt and game\assets-log.txt.
param([string]$Engine = '')
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
if (-not $Engine) {
    $dat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) {
        $Engine = (Get-Content $dat -Raw | ConvertFrom-Json).InstallationList | Where-Object { $_.AppName -like 'UE_*' } |
            Sort-Object { [version]($_.AppName -replace 'UE_', '') } | Select-Object -Last 1 -ExpandProperty InstallLocation
    }
}
if (-not $Engine -or -not (Test-Path "$Engine\Engine\Build\BatchFiles\Build.bat")) { 'No Unreal Engine found.'; exit 1 }
"engine=$Engine"
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { 'The Unreal editor is running; not building.'; exit 1 }
cmd /c "`"$Engine\Engine\Build\BatchFiles\Build.bat`" FishtankEditor Win64 Development -Project=`"$game\Fishtank.uproject`" -WaitMutex > build-log.txt 2>&1"
$build = $LASTEXITCODE
"build exit=$build"
Select-String -Path build-log.txt -Pattern 'error|warning C|Result:|Total execution' | Select-Object -First 60 | ForEach-Object { $_.Line }
if ($build -ne 0) { exit 1 }
& "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$game\Fishtank.uproject" -run=FishtankAssets -unattended -nopause -nosplash -stdout > assets-log.txt 2>&1
$assets = $LASTEXITCODE
"assets exit=$assets"
Select-String -Path assets-log.txt -Pattern 'Fishtank|Error|error:' | Select-Object -First 40 | ForEach-Object { $_.Line }
if ($assets -ne 0) { exit 1 }
exit 0
