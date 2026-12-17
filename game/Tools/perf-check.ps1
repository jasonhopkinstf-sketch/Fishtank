# 0.2.1: measures the packaged game's frame rate with one change at a time, to find what to trim.
# Each run takes the start view from the packaged game (Tools\shot-packaged.ps1) and reads fps.avg and fps.low1pct
# from its settings note (measured from 3 to 8 seconds in). Run Tools\package-unattended.ps1 first.
# Pictures and notes go in shots\perf\, the table in shots\perf\perf-check.csv.
#   Tools\perf-check.ps1               (all runs)
#   Tools\perf-check.ps1 asis res67    (just those)
param([string[]]$Only = @())
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game

# name = (-FTOff list, -FTCvars list)
$runs = [ordered]@{
    asis      = @('', '')
    nofish    = @('fish', '')
    nolumen   = @('lumen', '')
    novolfog  = @('volfog', '')
    fogcoarse = @('', 'r.VolumetricFog.GridPixelSize=16;r.VolumetricFog.GridSizeZ=64')
    res67     = @('', 'r.ScreenPercentage=67')
    lumenhigh = @('', 'sg.GlobalIlluminationQuality=2;sg.ReflectionQuality=2')
    lumenlow  = @('', 'r.Lumen.ScreenProbeGather.DownsampleFactor=32')
    shadowhigh = @('', 'sg.ShadowQuality=2')
    combo     = @('', 'r.VolumetricFog.GridPixelSize=16;r.VolumetricFog.GridSizeZ=64;r.ScreenPercentage=67;sg.GlobalIlluminationQuality=2;sg.ReflectionQuality=2;sg.ShadowQuality=2')
}

New-Item -ItemType Directory -Force -Path 'shots\perf' | Out-Null
$rows = @()
foreach ($name in $runs.Keys) {
    if ($Only.Count -and $Only -notcontains $name) { continue }
    $off = $runs[$name][0]; $cv = $runs[$name][1]
    $png = "shots\perf\$name.png"
    & "$PSScriptRoot\shot-packaged.ps1" -Out $png -At '0,-60,-3' -Yaw 90 -Pitch -5 -Off $off -Cvars $cv | Out-Null
    $note = "shots\perf\$name.txt"
    $avg = ''; $low = ''; $fish = ''
    if (Test-Path $note) {
        $t = Get-Content $note -Raw
        if ($t -match 'fps\.avg=([\d.]+) fps\.low1pct=([\d.]+)') { $avg = $Matches[1]; $low = $Matches[2] }
        if ($t -match 'fish=(\d+)') { $fish = $Matches[1] }
    }
    $row = [pscustomobject]@{ run = $name; fps_avg = $avg; fps_low1pct = $low; fish = $fish; off = $off; cvars = $cv }
    $rows += $row
    $row | Format-List | Out-String | Write-Output
}
$rows | Export-Csv -NoTypeInformation 'shots\perf\perf-check.csv'
'table: shots\perf\perf-check.csv'
