# Takes the standard set of screenshots of the cove, one game run each, into game\shots\.
#   Tools\shots.ps1            (all of them)
#   Tools\shots.ps1 kelp wreck (just those)
# Each spot is in metres as in sea.json: x across the bay, y out to sea, z up from the surface; then yaw and pitch.
param([string[]]$Only = @())
$spots = [ordered]@{
    start   = @('0,-60,-3', 90, -5)       # where a swimmer starts: sand shallows, looking out to sea
    kelp    = @('-64,-30,-8', 180, -5)    # the western kelp line in the lagoon
    lagoon  = @('-45,-12,-11', 90, -5)    # the small arch in the lagoon
    cave    = @('71,-55,-6.5', 90, -8)    # the mouth of the swim-through at the east point
    arch    = @('28,41,-12', 90, -5)      # the arch outside the reef
    wreck   = @('-30,57,-21', 90, -10)    # the scow on the outer slope
    dropoff = @('0,85,-26', 90, -25)      # over the edge of the drop-off, where the sharks are
}
$failed = 0
foreach ($name in $spots.Keys) {
    if ($Only.Count -and $Only -notcontains $name) { continue }
    $s = $spots[$name]
    & "$PSScriptRoot\shot.ps1" -Out "shots\$name.png" -At $s[0] -Yaw $s[1] -Pitch $s[2]
    if ($LASTEXITCODE -ne 0) { $failed++ }
}
if ($failed) { "$failed screenshot(s) failed"; exit 1 }
