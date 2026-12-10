# Entwicklung und lokale Tests

## Versionen

Die Programmversion steht ausschließlich in `CMakeLists.txt` (`project(RechnungsStudio VERSION x.y.z)`). Daraus werden die EXE-Versionsinformationen (`resources/app.rc.in`), die Anzeige im Programm und die Setup-Version (`build-release.ps1` übergibt `/DAppVersion` an Inno Setup) erzeugt. Für jede Version gehört eine zweisprachige Datei `docs/release-notes-<Version>.md` dazu.

## Branches

| Branch | Zuständigkeit |
| --- | --- |
| `main` | freigegebener Stand; Releases werden nur von hier veröffentlicht |
| `feature/…` | Entwicklung einzelner Funktionen; Zusammenführung nach Prüfung |

Ein Push erzeugt kein Release. Der Workflow `.github/workflows/build.yml` baut bei jedem Push auf `main` und bei Pull Requests, führt den Selbsttest und die E-Rechnungs-Validierung aus und stellt Setup und Beispielrechnungen 14 Tage als Artefakt bereit.

## Bauen

```powershell
python -m venv .venv
.\.venv\Scripts\pip install -r requirements-tools.txt
.\.venv\Scripts\aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --outputdir C:\Qt
.\build-release.ps1 -SelfTest
```

`QTDIR` überschreibt den Qt-Pfad, `ISCC_PATH` den Inno-Setup-Compiler. `-NoInstaller` überspringt das Setup. Ergebnisse:

- `build/`: CMake/Ninja-Build
- `dist/RechnungsStudio/`: lauffähiger Programmordner (windeployqt, Visual-C++-Laufzeit app-lokal)
- `dist/RechnungsStudio-Setup-<Version>.exe`, `dist/SHA256SUMS.txt`
- `artifacts/selftest/`: Beispielrechnungen (PDF, XML, PNG-Vorschau) bei `-SelfTest`

## Prüfen

`RechnungsStudio.exe --demo <Ordner>` legt in einem isolierten Datenverzeichnis Beispielkunden an, schreibt Rechnungen für alle Steuerfälle fest und archiviert sie:

| Datei | Fall |
| --- | --- |
| `01_standard` | Regelbesteuerung 19 %/7 %, Skonto, Referenz, GiroCode |
| `02_mehrseitig` | 34 Positionen, Leistungszeitraum, Übertrag |
| `03_reverse_charge_en` | Reverse Charge an EU-Unternehmen, englisch |
| `04_storno` | Stornorechnung (Belegart 381) mit Bezug |
| `05_kleinunternehmer_klassisch` | § 19 UStG, Privatkunde, Grundstückshinweis, Vorlage Klassisch |
| `06_entwurf_minimal` | Entwurf mit Wasserzeichen, Vorlage Minimal |
| `07_ig_lieferung` | Innergemeinschaftliche Lieferung |
| `08_ausfuhr_chf` | Ausfuhr in die Schweiz, CHF |
| `09_nicht_steuerbar_usd` | Nicht steuerbar, USA, USD |
| `10_fremdwaehrung_mit_ust` | Fremdwährung mit USt-Betrag in EUR |
| `11_kleinunternehmer_b2b` | § 19 UStG an Unternehmen mit E-Rechnung |

Anschließend wird geprüft, dass eine festgeschriebene Rechnung weder geändert noch gelöscht werden kann (Exit-Code ≠ 0 bei Fehler).

`tools/validate-einvoice.ps1` lädt Mustang-CLI in einer festgelegten Version, prüft die SHA-256-Summe und validiert alle Dateien: XML und ZUGFeRD-PDFs müssen EN 16931 bzw. XRechnung 3.0 erfüllen und PDF/A-3b-konform sein; PDFs ohne E-Rechnung müssen PDF/A-konform sein. Benötigt Java 11 oder neuer.

Für Oberflächenprüfungen speichert `RechnungsStudio.exe --data <Ordner>` mit gesetzter Umgebungsvariable `RS_SCREENSHOTS=<Ordner>` Bildschirmfotos von Assistent, Hauptfenster, Editor und Einstellungen (mit `QT_QPA_PLATFORM=offscreen` und `QT_QPA_FONTDIR=C:\Windows\Fonts` ohne sichtbare Fenster).

## Lizenzschlüssel ausstellen

Der private P-256-Signaturschlüssel liegt unter `%USERPROFILE%\RechnungsStudio-Lizenzierung\signing-key.p256`. Diesen Schlüssel und die personenbezogene Ausgabeliste verschlüsselt extern sichern. Für einen Neuaufbau gehören zusammengehöriger privater Schlüssel und der öffentliche Prüfschlüssel in `src/core/LicensePublicKey.h` zusammen. `-Init` nur vor der ersten Einrichtung verwenden. Der Austausch des Prüfschlüssels würde bestehende Lizenzen ungültig machen.

