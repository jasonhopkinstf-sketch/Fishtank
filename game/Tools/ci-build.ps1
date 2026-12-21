# Built on Ernest (.github/workflows/ernest-build.yml): builds one commit, packages it for Windows and Android, runs the
# secret checks that the package scripts run, and keeps the two files for the release, so that merging this code into
# main releases exactly what was built here. Runs from a GitHub Actions runner on Ernest; nothing to answer, no prompts.
#   Tools\ci-build.ps1 -Sha <commit> [-Repo owner/name] [-NoVersionCheck]
# Kept files: %USERPROFILE%\FishtankBuilds\<git tree>\ (or $env:FISHTANK_BUILDS), with build.json; the newest 4 stay.
# Fails when the version in Config\DefaultGame.ini is already released, so each change that can be merged is a new
# version (-NoVersionCheck skips that, for the release run itself).
param([Parameter(Mandatory)][string]$Sha, [string]$Repo = '', [switch]$NoVersionCheck)
$ErrorActionPreference = 'Continue'
$game = Split-Path -Parent $PSScriptRoot
$root = Split-Path -Parent $game
Set-Location $game
$builds = if ($env:FISHTANK_BUILDS) { $env:FISHTANK_BUILDS } else { Join-Path $env:USERPROFILE 'FishtankBuilds' }
function Say([string]$line) { $line; if ($env:GITHUB_STEP_SUMMARY) { Add-Content -Path $env:GITHUB_STEP_SUMMARY -Value $line } }

# Keep Ernest from going to sleep while it builds: an idle laptop sleeps after a few minutes, and GitHub then loses the
# runner and fails the build ("The self-hosted runner lost communication with the server"). This holds only while this
# script runs, and doesn't stop the lid from putting it to sleep.
Add-Type -Namespace Fishtank -Name Power -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint esFlags);'
[void][Fishtank.Power]::SetThreadExecutionState([uint32]'0x80000001')   # ES_CONTINUOUS | ES_SYSTEM_REQUIRED

$tree = (git -C $root rev-parse "$Sha^{tree}").Trim()
if ($LASTEXITCODE -ne 0 -or $tree -notmatch '^[0-9a-f]{40}$') { "Can't read commit $Sha."; exit 1 }
$version = ((Select-String -Path 'Config\DefaultGame.ini' -Pattern '^ProjectVersion=(.+)$').Matches[0].Groups[1].Value).Trim()
Say "### Fishtank $version, commit $($Sha.Substring(0,7))"

if (-not $NoVersionCheck -and $Repo) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $headers = @{ 'User-Agent' = 'fishtank-ci'; 'Accept' = 'application/vnd.github+json' }
    if ($env:GH_TOKEN) { $headers['Authorization'] = "Bearer $env:GH_TOKEN" }
    $released = $true
    try { Invoke-RestMethod -Uri "https://api.github.com/repos/$Repo/releases/tags/v$version" -Headers $headers | Out-Null }
    catch { if ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 404) { $released = $false } else { Say "Couldn't ask GitHub whether v$version is out: $($_.Exception.Message)"; exit 1 } }
    if ($released) { Say "Version $version is already released. Raise ProjectVersion in game/Config/DefaultGame.ini, so merging this makes a new version."; exit 1 }
}

$keep = Join-Path $builds $tree
$record = Join-Path $keep 'build.json'
if (Test-Path $record) {
    $b = Get-Content $record -Raw | ConvertFrom-Json
    if ($b.version -eq $version -and (Test-Path (Join-Path $keep $b.zip)) -and (Test-Path (Join-Path $keep $b.apk))) {
        Say "Already built from the same code (tree $($tree.Substring(0,7))) on $($b.built_at): nothing to do."
        exit 0
    }
}

$steps = @(
    @{ name = 'Compile and make the sea'; script = 'build-unattended.ps1' },
    @{ name = 'Windows package'; script = 'package-unattended.ps1' },
    @{ name = 'Android package'; script = 'package-android.ps1' }
)
foreach ($s in $steps) {
    $t = Get-Date
    "== $($s.name)"
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot $s.script)
    $code = $LASTEXITCODE
    $mins = [math]::Round(((Get-Date) - $t).TotalMinutes, 1)
    if ($code -ne 0) { Say "- $($s.name): **failed** after $mins min (exit $code). The log is above in this run."; exit 1 }
    Say "- $($s.name): ok, $mins min"
}

$zip = Join-Path $game "Packaged\Fishtank-windows-$version.zip"
$apk = Join-Path $game "Packaged\Fishtank-android-$version.apk"
foreach ($f in @($zip, $apk)) { if (-not (Test-Path $f)) { Say "Missing after packaging: $(Split-Path -Leaf $f)"; exit 1 } }

if (Test-Path $keep) { Remove-Item -Recurse -Force $keep }
New-Item -ItemType Directory -Force $keep | Out-Null
Copy-Item $zip, $apk $keep
$z = Get-Item (Join-Path $keep (Split-Path -Leaf $zip)); $a = Get-Item (Join-Path $keep (Split-Path -Leaf $apk))
$b = [ordered]@{
    sha = $Sha; tree = $tree; version = $version; built_at = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
    zip = $z.Name; zip_sha256 = (Get-FileHash $z.FullName -Algorithm SHA256).Hash.ToLower(); zip_bytes = $z.Length
    apk = $a.Name; apk_sha256 = (Get-FileHash $a.FullName -Algorithm SHA256).Hash.ToLower(); apk_bytes = $a.Length
    secret_check = 'clean'   # both package scripts stop before making their file unless the secret check is clean
}
($b | ConvertTo-Json) | Set-Content -Path $record -Encoding ASCII
Say ("- Files: {0} ({1:N0} MB), {2} ({3:N0} MB); secret checks clean" -f $z.Name, ($z.Length / 1MB), $a.Name, ($a.Length / 1MB))

# Keep the newest 4 builds; each is about 600 MB.
Get-ChildItem $builds -Directory | Sort-Object LastWriteTime -Descending | Select-Object -Skip 4 | ForEach-Object { Remove-Item -Recurse -Force $_.FullName }
Say "Built. Merge in Maijel releases this version."
exit 0
