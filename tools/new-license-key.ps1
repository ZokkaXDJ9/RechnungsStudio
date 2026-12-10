<#
Stellt Lizenzschlüssel für RechnungsStudio aus (ECDSA P-256, offline prüfbar).

  .\tools\new-license-key.ps1 -Init                       einmalig: Signaturschlüssel erzeugen und den
                                                          Prüfschlüssel nach src\core\LicensePublicKey.h schreiben
  .\tools\new-license-key.ps1 -Name "Muster GmbH"         unbefristeten Kauf-Schlüssel ausstellen
  .\tools\new-license-key.ps1 -Name "Muster GmbH" -Edition Abo -Months 1
                                                          Abo-Schlüssel: gültig für den bezahlten Zeitraum + 14 Tage Kulanz

Der private Signaturschlüssel liegt außerhalb des Repositorys (Standard: %USERPROFILE%\RechnungsStudio-Lizenzierung).
Ohne ihn lassen sich keine weiteren Schlüssel ausstellen. Sicher aufbewahren, extern sichern und niemals einchecken.
Ausgestellte Schlüssel werden in ausgestellte-lizenzen.csv im selben Ordner protokolliert.
#>
param(
    [string]$Name,
    [switch]$Init,
    [ValidateSet('Kauf', 'Abo')][string]$Edition = 'Kauf',
    [int]$Months = 1,
    [string]$KeyDir = (Join-Path $env:USERPROFILE 'RechnungsStudio-Lizenzierung'),
    [string]$Exe
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Core
$root = Split-Path -Parent $PSScriptRoot
$keyFile = Join-Path $KeyDir 'signing-key.p256'
$logFile = Join-Path $KeyDir 'ausgestellte-lizenzen.csv'
$header = Join-Path $root 'src\core\LicensePublicKey.h'
$alphabet = '0123456789ABCDEFGHJKMNPQRSTVWXYZ'   # Crockford Base32, muss src/core/License.cpp entsprechen

function ConvertTo-LicenseText([byte[]]$bytes) {
    $sb = New-Object Text.StringBuilder
    $buffer = 0; $bits = 0
    foreach ($b in $bytes) {
        $buffer = (($buffer -shl 8) -bor $b) -band 0xFFFF
        $bits += 8
        while ($bits -ge 5) { $bits -= 5; [void]$sb.Append($alphabet[($buffer -shr $bits) -band 31]) }
    }
    if ($bits -gt 0) { [void]$sb.Append($alphabet[($buffer -shl (5 - $bits)) -band 31]) }
    $s = $sb.ToString()
    (0..[Math]::Floor(($s.Length - 1) / 5) | ForEach-Object { $s.Substring($_ * 5, [Math]::Min(5, $s.Length - $_ * 5)) }) -join '-'
}

function Get-NormalizedName([string]$n) {
    ($n.Normalize([Text.NormalizationForm]::FormC) -replace '\s+', ' ').Trim().ToLowerInvariant()
}

if ($Init) {
    if (Test-Path $keyFile) { throw "Signaturschlüssel existiert bereits: $keyFile" }
    New-Item -ItemType Directory -Force $KeyDir | Out-Null
    $params = New-Object Security.Cryptography.CngKeyCreationParameters
    $params.ExportPolicy = [Security.Cryptography.CngExportPolicies]::AllowPlaintextExport
    $key = [Security.Cryptography.CngKey]::Create([Security.Cryptography.CngAlgorithm]::ECDsaP256, [NullString]::Value, $params)
    [IO.File]::WriteAllBytes($keyFile, $key.Export([Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob))
    $pub = $key.Export([Security.Cryptography.CngKeyBlobFormat]::EccPublicBlob)
    $lines = for ($i = 0; $i -lt $pub.Length; $i += 12) {
        '    ' + (($pub[$i..([Math]::Min($i + 11, $pub.Length - 1))] | ForEach-Object { '0x{0:X2}' -f $_ }) -join ', ') + ','
    }
    $text = "#pragma once`n`n// Öffentlicher Prüfschlüssel für Lizenzschlüssel (ECDSA P-256, BCRYPT_ECCPUBLIC_BLOB).`n" +
            "// Erzeugt mit tools/new-license-key.ps1 -Init. Der zugehörige private Schlüssel ist nicht Teil des Repositorys.`n" +
            "static const unsigned char kLicensePublicKey[] = {`n" + ($lines -join "`n") + "`n};`n"
    [IO.File]::WriteAllText($header, $text, (New-Object Text.UTF8Encoding $false))
    Write-Host "Signaturschlüssel: $keyFile"
    Write-Host "Prüfschlüssel:     $header"
    Write-Host 'Den Ordner mit dem Signaturschlüssel jetzt extern sichern (z. B. verschlüsselter USB-Stick).'
    return
}

if (-not $Name -or -not $Name.Trim()) { throw 'Bitte -Name "<Lizenznehmer>" angeben.' }
if (-not (Test-Path $keyFile)) { throw "Signaturschlüssel nicht gefunden: $keyFile (einmalig -Init ausführen)" }
$key = [Security.Cryptography.CngKey]::Import([IO.File]::ReadAllBytes($keyFile), [Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob)

# Sicherstellen, dass der Signaturschlüssel zum Prüfschlüssel im Programm passt
$pub = $key.Export([Security.Cryptography.CngKeyBlobFormat]::EccPublicBlob)
$embedded = [regex]::Matches([IO.File]::ReadAllText($header), '0x([0-9A-F]{2})') | ForEach-Object { [Convert]::ToByte($_.Groups[1].Value, 16) }
if ((@($embedded) -join ',') -ne (@($pub) -join ',')) { throw 'Signaturschlüssel passt nicht zu src\core\LicensePublicKey.h' }

$serial = 1
if (Test-Path $logFile) {
    $max = (Import-Csv $logFile -Delimiter ';' | ForEach-Object { [int]$_.Nummer } | Measure-Object -Maximum).Maximum
    if ($max) { $serial = $max + 1 }
}
# Abo: bezahlter Zeitraum ab heute + 14 Tage Kulanz; Kauf: unbefristet (0)
$editionCode = if ($Edition -eq 'Abo') { 2 } else { 1 }
$expiry = $null
$expiryDays = 0
if ($Edition -eq 'Abo') {
    if ($Months -lt 1 -or $Months -gt 24) { throw '-Months muss zwischen 1 und 24 liegen.' }
    $expiry = (Get-Date).Date.AddMonths($Months).AddDays(14)
    $expiryDays = [int]($expiry - [datetime]'2020-01-01').TotalDays
}
$expiryText = if ($expiry) { $expiry.ToString('yyyy-MM-dd') } else { '-' }
$message = [Text.Encoding]::UTF8.GetBytes("RechnungsStudio-Lizenz-v1`n$(Get-NormalizedName $Name)`n$serial`n$editionCode`n$expiryText")
$ecdsa = New-Object Security.Cryptography.ECDsaCng($key)
$ecdsa.HashAlgorithm = [Security.Cryptography.CngAlgorithm]::Sha256
$signature = $ecdsa.SignData($message)
if ($signature.Length -ne 64) { throw 'Unerwartete Signaturlänge' }
$serialBytes = [BitConverter]::GetBytes([uint32]$serial)
[Array]::Reverse($serialBytes)
$expiryBytes = [BitConverter]::GetBytes([uint16]$expiryDays)
[Array]::Reverse($expiryBytes)
# Aufbau: Version(1) | Lizenzart(1) | Lizenz-Nr.(4, BE) | Ablauf in Tagen seit 2020-01-01 (2, BE, 0 = unbefristet) | Signatur(64)
$licenseKey = ConvertTo-LicenseText ([byte[]](@([byte]1, [byte]$editionCode) + $serialBytes + $expiryBytes + $signature))

if (-not $Exe) {
    $Exe = @((Join-Path $root 'dist\RechnungsStudio\RechnungsStudio.exe'), (Join-Path $root 'build\RechnungsStudio.exe')) |
        Where-Object { Test-Path $_ } | Select-Object -First 1
}
if ($Exe) {
    $p = Start-Process $Exe -ArgumentList '--verify-license', "`"$($Name.Replace('"', ''))`"", '--key', $licenseKey -Wait -PassThru -NoNewWindow
    if ($p.ExitCode -ne 0) { throw "Das Programm akzeptiert den erzeugten Schlüssel nicht ($Exe)" }
}

if (-not (Test-Path $logFile)) { [IO.File]::WriteAllText($logFile, "Nummer;Name;Lizenzart;GueltigBis;Datum;Schluessel`r`n", (New-Object Text.UTF8Encoding $true)) }
[IO.File]::AppendAllText($logFile, "$serial;$($Name.Trim().Replace(';', ','));$Edition;$expiryText;$(Get-Date -Format 'yyyy-MM-dd');$licenseKey`r`n", (New-Object Text.UTF8Encoding $false))

Write-Host "Lizenznehmer: $($Name.Trim())"
Write-Host "Lizenz-Nr.:   $serial"
Write-Host "Lizenzart:    $Edition$(if ($expiry) { ", gültig bis " + $expiry.ToString('dd.MM.yyyy') })"
Write-Host "Schlüssel:    $licenseKey"
