# Release from Ernest (.github/workflows/ernest-release.yml): publishes the version on main as a GitHub release with the
# Windows zip and the phone APK, which Maijel then offers as Install. Uses the files Tools\ci-build.ps1 kept for the
# same code (same git tree), checking their sha256 against its record, and builds them first only when there are none.
# A version that is already released is left alone. The token is the one GitHub gives the run ($env:GH_TOKEN); it is
# never printed or written into a file that stays.
#   Tools\ci-release.ps1 -Sha <commit on main> -Repo owner/name
param([Parameter(Mandatory)][string]$Sha, [Parameter(Mandatory)][string]$Repo)
$ErrorActionPreference = 'Continue'
$game = Split-Path -Parent $PSScriptRoot
$root = Split-Path -Parent $game
Set-Location $game
$builds = if ($env:FISHTANK_BUILDS) { $env:FISHTANK_BUILDS } else { Join-Path $env:USERPROFILE 'FishtankBuilds' }
function Say([string]$line) { $line; if ($env:GITHUB_STEP_SUMMARY) { Add-Content -Path $env:GITHUB_STEP_SUMMARY -Value $line } }
# Keep Ernest awake while it builds or uploads (see ci-build.ps1).
Add-Type -Namespace Fishtank -Name Power -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint esFlags);'
[void][Fishtank.Power]::SetThreadExecutionState([uint32]'0x80000001')
if (-not $env:GH_TOKEN) { 'No GitHub token for this run, so nothing can be published.'; exit 1 }

[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$headers = @{ 'User-Agent' = 'fishtank-ci'; 'Accept' = 'application/vnd.github+json'; 'Authorization' = "Bearer $env:GH_TOKEN" }
$api = "https://api.github.com/repos/$Repo"

$version = ((Select-String -Path 'Config\DefaultGame.ini' -Pattern '^ProjectVersion=(.+)$').Matches[0].Groups[1].Value).Trim()
$tag = "v$version"
try { Invoke-RestMethod -Uri "$api/releases/tags/$tag" -Headers $headers | Out-Null; Say "$tag is already released; nothing to do. Raise ProjectVersion for a new one."; exit 0 }
catch { if (-not ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 404)) { Say "Couldn't ask GitHub about ${tag}: $($_.Exception.Message)"; exit 1 } }

$tree = (git -C $root rev-parse "$Sha^{tree}").Trim()
$keep = Join-Path $builds $tree
$record = Join-Path $keep 'build.json'
if (-not (Test-Path $record)) {
    Say "No build kept for this code yet (tree $($tree.Substring(0,7))), so building it now."
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'ci-build.ps1') -Sha $Sha -Repo $Repo -NoVersionCheck
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $record)) { Say 'The build failed, so nothing was released.'; exit 1 }
}
$b = Get-Content $record -Raw | ConvertFrom-Json
if ($b.version -ne $version) { Say "The kept build is $($b.version), not $version; not releasing."; exit 1 }
if ($b.secret_check -ne 'clean') { Say 'The kept build has no clean secret check; not releasing.'; exit 1 }
$files = @(@{ name = $b.zip; sha = $b.zip_sha256 }, @{ name = $b.apk; sha = $b.apk_sha256 })
foreach ($f in $files) {
    $path = Join-Path $keep $f.name
    if (-not (Test-Path $path)) { Say "Missing kept file $($f.name); not releasing."; exit 1 }
    if ((Get-FileHash $path -Algorithm SHA256).Hash.ToLower() -ne $f.sha) { Say "$($f.name) changed since it was built; not releasing."; exit 1 }
}

$body = "Fishtank $version, built from main at $($Sha.Substring(0,7)).`n`n- Windows: unzip and run Fishtank.exe.`n- Android: download the APK on the phone and install it.`n`nsha256`n- $($b.zip)  $($b.zip_sha256)`n- $($b.apk)  $($b.apk_sha256)"
$req = @{ tag_name = $tag; target_commitish = $Sha; name = "Fishtank $version"; body = $body; draft = $true; make_latest = 'true' } | ConvertTo-Json
# Made as a draft first, so Maijel never sees a release with only some of its files.
$rel = Invoke-RestMethod -Method Post -Uri "$api/releases" -Headers $headers -Body $req -ContentType 'application/json'
if (-not $rel.id) { Say 'GitHub did not make the release.'; exit 1 }

# curl.exe (part of Windows 10 and 11) streams the large files; the token goes in a header file deleted straight after.
$hdr = Join-Path $env:TEMP ("fishtank-h-" + [guid]::NewGuid().ToString('N'))
Set-Content -Path $hdr -Encoding ASCII -Value @("Authorization: Bearer $env:GH_TOKEN", 'Content-Type: application/octet-stream', 'User-Agent: fishtank-ci')
$ok = $true
try {
    foreach ($f in $files) {
        $path = Join-Path $keep $f.name
        & curl.exe -sS --fail -o NUL -X POST -H "@$hdr" --data-binary "@$path" "https://uploads.github.com/repos/$Repo/releases/$($rel.id)/assets?name=$($f.name)"
        if ($LASTEXITCODE -ne 0) { Say "Uploading $($f.name) failed (curl exit $LASTEXITCODE)."; $ok = $false; break }
        Say "- Uploaded $($f.name)"
    }
} finally { Remove-Item -Force $hdr -ErrorAction SilentlyContinue }

if (-not $ok) {
    Invoke-RestMethod -Method Delete -Uri "$api/releases/$($rel.id)" -Headers $headers | Out-Null
    Say 'Nothing was released (the half-made draft was deleted).'
    exit 1
}
$pub = @{ draft = $false; make_latest = 'true' } | ConvertTo-Json
Invoke-RestMethod -Method Patch -Uri "$api/releases/$($rel.id)" -Headers $headers -Body $pub -ContentType 'application/json' | Out-Null
Say "Released $tag. Maijel offers it as Install now."
exit 0
