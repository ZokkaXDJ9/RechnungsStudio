# Erzeugt src/core/CountryNames.inc (ISO 3166-1 alpha-2, deutsche und englische Namen) aus Unicode CLDR.
#   .\tools\generate-countries.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$cldr = '48.0.0'
$base = "https://raw.githubusercontent.com/unicode-org/cldr-json/$cldr/cldr-json/cldr-localenames-full/main"
$ProgressPreference = 'SilentlyContinue'
function Get-Names($lang) {
    $json = (Invoke-WebRequest "$base/$lang/territories.json" -UseBasicParsing).Content | ConvertFrom-Json
    $json.main.$lang.localeDisplayNames.territories
}
$de = Get-Names 'de'
$en = Get-Names 'en'
# Nur echte Länder/Gebiete (zwei Buchstaben), ohne Platzhalter und Regionen
$exclude = @('EU', 'EZ', 'UN', 'QO', 'ZZ', 'XA', 'XB', 'CP', 'DG', 'EA', 'IC', 'TA', 'AC', 'CQ')
$codes = $de.PSObject.Properties.Name | Where-Object { $_ -match '^[A-Z]{2}$' -and $_ -notin $exclude } | Sort-Object
$esc = { param($s) $s.Replace('\', '\\').Replace('"', '\"') }
$lines = foreach ($c in $codes) {
    $n = $de.$c; $e = $en.$c
    "    {QStringLiteral(`"$c`"), QStringLiteral(`"$(& $esc $n)`"), QStringLiteral(`"$(& $esc $e)`")},"
}
$text = "// Erzeugt mit tools/generate-countries.ps1 aus Unicode CLDR $cldr (Unicode License v3). Nicht von Hand ändern.`n" + ($lines -join "`n") + "`n"
[IO.File]::WriteAllText((Join-Path $root 'src\core\CountryNames.inc'), $text, (New-Object Text.UTF8Encoding $false))
Write-Host "$($codes.Count) Länder geschrieben."
