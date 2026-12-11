#include "Models.h"
#include "Format.h"

#include <QJsonArray>
#include <QMap>
#include <algorithm>

QString taxTreatmentName(TaxTreatment t)
{
    switch (t) {
    case TaxTreatment::Standard: return QStringLiteral("Regelbesteuerung (USt wird ausgewiesen)");
    case TaxTreatment::SmallBusiness: return QStringLiteral("Kleinunternehmer (§ 19 UStG)");
    case TaxTreatment::ReverseCharge: return QStringLiteral("Reverse Charge (§ 13b UStG / EU-Leistung)");
    case TaxTreatment::IntraCommunity: return QStringLiteral("Innergemeinschaftliche Lieferung (§ 4 Nr. 1b UStG)");
    case TaxTreatment::Export: return QStringLiteral("Ausfuhrlieferung Drittland (§ 4 Nr. 1a UStG)");
    case TaxTreatment::NonTaxable: return QStringLiteral("Nicht im Inland steuerbar (z. B. § 3a Abs. 2 UStG)");
    case TaxTreatment::Oss: return QStringLiteral("USt des Bestimmungslandes – EU-Privatkunde (OSS, § 18j UStG)");
    }
    return QString();
}

QString supplyTypeName(SupplyType t)
{
    switch (t) {
    case SupplyType::Goods: return QStringLiteral("Warenlieferung");
    case SupplyType::Services: return QStringLiteral("Dienstleistung");
    case SupplyType::Digital: return QStringLiteral("Elektronische Dienstleistung / Telekommunikation / Rundfunk");
    }
    return QString();
}

QString statusName(InvoiceStatus s)
{
    switch (s) {
    case InvoiceStatus::Draft: return QStringLiteral("Entwurf");
    case InvoiceStatus::Final: return QStringLiteral("Offen");
    case InvoiceStatus::Paid: return QStringLiteral("Bezahlt");
    case InvoiceStatus::Cancelled: return QStringLiteral("Storniert");
    }
    return QString();
}

QString statusKey(InvoiceStatus s)
{
    switch (s) {
    case InvoiceStatus::Draft: return QStringLiteral("draft");
    case InvoiceStatus::Final: return QStringLiteral("final");
    case InvoiceStatus::Paid: return QStringLiteral("paid");
    case InvoiceStatus::Cancelled: return QStringLiteral("cancelled");
    }
    return QStringLiteral("draft");
}

InvoiceStatus statusFromKey(const QString &k)
{
    if (k == QLatin1String("final")) return InvoiceStatus::Final;
    if (k == QLatin1String("paid")) return InvoiceStatus::Paid;
    if (k == QLatin1String("cancelled")) return InvoiceStatus::Cancelled;
    return InvoiceStatus::Draft;
}

// ---------------------------------------------------------------- CompanySettings

QString CompanySettings::displayName() const
{
    const QString name = companyName.trimmed();
    static const QStringList noSuffix = {QStringLiteral("Einzelunternehmen"), QStringLiteral("Freiberufler"),
                                         QStringLiteral("Privatperson"), QStringLiteral("Sonstige"), QString()};
    if (noSuffix.contains(legalForm) || name.contains(legalForm, Qt::CaseInsensitive))
        return name;
    return name + QLatin1Char(' ') + legalForm;
}

bool CompanySettings::needsRegisterInfo() const
{
    static const QStringList forms = {QStringLiteral("e.K."), QStringLiteral("OHG"), QStringLiteral("KG"),
                                      QStringLiteral("GmbH"), QStringLiteral("UG (haftungsbeschränkt)"),
                                      QStringLiteral("AG"), QStringLiteral("GmbH & Co. KG"), QStringLiteral("eG"),
                                      QStringLiteral("PartG"), QStringLiteral("PartG mbB")};
    return forms.contains(legalForm);
}

QString CompanySettings::defaultIntro(const QString &lang)
{
    if (lang == QLatin1String("en"))
        return QStringLiteral("Dear Sir or Madam,\n\nthank you for your order. We hereby invoice the following goods and services:");
    return QStringLiteral("Sehr geehrte Damen und Herren,\n\nvielen Dank für Ihren Auftrag. Hiermit stellen wir Ihnen folgende Lieferungen und Leistungen in Rechnung:");
}

