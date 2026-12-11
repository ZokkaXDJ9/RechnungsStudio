#pragma once

#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

// Steuerliche Behandlung einer Rechnung (bestimmt Pflichthinweise und USt-Kategorie EN 16931)
enum class TaxTreatment {
    Standard = 0,       // Regelbesteuerung (19 % / 7 % / 0 %)      -> S / Z
    SmallBusiness = 1,  // Kleinunternehmer § 19 UStG                -> E
    ReverseCharge = 2,  // Steuerschuldnerschaft Leistungsempf. § 13b -> AE
    IntraCommunity = 3, // innergem. Lieferung § 4 Nr. 1b, § 6a UStG -> K
    Export = 4,         // Ausfuhrlieferung § 4 Nr. 1a, § 6 UStG     -> G
    NonTaxable = 5,     // nicht im Inland steuerbar (§ 3a Abs. 2)    -> O
    Oss = 6             // USt des Bestimmungslandes (§ 3c, § 3a Abs. 5, OSS § 18j) -> S
};

// Art der Leistung (bestimmt den Leistungsort)
enum class SupplyType {
    Goods = 0,          // Lieferung von Gegenständen
    Services = 1,       // sonstige Leistung (Dienstleistung)
    Digital = 2         // Telekommunikation, Rundfunk, elektronisch erbrachte Leistungen (§ 3a Abs. 5 UStG)
};

enum class InvoiceKind { Invoice = 0, Cancellation = 1 };
enum class InvoiceStatus { Draft = 0, Final = 1, Paid = 2, Cancelled = 3 };

QString taxTreatmentName(TaxTreatment t);
QString supplyTypeName(SupplyType t);
QString statusName(InvoiceStatus s);
QString statusKey(InvoiceStatus s);
InvoiceStatus statusFromKey(const QString &k);

struct CompanySettings {
    // Unternehmen / Person
    QString companyName;
    QString legalForm = QStringLiteral("Einzelunternehmen");
    QString ownerName;          // Inhaber/in bzw. Ansprechpartner
    QString street;
    QString addressExtra;
    QString zip;
    QString city;
    QString country = QStringLiteral("DE");
    QString phone;
    QString email;
    QString website;

    // Steuern
    QString taxNumber;          // Steuernummer
    QString vatId;              // USt-IdNr.
    bool smallBusiness = false; // § 19 UStG
    double defaultVatRate = 19.0;

    // Handelsregister / Geschäftsbriefangaben (§ 37a HGB, § 35a GmbHG, § 80 AktG)
    QString registerCourt;
    QString registerNumber;
    QString managingDirectors;

    // Bank
    QString bankHolder;
    QString iban;
    QString bic;
    QString bankName;
    bool showGiroCode = true;

    // Rechnungen
    QString numberPattern = QStringLiteral("RE-{YYYY}-{NNNN}");
    bool resetCounterYearly = false;
    int paymentDays = 14;
    double skontoPercent = 0.0;
    int skontoDays = 0;
    QString currency = QStringLiteral("EUR");
    QString language = QStringLiteral("de");
    QString defaultUnit = QStringLiteral("Stk.");
    int defaultSupplyType = 1;  // SupplyType
    QString introText;
    QString closingText;
    QString introTextEn;
    QString closingTextEn;
    int eInvoiceMode = 1;       // 0 = nur PDF, 1 = ZUGFeRD (XML im PDF) + XRechnung-XML, 2 = nur XRechnung-XML zusätzlich

    // Design
    QString logoFile;           // Kopie im Datenverzeichnis
    int logoPosition = 0;       // 0 = rechts, 1 = links
    int logoHeightMm = 22;
    QColor accentColor = QColor(QStringLiteral("#1F4E79"));
    QString fontFamily = QStringLiteral("Segoe UI");
    int style = 0;              // 0 = Modern, 1 = Klassisch, 2 = Minimal
    bool foldMarks = true;
    bool showSenderLine = true;

    QString displayName() const;   // Firmenname inkl. Rechtsformzusatz
    QString zipCity() const { return (zip + QLatin1Char(' ') + city).trimmed(); }
    bool needsRegisterInfo() const;

    QJsonObject toJson() const;
    static CompanySettings fromJson(const QJsonObject &o);
    static QString defaultIntro(const QString &lang);
    static QString defaultClosing(const QString &lang);
};

