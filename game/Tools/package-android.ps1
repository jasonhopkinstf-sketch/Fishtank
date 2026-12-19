# Packages Fishtank for Android phones (arm64, ASTC textures) as ONE installable APK, with the game's content
# packed inside it (bPackageDataInsideApk in Config\DefaultEngine.ini), for running unattended.
#   game\PackagedAndroid\...                       Unreal's own output
#   game\Packaged\Fishtank-android-<version>.apk   what goes on the release (download it on the phone)
# Log: game\Saved\android-package-log.txt. Run game\Tools\build-unattended.ps1 first, so the sea's meshes are made.
# Needs the Android SDK, NDK 27.2 and JDK 17 already installed; this script installs nothing and accepts nothing.
# Gradle may download its own build tools into %USERPROFILE%\.gradle the first time.
param([string]$Engine = '', [string]$Config = 'Shipping')
$game = Split-Path -Parent $PSScriptRoot
Set-Location $game
. (Join-Path $PSScriptRoot 'engine.ps1')
if (-not $Engine) { $Engine = Find-FishtankEngine }
if (-not $Engine -or -not (Test-Path "$Engine\Engine\Build\BatchFiles\RunUAT.bat")) { "Unreal Engine $FishtankEngine not found."; exit 1 }
"engine=$Engine"
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { 'The Unreal editor is running; not packaging.'; exit 1 }
if (-not (Test-Path 'Content\Fishtank\Generated')) { 'The sea has not been made yet: run Tools\build-unattended.ps1 first.'; exit 1 }

# Use the machine's own settings when they are there; otherwise the usual install places.
if (-not $env:ANDROID_HOME) { $env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk" }
if (-not $env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT = $env:ANDROID_HOME }
if (-not $env:NDKROOT) { $env:NDKROOT = "$env:ANDROID_HOME\ndk\27.2.12479018" }
if (-not $env:NDK_ROOT) { $env:NDK_ROOT = $env:NDKROOT }
if (-not $env:JAVA_HOME) { $env:JAVA_HOME = "$env:USERPROFILE\jdk\jdk-17" }
foreach ($p in @($env:ANDROID_HOME, $env:NDKROOT, $env:JAVA_HOME)) { if (-not (Test-Path $p)) { "Missing: $p"; exit 1 } }

# 0.2.7: the Fishtank logo as the phone icon. Build\ is not kept in git, so the icons are copied in from Icons\Android each time.
foreach ($d in Get-ChildItem 'Icons\Android' -Directory) {
  New-Item -ItemType Directory -Force "Build\Android\res\$($d.Name)" | Out-Null
  Copy-Item -Force "$($d.FullName)\icon.png" "Build\Android\res\$($d.Name)\icon.png"
}

$version = ((Select-String -Path 'Config\DefaultGame.ini' -Pattern '^ProjectVersion=(.+)$').Matches[0].Groups[1].Value).Trim()
"version=$version config=$Config"
$out = Join-Path $game 'PackagedAndroid'
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force 'Saved' | Out-Null
$log = Join-Path $game 'Saved\android-package-log.txt'

cmd /c "`"$Engine\Engine\Build\BatchFiles\RunUAT.bat`" BuildCookRun -project=`"$game\Fishtank.uproject`" -platform=Android -cookflavor=ASTC -clientconfig=$Config -build -cook -stage -pak -package -nodebuginfo -archive -archivedirectory=`"$out`" -nop4 -utf8output -unattended > `"$log`" 2>&1"
$uat = $LASTEXITCODE
"package exit=$uat"
Select-String -Path $log -Pattern 'Error:|error:|BUILD SUCCESSFUL|BUILD FAILED|What went wrong|licen[cs]e|AutomationTool exiting' | Select-Object -Last 30 | ForEach-Object { $_.Line }
$apk = Get-ChildItem $out -Recurse -File -Filter *.apk -ErrorAction SilentlyContinue | Sort-Object Length -Descending | Select-Object -First 1
if ($uat -ne 0 -or -not $apk) { 'No APK.'; exit 1 }

# With the content inside the APK there should be no separate data file.
$obb = @(Get-ChildItem $out -Recurse -File -Filter *.obb -ErrorAction SilentlyContinue)
if ($obb.Count) { 'An .obb data file was still made, so the APK would not run alone:'; $obb | ForEach-Object { $_.FullName }; exit 1 }

# Nothing secret goes on the release. Check anyway.
$suspect = Get-ChildItem $out -Recurse -File -Include *.env, *.pem, *.key, *.pfx, *.jks, *.keystore, credentials*, *token* -ErrorAction SilentlyContinue
if ($suspect) { 'Files that look like keys are in the output; not copying:'; $suspect | ForEach-Object { $_.FullName }; exit 1 }
# And read inside the packed data, which a file-name check can't see (0.2.6).
& (Join-Path $PSScriptRoot 'secret-scan.ps1') -Engine $Engine -Staged (Join-Path $game 'Saved\StagedBuilds\Android_ASTC')
if ($LASTEXITCODE -ne 0) { exit 1 }

New-Item -ItemType Directory -Force 'Packaged' | Out-Null
$dest = Join-Path $game "Packaged\Fishtank-android-$version.apk"
Copy-Item -Force $apk.FullName $dest
$size = (Get-Item $dest).Length
"apk=$dest"
"size_mb={0:N0}" -f ($size / 1MB)
if ($size -ge 2GB) { 'The APK is over GitHub''s 2 GB limit for one release file.'; exit 1 }
"sha256=$((Get-FileHash $dest -Algorithm SHA256).Hash.ToLower())"
exit 0
