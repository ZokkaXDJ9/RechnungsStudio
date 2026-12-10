#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct CountryInfo {
    QString code;   // ISO 3166-1 alpha-2
    QString nameDe;
    QString nameEn;
    bool eu;        // Mitgliedstaat der EU
};

namespace countries {
const QList<CountryInfo> &all();   // DE, AT, CH zuerst, danach alphabetisch
QString name(const QString &code, const QString &lang = QStringLiteral("de"));
bool isEu(const QString &code);
// Länderpräfix der USt-IdNr. (Griechenland: EL)
QString vatPrefix(const QString &code);
// Umsatzsteuersätze der EU-Mitgliedstaaten (Stand 12/2026): Regelsatz zuerst, danach ermäßigte Sätze
QList<double> euVatRates(const QString &code);
// UN/ECE Recommendation 20 unit code for a free-text unit (EN 16931 BT-130)
QString unitCode(const QString &unit);
QStringList commonUnits();
QStringList currencies();
QStringList legalForms();
} // namespace countries