QString CompanySettings::defaultClosing(const QString &lang)
{
    if (lang == QLatin1String("en"))
        return QStringLiteral("Thank you for your business. We look forward to working with you again.\n\nKind regards");
    return QStringLiteral("Vielen Dank für die gute Zusammenarbeit.\n\nMit freundlichen Grüßen");
}

#define J_STR(f) o.insert(QStringLiteral(#f), f)
#define R_STR(f) c.f = o.value(QStringLiteral(#f)).toString(c.f)
#define R_BOOL(f) c.f = o.value(QStringLiteral(#f)).toBool(c.f)
#define R_INT(f) c.f = o.value(QStringLiteral(#f)).toInt(c.f)
#define R_DBL(f) c.f = o.value(QStringLiteral(#f)).toDouble(c.f)

QJsonObject CompanySettings::toJson() const
{
    QJsonObject o;
    J_STR(companyName); J_STR(legalForm); J_STR(ownerName); J_STR(street); J_STR(addressExtra);
    J_STR(zip); J_STR(city); J_STR(country); J_STR(phone); J_STR(email); J_STR(website);
    J_STR(taxNumber); J_STR(vatId); J_STR(smallBusiness); J_STR(defaultVatRate);
    J_STR(registerCourt); J_STR(registerNumber); J_STR(managingDirectors);
    J_STR(bankHolder); J_STR(iban); J_STR(bic); J_STR(bankName); J_STR(showGiroCode);
    J_STR(numberPattern); J_STR(resetCounterYearly); J_STR(paymentDays); J_STR(skontoPercent); J_STR(skontoDays);
    J_STR(currency); J_STR(language); J_STR(defaultUnit); J_STR(defaultSupplyType); J_STR(introText); J_STR(closingText);
    J_STR(introTextEn); J_STR(closingTextEn); J_STR(eInvoiceMode);
    J_STR(logoFile); J_STR(logoPosition); J_STR(logoHeightMm); J_STR(fontFamily); J_STR(style); J_STR(foldMarks);
    J_STR(showSenderLine);
    o.insert(QStringLiteral("accentColor"), accentColor.name());
    return o;
}

CompanySettings CompanySettings::fromJson(const QJsonObject &o)
{
    CompanySettings c;
    R_STR(companyName); R_STR(legalForm); R_STR(ownerName); R_STR(street); R_STR(addressExtra);
    R_STR(zip); R_STR(city); R_STR(country); R_STR(phone); R_STR(email); R_STR(website);
    R_STR(taxNumber); R_STR(vatId); R_BOOL(smallBusiness); R_DBL(defaultVatRate);
    R_STR(registerCourt); R_STR(registerNumber); R_STR(managingDirectors);
    R_STR(bankHolder); R_STR(iban); R_STR(bic); R_STR(bankName); R_BOOL(showGiroCode);
    R_STR(numberPattern); R_BOOL(resetCounterYearly); R_INT(paymentDays); R_DBL(skontoPercent); R_INT(skontoDays);
    R_STR(currency); R_STR(language); R_STR(defaultUnit); R_INT(defaultSupplyType); R_STR(introText); R_STR(closingText);
    R_STR(introTextEn); R_STR(closingTextEn); R_INT(eInvoiceMode);
    R_STR(logoFile); R_INT(logoPosition); R_INT(logoHeightMm); R_STR(fontFamily); R_INT(style); R_BOOL(foldMarks);
    R_BOOL(showSenderLine);
    const QColor col(o.value(QStringLiteral("accentColor")).toString());
    if (col.isValid()) c.accentColor = col;
    return c;
}

// ---------------------------------------------------------------- Customer

QString Customer::displayName() const
{
    if (!company.trimmed().isEmpty()) return company.trimmed();
    return contactPerson.trimmed();
}

QStringList Customer::addressLines(bool withCountry) const
{
    QStringList l;
    if (!company.trimmed().isEmpty()) l << company.trimmed();
    if (!contactPerson.trimmed().isEmpty()) l << contactPerson.trimmed();
    if (!street.trimmed().isEmpty()) l << street.trimmed();
    if (!addressExtra.trimmed().isEmpty()) l << addressExtra.trimmed();
    const QString zc = (zip.trimmed() + QLatin1Char(' ') + city.trimmed()).trimmed();
    if (!zc.isEmpty()) l << zc;
    if (withCountry && !country.isEmpty()) l << country;
    return l;
}

