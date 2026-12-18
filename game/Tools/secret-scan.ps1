# Opens what a package run actually packed and stops the release if any text in it holds a secret.
# 0.2.6: Epic's MetaHuman plugin ships a config file with an online-services client secret, and Unreal packed it
# into 0.2.5 although Fishtank never uses MetaHuman. A file-name check can't see inside the packed data, and on
# Windows that data is compressed, so this unpacks each .pak with Unreal's own UnrealPak and reads every text file.
#   Tools\secret-scan.ps1 -Engine <engine folder> -Staged <game>\Saved\StagedBuilds\<platform>
# Prints each hit as file and key name only (never the value) and exits 1 when there is one.
param([Parameter(Mandatory)][string]$Engine, [Parameter(Mandatory)][string]$Staged)
if (-not (Test-Path $Staged)) { "Nothing staged at $Staged, so the secret check can't run."; exit 1 }
$unrealPak = Join-Path $Engine 'Engine\Binaries\Win64\UnrealPak.exe'
if (-not (Test-Path $unrealPak)) { "UnrealPak not found at $unrealPak, so the secret check can't run."; exit 1 }

$work = Join-Path $env:TEMP ("fishtank-scan-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $work | Out-Null
try {
    $paks = @(Get-ChildItem $Staged -Recurse -File -Filter *.pak -ErrorAction SilentlyContinue)
    if (-not $paks.Count) { "No .pak files under $Staged, so the secret check can't run."; exit 1 }
    $i = 0
    foreach ($pak in $paks) {
        $i++
        $dest = Join-Path $work "pak$i"
        & $unrealPak $pak.FullName -Extract $dest | Out-Null
        if ($LASTEXITCODE -ne 0) { "UnrealPak could not open $($pak.Name), so the secret check can't run."; exit 1 }
    }
    $text = '*.ini', '*.json', '*.txt', '*.cfg', '*.xml', '*.properties', '*.env', '*.yaml', '*.yml'
    $files = @(Get-ChildItem $work -Recurse -File -Include $text -ErrorAction SilentlyContinue) +
             @(Get-ChildItem $Staged -Recurse -File -Include $text -ErrorAction SilentlyContinue)
    "secret check: $($paks.Count) pak file(s), $($files.Count) text file(s)"
    # A key whose name says secret, password, token or api key, set to a value of 8 or more characters.
    $pattern = '(?i)\b([A-Za-z0-9_.]*(secret|password|passwd|token|api_?key|private_?key)[A-Za-z0-9_.]*)\s*[=:]\s*"?([^"\s;,)]{8,})'
    # Key names checked by hand and known to hold no secret. Keep this list short and give each a reason.
    #   CommandLineOAuthSecretOverride: in Epic's BaseEngine.ini, inside the Cloud=(...) build-cache line; its value
    #   is the name of a command-line switch, not a secret (checked on Ernest, 0.2.6).
    $known = @('CommandLineOAuthSecretOverride')
    $hits = foreach ($f in $files) {
        Select-String -Path $f.FullName -Pattern $pattern -AllMatches -ErrorAction SilentlyContinue | ForEach-Object {
            $name = $_.Matches[0].Groups[1].Value
            if ($known -contains $name) { return }
            $where = $f.FullName.Replace($work, '<pak>').Replace($Staged, '<staged>')
            "$where : $name (value hidden)"
        }
    }
    if ($hits) { 'Secrets found in what was packed; not releasing:'; $hits | Sort-Object -Unique; exit 1 }
    'secret check: clean'
    exit 0
} finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
