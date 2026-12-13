# A whole MKWMP release from this Windows PC (tools/release/README.md). The server image is the only part CI
# builds: publishing the release starts .github/workflows/server-image.yml.
#
#   tools/release/release.ps1 -Zig C:\tools\zig\zig.exe [-DryRun]
#
# In order:
#   1. the version is VERSION's: X.Y.Z (tag v<version>, "Latest") or X.Y.Z-rc.N (tag alpha-v<version>, a GitHub
#      prerelease that is never "Latest"); anything else is refused;
#   2. the draft release <tag> is created when there is none (target: this checkout's HEAD; title "MKWRecompMP <version>";
#      notes: the top section of tools/release/notes.md, up to its first "---", which must name "MKWRecompMP <version>");
#   3. the mod: tools/release/windows.ps1 -NoUpload (voice, camera, the plugin for both systems, the package);
#   4. make_zips.py: mkwmp-mod-<version>.zip; sign_sums.py: SHA256SUMS and SHA256SUMS.sig over it, with the release
#      key (MKWMP_RELEASE_KEY, default ~/.mkwmp/release-ed25519.key: never in a repository, never printed);
#   -DryRun stops here and lists the three files. Otherwise:
#   5. upload; the draft must then hold exactly those three assets, or nothing is published;
#   6. publish (a test version as a prerelease, and an error if GitHub's "Latest" is the test version afterwards).
#
# Needs: Zig 0.15, Python 3 with the `cryptography` package, the voice library's sources (native/voice/fetch.py), and
# gh signed in to the repository.
param([Parameter(Mandatory)][string]$Zig, [string]$Python = 'python', [string]$Out, [switch]$DryRun)
$ErrorActionPreference = 'Stop'
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
Set-Location -LiteralPath $repo

$version = (Get-Content -LiteralPath "$repo/VERSION" -Raw).Trim()
if ($version -cmatch '^\d+\.\d+\.\d+$') { $tag = "v$version"; $alpha = $false }
elseif ($version -cmatch '^\d+\.\d+\.\d+-rc\.(0|[1-9]\d*)$') { $tag = "alpha-v$version"; $alpha = $true }
else { throw "version ${version}: a release is X.Y.Z, a test version X.Y.Z-rc.N (VERSION)" }
$key = if ($env:MKWMP_RELEASE_KEY) { $env:MKWMP_RELEASE_KEY } else { Join-Path $HOME '.mkwmp/release-ed25519.key' }
if (-not (Test-Path -LiteralPath $key -PathType Leaf)) { throw "no release key at $key (set MKWMP_RELEASE_KEY)" }
if (-not $Out) { $Out = Join-Path ([IO.Path]::GetTempPath()) "mkwmp-release-$version" }
$zips = @("mkwmp-mod-$version.zip")
$want = @($zips + 'SHA256SUMS', 'SHA256SUMS.sig' | Sort-Object)

function Invoke-Native([string]$what, [scriptblock]$run) {
    & $run
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit $LASTEXITCODE)" }
}

# 2. the draft
$notes = Join-Path ([IO.Path]::GetTempPath()) "mkwmp-notes-$version.md"
$top = [Collections.Generic.List[string]]::new()
foreach ($line in Get-Content -LiteralPath "$repo/tools/release/notes.md" -Encoding utf8) {
    if ($line -match '^---\s*$') { break }
    $top.Add($line)
}
if (-not ($top -join "`n").Contains("MKWRecompMP $version")) { throw "tools/release/notes.md: the top section is not MKWRecompMP $version" }
[IO.File]::WriteAllText($notes, ($top -join "`n") + "`n", [Text.UTF8Encoding]::new($false))
# The release is found by its tag (gh release view): the API's release list did not return the 1.7.1 draft, and the
# asset check then asked for the assets of an empty id (v1.7.0 and v1.7.1 were published by hand after it).
$draft = gh release view $tag --json isDraft --jq .isDraft 2>$null
if (-not $draft) {
    if ($DryRun) { Write-Host "dry run: no draft $tag yet (a real run creates it)" }
    else {
        $flags = @(if ($alpha) { '--prerelease', '--latest=false' } else { '--latest' })   # @(): one flag stays an array (a string would splat as characters)
        Invoke-Native 'gh release create' { gh release create $tag --draft @flags --target (git rev-parse HEAD) --title "MKWRecompMP $version" --notes-file $notes }
    }
} elseif ($draft -ne 'true') {
    throw "$tag is already published: a version is never released twice"
}

# 3. the mod
if (Test-Path -LiteralPath $Out) { Remove-Item -LiteralPath $Out -Recurse -Force -Confirm:$false }
New-Item -ItemType Directory -Force $Out | Out-Null
$modOut = Join-Path $Out 'mod'
& "$PSScriptRoot/windows.ps1" -Zig $Zig -Python $Python -Out $modOut -NoUpload
Copy-Item -LiteralPath (Join-Path $modOut 'mkwmp-mod-build.zip') -Destination $Out

# 4. the zip and the signed list
Invoke-Native 'make_zips.py' { & $Python -I "$repo/tools/release/make_zips.py" $version $Out }
Push-Location -LiteralPath $Out
try { Invoke-Native 'sign_sums.py' { & $Python -I "$repo/tools/release/sign_sums.py" $version $key @zips } } finally { Pop-Location }
$files = $want | ForEach-Object { Join-Path $Out $_ }
if ($DryRun) {
    Write-Host "dry run: nothing uploaded; the release $tag would hold:"
    Get-Item -LiteralPath $files | ForEach-Object { '{0,12:N0}  {1}' -f $_.Length, $_.Name }
    return
}

# 5. upload, then exactly the three assets
Invoke-Native 'gh release upload' { gh release upload $tag --clobber @files }
$have = @(gh release view $tag --json assets --jq '.assets[].name' | Sort-Object)
if (($have -join "`n") -ne ($want -join "`n")) {
    throw "the draft $tag holds:`n$($have -join "`n")`nnot the three assets:`n$($want -join "`n")`ndelete the others, then run this again"
}

# 6. publish
$flags = @(if ($alpha) { '--prerelease', '--latest=false' } else { '--latest' })   # @(): one flag stays an array (a string would splat as characters)
Invoke-Native 'gh release edit' { gh release edit $tag --draft=false @flags }
if ($alpha) {
    $latest = gh api "repos/{owner}/{repo}/releases/latest" --jq .tag_name 2>$null
    if ($latest -eq $tag) { throw "$tag is marked Latest: fix it now (gh release edit $tag --prerelease --latest=false)" }
}
Write-Host "published $tag"