QJsonObject Customer::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), static_cast<double>(id));
    J_STR(number); J_STR(company); J_STR(contactPerson); J_STR(street); J_STR(addressExtra); J_STR(zip);
    J_STR(city); J_STR(country); J_STR(email); J_STR(phone); J_STR(vatId); J_STR(leitwegId); J_STR(language);
    J_STR(business); J_STR(notes);
    return o;
}

Customer Customer::fromJson(const QJsonObject &o)
{
    Customer c;
    c.id = static_cast<qint64>(o.value(QStringLiteral("id")).toDouble());
    R_STR(number); R_STR(company); R_STR(contactPerson); R_STR(street); R_STR(addressExtra); R_STR(zip);
    R_STR(city); R_STR(country); R_STR(email); R_STR(phone); R_STR(vatId); R_STR(leitwegId); R_STR(language);
    R_BOOL(business); R_STR(notes);
    return c;
}

// ---------------------------------------------------------------- InvoiceItem

qint64 InvoiceItem::netCents() const
{
    return fmt::roundHalfUp(quantity * static_cast<double>(unitPriceCents));
}

QJsonObject InvoiceItem::toJson() const
{
    QJsonObject o;
    J_STR(description); J_STR(quantity); J_STR(unit); J_STR(vatRate);
    o.insert(QStringLiteral("unitPriceCents"), static_cast<double>(unitPriceCents));
    return o;
}

InvoiceItem InvoiceItem::fromJson(const QJsonObject &o)
{
    InvoiceItem c;
    R_STR(description); R_DBL(quantity); R_STR(unit); R_DBL(vatRate);
    c.unitPriceCents = static_cast<qint64>(o.value(QStringLiteral("unitPriceCents")).toDouble());
    return c;
}

// ---------------------------------------------------------------- Invoice

QString Invoice::vatCategory(double rate) const
{
    switch (tax) {
    case TaxTreatment::Standard: return rate > 0.0 ? QStringLiteral("S") : QStringLiteral("Z");
    case TaxTreatment::SmallBusiness: return QStringLiteral("E");
    case TaxTreatment::ReverseCharge: return QStringLiteral("AE");
    case TaxTreatment::IntraCommunity: return QStringLiteral("K");
    case TaxTreatment::Export: return QStringLiteral("G");
    case TaxTreatment::NonTaxable: return QStringLiteral("O");
    case TaxTreatment::Oss: return rate > 0.0 ? QStringLiteral("S") : QStringLiteral("Z");
    }
    return QStringLiteral("S");
}

Totals Invoice::totals() const
{
    // Aufschlüsselung nach Steuersätzen (§ 14 Abs. 4 Nr. 7/8 UStG). Die Steuer wird je Steuersatz
    // auf die Summe der Nettobeträge berechnet und kaufmännisch gerundet (entspricht EN 16931 BR-CO-17).
    Totals t;
    QMap<QString, TaxGroup> groups; // key: category|rate
    for (const InvoiceItem &it : items) {
        const double rate = chargesVat() ? it.vatRate : 0.0;
        const QString cat = vatCategory(rate);
        const QString key = cat + QLatin1Char('|') + QString::number(rate, 'f', 2);
        TaxGroup &g = groups[key];
        g.rate = rate;
        g.category = cat;
        g.baseCents += it.netCents();
        t.netCents += it.netCents();
    }
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        it->taxCents = fmt::roundHalfUp(static_cast<double>(it->baseCents) * it->rate / 100.0);
        t.taxCents += it->taxCents;
    }
    QList<TaxGroup> list = groups.values();
    std::sort(list.begin(), list.end(), [](const TaxGroup &a, const TaxGroup &b) { return a.rate > b.rate; });
    t.groups = list;
    t.grossCents = t.netCents + t.taxCents;
    return t;
}