struct Customer {
    qint64 id = 0;
    QString number;
    QString company;
    QString contactPerson;
    QString street;
    QString addressExtra;
    QString zip;
    QString city;
    QString country = QStringLiteral("DE");
    QString email;
    QString phone;
    QString vatId;
    QString leitwegId;          // Leitweg-ID für öffentliche Auftraggeber (XRechnung)
    QString language = QStringLiteral("de");
    bool business = true;       // Unternehmer (B2B) oder Privatperson (B2C)
    QString notes;

    QString displayName() const;
    QStringList addressLines(bool withCountry) const;
    QJsonObject toJson() const;
    static Customer fromJson(const QJsonObject &o);
};

struct Article {
    qint64 id = 0;
    QString number;
    QString description;
    QString unit = QStringLiteral("Stk.");
    qint64 priceCents = 0;
    double vatRate = 19.0;
};

struct InvoiceItem {
    QString description;        // erste Zeile = Titel, weitere Zeilen = Details
    double quantity = 1.0;
    QString unit = QStringLiteral("Stk.");
    qint64 unitPriceCents = 0;  // netto
    double vatRate = 19.0;

    qint64 netCents() const;
    QJsonObject toJson() const;
    static InvoiceItem fromJson(const QJsonObject &o);
};

struct TaxGroup {
    double rate = 0;
    QString category;           // EN 16931 VAT category (S, Z, E, AE, K, G, O)
    qint64 baseCents = 0;
    qint64 taxCents = 0;
};

struct Totals {
    qint64 netCents = 0;
    qint64 taxCents = 0;
    qint64 grossCents = 0;
    QList<TaxGroup> groups;
};

struct Invoice {
    qint64 id = 0;
    QString number;                         // wird erst beim Festschreiben vergeben
    InvoiceKind kind = InvoiceKind::Invoice;
    InvoiceStatus status = InvoiceStatus::Draft;

    QDate date = QDate::currentDate();
    QDate serviceFrom = QDate::currentDate();
    QDate serviceTo;                        // gültig => Leistungszeitraum
    int paymentDays = 14;
    QDate payableFrom;                      // Zahlungsbeginn ohne Frist, falls gesetzt
    TaxTreatment tax = TaxTreatment::Standard;
    SupplyType supply = SupplyType::Services;
    // abweichende Lieferanschrift / Bestimmungsort (EN 16931 BG-13)
    bool shipTo = false;
    QString shipName;
    QString shipStreet;
    QString shipZip;
    QString shipCity;
    QString shipCountry = QStringLiteral("DE");
    QString incoterms;                      // z. B. "DAP Zürich (Incoterms 2020)"
    QString currency = QStringLiteral("EUR");
    double eurRate = 1.0;                   // 1 EUR = x Fremdwährung (für USt-Ausweis in EUR)
    QString language = QStringLiteral("de");
    QString subject;
    QString buyerReference;                 // Bestell-/Referenznummer oder Leitweg-ID
    QString introText;
    QString closingText;
    double skontoPercent = 0;
    int skontoDays = 0;
    bool realEstateNotice = false;          // § 14 Abs. 4 Nr. 9 UStG

    qint64 customerId = 0;
    Customer customer;                      // Stammdaten-Snapshot
    CompanySettings seller;                 // Absender-Snapshot (bei Festschreibung eingefroren)
    QList<InvoiceItem> items;

    qint64 refInvoiceId = 0;                // Bezug (Storno)
    QString refNumber;
    QDate refDate;

    QString pdfFile;
    QString pdfSha256;
    QString xmlFile;
    QString xmlSha256;
    QDateTime finalizedAt;
    QDate paidDate;

    bool isFinal() const { return status != InvoiceStatus::Draft; }
    bool hasServicePeriod() const { return serviceTo.isValid() && serviceTo != serviceFrom; }
    QDate supplyDate() const { return hasServicePeriod() ? serviceTo : serviceFrom; }
    QDate dueDate() const { return payableFrom.isValid() ? QDate() : date.addDays(paymentDays); }
    // Land/PLZ/Ort, in das geliefert bzw. an dem die Leistung empfangen wird
    bool usesDeliveryAddress() const { return supply == SupplyType::Goods && shipTo; }
    QString destinationCountry() const { return usesDeliveryAddress() ? shipCountry : customer.country; }
    QString destinationZip() const { return usesDeliveryAddress() ? shipZip : customer.zip; }
    QString destinationCity() const { return usesDeliveryAddress() ? shipCity : customer.city; }
    bool chargesVat() const { return tax == TaxTreatment::Standard || tax == TaxTreatment::Oss; }
    Totals totals() const;
    QString vatCategory(double rate) const;

    QJsonObject toJson() const;
    static Invoice fromJson(const QJsonObject &o);
};
