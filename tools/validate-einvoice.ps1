# Prüft die vom Selbsttest erzeugten Rechnungen mit Mustang (veraPDF + EN-16931/XRechnung-Schematron).
#   .\tools\validate-einvoice.ps1                      prüft artifacts\selftest
#   .\tools\validate-einvoice.ps1 -Path <ordner> -Java <java.exe>
# Erwartung: Jede XML ist gültig; PDFs mit E-Rechnung sind gültiges ZUGFeRD (PDF/A-3b);
# PDFs ohne E-Rechnung (Privatkunden, Entwürfe) sind konformes PDF/A.
param([string]$Path, [string]$Java)
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Path) { $Path = Join-Path $root 'artifacts\selftest' }
if (-not (Test-Path $Path)) { throw "Ordner nicht gefunden: $Path (zuerst .\build-release.ps1 -SelfTest)" }

if (-not $Java) {
    foreach ($candidate in @($env:JAVA_HOME_21_X64, $env:JAVA_HOME_17_X64, $env:JAVA_HOME)) {
        if ($candidate -and (Test-Path (Join-Path $candidate 'bin\java.exe'))) { $Java = Join-Path $candidate 'bin\java.exe'; break }
    }
    if (-not $Java) { $Java = 'java' }
}

$mustangVersion = '2.26.0'
$mustangSha256 = '42D7868CB68264874A7B8CAB4C3587B03B23CCC7CD72373DA917F66758BB9736'
$tools = Join-Path $root '.tools'
$jar = Join-Path $tools "Mustang-CLI-$mustangVersion.jar"
if (-not (Test-Path $jar) -or (Get-FileHash $jar).Hash -ne $mustangSha256) {
    New-Item -ItemType Directory -Force $tools | Out-Null
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest "https://github.com/ZUGFeRD/mustangproject/releases/download/core-$mustangVersion/Mustang-CLI-$mustangVersion.jar" -OutFile $jar
    if ((Get-FileHash $jar).Hash -ne $mustangSha256) { Remove-Item $jar -Force; throw 'Mustang-CLI: Prüfsumme stimmt nicht' }
}

$failed = 0
$files = Get-ChildItem $Path -File | Where-Object { $_.Extension -in '.pdf', '.xml' } | Sort-Object Name
foreach ($f in $files) {
    $report = & $Java -jar $jar --action validate --source $f.FullName --no-notices 2>$null | Out-String
    $status = @([regex]::Matches($report, '<summary status="(\w+)"') | ForEach-Object { $_.Groups[1].Value })
    $pdfa = [regex]::Match($report, 'flavour=(\w+).*?isCompliant=(\w+)')
    $hasXml = Test-Path ([IO.Path]::ChangeExtension($f.FullName, '.xml'))
    if ($f.Extension -eq '.xml' -or $hasXml) {
        $ok = $status.Count -gt 0 -and -not ($status -contains 'invalid')
        $detail = 'E-Rechnung ' + ($status -join ',')
    } else {
        $ok = $pdfa.Success -and $pdfa.Groups[2].Value -eq 'true'
        $detail = if ($pdfa.Success) { "PDF/A-$($pdfa.Groups[1].Value) konform=$($pdfa.Groups[2].Value)" } else { 'keine PDF/A-Auswertung' }
    }
    if ($pdfa.Success -and $pdfa.Groups[2].Value -ne 'true') { $ok = $false }
    '{0} {1,-36} {2}' -f ($(if ($ok) { 'OK  ' } else { 'FEHL' })), $f.Name, $detail
    if (-not $ok) {
        $failed++
        [regex]::Matches($report, '\[BR-[^\]]*\][^<]{0,200}') | Select-Object -First 5 | ForEach-Object { '      ' + $_.Value }
    }
}
if ($files.Count -eq 0) { throw 'Keine PDF/XML-Dateien gefunden' }
if ($failed -gt 0) { throw "$failed Datei(en) ungültig" }
Write-Host "Alle $($files.Count) Dateien gültig."
