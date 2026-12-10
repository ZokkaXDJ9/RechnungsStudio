#include "Countries.h"

#include <QCollator>
#include <QHash>
#include <QLocale>
#include <algorithm>
#include <QStringList>

namespace countries {

namespace {
const QStringList kEu = {QStringLiteral("AT"), QStringLiteral("BE"), QStringLiteral("BG"), QStringLiteral("HR"),
                         QStringLiteral("CY"), QStringLiteral("CZ"), QStringLiteral("DK"), QStringLiteral("EE"),
                         QStringLiteral("FI"), QStringLiteral("FR"), QStringLiteral("DE"), QStringLiteral("GR"),
                         QStringLiteral("HU"), QStringLiteral("IE"), QStringLiteral("IT"), QStringLiteral("LV"),
                         QStringLiteral("LT"), QStringLiteral("LU"), QStringLiteral("MT"), QStringLiteral("NL"),
                         QStringLiteral("PL"), QStringLiteral("PT"), QStringLiteral("RO"), QStringLiteral("SK"),
                         QStringLiteral("SI"), QStringLiteral("ES"), QStringLiteral("SE")};
}

const QList<CountryInfo> &all()
{
    static const QList<CountryInfo> list = [] {
        struct Raw { QString code, de, en; };
        const QList<Raw> raw = {
#include "CountryNames.inc"
        };
        QList<CountryInfo> head, rest;
        for (const Raw &r : raw) {
            const CountryInfo ci{r.code, r.de, r.en, kEu.contains(r.code)};
            if (r.code == QLatin1String("DE") || r.code == QLatin1String("AT") || r.code == QLatin1String("CH")) head << ci;
            else rest << ci;
        }
        std::sort(head.begin(), head.end(), [](const CountryInfo &a, const CountryInfo &b) {
            static const QStringList order = {QStringLiteral("DE"), QStringLiteral("AT"), QStringLiteral("CH")};
            return order.indexOf(a.code) < order.indexOf(b.code);
        });
        QCollator col(QLocale(QLocale::German, QLocale::Germany));
        std::sort(rest.begin(), rest.end(), [&col](const CountryInfo &a, const CountryInfo &b) { return col.compare(a.nameDe, b.nameDe) < 0; });
        return head + rest;
    }();
    return list;
}

QString name(const QString &code, const QString &lang)
{
    for (const CountryInfo &c : all())
        if (c.code == code) return lang == QLatin1String("en") ? c.nameEn : c.nameDe;
    return code;
}

bool isEu(const QString &code)
{
    return kEu.contains(code);
}

QString vatPrefix(const QString &code)
{
    return code == QLatin1String("GR") ? QStringLiteral("EL") : code;
}

QList<double> euVatRates(const QString &code)
{
    // Quelle: EU-Kommission TEDB / nationale Angaben, Stand Dezember 2026 (vor Verwendung im Einzelfall prüfen)
    static const QHash<QString, QList<double>> rates = {
        {QStringLiteral("AT"), {20, 13, 10}}, {QStringLiteral("BE"), {21, 12, 6}},   {QStringLiteral("BG"), {20, 9}},
        {QStringLiteral("HR"), {25, 13, 5}},  {QStringLiteral("CY"), {19, 9, 5}},    {QStringLiteral("CZ"), {21, 12}},
        {QStringLiteral("DK"), {25}},         {QStringLiteral("EE"), {24, 13, 9}},   {QStringLiteral("FI"), {25.5, 13.5, 10}},
        {QStringLiteral("FR"), {20, 10, 5.5, 2.1}}, {QStringLiteral("DE"), {19, 7}}, {QStringLiteral("GR"), {24, 13, 6}},
        {QStringLiteral("HU"), {27, 18, 5}},  {QStringLiteral("IE"), {23, 13.5, 9}}, {QStringLiteral("IT"), {22, 10, 5, 4}},
        {QStringLiteral("LV"), {21, 12, 5}},  {QStringLiteral("LT"), {21, 12, 5}}, {QStringLiteral("LU"), {17, 14, 8, 3}},
        {QStringLiteral("MT"), {18, 12, 7, 5}}, {QStringLiteral("NL"), {21, 9}},     {QStringLiteral("PL"), {23, 8, 5}},
        {QStringLiteral("PT"), {23, 13, 6}},  {QStringLiteral("RO"), {21, 11}},      {QStringLiteral("SK"), {23, 19, 5}},
        {QStringLiteral("SI"), {22, 9.5, 5}}, {QStringLiteral("ES"), {21, 10, 4}},   {QStringLiteral("SE"), {25, 12, 6}},
    };
    return rates.value(code);
}
QString unitCode(const QString &unitIn)
{
    static const QHash<QString, QString> map = {
        {QStringLiteral("stk"), QStringLiteral("H87")},   {QStringLiteral("stück"), QStringLiteral("H87")},
        {QStringLiteral("pcs"), QStringLiteral("H87")},   {QStringLiteral("piece"), QStringLiteral("H87")},
        {QStringLiteral("std"), QStringLiteral("HUR")},   {QStringLiteral("stunde"), QStringLiteral("HUR")},
        {QStringLiteral("stunden"), QStringLiteral("HUR")}, {QStringLiteral("h"), QStringLiteral("HUR")},
        {QStringLiteral("hrs"), QStringLiteral("HUR")},   {QStringLiteral("hour"), QStringLiteral("HUR")},
        {QStringLiteral("min"), QStringLiteral("MIN")},   {QStringLiteral("minute"), QStringLiteral("MIN")},
        {QStringLiteral("tag"), QStringLiteral("DAY")},   {QStringLiteral("tage"), QStringLiteral("DAY")},
        {QStringLiteral("day"), QStringLiteral("DAY")},   {QStringLiteral("woche"), QStringLiteral("WEE")},
        {QStringLiteral("monat"), QStringLiteral("MON")}, {QStringLiteral("month"), QStringLiteral("MON")},
        {QStringLiteral("jahr"), QStringLiteral("ANN")},  {QStringLiteral("year"), QStringLiteral("ANN")},
        {QStringLiteral("pausch"), QStringLiteral("LS")}, {QStringLiteral("pauschal"), QStringLiteral("LS")},
        {QStringLiteral("psch"), QStringLiteral("LS")},   {QStringLiteral("flat"), QStringLiteral("LS")},
        {QStringLiteral("kg"), QStringLiteral("KGM")},    {QStringLiteral("g"), QStringLiteral("GRM")},
        {QStringLiteral("t"), QStringLiteral("TNE")},     {QStringLiteral("m"), QStringLiteral("MTR")},
        {QStringLiteral("km"), QStringLiteral("KMT")},    {QStringLiteral("m²"), QStringLiteral("MTK")},
        {QStringLiteral("qm"), QStringLiteral("MTK")},    {QStringLiteral("m³"), QStringLiteral("MTQ")},
        {QStringLiteral("l"), QStringLiteral("LTR")},     {QStringLiteral("liter"), QStringLiteral("LTR")},
        {QStringLiteral("kwh"), QStringLiteral("KWH")},   {QStringLiteral("paket"), QStringLiteral("XPK")},
        {QStringLiteral("set"), QStringLiteral("SET")},   {QStringLiteral("paar"), QStringLiteral("PR")},
    };
    QString u = unitIn.trimmed().toLower();
    if (u.endsWith(QLatin1Char('.'))) u.chop(1);
    return map.value(u, QStringLiteral("C62")); // C62 = "one" (Einheit)
}

QStringList commonUnits()
{
    return {QStringLiteral("Stk."), QStringLiteral("Std."), QStringLiteral("Tag"), QStringLiteral("Pausch."),
            QStringLiteral("Monat"), QStringLiteral("km"), QStringLiteral("kg"), QStringLiteral("m"),
            QStringLiteral("m²"), QStringLiteral("l"), QStringLiteral("Set"), QStringLiteral("min")};
}

QStringList currencies()
{
    return {QStringLiteral("EUR"), QStringLiteral("CHF"), QStringLiteral("USD"), QStringLiteral("GBP"),
            QStringLiteral("PLN"), QStringLiteral("CZK"), QStringLiteral("DKK"), QStringLiteral("SEK"),
            QStringLiteral("NOK"), QStringLiteral("HUF"), QStringLiteral("RON"), QStringLiteral("ISK"),
            QStringLiteral("JPY"), QStringLiteral("CNY"), QStringLiteral("INR"), QStringLiteral("SGD"),
            QStringLiteral("HKD"), QStringLiteral("KRW"), QStringLiteral("AED"), QStringLiteral("TRY"),
            QStringLiteral("ILS"), QStringLiteral("CAD"), QStringLiteral("AUD"), QStringLiteral("NZD"),
            QStringLiteral("ZAR"), QStringLiteral("BRL"), QStringLiteral("MXN")};
}

QStringList legalForms()
{
    return {QStringLiteral("Einzelunternehmen"), QStringLiteral("Freiberufler"), QStringLiteral("e.K."),
            QStringLiteral("GbR"), QStringLiteral("OHG"), QStringLiteral("KG"), QStringLiteral("GmbH"),
            QStringLiteral("UG (haftungsbeschränkt)"), QStringLiteral("GmbH & Co. KG"), QStringLiteral("AG"),
            QStringLiteral("eG"), QStringLiteral("PartG"), QStringLiteral("PartG mbB"), QStringLiteral("e.V."),
            QStringLiteral("Privatperson"), QStringLiteral("Sonstige")};
}

} // namespace countries
