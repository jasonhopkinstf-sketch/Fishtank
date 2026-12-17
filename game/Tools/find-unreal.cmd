@echo off
rem Sets UE to the newest Unreal Engine the Epic Games Launcher installed, unless UE is already set.
rem Used by build.cmd, package.cmd and Tools\build-assets.cmd.
if defined UE goto :eof
for /f "usebackq delims=" %%L in (`powershell -NoProfile -Command "$f = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'; if (Test-Path $f) { (Get-Content $f -Raw | ConvertFrom-Json).InstallationList | Where-Object { $_.AppName -like 'UE_*' } | Sort-Object { [version]($_.AppName -replace 'UE_', '') } | Select-Object -Last 1 -ExpandProperty InstallLocation }"`) do set "UE=%%L"
if defined UE goto :eof
for /d %%D in ("%ProgramFiles%\Epic Games\UE_*") do set "UE=%%D"
