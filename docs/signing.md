# Windows SmartScreen und Herausgeber

Das Setup ist derzeit nicht mit Authenticode signiert. Deshalb kann Windows „Unbekannter Herausgeber“ und die SmartScreen-Meldung „Der Computer wurde durch Windows geschützt“ anzeigen. Über **Weitere Informationen → Trotzdem ausführen** lässt sich das Setup starten. Die Prüfsumme in `SHA256SUMS.txt` des Releases bestätigt, dass die Datei unverändert ist:

```powershell
Get-FileHash .\RechnungsStudio-Setup-1.0.0.exe -Algorithm SHA256
```

Microsoft bewertet sowohl die Herausgeberidentität als auch die Reputation einer konkreten Datei. Ein vertrauenswürdiges Codesignaturzertifikat macht den Herausgeber überprüfbar; auch neu signierte Dateien können zunächst eine Warnung auslösen. Selbstsignierte Zertifikate lösen das Problem für fremde Rechner nicht.

Mögliche Wege:

- **Öffentlich vertrauenswürdige Codesignierung**, etwa mit einem eigenen Zertifikat oder Microsoft Artifact Signing. Erfordert eine Identitätsprüfung und gewöhnlich laufende Kosten.
- **SignPath Foundation** bietet auf Antrag kostenlose Signierung geeigneter Open-Source-Projekte; Voraussetzung sind u. a. ein öffentliches Repository und ein nachvollziehbarer Buildprozess.
- **Microsoft Store**: Über den Store verteilte Pakete erhalten diese SmartScreen-Downloadwarnung nicht.

Es wurde kein Zertifikat gekauft, kein Signierkonto angelegt und kein Antrag an Dritte gesendet.

- [Microsoft: SmartScreen reputation and signing](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation)
- [SignPath Foundation](https://signpath.org/)
