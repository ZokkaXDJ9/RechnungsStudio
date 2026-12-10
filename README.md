# RechnungsStudio

RechnungsStudio ist ein Windows-Programm zum Schreiben, Drucken und Archivieren von Rechnungen, einschließlich ZUGFeRD und XRechnung. [English documentation](docs/README.en.md)

![Beispielrechnung im Stil „Modern“](docs/images/rechnung-modern.png)

## Installation

- **`RechnungsStudio-Setup-<Version>.exe`** installiert das Programm. `SHA256SUMS.txt` enthält die Prüfsumme des Setups. [GitHub Releases](https://github.com/ZokkaXDJ9/RechnungsStudio/releases/latest)

Das Setup fragt, ob für den aktuellen Benutzer (ohne Administratorrechte, `%LOCALAPPDATA%\Programs\RechnungsStudio`) oder für alle Benutzer (`%ProgramFiles%\RechnungsStudio`) installiert wird. Qt, die Visual-C++-Laufzeit und alle Plugins sind enthalten; es ist kein weiterer Download nötig. Ein Desktop-Symbol ist optional.

Die Deinstallation entfernt nur die Programmdateien. **Rechnungsdaten und Archiv bleiben erhalten**, weil Rechnungen 8 Jahre aufzubewahren sind (§ 14b UStG, § 147 AO). Der Speicherort wird bei der Deinstallation angezeigt.

Das Setup ist derzeit unsigniert. Windows kann deshalb „Unbekannter Herausgeber“ und eine SmartScreen-Warnung anzeigen. Details unter [Signierung und SmartScreen](docs/signing.md).

## Lizenz und Updates

RechnungsStudio kann 30 Tage getestet werden. Im anschließenden Lesemodus bleiben Ansicht, Druck, Export, Zahlungserfassung und Datensicherung verfügbar. Festschreibung und Storno erfordern dann eine gültige Lizenz. Unter **Hilfe → Lizenz** lässt sich ein 15-stelliger Code zusammen mit dem Lizenznehmer einlösen. Dabei sendet die App Name und Code per HTTPS an den Lizenzserver. Bestehende signierte Lizenzschlüssel und bereits aktivierte Lizenzen werden lokal geprüft.

Die Kauflizenz kostet **59,00 € einmalig** und umfasst die unbefristete Nutzung mit allen künftigen Updates. Das monatlich kündbare Abo kostet **4,90 € pro Monat**. Eine gegebenenfalls anfallende Umsatzsteuer ist enthalten. Bezug über Zetalon Studios unter leander.volprich@web.de oder zetalon-studios.com.

Die Anwendung prüft beim Start sowie auf Wunsch unter **Hilfe → Nach Updates suchen** bei GitHub, ob ein Update verfügbar ist. Sie prüft Größe und SHA-256 der Setup-Datei vor der Installation. Die Startprüfung lässt sich in **Extras** oder **Daten & Sicherung** deaktivieren.

## Einrichtung beim ersten Start

Ein Assistent fragt einmalig alle Angaben ab, die für eine Rechnung benötigt werden. Alles wird gespeichert und auf jeder Rechnung wiederverwendet; später änderbar unter **Extras → Einstellungen**.

| Schritt | Inhalt |
| --- | --- |
| Unternehmen / Person | Name, Rechtsform, Inhaber/in, Anschrift, Telefon, E-Mail, Webseite |
| Steuern & Register | Steuernummer, USt-IdNr., Kleinunternehmerregelung (§ 19 UStG), Standard-Steuersatz, Registergericht, Registernummer, Geschäftsführung |
| Bankverbindung | Kontoinhaber, IBAN mit Prüfziffernkontrolle, BIC, Bank, GiroCode an/aus |
| Rechnungen | Nummernmuster (z. B. `RE-{YYYY}-{NNNN}`), nächste Nummer, Zahlungsziel, Skonto, Währung, Sprache, Einheit, Leistungsart, E-Rechnungsformat, Standardtexte Deutsch/Englisch |
| Design & Logo | Logo (PNG/JPG/SVG), Position und Höhe, Vorlage, Akzentfarbe, Schriftart, Falzmarken, Absenderzeile – mit Live-Vorschau |
| Lizenz | Teststatus, Preise und optionale Eingabe des Lizenzschlüssels |

Pflichtangaben werden bereits im Assistenten geprüft. Für Rechtsformen mit Handelsregistereintrag weist er auf die Geschäftsbriefangaben hin.

![Einrichtungsassistent, Schritt Design & Logo](docs/images/assistent-design.png)

## Rechnungen

![Rechnungseditor mit Live-Vorschau](docs/images/editor.png)

Eine neue Rechnung enthält eine Position mit **Pos., Beschreibung, Menge, Einheit, Einzelpreis, USt und Gesamt**. Positionen lassen sich hinzufügen, duplizieren, verschieben, aus dem Artikelstamm übernehmen und als Artikel speichern. Die erste Zeile der Beschreibung ist die Bezeichnung, weitere Zeilen erscheinen als Detailtext. Rabatte werden als eigene Position mit negativer Menge erfasst.

Rechts im Editor zeigt eine Live-Vorschau die Rechnung exakt so, wie sie gedruckt bzw. als PDF erzeugt wird. Netto, Umsatzsteuer je Steuersatz und Gesamtbetrag werden aufgeschlüsselt. **Drucken**, **Druckvorschau** und **PDF speichern** sind jederzeit verfügbar; Entwürfe tragen ein Wasserzeichen.

**Festschreiben & ausstellen** prüft alle Pflichtangaben, vergibt die fortlaufende Rechnungsnummer und archiviert die Rechnung unveränderbar. Korrekturen erfolgen über **Stornieren**: Eine Stornorechnung mit eigener Nummer verweist auf das Original; optional wird eine korrigierte Kopie als neuer Entwurf angelegt. **Zahlung erfassen** markiert Rechnungen als bezahlt. Die Übersicht zeigt offene, überfällige und bezahlte Rechnungen sowie den Jahresumsatz.

Kunden und Artikel werden gespeichert. Für den Steuervorschlag berücksichtigt die Anwendung Kundentyp, Leistungsart und bei Waren eine abweichende Lieferadresse. **Prüfung & Hinweise** zeigt unter anderem Regeln zu OSS, Sondergebieten, Rechnungsfristen und Sanktionen an. [Rechtsprüfung und Testmatrix](docs/rechtspruefung.md)

Unter **Extras → Einstellungen → Daten & Sicherung** lässt sich ein Prüfexport mit UTF-8-CSV, `index.xml` und den Archivdateien erstellen.

![Rechnungsübersicht](docs/images/uebersicht.png)

## Design

![Vorlage „Klassisch“ als Kleinunternehmer](docs/images/rechnung-klassisch.png)

- Layout nach DIN 5008 Form B für Fensterumschläge DIN lang, mit Falz- und Lochmarken
- Vorlagen **Modern**, **Klassisch** und **Minimal**; Akzentfarbe und Schriftart frei wählbar
- Logo links oder rechts; ohne Logo wird der Firmenname als Schriftzug gesetzt
- Informationsblock mit Rechnungsnummer, Datum, Leistungsdatum bzw. -zeitraum, Kundennummer, Referenz, Fälligkeit
- GiroCode (EPC-QR) neben dem Rechnungsbetrag zum Bezahlen per Banking-App
- Mehrseitige Rechnungen mit Übertrag, Folgeseitenkopf und „Seite x von y“
- Fußzeile mit Anschrift, Kontakt, Bankverbindung, Steuer- und Registerangaben
- Rechnungen auf Deutsch oder Englisch

## Rechtliche Grundlagen

| Vorschrift | Umsetzung |
| --- | --- |
| § 14 Abs. 4 UStG, Art. 226 MwStSystRL | Prüfung aller Pflichtangaben vor dem Festschreiben |
| § 14 Abs. 4 Nr. 4 UStG | Fortlaufende, einmalige Rechnungsnummer; Vergabe erst beim Festschreiben |
| § 14 Abs. 4 Nr. 6 UStG | Leistungsdatum bzw. Leistungszeitraum auf jeder Rechnung |
| § 14 Abs. 4 Nr. 7/8 UStG | Entgelt nach Steuersätzen aufgeschlüsselt, Steuer je Satz kaufmännisch gerundet, Skonto als vereinbarte Minderung |
| § 19 UStG, § 14c UStG | Kleinunternehmerhinweis; USt-Ausweis wird blockiert |
| § 13b UStG, § 14a UStG, Art. 196 MwStSystRL | Reverse Charge mit Pflichthinweis und USt-IdNr. beider Parteien |
| § 4 Nr. 1b, § 6a UStG | Innergemeinschaftliche Lieferung |
| § 4 Nr. 1a, § 6 UStG | Ausfuhrlieferung in Drittländer |
| § 3a Abs. 2 UStG | Nicht im Inland steuerbare Leistungen |
| § 3c, § 3a Abs. 5 UStG | Hinweis auf OSS/Bestimmungslandprinzip bei EU-Privatkunden |
| § 33 UStDV | Kleinbetragsrechnung bis 250 € |
| § 14 Abs. 4 Nr. 9 UStG | Aufbewahrungshinweis bei Grundstücksleistungen an Privatpersonen |
| Art. 230 MwStSystRL | Umsatzsteuerbetrag zusätzlich in Euro bei Fremdwährungsrechnungen |
| § 37a, § 125a HGB, § 35a GmbHG, § 80 AktG | Rechtsform, Registergericht, Registernummer, Geschäftsführung in der Fußzeile |
| GoBD, § 14b UStG, § 147 AO | Unveränderbarkeit per Datenbank-Trigger, Storno statt Löschen, PDF/A-Archiv mit SHA-256, unveränderbares Protokoll, Integritätsprüfung, Datensicherung |
| § 14 Abs. 1, § 27 Abs. 38 UStG | E-Rechnung nach EN 16931: ZUGFeRD/Factur-X (PDF/A-3b) und XRechnung 3.0 (CII) |
| DSGVO | Ausschließlich lokale Datenhaltung |

Die Software unterstützt bei der Einhaltung der Vorgaben, ersetzt aber keine Steuerberatung.

## E-Rechnung

Je nach Einstellung erzeugt das Festschreiben:

- **ZUGFeRD/Factur-X**: PDF/A-3b mit eingebetteter `factur-x.xml` (Profil EN 16931) – empfohlen
- **XRechnung 3.0**: separate CII-XML-Datei, z. B. für öffentliche Auftraggeber mit Leitweg-ID
- nur **PDF/A**

E-Rechnungen werden für Unternehmenskunden erzeugt, sofern die EN-16931-Pflichtfelder vorhanden sind (u. a. E-Mail-Adressen beider Seiten). Rechnungen an Privatpersonen werden als PDF/A ausgestellt. Stornorechnungen werden als Belegart 381 mit Bezug auf die Originalrechnung übertragen.

## Bauen und prüfen

Voraussetzungen: Windows 10/11, Visual Studio 2022 mit C++-Workload, Python 3, Inno Setup 6. Endnutzer brauchen diese Werkzeuge nicht.

```powershell
python -m venv .venv
.\.venv\Scripts\pip install -r requirements-tools.txt
.\.venv\Scripts\aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --outputdir C:\Qt
.\build-release.ps1 -SelfTest
.\tools\validate-einvoice.ps1
```

`build-release.ps1` baut das Programm, stellt Qt und die Visual-C++-Laufzeit bereit und erzeugt `dist\RechnungsStudio-Setup-<Version>.exe` sowie `dist\SHA256SUMS.txt`. `-SelfTest` erzeugt Beispielrechnungen aller Steuerfälle unter `artifacts\selftest` und prüft die Unveränderbarkeit festgeschriebener Rechnungen. `validate-einvoice.ps1` prüft diese Dateien mit Mustang (veraPDF und EN-16931-/XRechnung-Regeln). Der GitHub-Workflow führt Build, Selbsttest und Validierung bei jedem Push aus. Details unter [docs/development.md](docs/development.md).

## Dateien und Daten

- `src/core/`: Datenmodell, Cent-genaue Beträge, SQLite-Datenbank, rechtliche Prüfungen
- `src/output/`: Rechnungs-Renderer (DIN 5008), PDF/A- und ZUGFeRD-Erzeugung, XRechnung, GiroCode
- `src/ui/`: Hauptfenster, Rechnungseditor, Einrichtungsassistent, Einstellungen, Dialoge
- `installer/`: Inno-Setup-Skript, Liesmich und Lizenzhinweise für das Setup
- `third_party/qrcodegen/`: QR-Code-Bibliothek
- `%APPDATA%\RechnungsStudio\rechnungen.db`: Datenbank (Stammdaten, Rechnungen, Protokoll)
- `%APPDATA%\RechnungsStudio\Archiv\<Jahr>\`: festgeschriebene Rechnungen als PDF/A und XML, schreibgeschützt
- `%APPDATA%\RechnungsStudio\logo_*.png|svg`: Kopien der gewählten Logos

Datensicherung, Archiv-Integritätsprüfung und Protokoll unter **Einstellungen → Daten & Sicherung**. `RechnungsStudio.exe --data <Ordner>` verwendet ein abweichendes Datenverzeichnis.

## Quellen und Lizenzen

Für diese Fassung gelten die proprietären Lizenzbedingungen von RechnungsStudio. Die Lizenzhinweise der verwendeten Drittkomponenten stehen im Ordner `licenses/`. [Lizenzbedingungen](LICENSE)

- [Qt 6.8](https://www.qt.io/), LGPLv3, dynamisch eingebunden.
- [QR Code generator library](https://www.nayuki.io/page/qr-code-generator-library), MIT.
- [Unicode CLDR](https://cldr.unicode.org/), Unicode License v3.
- [SQLite](https://www.sqlite.org/), Public Domain.
- [Inno Setup](https://jrsoftware.org/), Lizenz unter `licenses/Inno-Setup.txt`.
- [XRechnung (KoSIT)](https://xeinkauf.de/xrechnung/), [ZUGFeRD/Factur-X (FeRD)](https://www.ferd-net.de/), [EPC-QR-Code (EPC069-12)](https://www.europeanpaymentscouncil.eu/document-library/guidance-documents/quick-response-code-guidelines-enable-data-capture-initiation)
- [Mustang](https://www.mustangproject.org/) zur Validierung (nur Entwicklung).
