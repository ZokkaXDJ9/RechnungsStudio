[CmdletBinding()]
param([string]$Repository = 'ZokkaXDJ9/RechnungsStudio', [switch]$Publish, [switch]$SkipPush)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if ($Repository -notmatch '^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$') { throw 'Invalid repository.' }
Push-Location $projectRoot
try {
    $version = [regex]::Match([IO.File]::ReadAllText((Join-Path $projectRoot 'CMakeLists.txt')), 'project\(RechnungsStudio VERSION ([0-9.]+)').Groups[1].Value
    if (-not $version) { throw 'Version not found in CMakeLists.txt.' }
    $tag = 'v' + $version
    if ((& git branch --show-current).Trim() -ne 'main') { throw 'Publish releases only from main.' }
    $origin = (& git remote get-url origin).Trim().TrimEnd('/')
    if ($origin -notin @("https://github.com/$Repository", "https://github.com/$Repository.git", "git@github.com:$Repository.git")) {
        throw 'Origin does not match target repository.'
    }
    $changes = @(& git status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0) { throw 'Could not verify the release checkout.' }
    if ($changes.Count -ne 0) { throw "Commit the tested release before publishing.`n$($changes -join "`n")" }
    $notes = "docs\release-notes-$version.md"
    if (-not (Test-Path -LiteralPath $notes)) { throw "Missing release notes: $notes" }

    $assets = @("dist\RechnungsStudio-Setup-$version.exe", 'dist\SHA256SUMS.txt')
    $sums = @{}
    foreach ($line in [IO.File]::ReadAllLines((Join-Path $projectRoot 'dist\SHA256SUMS.txt'))) {
        $parts = $line.Trim() -split '\s+', 2
        if ($parts.Count -eq 2) { $sums[$parts[1].TrimStart('*')] = $parts[0].ToUpperInvariant() }
    }
    foreach ($asset in $assets) {
        if (-not (Test-Path -LiteralPath $asset)) { throw "Missing release asset: $asset" }
        $name = [IO.Path]::GetFileName($asset)
        if ($name -ne 'SHA256SUMS.txt' -and (Get-FileHash -LiteralPath $asset).Hash -ne $sums[$name]) { throw "Release checksum mismatch: $name" }
    }

    if (!$SkipPush) {
        & git push origin main
        if ($LASTEXITCODE -ne 0) { throw 'Push failed.' }
    }
    $commit = (& git rev-parse HEAD).Trim()
    & gh release create $tag --repo $Repository --target $commit --title "RechnungsStudio $version" --notes-file $notes --draft @assets
    if ($LASTEXITCODE -ne 0) { throw 'Release creation failed. Existing releases are not overwritten.' }
    # A new draft has no public tag yet; resolve it through the authenticated release list.
    $releaseList = & gh api "repos/$Repository/releases?per_page=100" | ConvertFrom-Json
    if ($LASTEXITCODE -ne 0) { throw 'Draft release verification failed.' }
    $draftMatches = @($releaseList | Where-Object { $_.tag_name -eq $tag -and $_.draft -and $_.target_commitish -eq $commit })
    if ($draftMatches.Count -ne 1) { throw 'Expected exactly one unpublished draft for the tested commit.' }
    $remote = $draftMatches[0]
    foreach ($asset in $assets) {
        $name = [IO.Path]::GetFileName($asset)
        $found = @($remote.assets | Where-Object name -eq $name)
        if ($found.Count -ne 1 -or $found[0].size -ne (Get-Item -LiteralPath $asset).Length) { throw "Uploaded release asset mismatch: $name" }
        $digest = 'sha256:' + (Get-FileHash -LiteralPath $asset).Hash.ToLowerInvariant()
        if ($found[0].digest -and $found[0].digest -ne $digest) { throw "Uploaded release digest mismatch: $name" }
    }
    if ($Publish) {
        & gh api --method PATCH "repos/$Repository/releases/$($remote.id)" -F draft=false -f make_latest=true --jq .html_url
        if ($LASTEXITCODE -ne 0) { throw 'Release publication failed; draft retained.' }
    }
    else {
        Write-Host "Draft created: $($remote.html_url)"
    }
}
finally { Pop-Location }