```powershell
.\tools\new-license-key.ps1 -Name 'Muster GmbH'
.\tools\new-license-key.ps1 -Name 'Muster GmbH' -Edition Abo -Months 1
```

Das Abo erhält den gekauften Zeitraum ab Ausstellungsdatum zuzüglich 14 Tagen Kulanz. `RechnungsStudio.exe --verify-license <Name> --key <Schlüssel>` prüft die Signatur und Namensbindung ohne Datenbank. Exitcode 0 steht für einen korrekt signierten Schlüssel. Der Ablauf wird bei der Aktivierung und im Betrieb geprüft. Die Ausgabeliste bleibt im Schlüsselverzeichnis.

Zu einer bereits ausgestellten Lizenz lässt sich ein 15-stelliger Aktivierungscode erzeugen.

```powershell
node .\tools\new-activation-code.mjs 4
```

Die Zahl ist die Lizenznummer aus der Ausgabeliste. Das Werkzeug schreibt einen Datensatz für den Lizenzserver außerhalb dieses Repositorys. Auf dem Server wird der Datensatz mit `Aktivierung-Registrieren.ps1` registriert. Empfänger geben den Lizenznehmer und den Aktivierungscode im Programm ein. Die App sendet diese Angaben nur beim Einlösen per HTTPS. Sie prüft die zurückgegebene signierte Lizenz und speichert sie für die Offline-Prüfung.

## Updates prüfen

`RechnungsStudio.exe --update` prüft GitHub Releases ohne Datenbank und startet bei einer neueren Version das stille Setup. Die interaktive Variante unter **Hilfe → Nach Updates suchen** kann das Programm nach dem Setup neu starten. Für Updates aus dem Programm ist eine Installation per Setup erforderlich. Zum End-to-End-Test eine niedrigere Version in einer Testumgebung installieren und nach Veröffentlichung die vollständige Aktualisierung in beiden Installationsvarianten durchführen.

## Veröffentlichen

Ein Push auf `main` startet GitHub Actions. Wenn die Version aus `CMakeLists.txt` noch aussteht, baut der Workflow das Windows-Setup, prüft die Beispielrechnungen und veröffentlicht das Release samt SHA-256-Prüfsumme. Die Update-Suche der App findet das veröffentlichte Release. Für eine neue Ausgabe werden die Version und die zugehörigen Release-Notes eingecheckt.

Der manuelle Ablauf steht für lokale Builds bereit:

```powershell
.\build-release.ps1 -SelfTest
.\tools\validate-einvoice.ps1
git commit ...                       # Arbeitsstand muss sauber sein
.\tools\publish-release.ps1          # Entwurf mit Setup und SHA256SUMS.txt anlegen und prüfen
.\tools\publish-release.ps1 -Publish # bzw. direkt veröffentlichen
```

Das Skript prüft Branch, Remote, sauberen Arbeitsstand und Prüfsummen, legt das Release `v<Version>` als Entwurf mit den Release-Notes an, vergleicht Größe und Digest der hochgeladenen Dateien und veröffentlicht erst mit `-Publish`. Vorhandene Releases werden nicht überschrieben. Benötigt die GitHub CLI (`gh auth login`).

## Datenbank

SQLite unter `%APPDATA%\RechnungsStudio\rechnungen.db`. Tabellen: `settings` (Firmendaten als JSON, Zähler), `customers`, `articles`, `invoices` (Kopfdaten und vollständiger Rechnungs-Snapshot als JSON), `audit_log`. Trigger verhindern Änderungen und Löschungen festgeschriebener Rechnungen sowie des Protokolls. Schemaänderungen erfolgen in `Database::migrate()` und müssen vorhandene Datenbanken weiterverwenden.

Der Betriebsprüfungsexport enthält UTF-8-CSV ohne Kopfzeile mit Semikolon als Feldtrenner. Die Spalten und Verknüpfungen stehen in `index.xml` nach Beschreibungsstandard 1.1. Die zugehörige lokale DTD liegt daneben. Geldspalten enthalten ganzzahlige Cent in der Belegwährung. Beleg- und Stammdaten sind zusätzlich als vollständige JSON-Snapshots enthalten. Der Export enthält die archivierten PDF- und XML-Dateien. PDF-Kopien und neu archivierte XML-Kopien werden gegen die gespeicherten SHA-256-Prüfsummen geprüft. Den gesamten Ausgabeordner zusammen übergeben.
