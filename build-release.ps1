# Baut RechnungsStudio (Release), stellt alle Laufzeitdateien bereit, erzeugt das Setup und SHA256SUMS.txt.
#   .\build-release.ps1                 Build + Deploy + Setup
#   .\build-release.ps1 -NoInstaller    nur Build + Deploy (dist\RechnungsStudio)
#   .\build-release.ps1 -SelfTest       zusätzlich Beispielrechnungen aller Steuerfälle erzeugen (artifacts\selftest)
param([switch]$NoInstaller, [switch]$SelfTest)
# Native Tools schreiben Warnungen auf stderr; Fehler werden über $LASTEXITCODE geprüft.
$ErrorActionPreference = 'Continue'
$root = $PSScriptRoot

$version = [regex]::Match([IO.File]::ReadAllText((Join-Path $root 'CMakeLists.txt')), 'project\(RechnungsStudio VERSION ([0-9.]+)').Groups[1].Value
if (-not $version) { throw 'Version in CMakeLists.txt nicht gefunden' }
Write-Host "RechnungsStudio $version"

$qt = if ($env:QTDIR) { $env:QTDIR } else { 'C:\Qt\6.8.3\msvc2022_64' }
if (-not (Test-Path (Join-Path $qt 'bin\windeployqt.exe'))) { throw "Qt nicht gefunden: $qt (QTDIR setzen)" }
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$venv = Join-Path $root '.venv\Scripts'
$build = Join-Path $root 'build'
$distRoot = Join-Path $root 'dist'
$dist = Join-Path $distRoot 'RechnungsStudio'

if (-not (Test-Path (Join-Path $root 'resources\app.ico'))) { & (Join-Path $root 'tools\make_icon.ps1') }

if (Test-Path $venv) { $env:PATH = "$venv;$env:PATH" }
$cmds = @(
    "call `"$vcvars`" >nul",
    "cmake -S `"$root`" -B `"$build`" -G Ninja -Wno-dev -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=`"$qt`"",
    "cmake --build `"$build`" --config Release"
) -join ' && '
& $env:ComSpec /c $cmds
if ($LASTEXITCODE -ne 0) { throw 'Build fehlgeschlagen' }

if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item (Join-Path $build 'RechnungsStudio.exe') $dist
& $env:ComSpec /c "call `"$vcvars`" >nul && `"$qt\bin\windeployqt.exe`" --release --no-quick-import --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime --translations de `"$dist\RechnungsStudio.exe`""
if ($LASTEXITCODE -ne 0) { throw 'windeployqt fehlgeschlagen' }
# Visual-C++-Laufzeit app-lokal mitliefern (kein separates Redistributable nötig)
$crt = Get-ChildItem (Join-Path $vs 'VC\Redist\MSVC') -Directory | Where-Object Name -match '^\d' | Sort-Object Name -Descending | Select-Object -First 1
Copy-Item (Join-Path $crt.FullName 'x64\Microsoft.VC143.CRT\*.dll') $dist
Copy-Item (Join-Path $root 'installer\LIZENZEN.txt') $dist
Copy-Item (Join-Path $root 'installer\LIESMICH.txt') $dist
Copy-Item (Join-Path $root 'licenses') $dist -Recurse
# Lizenzbedingungen als UTF-8 mit BOM/CRLF für Setup-Assistent und Programmordner
$terms = ([IO.File]::ReadAllText((Join-Path $root 'LICENSE')) -replace "`r?`n", "`r`n")
[IO.File]::WriteAllText((Join-Path $build 'Lizenzbedingungen.txt'), $terms, (New-Object Text.UTF8Encoding $true))
Copy-Item (Join-Path $build 'Lizenzbedingungen.txt') $dist

if ($SelfTest) {
    $out = Join-Path $root 'artifacts\selftest'
    if (Test-Path $out) { Remove-Item -Recurse -Force $out }
    Copy-Item (Join-Path $root 'resources\demo_logo.svg') $dist
    $p = Start-Process (Join-Path $dist 'RechnungsStudio.exe') -ArgumentList '--demo', "`"$out`"" -Wait -PassThru -NoNewWindow
    Remove-Item (Join-Path $dist 'demo_logo.svg') -Force
    if ($p.ExitCode -ne 0) { throw "Selbsttest fehlgeschlagen (Exit $($p.ExitCode))" }
    Write-Host "Selbsttest: Beispielrechnungen unter $out"
}

if (-not $NoInstaller) {
    $iscc = @($env:ISCC_PATH, "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", 'C:\Program Files (x86)\Inno Setup 6\ISCC.exe') |
        Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $iscc) { throw 'Inno Setup (ISCC.exe) nicht gefunden - installieren oder ISCC_PATH setzen' }
    Get-ChildItem $distRoot -Filter 'RechnungsStudio-Setup-*.exe' -ErrorAction SilentlyContinue | Remove-Item -Force
    # Virenscanner sperren die frisch geschriebene Setup-Datei gelegentlich kurz -> bis zu 3 Versuche
    for ($i = 1; $i -le 3; $i++) {
        & $iscc /Q "/DAppVersion=$version" (Join-Path $root 'installer\setup.iss')
        if ($LASTEXITCODE -eq 0) { break }
        Start-Sleep -Seconds 3
    }
    if ($LASTEXITCODE -ne 0) { throw 'Installer-Erstellung fehlgeschlagen' }
    $setup = Join-Path $distRoot "RechnungsStudio-Setup-$version.exe"
    if (-not (Test-Path $setup)) { throw "Setup fehlt: $setup" }
    $hash = (Get-FileHash -Algorithm SHA256 $setup).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText((Join-Path $distRoot 'SHA256SUMS.txt'), "$hash *$([IO.Path]::GetFileName($setup))`n")
    Write-Host "Setup: $setup"
    Write-Host "SHA-256: $hash"
}
