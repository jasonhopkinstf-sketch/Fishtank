# 0.1.9: finds which part of the water looks different in the packaged game. For each test it takes the start view
# twice, from the editor (Tools\shot.ps1) and from the packaged game (Tools\shot-packaged.ps1), with that part
# switched off, and measures both pictures. The part whose removal makes the two match is the one to fix.
# Run Tools\build-unattended.ps1 and Tools\package-unattended.ps1 first. Pictures and notes go in shots\colour\,
# the table in shots\colour\colour-check.csv.
#   Tools\colour-check.ps1                    (all tests)
#   Tools\colour-check.ps1 fixedexposure sky  (just those)
# 0.2.1: the green was Lumen lighting the fog, now switched off. 'asis' is the new look; 'foglumen' puts Lumen's
# light back into the fog (the 0.2.0 look). The target is the deep teal of the 0.1.8 editor shot, mid about 0,120,133.
# Since 0.2.0, take these after packaging, so Lumen's data is ready in the editor too.
param([string[]]$Only = @())
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
Add-Type -AssemblyName System.Drawing

# Auto exposure adapts to whatever is on screen, so every test but the first holds exposure fixed and then
# switches one more part off.
$tests = [ordered]@{
    asis          = ''
    foglumen      = 'foglumen'
    fixedexposure = 'fixedexposure'
    fog           = 'fixedexposure,fog'
    volfog        = 'fixedexposure,volfog'
    sky           = 'fixedexposure,sky'
    fill          = 'fixedexposure,fill'
    caustics      = 'fixedexposure,caustics'
    dome          = 'fixedexposure,dome'
    surface       = 'fixedexposure,surface'
    lumen         = 'fixedexposure,lumen'
    post          = 'fixedexposure,post'
}

function Measure-Shot([string]$Path) {
    if (-not (Test-Path $Path)) { return $null }
    $b = [System.Drawing.Bitmap]::FromFile((Resolve-Path $Path))
    try {
        $r = @{}
        # whole picture, the middle (open water ahead), and a band across the upper third (water above the horizon)
        $boxes = @{ all = @(0, 0, 1, 1); mid = @(0.45, 0.45, 0.55, 0.55); upper = @(0.2, 0.2, 0.8, 0.33) }
        foreach ($k in $boxes.Keys) {
            $x0 = [int]($boxes[$k][0] * $b.Width); $y0 = [int]($boxes[$k][1] * $b.Height)
            $x1 = [int]($boxes[$k][2] * $b.Width) - 1; $y1 = [int]($boxes[$k][3] * $b.Height) - 1
            $sr = 0; $sg = 0; $sb = 0; $n = 0
            for ($y = $y0; $y -le $y1; $y += 6) {
                for ($x = $x0; $x -le $x1; $x += 6) {
                    $c = $b.GetPixel($x, $y); $sr += $c.R; $sg += $c.G; $sb += $c.B; $n++
                }
            }
            $r[$k] = '{0},{1},{2}' -f [int]($sr / $n), [int]($sg / $n), [int]($sb / $n)
        }
        return $r
    } finally { $b.Dispose() }
}

New-Item -ItemType Directory -Force -Path 'shots\colour' | Out-Null
$rows = @()
foreach ($name in $tests.Keys) {
    if ($Only.Count -and $Only -notcontains $name) { continue }
    $off = $tests[$name]
    $ed = "shots\colour\$name-editor.png"; $pk = "shots\colour\$name-packaged.png"
    & "$PSScriptRoot\shot.ps1" -Out $ed -At '0,-60,-3' -Yaw 90 -Pitch -5 -Off $off | Out-Null
    & "$PSScriptRoot\shot-packaged.ps1" -Out $pk -At '0,-60,-3' -Yaw 90 -Pitch -5 -Off $off | Out-Null
    $e = Measure-Shot $ed; $p = Measure-Shot $pk
    $row = [pscustomobject]@{
        test = $name; off = $off
        editor_all = $e.all; packaged_all = $p.all
        editor_mid = $e.mid; packaged_mid = $p.mid
        editor_upper = $e.upper; packaged_upper = $p.upper
    }
    $rows += $row
    $row | Format-List | Out-String | Write-Output
    # every line of the settings notes that differs between the two runs
    $en = "shots\colour\$name-editor.txt"; $pn = "shots\colour\$name-packaged.txt"
    if ((Test-Path $en) -and (Test-Path $pn)) {
        Compare-Object (Get-Content $en) (Get-Content $pn) | ForEach-Object {
            '  {0} {1}' -f ($(if ($_.SideIndicator -eq '<=') { 'editor:  ' } else { 'packaged:' })), $_.InputObject
        }
    } else { '  (a settings note is missing)' }
}
$rows | Export-Csv -NoTypeInformation 'shots\colour\colour-check.csv'
'table: shots\colour\colour-check.csv'
