#include "TaxRules.h"
#include "Countries.h"
#include "Format.h"

#include <QHash>
#include <QRegularExpression>
#include <cmath>

namespace taxrules {

namespace {

constexpr Severity Info = Severity::Info;
constexpr Severity Warn = Severity::Warning;
constexpr Severity Err = Severity::Error;

QString eur(qint64 cents)
{
    return fmt::money(cents, QStringLiteral("EUR"), QStringLiteral("de"));
}

QString treatmentShort(TaxTreatment t)
{
    switch (t) {
    case TaxTreatment::Standard: return QStringLiteral("Regelbesteuerung (deutsche USt)");
    case TaxTreatment::SmallBusiness: return QStringLiteral("Kleinunternehmer");
    case TaxTreatment::ReverseCharge: return QStringLiteral("Reverse Charge");
    case TaxTreatment::IntraCommunity: return QStringLiteral("innergemeinschaftliche Lieferung");
    case TaxTreatment::Export: return QStringLiteral("Ausfuhrlieferung");
    case TaxTreatment::NonTaxable: return QStringLiteral("nicht im Inland steuerbar");
    case TaxTreatment::Oss: return QStringLiteral("USt des Bestimmungslandes (OSS)");
    }
    return QString();
}

// ---------------------------------------------------------------- Länderwissen (Stand 12/2026)

struct CountryRule {
    QString tax;        // Umsatzsteuer im Zielland
    QString digitalB2c; // elektronische Leistungen an Privatkunden
    QString goodsB2c;   // Warenlieferungen an Privatkunden / Einfuhr
    QString b2b;        // Leistungen an Unternehmen
    QString extra;
};

const QHash<QString, CountryRule> &rules()
{
    static const QHash<QString, CountryRule> r = [] {
        QHash<QString, CountryRule> m;
        const CountryRule ch{
            QStringLiteral("Mehrwertsteuer 8,1 % (ermäßigt 2,6 %, Beherbergung 3,8 %)."),
            QStringLiteral("Ausländische Anbieter von Leistungen an Privatkunden in der Schweiz werden ab CHF 100.000 "
                           "weltweitem Jahresumsatz mehrwertsteuerpflichtig (Registrierung bei der ESTV)."),
            QStringLiteral("Bei der Einfuhr werden Einfuhrsteuer und ggf. Zoll erhoben. Versandhändler mit mindestens "
                           "CHF 100.000 Jahresumsatz aus Kleinsendungen in die Schweiz müssen sich bei der ESTV registrieren."),
            QStringLiteral("Unternehmen in der Schweiz versteuern bezogene Dienstleistungen selbst (Bezugsteuer)."),
            QString()};
        m.insert(QStringLiteral("CH"), ch);
        CountryRule li = ch;
        li.extra = QStringLiteral("Liechtenstein gehört zum Schweizer Mehrwertsteuer- und Zollgebiet.");
        m.insert(QStringLiteral("LI"), li);
        const CountryRule gb{
            QStringLiteral("VAT 20 %."),
            QStringLiteral("Ausländische Anbieter müssen sich ohne Umsatzschwelle ab dem ersten Umsatz an Privatkunden bei "
                           "HMRC für die britische VAT registrieren."),
            QStringLiteral("Sendungen bis 135 £ an Privatkunden: Der Verkäufer muss britische VAT beim Verkauf berechnen "
                           "(Registrierung bei HMRC). Über 135 £: Einfuhr-VAT und Zoll bei der Einfuhr."),
            QStringLiteral("Im Vereinigten Königreich umsatzsteuerlich registrierte Unternehmen wenden das "
                           "Reverse-Charge-Verfahren an."),
            QString()};
        m.insert(QStringLiteral("GB"), gb);
        CountryRule im = gb;
        im.extra = QStringLiteral("Die Isle of Man gehört zum britischen Mehrwertsteuergebiet.");
        m.insert(QStringLiteral("IM"), im);
        m.insert(QStringLiteral("NO"),
                 {QStringLiteral("Merverdiavgift 25 % (ermäßigt 15 % und 12 %)."),
                  QStringLiteral("Elektronische Dienstleistungen an Privatkunden: Registrierung im VOEC-Verfahren ab NOK 50.000 "
                                 "Umsatz innerhalb von 12 Monaten."),
                  QStringLiteral("Waren mit einem Einzelwert unter NOK 3.000 an Privatkunden: norwegische Mehrwertsteuer beim "
                                 "Verkauf über VOEC (Registrierung ab NOK 50.000). Darüber Einfuhrabgaben."),
                  QStringLiteral("Unternehmen in Norwegen wenden für bezogene Dienstleistungen das Reverse-Charge-Verfahren an."),
                  QString()});
        m.insert(QStringLiteral("IS"),
                 {QStringLiteral("Mehrwertsteuer 24 %."),
                  QStringLiteral("Ausländische Anbieter elektronischer Dienstleistungen an Privatkunden müssen sich ab einem "
                                 "Jahresumsatz von ISK 2 Mio. registrieren."),
                  QString(), QString(), QString()});
        m.insert(QStringLiteral("US"),
                 {QStringLiteral("Keine bundesweite Umsatzsteuer; die Bundesstaaten erheben Sales Tax."),
                  QStringLiteral("Viele Bundesstaaten besteuern digitale Produkte. Ausländische Verkäufer werden bei Überschreiten "
                                 "der Schwellen der Bundesstaaten (häufig 100.000 USD Umsatz) steuerpflichtig (Economic Nexus)."),
                  QStringLiteral("Die Zollfreigrenze von 800 USD (De-minimis) ist seit 29.08.2025 für alle Länder ausgesetzt: "
                                 "Auch Kleinsendungen werden verzollt. Zollsätze und Einfuhrformalitäten vor dem Versand prüfen."),
                  QString(), QString()});
        m.insert(QStringLiteral("CA"),
                 {QStringLiteral("GST 5 %, zuzüglich provinzieller Steuern (HST, PST, QST)."),
                  QStringLiteral("Vereinfachte GST/HST-Registrierung für ausländische Anbieter digitaler Leistungen an "
                                 "Privatkunden ab 30.000 CAD Umsatz in 12 Monaten."),
                  QStringLiteral("GST/HST und ggf. Zoll werden bei der Einfuhr erhoben."), QString(), QString()});
        m.insert(QStringLiteral("AU"),
                 {QStringLiteral("GST 10 %."),
                  QStringLiteral("GST-Registrierung für ausländische Anbieter ab 75.000 AUD Umsatz mit Australien."),
                  QStringLiteral("Waren bis 1.000 AUD an Privatkunden: australische GST beim Verkauf (Registrierung ab "
                                 "75.000 AUD Umsatz)."),
                  QStringLiteral("Keine GST bei Leistungen an in Australien registrierte Unternehmen (ABN)."), QString()});
        m.insert(QStringLiteral("NZ"),
                 {QStringLiteral("GST 15 %."),
                  QStringLiteral("GST-Registrierung für ausländische Anbieter ab 60.000 NZD Umsatz mit Neuseeland."),
                  QStringLiteral("Waren bis 1.000 NZD an Privatkunden: neuseeländische GST beim Verkauf (Registrierung ab "
                                 "60.000 NZD Umsatz)."),
                  QStringLiteral("Keine GST bei Leistungen an in Neuseeland registrierte Unternehmen."), QString()});
        m.insert(QStringLiteral("JP"),
                 {QStringLiteral("Verbrauchsteuer 10 % (ermäßigt 8 %)."),
                  QStringLiteral("Ausländische Anbieter digitaler Leistungen an Privatkunden werden ab 10 Mio. JPY steuerpflichtigem "
                                 "Umsatz registrierungspflichtig; Plattformen gelten seit 01.04.2025 teilweise als Leistende."),
                  QString(), QStringLiteral("Leistungen an Unternehmen: Reverse-Charge-Verfahren beim Empfänger."),
                  QStringLiteral("Japanische Geschäftskunden benötigen für den Vorsteuerabzug qualifizierte Rechnungen "
                                 "(Registrierungsnummer T + 13 Ziffern), die nur in Japan registrierte Anbieter ausstellen.")});
        m.insert(QStringLiteral("CN"),
                 {QStringLiteral("Mehrwertsteuer 13 % (ermäßigt 9 % und 6 %)."), QString(), QString(),
                  QStringLiteral("Bei Dienstleistungen an Kunden in China behält der Leistungsempfänger in der Regel Steuern ein "
                                 "(Mehrwertsteuer und ggf. Quellensteuer); Doppelbesteuerungsabkommen beachten."),
                  QString()});
        m.insert(QStringLiteral("IN"),
                 {QStringLiteral("IGST 18 %."),
                  QStringLiteral("OIDAR-Leistungen an Privatkunden: Registrierung ohne Umsatzschwelle ab dem ersten Umsatz."),
                  QString(),
                  QStringLiteral("Unternehmen mit GSTIN wenden das Reverse-Charge-Verfahren an; ggf. Quellensteuer nach indischem "
                                 "Recht (Doppelbesteuerungsabkommen beachten)."),
                  QString()});
        m.insert(QStringLiteral("KR"),
                 {QStringLiteral("Mehrwertsteuer 10 %."),
                  QStringLiteral("Ausländische Anbieter elektronischer Dienstleistungen an Privatkunden müssen sich vereinfacht "
                                 "registrieren."),
                  QString(), QString(), QString()});
        m.insert(QStringLiteral("SG"),
                 {QStringLiteral("GST 9 %."),
                  QStringLiteral("Registrierung im OVR-Verfahren bei weltweitem Umsatz über 1 Mio. SGD und Umsätzen an "
                                 "Privatkunden in Singapur über 100.000 SGD."),
                  QStringLiteral("Waren bis 400 SGD an Privatkunden: GST beim Verkauf (OVR, gleiche Schwellen)."), QString(),
                  QString()});
        m.insert(QStringLiteral("AE"),
                 {QStringLiteral("Mehrwertsteuer 5 %."),
                  QStringLiteral("Ausländische Unternehmen ohne Sitz in den VAE können für Leistungen an Privatkunden ohne "
                                 "Umsatzschwelle registrierungspflichtig sein."),
                  QString(), QString(), QString()});
        m.insert(QStringLiteral("TR"),
                 {QStringLiteral("Mehrwertsteuer 20 %."),
                  QStringLiteral("Ausländische Anbieter elektronischer Dienstleistungen an Privatkunden müssen sich registrieren."),
                  QString(), QString(),
                  QStringLiteral("Zollunion EU–Türkei: Für Industriewaren wird die Warenverkehrsbescheinigung A.TR verwendet.")});
        m.insert(QStringLiteral("UA"),
                 {QStringLiteral("Mehrwertsteuer 20 %."),
                  QStringLiteral("Ausländische Anbieter elektronischer Dienstleistungen an Privatkunden müssen sich ab 1 Mio. UAH "
                                 "Jahresumsatz registrieren."),
                  QString(), QString(), QString()});
        m.insert(QStringLiteral("RS"), {QStringLiteral("Mehrwertsteuer 20 %."), QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("BA"), {QStringLiteral("Mehrwertsteuer 17 %."), QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("AL"), {QStringLiteral("Mehrwertsteuer: 2026 regulär 20 %. Den Satz für spätere Leistungsdaten örtlich prüfen."),
                                       QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("MK"), {QStringLiteral("Mehrwertsteuer 18 %."), QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("ME"), {QStringLiteral("Mehrwertsteuer 21 %."), QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("MD"), {QStringLiteral("Mehrwertsteuer 20 %."), QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("IL"), {QStringLiteral("Mehrwertsteuer 18 %."), QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("BR"),
                 {QStringLiteral("Steuerreform: CBS/IBS mit Testsätzen 2026, CBS ab 2027 vollständig; PIS/COFINS entfallen 2027."),
                  QString(), QString(),
                  QStringLiteral("Bei Dienstleistungen an Kunden in Brasilien fallen häufig Quellen- und Einfuhrsteuern an, die "
                                 "der Empfänger abführt."),
                  QString()});
        m.insert(QStringLiteral("MX"),
                 {QStringLiteral("IVA 16 %."),
                  QStringLiteral("Ausländische Anbieter digitaler Dienstleistungen an Privatkunden müssen sich beim SAT "
                                 "registrieren und IVA abführen."),
                  QString(), QString(), QString()});
        m.insert(QStringLiteral("ZA"),
                 {QStringLiteral("VAT 15 %."),
                  QStringLiteral("Registrierungspflicht für ausländische Anbieter elektronischer Dienstleistungen ab 2,3 Mio. ZAR "
                                 "Umsatz in 12 Monaten (seit 01.04.2026); Leistungen nur an registrierte Unternehmen sind ausgenommen."),
                  QString(), QString(), QString()});
        m.insert(QStringLiteral("RU"), {QStringLiteral("Mehrwertsteuer 22 % (seit 01.01.2026)."), QString(), QString(), QString(), QString()});
        m.insert(QStringLiteral("BY"), {QStringLiteral("Mehrwertsteuer 20 %."), QString(), QString(), QString(), QString()});
        return m;
    }();
    return r;
}

// Länder mit Präferenzabkommen der EU, in denen eine Ursprungserklärung auf der Rechnung verwendet wird
const QStringList kPreferenceCountries = {
    QStringLiteral("CH"), QStringLiteral("LI"), QStringLiteral("NO"), QStringLiteral("IS"), QStringLiteral("GB"),
    QStringLiteral("JP"), QStringLiteral("KR"), QStringLiteral("CA"), QStringLiteral("MX"), QStringLiteral("SG"),
    QStringLiteral("NZ"), QStringLiteral("VN"), QStringLiteral("CL"), QStringLiteral("ZA"), QStringLiteral("UA"),
    QStringLiteral("MD"), QStringLiteral("GE"), QStringLiteral("RS"), QStringLiteral("BA"), QStringLiteral("AL"),
    QStringLiteral("MK"), QStringLiteral("ME"), QStringLiteral("XK"), QStringLiteral("IL"), QStringLiteral("MA"),
    QStringLiteral("TN"), QStringLiteral("EG"), QStringLiteral("JO"), QStringLiteral("LB"), QStringLiteral("DZ"),
    QStringLiteral("FO"), QStringLiteral("CO"), QStringLiteral("PE"), QStringLiteral("EC"), QStringLiteral("CR"),
    QStringLiteral("PA"), QStringLiteral("GT"), QStringLiteral("HN"), QStringLiteral("NI"), QStringLiteral("SV")};

QString sanctionsText(const QString &code)
{
    if (code == QLatin1String("RU"))
        return QStringLiteral("Sanktionen Russland: Die VO (EU) Nr. 833/2014 und 269/2014 in aktueller Fassung beschränken zahlreiche "
                              "Warenlieferungen, Dienstleistungen und Zahlungen. Vor Auftragsannahme die konkrete Leistung, "
                              "Ausnahmen, Genehmigungen und Geschäftspartner prüfen (BAFA, Zoll, EU Sanctions Map).");
    if (code == QLatin1String("BY"))
        return QStringLiteral("Sanktionen Belarus (VO (EG) Nr. 765/2006): Ausfuhr- und Dienstleistungsverbote sowie "
                              "Finanzbeschränkungen. Zulässigkeit vor jeder Lieferung oder Leistung prüfen "
                              "(BAFA, Zoll, EU Sanctions Map).");
    if (code == QLatin1String("IR"))
        return QStringLiteral("SANKTIONEN Iran: EU- und UN-Maßnahmen seit 27.09.2025 wieder in Kraft (VO (EU) Nr. 267/2012) – "
                              "u. a. Güter mit doppeltem Verwendungszweck, Energiesektor, zahlreiche gelistete Personen. "
                              "Zulässigkeit vor jeder Lieferung oder Leistung prüfen.");
    if (code == QLatin1String("KP"))
        return QStringLiteral("Sanktionen Nordkorea (VO (EU) 2017/1509): umfassende Handels- und Finanzbeschränkungen. "
                              "Zulässigkeit und Genehmigungspflichten prüfen.");
    if (code == QLatin1String("SY"))
        return QStringLiteral("Syrien: Die EU-Wirtschaftssanktionen wurden 2025 weitgehend aufgehoben; einzelne Beschränkungen "
                              "und Listungen bestehen fort. Empfänger gegen die EU-Finanzsanktionsliste prüfen.");
    if (code == QLatin1String("UA"))
        return QStringLiteral("Ukraine: Für die nicht von der Regierung kontrollierten Gebiete (Krim, Sewastopol, Donezk, "
                              "Luhansk, Saporischschja, Cherson) gelten weitreichende EU-Handels- und Dienstleistungsverbote "
                              "(VO (EU) Nr. 692/2014, 2022/263). Lieferort prüfen.");
    static const QStringList restricted = {QStringLiteral("AF"), QStringLiteral("CF"), QStringLiteral("CD"), QStringLiteral("LY"),
                                           QStringLiteral("ML"), QStringLiteral("MM"), QStringLiteral("SD"), QStringLiteral("SS"),
                                           QStringLiteral("VE"), QStringLiteral("IQ"), QStringLiteral("LB"), QStringLiteral("YE"),
                                           QStringLiteral("SO"), QStringLiteral("HT"), QStringLiteral("NI"), QStringLiteral("GN")};
    if (restricted.contains(code))
        return QStringLiteral("EU-Restriktivmaßnahmen für %1 prüfen. Je nach Regime gelten unterschiedliche "
                              "Beschränkungen; den Empfänger gegen die EU-Finanzsanktionsliste prüfen.").arg(countries::name(code));
    return QString();
}

bool strongSanctions(const QString &code)
{
    static const QStringList s = {QStringLiteral("RU"), QStringLiteral("BY"), QStringLiteral("IR"), QStringLiteral("KP"),
                                  QStringLiteral("UA"), QStringLiteral("SY")};
    return s.contains(code);
}

QString euEInvoiceNote(const QString &code)
{
    static const QHash<QString, QString> notes = {
        {QStringLiteral("BE"), QStringLiteral("Belgien: Seit 01.01.2026 sind strukturierte E-Rechnungen (Peppol BIS) zwischen in "
                                              "Belgien ansässigen Unternehmen Pflicht. Ohne belgische Niederlassung gilt die Pflicht "
                                              "für Sie nicht; Ihr Kunde kann aber eine strukturierte Rechnung wünschen.")},
        {QStringLiteral("PL"), QStringLiteral("Polen: KSeF-Pflicht seit 2026 für in Polen ansässige Unternehmen; ohne polnische "
                                              "Niederlassung gilt sie für Sie nicht.")},
        {QStringLiteral("FR"), QStringLiteral("Frankreich: Seit 01.09.2026 müssen alle Unternehmen E-Rechnungen empfangen; die "
                                              "Ausstellungspflicht für französische Unternehmen wird bis 01.09.2027 eingeführt. Bei "
                                              "einer Registrierung in Frankreich E-Reporting-Pflichten prüfen.")},
        {QStringLiteral("IT"), QStringLiteral("Italien: Inländische Rechnungen laufen über das SDI. Ihr Kunde meldet Rechnungen "
                                              "ausländischer Lieferanten selbst; ohne italienische Registrierung besteht für Sie keine "
                                              "SDI-Pflicht.")},
        {QStringLiteral("HR"), QStringLiteral("Kroatien: E-Rechnungspflicht (Fiskalisierung 2.0) seit 01.01.2026 für inländische "
                                              "Unternehmen; ohne kroatische Registrierung gilt sie für Sie nicht.")},
        {QStringLiteral("GR"), QStringLiteral("Griechenland: B2B-E-Rechnung über myDATA 2026 für griechische Unternehmen eingeführt; "
                                              "ohne griechische Niederlassung gilt sie für Sie nicht. USt-IdNr. mit Präfix EL.")},
        {QStringLiteral("ES"), QStringLiteral("Spanien: Die B2B-E-Rechnungspflicht nach Real Decreto 238/2026 greift je nach "
                                              "Umsatz 12 oder 24 Monate nach Inkrafttreten der technischen Ministerialverordnung. "
                                              "Aktuellen Anwendungsbeginn im Zielland prüfen.")},
        {QStringLiteral("RO"), QStringLiteral("Rumänien: RO e-Factura gilt für in Rumänien ansässige Unternehmen.")},
    };
    return notes.value(code);
}

bool containsAny(const QString &text, std::initializer_list<const char *> words)
{
    for (const char *w : words)
        if (text.contains(QString::fromUtf8(w), Qt::CaseInsensitive)) return true;
    return false;
}

bool hasForeignEuVatId(const Invoice &inv)
{
    const QString v = normalizeVatId(inv.customer.vatId);
    const QString prefix = v.left(2);
    const bool eligible = (countries::isEu(prefix) && prefix != QLatin1String("DE") && prefix != QLatin1String("GR")) ||
                          prefix == QLatin1String("EL") ||
                          (prefix == QLatin1String("XI") && inv.supply == SupplyType::Goods);
    return v.size() > 2 && eligible && vatIdProblem(v).isEmpty();
}

bool ossExceeded(const Invoice &inv, const Volumes &v)
{
    return v.euB2cPrev > kOssThreshold || v.euB2cCur + qMax<qint64>(0, netEur(inv)) > kOssThreshold;
}

} // namespace

// ================================================================ öffentliche Funktionen

QString Destination::label() const
{
    QString l = countries::name(country);
    if (!territory.isEmpty()) l += QStringLiteral(" (") + territory + QLatin1Char(')');
    return l;
}

QString normalizeVatId(const QString &vatId)
{
    QString s = vatId.toUpper();
    s.remove(QRegularExpression(QStringLiteral("[^A-Z0-9+*]")));
    return s;
}

QString vatIdProblem(const QString &vatIdIn)
{
    const QString v = normalizeVatId(vatIdIn);
    if (v.isEmpty()) return QString();
    if (v.startsWith(QLatin1String("GR")))
        return QStringLiteral("Griechische USt-IdNr. beginnen mit dem Präfix EL, nicht GR.");
    static const QHash<QString, QString> formats = {
        {QStringLiteral("AT"), QStringLiteral("U\\d{8}")},       {QStringLiteral("BE"), QStringLiteral("[01]\\d{9}")},
        {QStringLiteral("BG"), QStringLiteral("\\d{9,10}")},     {QStringLiteral("CY"), QStringLiteral("\\d{8}[A-Z]")},
        {QStringLiteral("CZ"), QStringLiteral("\\d{8,10}")},     {QStringLiteral("DE"), QStringLiteral("\\d{9}")},
        {QStringLiteral("DK"), QStringLiteral("\\d{8}")},        {QStringLiteral("EE"), QStringLiteral("\\d{9}")},
        {QStringLiteral("EL"), QStringLiteral("\\d{9}")},        {QStringLiteral("ES"), QStringLiteral("[A-Z0-9]\\d{7}[A-Z0-9]")},
        {QStringLiteral("FI"), QStringLiteral("\\d{8}")},        {QStringLiteral("FR"), QStringLiteral("[A-Z0-9]{2}\\d{9}")},
        {QStringLiteral("HR"), QStringLiteral("\\d{11}")},       {QStringLiteral("HU"), QStringLiteral("\\d{8}")},
        {QStringLiteral("IE"), QStringLiteral("\\d{7}[A-Z]{1,2}|\\d[A-Z+*]\\d{5}[A-Z]")},
        {QStringLiteral("IT"), QStringLiteral("\\d{11}")},       {QStringLiteral("LT"), QStringLiteral("\\d{9}|\\d{12}")},
        {QStringLiteral("LU"), QStringLiteral("\\d{8}")},        {QStringLiteral("LV"), QStringLiteral("\\d{11}")},
        {QStringLiteral("MT"), QStringLiteral("\\d{8}")},        {QStringLiteral("NL"), QStringLiteral("\\d{9}B\\d{2}")},
        {QStringLiteral("PL"), QStringLiteral("\\d{10}")},       {QStringLiteral("PT"), QStringLiteral("\\d{9}")},
        {QStringLiteral("RO"), QStringLiteral("[1-9]\\d{1,9}")}, {QStringLiteral("SE"), QStringLiteral("\\d{10}01")},
        {QStringLiteral("SI"), QStringLiteral("\\d{8}")},        {QStringLiteral("SK"), QStringLiteral("\\d{10}")},
        {QStringLiteral("XI"), QStringLiteral("\\d{9}|\\d{12}|GD\\d{3}|HA\\d{3}")},
    };
    const QString prefix = v.left(2);
    if (!formats.contains(prefix)) return QString(); // Nicht-EU-Steuernummern werden nicht geprüft
    const QRegularExpression re(QStringLiteral("^(?:%1)$").arg(formats.value(prefix)));
    if (!re.match(v.mid(2)).hasMatch())
        return QStringLiteral("Die USt-IdNr. %1 entspricht nicht dem Format für %2.").arg(v, prefix);
    return QString();
}

Destination destination(const Invoice &inv)
{
    Destination d;
    d.country = inv.destinationCountry().trimmed().toUpper();
    const QString zip = inv.destinationZip().trimmed().toUpper().remove(QLatin1Char(' '));
    const QString city = inv.destinationCity().trimmed();
    Zone base = Zone::ThirdCountry;
    if (d.country == QLatin1String("DE")) base = Zone::Domestic;
    else if (countries::isEu(d.country) || d.country == QLatin1String("MC")) base = Zone::EuVat;
    d.goodsZone = d.servicesZone = base;

    auto outside = [&](const QString &name) {
        d.territory = name;
        d.goodsZone = d.servicesZone = Zone::ThirdCountry;
    };
    if (d.country == QLatin1String("DE")) {
        if (zip == QLatin1String("78266") || containsAny(city, {"Büsingen", "Buesingen"})) outside(QStringLiteral("Büsingen am Hochrhein"));
        else if (zip == QLatin1String("27498") || containsAny(city, {"Helgoland"})) outside(QStringLiteral("Helgoland"));
    } else if (d.country == QLatin1String("ES")) {
        if ((zip.size() == 5 && (zip.startsWith(QLatin1String("35")) || zip.startsWith(QLatin1String("38")))) ||
            containsAny(city, {"Gran Canaria", "Tenerife", "Lanzarote", "Fuerteventura", "La Gomera", "El Hierro"}))
            outside(QStringLiteral("Kanarische Inseln"));
        else if (zip.startsWith(QLatin1String("51")) || containsAny(city, {"Ceuta"})) outside(QStringLiteral("Ceuta"));
        else if (zip.startsWith(QLatin1String("52")) || containsAny(city, {"Melilla"})) outside(QStringLiteral("Melilla"));
    } else if (d.country == QLatin1String("FR")) {
        static const QHash<QString, QString> dom = {
            {QStringLiteral("971"), QStringLiteral("Guadeloupe")},   {QStringLiteral("972"), QStringLiteral("Martinique")},
            {QStringLiteral("973"), QStringLiteral("Französisch-Guayana")}, {QStringLiteral("974"), QStringLiteral("Réunion")},
            {QStringLiteral("975"), QStringLiteral("Saint-Pierre und Miquelon")}, {QStringLiteral("976"), QStringLiteral("Mayotte")},
            {QStringLiteral("977"), QStringLiteral("Saint-Barthélemy")}, {QStringLiteral("978"), QStringLiteral("Saint-Martin")},
            {QStringLiteral("986"), QStringLiteral("Wallis und Futuna")}, {QStringLiteral("987"), QStringLiteral("Französisch-Polynesien")},
            {QStringLiteral("988"), QStringLiteral("Neukaledonien")}};
        if (zip == QLatin1String("97133")) outside(QStringLiteral("Saint-Barthélemy"));
        else if (zip == QLatin1String("97150")) outside(QStringLiteral("Saint-Martin"));
        else if (zip.size() == 5 && dom.contains(zip.left(3))) outside(dom.value(zip.left(3)));
    } else if (d.country == QLatin1String("FI")) {
        if ((zip.size() == 5 && zip.startsWith(QLatin1String("22"))) || containsAny(city, {"Åland", "Aland", "Mariehamn", "Maarianhamina"}))
            outside(QStringLiteral("Åland"));
    } else if (d.country == QLatin1String("AX")) {
        d.territory = QStringLiteral("Åland");
    } else if (d.country == QLatin1String("IT")) {
        if (containsAny(city, {"Livigno"})) outside(QStringLiteral("Livigno"));
        else if (containsAny(city, {"Campione"})) outside(QStringLiteral("Campione d'Italia"));
    } else if (d.country == QLatin1String("GR")) {
        if (zip == QLatin1String("63086") || containsAny(city, {"Athos", "Agion Oros", "Karyes"})) outside(QStringLiteral("Berg Athos"));
    } else if (d.country == QLatin1String("GB")) {
        if (zip.startsWith(QLatin1String("BT"))) {
            d.territory = QStringLiteral("Nordirland");
            d.northernIreland = true;
            d.goodsZone = Zone::EuVat;      // Windsor-Rahmen: EU-Regeln für Waren
            d.servicesZone = Zone::ThirdCountry;
        }
    }
    return d;
}

Zone zoneFor(const Invoice &inv, const Destination &d)
{
    return inv.supply == SupplyType::Goods ? d.goodsZone : d.servicesZone;
}

QList<double> destinationVatRates(const Destination &d, const QDate &date)
{
    if (d.northernIreland) return {20, 5, 0};
    if (d.country == QLatin1String("LT") && date.isValid() && date < QDate(2026, 1, 1)) return {21, 9, 5};
    return countries::euVatRates(d.country == QLatin1String("MC") ? QStringLiteral("FR") : d.country);
}

qint64 netEur(const Invoice &inv)
{
    const qint64 net = inv.totals().netCents;
    if (inv.currency == QLatin1String("EUR") || inv.eurRate <= 0) return net;
    return fmt::roundHalfUp(static_cast<double>(net) / inv.eurRate);
}

bool isEuB2cDistance(const Invoice &inv)
{
    if (inv.supply == SupplyType::Services) return false;
    const Destination d = destination(inv);
    if (zoneFor(inv, d) != Zone::EuVat) return false;
    return !inv.customer.business;
}

bool countsTowardsTurnover(const Invoice &inv)
{
    // Gesamtumsatz (§ 19 Abs. 2 UStG): nicht im Inland steuerbare Umsätze zählen nicht
    return inv.tax != TaxTreatment::NonTaxable && inv.tax != TaxTreatment::Oss;
}

bool isDomesticB2bEInvoiceCase(const Invoice &inv, const CompanySettings &s)
{
    // Pflicht nur zwischen im Inland ansässigen Unternehmern; Kleinbetragsrechnungen und Kleinunternehmer ausgenommen
    const Destination d = destination(inv);
    const qint64 gross = inv.currency == QLatin1String("EUR") ? inv.totals().grossCents
                                                               : fmt::roundHalfUp(inv.totals().grossCents / qMax(inv.eurRate, 1e-9));
    const bool domesticSupply = zoneFor(inv, d) == Zone::Domestic ||
                                (inv.supply == SupplyType::Goods && inv.tax == TaxTreatment::Standard);
    const bool smallInvoice = inv.tax == TaxTreatment::Standard && std::llabs(gross) <= 250'00;
    const bool domesticVat = inv.tax == TaxTreatment::Standard || inv.tax == TaxTreatment::ReverseCharge;
    return inv.customer.business && inv.customer.country == QLatin1String("DE") && s.country == QLatin1String("DE") &&
           domesticSupply && domesticVat && !smallInvoice;
}

bool eInvoiceMandatory(const Invoice &inv, const CompanySettings &s, const Volumes &v)
{
    if (!isDomesticB2bEInvoiceCase(inv, s)) return false;
    const QDate sd = inv.supplyDate();
    if (sd >= QDate(2028, 1, 1)) return true;
    return sd >= QDate(2027, 1, 1) && v.turnoverPrev > kEInvoiceTurnover2027;
}

TaxTreatment suggest(const Invoice &inv, const CompanySettings &seller, const Volumes &v)
{
    const Destination d = destination(inv);
    const Zone z = zoneFor(inv, d);
    const bool b2b = inv.customer.business;
    if (seller.smallBusiness && (z == Zone::Domestic ||
        (z == Zone::EuVat && ((inv.supply == SupplyType::Goods && b2b) || (!b2b && !ossExceeded(inv, v))))))
        return TaxTreatment::SmallBusiness;
    switch (inv.supply) {
    case SupplyType::Goods:
        if (z == Zone::Domestic) return TaxTreatment::Standard;
        if (z == Zone::ThirdCountry) return TaxTreatment::Export;
        if (b2b && hasForeignEuVatId(inv)) return TaxTreatment::IntraCommunity;
        return !b2b && ossExceeded(inv, v) ? TaxTreatment::Oss : TaxTreatment::Standard;
    case SupplyType::Services:
        if (z == Zone::Domestic) return TaxTreatment::Standard;
        if (z == Zone::EuVat) return b2b ? TaxTreatment::ReverseCharge : TaxTreatment::Standard;
        return b2b ? TaxTreatment::NonTaxable : TaxTreatment::Standard;
    case SupplyType::Digital:
        if (z == Zone::Domestic) return TaxTreatment::Standard;
        if (z == Zone::EuVat) {
            if (b2b) return TaxTreatment::ReverseCharge;
            return ossExceeded(inv, v) ? TaxTreatment::Oss : TaxTreatment::Standard;
        }
        return TaxTreatment::NonTaxable;
    }
    return TaxTreatment::Standard;
}

QList<Notice> analyze(const Invoice &inv, const CompanySettings &s, const Volumes &v)
{
    QList<Notice> n;
    auto add = [&n](Severity sev, const QString &text) { n << Notice{sev, text}; };
    const Customer &c = inv.customer;
    const Destination d = destination(inv);
    const Zone z = zoneFor(inv, d);
    const bool b2b = c.business;
    const TaxTreatment t = inv.tax;
    const QString vat = normalizeVatId(c.vatId);
    const QString dest = d.label();
    const qint64 net = netEur(inv);
    const QDate sd = inv.supplyDate();

    // --- Grundannahmen
    if (s.country != QLatin1String("DE"))
        add(Warn, QStringLiteral("RechnungsStudio prüft nach deutschem Umsatzsteuerrecht. Ihr Unternehmenssitz liegt nicht in "
                                 "Deutschland – die steuerliche Behandlung bitte nach dem Recht Ihres Sitzstaates prüfen."));

    // --- Sanktionen
    QStringList sanctionCodes{c.country};
    if (d.country != c.country) sanctionCodes << d.country;
    for (const QString &code : sanctionCodes) {
        const QString st = sanctionsText(code);
        if (!st.isEmpty()) add(Warn, st);
    }

    // --- USt-IdNr.
    const QString vatProblem = vatIdProblem(vat);
    const bool vatNeeded = t == TaxTreatment::IntraCommunity || (t == TaxTreatment::ReverseCharge && z == Zone::EuVat);
    if (!vatProblem.isEmpty()) add(vatNeeded ? Err : Warn, vatProblem);
    if (!vat.isEmpty() && z == Zone::EuVat && !d.northernIreland) {
        const QString expected = countries::vatPrefix(d.country == QLatin1String("MC") ? QStringLiteral("FR") : d.country);
        if (!vat.startsWith(expected) && !vat.startsWith(QLatin1String("DE")))
            add(Info, QStringLiteral("Die USt-IdNr. des Kunden (%1) stammt nicht aus dem Bestimmungsland %2. Das ist zulässig, "
                                     "bei Warenlieferungen aber auf ein Reihengeschäft (§ 3 Abs. 6a UStG) prüfen.")
                          .arg(vat.left(2), dest));
    }
    if (d.northernIreland && inv.supply == SupplyType::Goods && b2b && !vat.isEmpty() && !vat.startsWith(QLatin1String("XI")))
        add(Warn, QStringLiteral("Nordirland: Für steuerfreie innergemeinschaftliche Warenlieferungen ist eine USt-IdNr. mit "
                                 "Präfix XI erforderlich."));

    // --- Kleinunternehmer (§ 19 UStG)
    if (t == TaxTreatment::SmallBusiness) {
        if (v.turnoverPrev > kSmallBusinessPrev)
            add(Err, QStringLiteral("Kleinunternehmerregelung nicht anwendbar: Der Vorjahresumsatz laut RechnungsStudio (%1) "
                                    "übersteigt 25.000 € (§ 19 Abs. 1 UStG). Bitte Regelbesteuerung in den Einstellungen wählen.")
                              .arg(eur(v.turnoverPrev)));
        else if (v.turnoverCur + net > kSmallBusinessCur)
            add(Err, QStringLiteral("Mit dieser Rechnung übersteigt der Umsatz des laufenden Jahres 100.000 € (%1). Ab diesem "
                                    "Umsatz gilt die Regelbesteuerung – bereits diese Rechnung muss mit Umsatzsteuer ausgestellt "
                                    "werden (§ 19 Abs. 1 UStG).").arg(eur(v.turnoverCur + net)));
        else if (v.turnoverCur + net > kSmallBusinessPrev)
            add(Warn, QStringLiteral("Der Umsatz des laufenden Jahres übersteigt laut RechnungsStudio 25.000 € (%1). Im Gründungsjahr "
                                     "ist bereits der grenzüberschreitende Umsatz steuerpflichtig. In anderen Jahren ist § 19 UStG "
                                     "im Folgejahr regelmäßig nicht mehr anwendbar.").arg(eur(v.turnoverCur + net)));
        if (v.turnoverCur + net > kSmallBusinessPrev / 2 || v.turnoverPrev > 0)
            add(Info, QStringLiteral("Umsatzgrenzen nach Rechnungen in RechnungsStudio; maßgeblich sind die tatsächlich "
                                     "vereinnahmten Entgelte aller Umsätze."));
        if (z == Zone::EuVat && inv.supply != SupplyType::Goods && b2b)
            add(Err, QStringLiteral("Bei EU-B2B-Dienstleistungen am Leistungsort des Empfängers prüfen Sie „Reverse Charge“ (§ 3a Abs. 2, "
                                    "§ 14a Abs. 1 UStG). Die deutsche Kleinunternehmerbefreiung gilt dort nicht. Für die "
                                    "grenzüberschreitende Kleinunternehmerregelung nach § 19a UStG sind gesonderte Angaben erforderlich."));
        if (isEuB2cDistance(inv) && ossExceeded(inv, v))
            add(Err, QStringLiteral("EU-Privatkunden: Die Schwelle von 10.000 € für Fernverkäufe/elektronische Leistungen ist "
                                    "überschritten. Der Umsatz ist im Bestimmungsland steuerpflichtig; die Kleinunternehmerbefreiung "
                                    "gilt dort nicht (§ 3c, § 3a Abs. 5 UStG). OSS, Registrierung im Zielland oder die dortige "
                                    "Kleinunternehmerbefreiung nach § 19a UStG prüfen."));
    }
    if (b2b && z == Zone::EuVat && !hasForeignEuVatId(inv) && inv.supply == SupplyType::Goods && t == TaxTreatment::Standard)
        add(Warn, QStringLiteral("EU-Warenlieferung an Unternehmen ohne bestätigte ausländische USt-IdNr.: "
                                 "Erwerbsbesteuerung, Fernverkauf und Voraussetzungen für die Steuerbefreiung prüfen."));

    // --- Leistungsort und steuerliche Behandlung
    if (t != TaxTreatment::SmallBusiness) {
        const TaxTreatment expected = suggest(inv, s, v);
        const QString kind = supplyTypeName(inv.supply);
        const QString who = b2b ? QStringLiteral("ein Unternehmen") : QStringLiteral("eine Privatperson");
        if (t == TaxTreatment::IntraCommunity && inv.supply != SupplyType::Goods)
            add(Err, QStringLiteral("Eine innergemeinschaftliche Lieferung (§ 4 Nr. 1b UStG) gibt es nur bei Warenlieferungen. "
                                    "Für Dienstleistungen an EU-Unternehmen „Reverse Charge“ wählen."));
        else if (t == TaxTreatment::IntraCommunity && z != Zone::EuVat)
            add(Err, QStringLiteral("Innergemeinschaftliche Lieferungen setzen voraus, dass die Ware in einen anderen EU-Mitgliedstaat "
                                    "gelangt (Bestimmungsland: %1).").arg(dest));
        else if (t == TaxTreatment::IntraCommunity && !b2b)
            add(Err, QStringLiteral("Innergemeinschaftliche Lieferungen sind nur an Unternehmer mit USt-IdNr. steuerfrei (§ 6a UStG)."));
        if (t == TaxTreatment::Export && inv.supply != SupplyType::Goods)
            add(Err, QStringLiteral("Eine Ausfuhrlieferung (§ 4 Nr. 1a UStG) gibt es nur bei Warenlieferungen. Für Dienstleistungen "
                                    "in Drittländer „Nicht im Inland steuerbar“ bzw. deutsche USt wählen."));
        else if (t == TaxTreatment::Export && z != Zone::ThirdCountry)
            add(Err, QStringLiteral("Ausfuhrlieferungen setzen voraus, dass die Ware das EU-Mehrwertsteuergebiet verlässt "
                                    "(Bestimmungsland: %1).").arg(dest));
        if (t == TaxTreatment::ReverseCharge && z == Zone::EuVat && !b2b)
            add(Err, QStringLiteral("Reverse Charge ist nur gegenüber Unternehmern zulässig. An Privatpersonen in der EU wird deutsche "
                                    "USt bzw. oberhalb der 10.000-€-Schwelle die USt des Bestimmungslandes berechnet."));
        if (t == TaxTreatment::ReverseCharge && z == Zone::Domestic)
            add(Warn, QStringLiteral("Inländisches Reverse Charge gilt nur in den Fällen des § 13b Abs. 2 UStG (z. B. Bauleistungen an "
                                     "Bauleistende, Gebäudereinigung, Lieferung von Schrott). Voraussetzungen prüfen."));
        if (t == TaxTreatment::Oss) {
            if (z != Zone::EuVat)
                add(Err, QStringLiteral("Die USt des Bestimmungslandes (OSS) gilt nur für Empfänger in einem anderen EU-Mitgliedstaat."));
            else if (b2b)
                add(Err, QStringLiteral("OSS setzt hier einen Privatkunden oder einen gleichgestellten Erwerber voraus. "
                                        "Unternehmerstatus und Erwerbsbesteuerung prüfen."));
            else if (inv.supply == SupplyType::Services)
                add(Warn, QStringLiteral("Allgemeine Dienstleistungen an EU-Privatkunden sind am Sitz des Anbieters steuerbar. "
                                         "OSS hier nur verwenden, wenn der konkrete Leistungsort im anderen Mitgliedstaat liegt "
                                         "(z. B. § 3a Abs. 3 UStG)."));
            const QList<double> rates = destinationVatRates(d, sd);
            for (int i = 0; i < inv.items.size(); ++i) {
                bool known = false;
                for (double r : rates) known = known || std::abs(r - inv.items[i].vatRate) < 0.001;
                if (!known && !rates.isEmpty())
                    add(Warn, QStringLiteral("Position %1: %2 ist kein bekannter Steuersatz für %3 (Regelsatz %4).")
                                  .arg(i + 1).arg(fmt::percent(inv.items[i].vatRate, QStringLiteral("de")), dest,
                                                  fmt::percent(rates.first(), QStringLiteral("de"))));
            }
            add(Info, QStringLiteral("OSS: Registrierung beim BZSt erforderlich; Umsätze vierteljährlich bis zum Ende des Folgemonats "
                                     "im OSS-Verfahren erklären (§ 18j UStG)."));
        }
        if (t == TaxTreatment::Standard && expected == TaxTreatment::Oss)
            add(Err, QStringLiteral("Die Lieferschwelle von 10.000 € für EU-Fernverkäufe und elektronische Leistungen an Privatkunden "
                                    "ist überschritten (Vorjahr %1, laufendes Jahr inkl. dieser Rechnung %2). Es ist die "
                                    "Umsatzsteuer des Bestimmungslandes %3 zu berechnen (§ 3c, § 3a Abs. 5 UStG) – Behandlung "
                                    "„USt des Bestimmungslandes (OSS)“ wählen.")
                              .arg(eur(v.euB2cPrev), eur(v.euB2cCur + net), dest));
        else if (t != expected && t != TaxTreatment::SmallBusiness &&
                 !(t == TaxTreatment::Oss && expected == TaxTreatment::Standard) &&
                 !(t == TaxTreatment::ReverseCharge && z == Zone::Domestic)) {
            QString why;
            switch (expected) {
            case TaxTreatment::Standard:
                why = z == Zone::ThirdCountry
                          ? QStringLiteral("Dienstleistungen an Privatpersonen im Drittland sind grundsätzlich in Deutschland steuerbar "
                                           "(§ 3a Abs. 1 UStG); Ausnahme: Katalogleistungen nach § 3a Abs. 4 UStG (z. B. Beratung, "
                                           "Werbung, Datenverarbeitung, Überlassung von Informationen, Rechte) – dann „Nicht im "
                                           "Inland steuerbar“.")
                          : QStringLiteral("Der Leistungsort liegt in Deutschland.");
                break;
            case TaxTreatment::IntraCommunity:
                why = QStringLiteral("Warenlieferung an ein Unternehmen mit USt-IdNr. in einem anderen EU-Mitgliedstaat (§ 4 Nr. 1b, "
                                     "§ 6a UStG). Ein Ausweis deutscher USt würde nach § 14c UStG geschuldet.");
                break;
            case TaxTreatment::ReverseCharge:
                why = QStringLiteral("Leistungsort beim Unternehmen im EU-Ausland (§ 3a Abs. 2 UStG); der Leistungsempfänger schuldet "
                                     "die Steuer. Ausnahmen u. a. für Grundstücksleistungen und Eintrittsberechtigungen (§ 3a Abs. 3 UStG).");
                break;
            case TaxTreatment::Export:
                why = QStringLiteral("Die Ware gelangt in ein Gebiet außerhalb des EU-Mehrwertsteuergebiets (§ 4 Nr. 1a, § 6 UStG).");
                break;
            case TaxTreatment::NonTaxable:
                why = inv.supply == SupplyType::Digital && !b2b
                          ? QStringLiteral("Elektronische Leistungen an Privatpersonen im Drittland werden am Wohnsitz des Kunden "
                                           "erbracht (§ 3a Abs. 5 UStG).")
                          : QStringLiteral("Leistungsort beim Unternehmen im Drittland (§ 3a Abs. 2 UStG).");
                break;
            default:
                break;
            }
            add(Warn, QStringLiteral("%1 an %2 in %3: In der Regel ist „%4“ anzuwenden – gewählt ist „%5“. %6")
                          .arg(kind, who, dest, treatmentShort(expected), treatmentShort(t), why));
        }
        if (isEuB2cDistance(inv) && !ossExceeded(inv, v) && v.euB2cCur + net > kOssThreshold * 8 / 10)
            add(Info, QStringLiteral("EU-Fernverkäufe/elektronische Leistungen an Privatkunden: %1 von 10.000 € im laufenden Jahr "
                                     "erreicht. Ab Überschreiten gilt die USt des Bestimmungslandes.").arg(eur(v.euB2cCur + net)));
    }

    // --- Pflichtangaben je Behandlung
    if (vatNeeded && vat.isEmpty())
        add(Err, QStringLiteral("USt-IdNr. des Leistungsempfängers fehlt (§ 14a Abs. 1 bzw. 3 UStG)."));
    if (vatNeeded && s.vatId.trimmed().isEmpty())
        add(Err, QStringLiteral("Eigene USt-IdNr. fehlt (§ 14a Abs. 1 bzw. 3 UStG)."));
    if (t == TaxTreatment::IntraCommunity && !vat.isEmpty() && !hasForeignEuVatId(inv))
        add(Err, QStringLiteral("Für eine steuerfreie innergemeinschaftliche Lieferung muss der Erwerber eine USt-IdNr. eines "
                                "anderen Mitgliedstaates oder für Nordirland eine XI-Nummer verwenden (§ 6a Abs. 1 Nr. 4 UStG)."));
    if (t == TaxTreatment::ReverseCharge && z == Zone::EuVat && !vat.isEmpty() && !hasForeignEuVatId(inv))
        add(Err, QStringLiteral("Für EU-Reverse-Charge benötigen Sie die gültige ausländische EU-USt-IdNr. "
                                "des Leistungsempfängers (§ 14a Abs. 1 UStG)."));
    if (vatNeeded) {
        add(Info, QStringLiteral("Gültigkeit der USt-IdNr. des Kunden qualifiziert beim BZSt bestätigen lassen und das Ergebnis "
                                 "aufbewahren (§ 18e UStG, https://evatr.bff-online.de)."));
        const QDate deadline = QDate(sd.year(), sd.month(), 1).addMonths(1).addDays(14);
        if (inv.date > deadline)
            add(Warn, QStringLiteral("Rechnungen über %1 sind bis zum 15. des Folgemonats auszustellen (hier: %2, § 14a Abs. %3 UStG).")
                          .arg(t == TaxTreatment::IntraCommunity ? QStringLiteral("innergemeinschaftliche Lieferungen")
                                                                  : QStringLiteral("Leistungen an EU-Unternehmen"),
                               fmt::date(deadline, QStringLiteral("de")),
                               t == TaxTreatment::IntraCommunity ? QStringLiteral("3") : QStringLiteral("1")));
        if (!s.smallBusiness)
            add(Info, t == TaxTreatment::IntraCommunity
                          ? QStringLiteral("Zusammenfassende Meldung: grundsätzlich bis zum 25. des Folgemonats, bei Einhaltung der "
                                           "50.000-€-Grenze ggf. vierteljährlich (§ 18a Abs. 1 UStG). Gelangensnachweis "
                                           "aufbewahren (§§ 17a–17d UStDV, Art. 45a MwStVO).")
                          : QStringLiteral("Zusammenfassende Meldung: grundsätzlich bis zum 25. nach Quartalsende (§ 18a Abs. 2 UStG)."));
    }
    const bool germanTaxRules = t == TaxTreatment::Standard || t == TaxTreatment::SmallBusiness ||
                                t == TaxTreatment::IntraCommunity || t == TaxTreatment::Export ||
                                (t == TaxTreatment::ReverseCharge && z == Zone::Domestic);
    if (germanTaxRules && (b2b || (inv.realEstateNotice && t == TaxTreatment::Standard)) && inv.date > sd.addMonths(6))
        add(Warn, QStringLiteral("Für diese Leistung gilt grundsätzlich die sechsmonatige Rechnungsfrist (§ 14 Abs. 2 UStG)."));
    if (t == TaxTreatment::Export) {
        add(Info, QStringLiteral("Ausfuhrnachweis (Ausgangsvermerk) aufbewahren (§ 6 Abs. 4 UStG, §§ 8–11 UStDV)."));
        if (net > 1000'00)
            add(Warn, QStringLiteral("Über 1.000 € Warenwert je Sendung ist regelmäßig eine elektronische Zollanmeldung erforderlich. "
                                     "Auch Gewicht, Zollgebiet und Beschränkungen prüfen."));
        if (!b2b)
            add(Info, QStringLiteral("Ausfuhr an Privatpersonen ist nur steuerfrei, wenn Sie die Ware selbst ins Drittland befördern "
                                     "oder versenden; holt der Kunde ab, gelten besondere Voraussetzungen (§ 6 Abs. 1, 3a UStG)."));
    }
    if (t == TaxTreatment::NonTaxable && z == Zone::Domestic)
        add(Warn, QStringLiteral("Der Empfänger sitzt in Deutschland – „nicht im Inland steuerbar“ nur in Ausnahmefällen "
                                 "(z. B. Grundstück im Ausland). Bitte prüfen."));

    // --- E-Rechnung im Inland (§ 14 Abs. 1, § 27 Abs. 38 UStG)
    if (isDomesticB2bEInvoiceCase(inv, s)) {
        const bool year2027 = sd >= QDate(2027, 1, 1) && sd < QDate(2028, 1, 1);
        const bool mandatory = eInvoiceMandatory(inv, s, v);
        if (mandatory && s.eInvoiceMode == 0)
            add(Err, QStringLiteral("Für diese inländische B2B-Rechnung ist eine E-Rechnung Pflicht (§ 14 Abs. 1, § 27 Abs. 38 UStG). "
                                    "Bitte unter Einstellungen → Rechnungen ein E-Rechnungsformat wählen."));
        else if (year2027 && !mandatory)
            add(Info, QStringLiteral("Leistungen ab 2027: Papier- oder PDF-Rechnungen sind nur noch zulässig, wenn Ihr Vorjahresumsatz "
                                     "800.000 € nicht überstiegen hat; ab 2028 ist die E-Rechnung Pflicht."));
    }

    // --- Allgemeine Ausfuhrkontrolle
    if (z == Zone::ThirdCountry && !strongSanctions(d.country)) {
        if (inv.supply == SupplyType::Goods)
            add(Info, QStringLiteral("Vor dem Versand Ausfuhrbeschränkungen (Dual-Use-VO (EU) 2021/821, AWG/AWV) und den Empfänger "
                                     "gegen EU-Sanktionslisten prüfen."));
        else
            add(Info, QStringLiteral("Empfänger gegen EU-Sanktionslisten prüfen (Finanzsanktionsliste)."));
    }
    return n;
}

QList<Notice> countryNotices(const Invoice &inv)
{
    QList<Notice> n;
    auto add = [&n](Severity sev, const QString &text) {
        if (!text.isEmpty()) n << Notice{sev, text};
    };
    const Destination d = destination(inv);
    const Zone z = zoneFor(inv, d);
    const bool b2b = inv.customer.business;
    const QString name = countries::name(d.country);

    if (!d.territory.isEmpty() && !d.northernIreland) {
        if (d.country == QLatin1String("AX") || d.territory == QLatin1String("Åland"))
            add(Warn, QStringLiteral("Åland gehört nicht zum Mehrwertsteuergebiet der EU. Warenlieferungen sind Ausfuhren (Zollanmeldung, "
                                     "Ausgangsvermerk); bei Dienstleistungen gilt Åland als Drittland."));
        else if (d.territory.startsWith(QLatin1String("Büsingen")))
            add(Warn, QStringLiteral("Büsingen am Hochrhein gehört zum Schweizer Zoll- und Mehrwertsteuergebiet. Warenlieferungen sind "
                                     "Ausfuhren; es gelten die Schweizer Regeln."));
        else
            add(Warn, QStringLiteral("%1 gehört nicht zum Mehrwertsteuergebiet der EU. Warenlieferungen dorthin sind Ausfuhren "
                                     "(§ 6 UStG, Zollanmeldung und Ausgangsvermerk); bei Dienstleistungen gilt das Gebiet als "
                                     "Drittland (§ 3a UStG).").arg(d.territory));
    }
    if (d.northernIreland)
        add(Warn, QStringLiteral("Nordirland: Für Warenlieferungen gelten die EU-Mehrwertsteuerregeln (Windsor-Rahmen) – an "
                                 "Unternehmen mit USt-IdNr. (Präfix XI) als innergemeinschaftliche Lieferung. Dienstleistungen werden "
                                 "wie Leistungen in das Vereinigte Königreich behandelt."));
    if (d.country == QLatin1String("MC"))
        add(Info, QStringLiteral("Monaco gehört zum französischen Mehrwertsteuergebiet; es gelten die Regeln für Frankreich."));
    if (d.country == QLatin1String("SM"))
        add(Warn, QStringLiteral("San Marino gehört zum EU-Zollgebiet für den Warenverkehr, liegt aber außerhalb des "
                                 "EU-Mehrwertsteuergebiets. Das besondere Verfahren für Lieferungen nach San Marino prüfen."));
    if (d.country == QLatin1String("VA"))
        add(Warn, QStringLiteral("Vatikanstadt liegt außerhalb des EU-Zoll- und Mehrwertsteuergebiets. "
                                 "Einfuhrverfahren und zuständige Abfertigungsstelle prüfen."));
    if ((d.country == QLatin1String("GB") || d.country == QLatin1String("IM")) &&
        inv.supply != SupplyType::Goods && b2b && inv.supplyDate() >= QDate(2027, 4, 1))
        add(Warn, QStringLiteral("Britische VAT ab 01.04.2027: HMRC sieht Reverse Charge für bezogene Dienstleistungen "
                                 "nur noch bei britisch umsatzsteuerlich registrierten Geschäftskunden vor. Für andere Kunden "
                                 "eigene Registrierung und aktuellen Rechtsstand prüfen."));
    if (z == Zone::EuVat && inv.tax == TaxTreatment::Oss && inv.supplyDate() >= QDate(2027, 1, 1))
        add(Info, QStringLiteral("ViDA ab 01.01.2027: Für bestimmte OSS- und IOSS-Umsätze ändern sich Anwendungsbereich und "
                                 "Verfahren. Die 10.000-€-Schwelle für EU-Fernverkäufe und elektronische Leistungen bleibt bestehen."));

    if (z == Zone::EuVat && b2b) add(Info, euEInvoiceNote(d.country == QLatin1String("MC") ? QStringLiteral("FR") : d.country));

    const QString st = sanctionsText(d.country);
    if (!st.isEmpty()) add(Warn, st);

    if (z == Zone::ThirdCountry) {
        const QString ruleCountry = d.territory.startsWith(QLatin1String("Büsingen")) ? QStringLiteral("CH") :
            (!d.territory.isEmpty() && !d.northernIreland ? QString() : d.country);
        const CountryRule r = rules().value(ruleCountry);
        const bool hasRule = rules().contains(ruleCountry);
        add(Warn, QStringLiteral("Auslandsangaben ohne Gewähr. Steuersatz, Registrierung, Rechnungsformat und Einfuhrverfahren "
                                 "für die konkrete Leistung im Zielland prüfen."));
        if (hasRule) add(Info, name + QStringLiteral(": ") + r.tax);
        if (inv.supply == SupplyType::Digital && !b2b)
            add(Warn, hasRule && !r.digitalB2c.isEmpty()
                          ? r.digitalB2c
                          : QStringLiteral("Elektronische Leistungen an Privatkunden in %1: Viele Staaten verlangen eine "
                                           "Steuerregistrierung ausländischer Anbieter. Pflichten im Zielland prüfen.").arg(name));
        if (inv.supply == SupplyType::Goods) {
            add(b2b ? Info : Warn, hasRule && !r.goodsB2c.isEmpty()
                                       ? r.goodsB2c
                                       : QStringLiteral("Bei der Einfuhr nach %1 fallen in der Regel Einfuhrumsatzsteuer und ggf. "
                                                        "Zoll an. Wer sie trägt, regeln die Lieferbedingungen (Incoterms).").arg(name));
            if (inv.incoterms.trimmed().isEmpty())
                add(Info, QStringLiteral("Lieferbedingungen (Incoterms 2020, z. B. DAP oder DDP) auf der Rechnung angeben – sie "
                                         "bestimmen, wer Transport, Zoll und Einfuhrabgaben trägt."));
            if (kPreferenceCountries.contains(d.country))
                add(Info, QStringLiteral("Präferenzabkommen EU–%1: Für Ursprungswaren kann eine Ursprungserklärung auf der Rechnung "
                                         "in Betracht kommen. Wertgrenze, Wortlaut und etwaige Bewilligung oder REX-Registrierung "
                                         "richten sich nach dem Abkommen.").arg(name));
            if (kPreferenceCountries.contains(d.country) && inv.supplyDate() >= QDate(2027, 12, 23))
                add(Info, QStringLiteral("Ab 23.12.2027 die geänderten unionsrechtlichen REX- und Ursprungsregeln "
                                         "sowie die Vorgaben des konkreten Präferenzabkommens prüfen."));
            add(Info, QStringLiteral("Für die Zollabfertigung: Warenbezeichnung, Zolltarifnummer, Ursprungsland sowie Netto- und "
                                     "Bruttogewicht in den Versandpapieren bzw. der Handelsrechnung angeben."));
        }
        if (inv.supply != SupplyType::Goods && b2b)
            add(Info, hasRule && !r.b2b.isEmpty()
                          ? r.b2b
                          : QStringLiteral("Im Empfängerland gilt häufig das Reverse-Charge-Verfahren oder eine Quellensteuer; "
                                           "Doppelbesteuerungsabkommen beachten."));
        if (hasRule) add(Info, r.extra);
    }
    return n;
}

} // namespace taxrules
