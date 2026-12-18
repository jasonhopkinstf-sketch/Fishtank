@echo off
rem Sets UE to Unreal Engine 5.8 (the version the cove is pinned to, see Tools\engine.ps1), unless UE is already set.
rem Used by build.cmd, package.cmd and Tools\build-assets.cmd.
if defined UE goto :eof
for /f "usebackq delims=" %%L in (`powershell -NoProfile -Command ". '%~dp0engine.ps1'; Find-FishtankEngine"`) do set "UE=%%L"
if defined UE goto :eof
