#pragma once

#include "Models.h"

#include <QList>

// Umsatzsteuerliche Einordnung und länderspezifische Prüfungen (Stand Dezember 2026).
// Grundlage: UStG/UStDV, MwStSystRL 2006/112/EG, EU-Sanktionsverordnungen, Angaben der Steuerverwaltungen.
namespace taxrules {

enum class Severity { Info = 0, Warning = 1, Error = 2 };
struct Notice {
    Severity severity;
    QString text;
};

enum class Zone { Domestic, EuVat, ThirdCountry };

struct Destination {
    QString country;           // ISO 3166-1 alpha-2
    QString territory;         // Sondergebiet außerhalb des Mehrwertsteuergebiets, z. B. "Kanarische Inseln"
    Zone goodsZone = Zone::Domestic;
    Zone servicesZone = Zone::Domestic;
    bool northernIreland = false;
    QString label() const;     // "Spanien (Kanarische Inseln)"
};

// Umsätze laut RechnungsStudio in Euro-Cent (netto)
struct Volumes {
    qint64 turnoverPrev = 0;   // Gesamtumsatz Vorjahr (Kleinunternehmergrenze 25.000 €)
    qint64 turnoverCur = 0;    // Gesamtumsatz laufendes Jahr (100.000 €)
    qint64 euB2cPrev = 0;      // EU-Fernverkäufe und TBE-Leistungen an Privatkunden (Schwelle 10.000 €)
    qint64 euB2cCur = 0;
};

constexpr qint64 kSmallBusinessPrev = 25000'00;
constexpr qint64 kSmallBusinessCur = 100000'00;
constexpr qint64 kOssThreshold = 10000'00;
constexpr qint64 kEInvoiceTurnover2027 = 800000'00;

Destination destination(const Invoice &inv);
Zone zoneFor(const Invoice &inv, const Destination &d);
QList<double> destinationVatRates(const Destination &d, const QDate &date);
TaxTreatment suggest(const Invoice &inv, const CompanySettings &seller, const Volumes &v);
QList<Notice> analyze(const Invoice &inv, const CompanySettings &seller, const Volumes &v);
QList<Notice> countryNotices(const Invoice &inv);
QString vatIdProblem(const QString &vatId);
QString normalizeVatId(const QString &vatId);
bool isEuB2cDistance(const Invoice &inv);
bool countsTowardsTurnover(const Invoice &inv);
qint64 netEur(const Invoice &inv);
// Inländische B2B-Rechnung über 250 € (E-Rechnungs-Regelung) bzw. Pflicht zur E-Rechnung nach Leistungsdatum
bool isDomesticB2bEInvoiceCase(const Invoice &inv, const CompanySettings &seller);
bool eInvoiceMandatory(const Invoice &inv, const CompanySettings &seller, const Volumes &v);

} // namespace taxrules