QJsonObject Invoice::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("number"), number);
    o.insert(QStringLiteral("kind"), static_cast<int>(kind));
    o.insert(QStringLiteral("date"), date.toString(Qt::ISODate));
    o.insert(QStringLiteral("serviceFrom"), serviceFrom.toString(Qt::ISODate));
    o.insert(QStringLiteral("serviceTo"), serviceTo.toString(Qt::ISODate));
    o.insert(QStringLiteral("paymentDays"), paymentDays);
    if (payableFrom.isValid()) o.insert(QStringLiteral("payableFrom"), payableFrom.toString(Qt::ISODate));
    o.insert(QStringLiteral("tax"), static_cast<int>(tax));
    o.insert(QStringLiteral("supply"), static_cast<int>(supply));
    o.insert(QStringLiteral("shipTo"), shipTo);
    o.insert(QStringLiteral("shipName"), shipName);
    o.insert(QStringLiteral("shipStreet"), shipStreet);
    o.insert(QStringLiteral("shipZip"), shipZip);
    o.insert(QStringLiteral("shipCity"), shipCity);
    o.insert(QStringLiteral("shipCountry"), shipCountry);
    o.insert(QStringLiteral("incoterms"), incoterms);
    o.insert(QStringLiteral("currency"), currency);
    o.insert(QStringLiteral("eurRate"), eurRate);
    o.insert(QStringLiteral("language"), language);
    o.insert(QStringLiteral("subject"), subject);
    o.insert(QStringLiteral("buyerReference"), buyerReference);
    o.insert(QStringLiteral("introText"), introText);
    o.insert(QStringLiteral("closingText"), closingText);
    o.insert(QStringLiteral("skontoPercent"), skontoPercent);
    o.insert(QStringLiteral("skontoDays"), skontoDays);
    o.insert(QStringLiteral("realEstateNotice"), realEstateNotice);
    o.insert(QStringLiteral("customerId"), static_cast<double>(customerId));
    o.insert(QStringLiteral("customer"), customer.toJson());
    o.insert(QStringLiteral("seller"), seller.toJson());
    QJsonArray arr;
    for (const InvoiceItem &it : items) arr.append(it.toJson());
    o.insert(QStringLiteral("items"), arr);
    o.insert(QStringLiteral("refInvoiceId"), static_cast<double>(refInvoiceId));
    o.insert(QStringLiteral("refNumber"), refNumber);
    o.insert(QStringLiteral("refDate"), refDate.toString(Qt::ISODate));
    return o;
}

Invoice Invoice::fromJson(const QJsonObject &o)
{
    Invoice c;
    c.number = o.value(QStringLiteral("number")).toString();
    c.kind = static_cast<InvoiceKind>(o.value(QStringLiteral("kind")).toInt());
    c.date = QDate::fromString(o.value(QStringLiteral("date")).toString(), Qt::ISODate);
    c.serviceFrom = QDate::fromString(o.value(QStringLiteral("serviceFrom")).toString(), Qt::ISODate);
    c.serviceTo = QDate::fromString(o.value(QStringLiteral("serviceTo")).toString(), Qt::ISODate);
    R_INT(paymentDays);
    c.payableFrom = QDate::fromString(o.value(QStringLiteral("payableFrom")).toString(), Qt::ISODate);
    c.tax = static_cast<TaxTreatment>(o.value(QStringLiteral("tax")).toInt());
    // Rechnungen aus Version 1.0 enthalten keine Leistungsart: als Dienstleistung behandeln
    c.supply = static_cast<SupplyType>(o.value(QStringLiteral("supply")).toInt(static_cast<int>(SupplyType::Services)));
    R_BOOL(shipTo); R_STR(shipName); R_STR(shipStreet); R_STR(shipZip); R_STR(shipCity); R_STR(shipCountry); R_STR(incoterms);
    R_STR(currency); R_DBL(eurRate); R_STR(language); R_STR(subject); R_STR(buyerReference);
    R_STR(introText); R_STR(closingText); R_DBL(skontoPercent); R_INT(skontoDays); R_BOOL(realEstateNotice);
    c.customerId = static_cast<qint64>(o.value(QStringLiteral("customerId")).toDouble());
    c.customer = Customer::fromJson(o.value(QStringLiteral("customer")).toObject());
    c.seller = CompanySettings::fromJson(o.value(QStringLiteral("seller")).toObject());
    const QJsonArray arr = o.value(QStringLiteral("items")).toArray();
    for (const QJsonValue &v : arr) c.items.append(InvoiceItem::fromJson(v.toObject()));
    c.refInvoiceId = static_cast<qint64>(o.value(QStringLiteral("refInvoiceId")).toDouble());
    R_STR(refNumber);
    c.refDate = QDate::fromString(o.value(QStringLiteral("refDate")).toString(), Qt::ISODate);
    if (!c.date.isValid()) c.date = QDate::currentDate();
    return c;
}
