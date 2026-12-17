# Finds the Unreal Engine the cove is built with. The cove is pinned to one engine version so that
# installing a newer Unreal next to it doesn't switch the build partway through; change $FishtankEngine
# here (and EngineAssociation in Fishtank.uproject) to move the cove to another version.
$FishtankEngine = '5.8'
function Find-FishtankEngine {
    $dat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) {
        $hit = (Get-Content $dat -Raw | ConvertFrom-Json).InstallationList |
            Where-Object { $_.AppName -eq "UE_$FishtankEngine" } | Select-Object -First 1 -ExpandProperty InstallLocation
        if ($hit -and (Test-Path $hit)) { return $hit }
    }
    $usual = Join-Path $env:ProgramFiles "Epic Games\UE_$FishtankEngine"
    if (Test-Path $usual) { return $usual }
    return ''
}
