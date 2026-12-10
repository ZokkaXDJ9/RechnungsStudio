# RechnungsStudio

RechnungsStudio is a Windows application for creating, printing and archiving invoices, including ZUGFeRD and XRechnung e-invoices. [Deutsche Dokumentation](../README.md)

![Sample invoice, "Modern" template](images/rechnung-modern.png)

## Installation

- **`RechnungsStudio-Setup-<version>.exe`** installs the application. `SHA256SUMS.txt` contains the installer checksum. [GitHub Releases](https://github.com/ZokkaXDJ9/RechnungsStudio/releases/latest)

The setup installs either for the current user (no administrator rights, `%LOCALAPPDATA%\Programs\RechnungsStudio`) or for all users (`%ProgramFiles%\RechnungsStudio`). Qt, the Visual C++ runtime and all plugins are included. The setup language is German.

Uninstalling removes the program files only. **Invoice data and the archive are kept** because invoices must be retained for 8 years (§ 14b UStG, § 147 AO).

The setup is currently unsigned. Windows may show "Unknown publisher" and a SmartScreen warning. See [signing.md](signing.md) (German).

## License and updates

The 30-day trial is followed by read-only access for viewing, printing and exporting invoices, recording payments and making backups. A valid license is then required to issue or cancel invoices. Under **Hilfe → Lizenz**, enter the licensee name and a 15-digit code to redeem it over HTTPS. Existing signed keys and activated licenses are verified offline.

A perpetual license costs **€59.00** including all future updates. A subscription costs **€4.90 per month** and can be cancelled monthly. Prices include VAT where applicable. Contact Zetalon Studios at leander.volprich@web.de or zetalon-studios.com.

The update check runs at startup and on demand under **Hilfe → Nach Updates suchen**. The app verifies the installer size and SHA-256 checksum before running it. The startup check can be disabled.

## First start

A wizard asks once for everything an invoice requires: company or person, legal form, address and contact; tax number, VAT ID, small-business scheme (§ 19 UStG), commercial register; bank account with IBAN check; invoice number pattern, payment terms, early-payment discount, currency, language, e-invoice format, default texts in German and English; logo, template, accent colour and font with a live preview. Everything is stored and reused; it can be changed later under **Extras → Einstellungen**.

## Invoices

![Invoice editor with live preview](images/editor.png)

A new invoice starts with one line item: **item, description, quantity, unit, unit price, VAT rate, amount**. Items can be added, duplicated, reordered, taken from and saved to the article catalogue. A live preview shows the exact printed/PDF result. Net amount, VAT per rate and total are itemised. Print, print preview and PDF export are always available; drafts carry a watermark.

**Finalising** checks all mandatory information, assigns the sequential invoice number and archives the invoice immutably. Corrections use **cancellation invoices** that reference the original. Payments can be recorded; the overview shows open, overdue and paid invoices.

The application UI is German. Invoices can be issued in German or English.

## Design

DIN 5008 layout for window envelopes with fold marks; templates **Modern**, **Classic** and **Minimal**; free accent colour and font; logo left or right; information block; GiroCode (EPC QR) next to the total; multi-page invoices with carried-forward subtotals; footer with address, contact, bank, tax and register details.

## Legal requirements covered

The editor uses the supply type and, for goods, the delivery address to suggest a tax treatment. It displays notices on EU OSS, special territories, deadlines and sanctions. The audit export under **Extras → Einstellungen → Daten & Sicherung** includes structured CSV files, `index.xml` and the archived files. [Legal review and test matrix in German](rechtspruefung.md)

Mandatory invoice content (§ 14 (4) UStG, Art. 226 VAT Directive); sequential unique numbering; supply date or period; amounts broken down by VAT rate; small-business scheme (§ 19 UStG); reverse charge (§ 13b UStG, Art. 196 VAT Directive); intra-Community supplies; exports; supplies not taxable in Germany; OSS hint for EU consumers; simplified invoices up to €250 (§ 33 UStDV); retention notice for real-estate services to consumers; VAT amount in EUR for foreign-currency invoices (Art. 230 VAT Directive); company letter details (§ 37a HGB, § 35a GmbHG, § 80 AktG); GoBD immutability with database triggers, cancellation instead of deletion, PDF/A archive with SHA-256, immutable audit log; e-invoices according to EN 16931 (ZUGFeRD/Factur-X PDF/A-3b and XRechnung 3.0 CII); local data storage only (GDPR).

The software supports compliance but does not replace tax advice.

## Build and verify

Requirements: Windows 10/11, Visual Studio 2022 with C++ workload, Python 3, Inno Setup 6.

```powershell
python -m venv .venv
.\.venv\Scripts\pip install -r requirements-tools.txt
.\.venv\Scripts\aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --outputdir C:\Qt
.\build-release.ps1 -SelfTest
.\tools\validate-einvoice.ps1
```

The build produces `dist\RechnungsStudio-Setup-<version>.exe` and `dist\SHA256SUMS.txt`. `-SelfTest` generates sample invoices for all tax cases in `artifacts\selftest`; `validate-einvoice.ps1` validates them with Mustang (veraPDF and EN 16931/XRechnung rules). The GitHub workflow runs build, self-test and validation on every push. See [development.md](development.md) (German).

## Data

`%APPDATA%\RechnungsStudio` contains the SQLite database, the read-only archive (`Archiv\<year>\`) and logo copies. Backup, archive integrity check and audit log are under **Einstellungen → Daten & Sicherung**.

## Licenses

Proprietary license terms apply to this version. Third-party notices in `licenses/` cover Qt (LGPLv3, dynamically linked), QR Code generator library (MIT), SQLite (public domain), Inno Setup and Unicode CLDR (Unicode License v3). [RechnungsStudio license terms](../LICENSE)
