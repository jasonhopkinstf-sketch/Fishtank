# 0.2.1: measures the packaged game's frame rate with one change at a time, to find what to trim.
# Each run takes the start view from the packaged game (Tools\shot-packaged.ps1) and reads fps.avg and fps.low1pct
# from its settings note (measured from 3 to 8 seconds in). Run Tools\package-unattended.ps1 first.
# Pictures and notes go in shots\perf\, the table in shots\perf\perf-check.csv.
#   Tools\perf-check.ps1               (all runs)
#   Tools\perf-check.ps1 asis res67    (just those)
param([string[]]$Only = @())
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game

# name = (-FTOff list, -FTCvars list). Since 0.2.1 the game sets shadows, Lumen lighting and reflections to High
# (quality 2) at every start, so 'asis' is that, a saved quality from an earlier run can't carry over, and the
# other runs change one thing from it. 'epic' is Unreal's top quality, the 0.2.0 look.
$runs = [ordered]@{
    asis      = @('', '')
    epic      = @('', 'sg.ShadowQuality=3;sg.GlobalIlluminationQuality=3;sg.ReflectionQuality=3')
    nofish    = @('fish', '')
    nolumen   = @('lumen', '')
    novolfog  = @('volfog', '')
    shadow3   = @('', 'sg.ShadowQuality=3')
    gi3       = @('', 'sg.GlobalIlluminationQuality=3;sg.ReflectionQuality=3')
    # 0.3.3: the quality levels (2 is 'asis' on a PC), full resolution, and the 0.3.2 narrow sun, to measure each saving.
    q1        = @('', '', 1)
    q0        = @('', '', 0)
    res100    = @('', 'r.ScreenPercentage=100')
    sun1      = @('', '', -1, '1')
    # 0.3.4: each 0.3.4 saving put back on its own, to measure what it saves: Unreal's finer shadow pages and full
    # soft-shadow search, Lumen's reflections, and the light shafts' finer grid.
    vsmfine   = @('', 'r.Shadow.Virtual.ResolutionLodBiasDirectional=-1.5;r.Shadow.Virtual.SMRT.RayCountDirectional=8;r.Shadow.Virtual.SMRT.SamplesPerRayDirectional=4')
    lumrefl   = @('', 'r.Lumen.Reflections.Allow=1')
    fogfine   = @('', 'r.VolumetricFog.GridPixelSize=8;r.VolumetricFog.GridSizeZ=128')
    res100q1  = @('', 'r.ScreenPercentage=100', 1)
}

New-Item -ItemType Directory -Force -Path 'shots\perf' | Out-Null
$rows = @()
foreach ($name in $runs.Keys) {
    if ($Only.Count -and $Only -notcontains $name) { continue }
    $off = $runs[$name][0]; $cv = $runs[$name][1]
    $q = if ($runs[$name].Count -gt 2) { $runs[$name][2] } else { -1 }
    $sun = if ($runs[$name].Count -gt 3) { $runs[$name][3] } else { '' }
    $png = "shots\perf\$name.png"
    & "$PSScriptRoot\shot-packaged.ps1" -Out $png -At '0,-60,-3' -Yaw 90 -Pitch -5 -Off $off -Cvars $cv -Quality $q -SunAngle $sun | Out-Null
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
