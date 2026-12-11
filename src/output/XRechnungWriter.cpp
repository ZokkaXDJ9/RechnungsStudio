#include "XRechnungWriter.h"
#include "InvoiceRenderer.h"
#include "core/Countries.h"
#include "core/Format.h"

#include <QXmlStreamWriter>

namespace einvoice {

namespace {

class Cii
{
public:
    explicit Cii(QByteArray *out) : w(out) { w.setAutoFormatting(true); w.setAutoFormattingIndent(2); }

    void start(const char *name) { w.writeStartElement(QString::fromLatin1(name)); }
    void end() { w.writeEndElement(); }
    void el(const char *name, const QString &value)
    {
        if (!value.isEmpty()) w.writeTextElement(QString::fromLatin1(name), value);
    }
    void elAttr(const char *name, const char *attr, const QString &attrValue, const QString &value)
    {
        w.writeStartElement(QString::fromLatin1(name));
        w.writeAttribute(QString::fromLatin1(attr), attrValue);
        w.writeCharacters(value);
        w.writeEndElement();
    }
    void date(const char *outer, const QDate &d, const char *inner = "udt:DateTimeString")
    {
        start(outer);
        elAttr(inner, "format", QStringLiteral("102"), d.toString(QStringLiteral("yyyyMMdd")));
        end();
    }

    QXmlStreamWriter w;
};

QString exemptionCode(const QString &category)
{
    if (category == QLatin1String("AE")) return QStringLiteral("VATEX-EU-AE");
    if (category == QLatin1String("K")) return QStringLiteral("VATEX-EU-IC");
    if (category == QLatin1String("G")) return QStringLiteral("VATEX-EU-G");
    if (category == QLatin1String("O")) return QStringLiteral("VATEX-EU-O");
    return QString();
}

} // namespace

QByteArray generateCii(const Invoice &original, Profile profile)
{
    // Stornorechnungen werden als Gutschrift-Beleg (381) mit positiven Beträgen übertragen.
    Invoice inv = original;
    const bool creditNote = inv.kind == InvoiceKind::Cancellation;
    for (InvoiceItem &it : inv.items) {
        if (creditNote) it.quantity = -it.quantity;
        if (it.unitPriceCents < 0) { // Preise dürfen nicht negativ sein (BR-27)
            it.unitPriceCents = -it.unitPriceCents;
            it.quantity = -it.quantity;
        }
    }
    const Totals t = inv.totals();
    const CompanySettings &s = inv.seller;
    const Customer &c = inv.customer;
    const bool categoryO = inv.tax == TaxTreatment::NonTaxable;

    QByteArray out;
    Cii x(&out);
    x.w.writeStartDocument(QStringLiteral("1.0"));
    x.start("rsm:CrossIndustryInvoice");
    x.w.writeAttribute(QStringLiteral("xmlns:rsm"), QStringLiteral("urn:un:unece:uncefact:data:standard:CrossIndustryInvoice:100"));
    x.w.writeAttribute(QStringLiteral("xmlns:ram"), QStringLiteral("urn:un:unece:uncefact:data:standard:ReusableAggregateBusinessInformationEntity:100"));
    x.w.writeAttribute(QStringLiteral("xmlns:qdt"), QStringLiteral("urn:un:unece:uncefact:data:standard:QualifiedDataType:100"));
    x.w.writeAttribute(QStringLiteral("xmlns:udt"), QStringLiteral("urn:un:unece:uncefact:data:standard:UnqualifiedDataType:100"));

    // --- Kontext
    x.start("rsm:ExchangedDocumentContext");
    x.start("ram:BusinessProcessSpecifiedDocumentContextParameter");
    x.el("ram:ID", QStringLiteral("urn:fdc:peppol.eu:2017:poacc:billing:01:1.0"));
    x.end();
    x.start("ram:GuidelineSpecifiedDocumentContextParameter");
    x.el("ram:ID", profile == Profile::XRechnung
                       ? QStringLiteral("urn:cen.eu:en16931:2017#compliant#urn:xeinkauf.de:kosit:xrechnung_3.0")
                       : QStringLiteral("urn:cen.eu:en16931:2017"));
    x.end();
    x.end();

    // --- Kopf
    x.start("rsm:ExchangedDocument");
    x.el("ram:ID", inv.number);
    x.el("ram:TypeCode", creditNote ? QStringLiteral("381") : QStringLiteral("380"));
    x.date("ram:IssueDateTime", inv.date);
    const QString note = InvoiceRenderer::taxNote(inv, inv.language);
    if (!note.isEmpty()) {
        x.start("ram:IncludedNote");
        x.el("ram:Content", note);
        x.end();
    }
    if (!inv.subject.isEmpty()) {
        x.start("ram:IncludedNote");
        x.el("ram:Content", inv.subject);
        x.end();
    }
    QStringList reg;
    if (!s.registerCourt.isEmpty() || !s.registerNumber.isEmpty())
        reg << (s.registerCourt + QLatin1Char(' ') + s.registerNumber).trimmed();
    if (!s.managingDirectors.isEmpty()) reg << QStringLiteral("Geschäftsführung: ") + s.managingDirectors;
    if (!reg.isEmpty()) {
        x.start("ram:IncludedNote");
        x.el("ram:Content", reg.join(QStringLiteral(", ")));
        x.el("ram:SubjectCode", QStringLiteral("REG"));
        x.end();
    }
    x.end();

    x.start("rsm:SupplyChainTradeTransaction");

    // --- Positionen
    for (int i = 0; i < inv.items.size(); ++i) {
        const InvoiceItem &it = inv.items.at(i);
        const QString desc = it.description.trimmed();
        const QString name = desc.section(QLatin1Char('\n'), 0, 0).trimmed();
        const QString details = desc.section(QLatin1Char('\n'), 1).trimmed();
        const double rate = inv.chargesVat() ? it.vatRate : 0.0;
        const QString cat = inv.vatCategory(rate);

        x.start("ram:IncludedSupplyChainTradeLineItem");
        x.start("ram:AssociatedDocumentLineDocument");
        x.el("ram:LineID", QString::number(i + 1));
        x.end();
        x.start("ram:SpecifiedTradeProduct");
        x.el("ram:Name", name.isEmpty() ? QStringLiteral("-") : name);
        x.el("ram:Description", details);
        x.end();
        x.start("ram:SpecifiedLineTradeAgreement");
        x.start("ram:NetPriceProductTradePrice");
        x.el("ram:ChargeAmount", fmt::plainAmount(it.unitPriceCents));
        x.end();
        x.end();
        x.start("ram:SpecifiedLineTradeDelivery");
        x.elAttr("ram:BilledQuantity", "unitCode", countries::unitCode(it.unit), fmt::plainNumber(it.quantity, 4));
        x.end();
        x.start("ram:SpecifiedLineTradeSettlement");
        x.start("ram:ApplicableTradeTax");
        x.el("ram:TypeCode", QStringLiteral("VAT"));
        x.el("ram:CategoryCode", cat);
        if (cat != QLatin1String("O")) x.el("ram:RateApplicablePercent", fmt::plainNumber(rate, 2));
        x.end();
        x.start("ram:SpecifiedTradeSettlementLineMonetarySummation");
        x.el("ram:LineTotalAmount", fmt::plainAmount(it.netCents()));
        x.end();
        x.end();
        x.end();
    }

    // --- Vereinbarungen / Parteien
    x.start("ram:ApplicableHeaderTradeAgreement");
    QString buyerRef = c.leitwegId.trimmed();
    if (buyerRef.isEmpty()) buyerRef = inv.buyerReference.trimmed();
    if (buyerRef.isEmpty()) buyerRef = c.number.trimmed();
    if (buyerRef.isEmpty()) buyerRef = QStringLiteral("n/a");
    x.el("ram:BuyerReference", buyerRef);

    x.start("ram:SellerTradeParty");
    if (s.vatId.isEmpty() || categoryO) {
        // BR-CO-26: ohne USt-IdNr. ist eine Verkäuferkennung (BT-29) erforderlich
        x.el("ram:ID", !s.taxNumber.isEmpty() ? s.taxNumber
                                              : (!s.registerNumber.isEmpty() ? s.registerNumber : s.displayName()));
    }
    x.el("ram:Name", s.displayName());
    if (!s.registerNumber.isEmpty()) {
        x.start("ram:SpecifiedLegalOrganization");
        x.el("ram:ID", s.registerNumber);
        x.end();
    }
    x.start("ram:DefinedTradeContact");
    x.el("ram:PersonName", s.ownerName.isEmpty() ? s.displayName() : s.ownerName);
    if (!s.phone.isEmpty()) {
        x.start("ram:TelephoneUniversalCommunication");
        x.el("ram:CompleteNumber", s.phone);
        x.end();
    }
    if (!s.email.isEmpty()) {
        x.start("ram:EmailURIUniversalCommunication");
        x.el("ram:URIID", s.email);
        x.end();
    }
    x.end();
    x.start("ram:PostalTradeAddress");
    x.el("ram:PostcodeCode", s.zip);
    x.el("ram:LineOne", s.street);
    x.el("ram:LineTwo", s.addressExtra);
    x.el("ram:CityName", s.city);
    x.el("ram:CountryID", s.country);
    x.end();
    if (!s.email.isEmpty()) {
        x.start("ram:URIUniversalCommunication");
        x.elAttr("ram:URIID", "schemeID", QStringLiteral("EM"), s.email);
        x.end();
    }
    if (!s.vatId.isEmpty() && !categoryO) {
        x.start("ram:SpecifiedTaxRegistration");
        x.elAttr("ram:ID", "schemeID", QStringLiteral("VA"), s.vatId.toUpper().remove(QLatin1Char(' ')));
        x.end();
    }
    if (!s.taxNumber.isEmpty()) {
        x.start("ram:SpecifiedTaxRegistration");
        x.elAttr("ram:ID", "schemeID", QStringLiteral("FC"), s.taxNumber);
        x.end();
    }
    x.end(); // Seller

    x.start("ram:BuyerTradeParty");
    x.el("ram:ID", c.number);
    x.el("ram:Name", c.displayName());
    if (!c.company.isEmpty() && !c.contactPerson.isEmpty()) {
        x.start("ram:DefinedTradeContact");
        x.el("ram:PersonName", c.contactPerson);
        if (!c.phone.isEmpty()) {
            x.start("ram:TelephoneUniversalCommunication");
            x.el("ram:CompleteNumber", c.phone);
            x.end();
        }
        if (!c.email.isEmpty()) {
            x.start("ram:EmailURIUniversalCommunication");
            x.el("ram:URIID", c.email);
            x.end();
        }
        x.end();
    }
    x.start("ram:PostalTradeAddress");
    x.el("ram:PostcodeCode", c.zip);
    x.el("ram:LineOne", c.street);
    x.el("ram:LineTwo", c.addressExtra);
    x.el("ram:CityName", c.city);
    x.el("ram:CountryID", c.country);
    x.end();
    if (!c.email.isEmpty()) {
        x.start("ram:URIUniversalCommunication");
        x.elAttr("ram:URIID", "schemeID", QStringLiteral("EM"), c.email);
        x.end();
    }
    if (!c.vatId.isEmpty() && !categoryO) {
        x.start("ram:SpecifiedTaxRegistration");
        x.elAttr("ram:ID", "schemeID", QStringLiteral("VA"), c.vatId.toUpper().remove(QLatin1Char(' ')));
        x.end();
    }
    x.end(); // Buyer

    if (!c.leitwegId.trimmed().isEmpty() && !inv.buyerReference.trimmed().isEmpty()) {
        x.start("ram:BuyerOrderReferencedDocument");
        x.el("ram:IssuerAssignedID", inv.buyerReference.trimmed());
        x.end();
    }
    x.end(); // Agreement

    // --- Lieferung
    x.start("ram:ApplicableHeaderTradeDelivery");
    if (inv.shipTo) {
        // Lieferanschrift (BG-13)
        x.start("ram:ShipToTradeParty");
        x.el("ram:Name", inv.shipName.trimmed().isEmpty() ? c.displayName() : inv.shipName.trimmed());
        x.start("ram:PostalTradeAddress");
        x.el("ram:PostcodeCode", inv.shipZip);
        x.el("ram:LineOne", inv.shipStreet);
        x.el("ram:CityName", inv.shipCity);
        x.el("ram:CountryID", inv.shipCountry);
        x.end();
        x.end();
    } else if (inv.tax == TaxTreatment::IntraCommunity || inv.tax == TaxTreatment::Export) {
        x.start("ram:ShipToTradeParty");
        x.el("ram:Name", c.displayName());
        x.start("ram:PostalTradeAddress");
        x.el("ram:PostcodeCode", c.zip);
        x.el("ram:LineOne", c.street);
        x.el("ram:CityName", c.city);
        x.el("ram:CountryID", c.country);
        x.end();
        x.end();
    }
    if (!inv.hasServicePeriod() && inv.serviceFrom.isValid()) {
        x.start("ram:ActualDeliverySupplyChainEvent");
        x.date("ram:OccurrenceDateTime", inv.serviceFrom);
        x.end();
    }
    x.end();

    // --- Abrechnung
    x.start("ram:ApplicableHeaderTradeSettlement");
    x.el("ram:PaymentReference", inv.number);
    if (inv.currency != QLatin1String("EUR")) x.el("ram:TaxCurrencyCode", QStringLiteral("EUR"));
    x.el("ram:InvoiceCurrencyCode", inv.currency);

    x.start("ram:SpecifiedTradeSettlementPaymentMeans");
    if (!s.iban.isEmpty()) {
        x.el("ram:TypeCode", QStringLiteral("58"));
        x.el("ram:Information", QStringLiteral("SEPA-Überweisung"));
        x.start("ram:PayeePartyCreditorFinancialAccount");
        x.el("ram:IBANID", fmt::normalizeIban(s.iban));
        x.el("ram:AccountName", s.bankHolder.isEmpty() ? s.displayName() : s.bankHolder);
        x.end();
        if (!s.bic.isEmpty()) {
            x.start("ram:PayeeSpecifiedCreditorFinancialInstitution");
            x.el("ram:BICID", s.bic.toUpper().remove(QLatin1Char(' ')));
            x.end();
        }
    } else {
        x.el("ram:TypeCode", QStringLiteral("1"));
    }
    x.end();

    for (const TaxGroup &g : t.groups) {
        x.start("ram:ApplicableTradeTax");
        x.el("ram:CalculatedAmount", fmt::plainAmount(g.taxCents));
        x.el("ram:TypeCode", QStringLiteral("VAT"));
        if (g.category != QLatin1String("S") && g.category != QLatin1String("Z"))
            x.el("ram:ExemptionReason", note.isEmpty() ? QStringLiteral("Steuerbefreit") : note);
        x.el("ram:BasisAmount", fmt::plainAmount(g.baseCents));
        x.el("ram:CategoryCode", g.category);
        x.el("ram:ExemptionReasonCode", exemptionCode(g.category));
        // BR-DE-14 (XRechnung): Steuersatz in der Aufschlüsselung immer angeben, bei Kategorie O mit 0
        x.el("ram:RateApplicablePercent", fmt::plainNumber(g.category == QLatin1String("O") ? 0.0 : g.rate, 2));
        x.end();
    }

    if (inv.hasServicePeriod()) {
        x.start("ram:BillingSpecifiedPeriod");
        x.date("ram:StartDateTime", inv.serviceFrom);
        x.date("ram:EndDateTime", inv.serviceTo);
        x.end();
    }

    x.start("ram:SpecifiedTradePaymentTerms");
    QString terms;
    if (inv.payableFrom.isValid())
        terms = QStringLiteral("Zahlbar ab %1 ohne Abzug.").arg(fmt::date(inv.payableFrom, QStringLiteral("de")));
    else if (inv.paymentDays <= 0) terms = QStringLiteral("Zahlbar sofort ohne Abzug.");
    else terms = QStringLiteral("Zahlbar bis %1 ohne Abzug.").arg(fmt::date(inv.dueDate(), QStringLiteral("de")));
    if (inv.skontoPercent > 0 && inv.skontoDays > 0) {
        // XRechnung-Konvention für Skonto (Kapitel "Skonto" der KoSIT-Spezifikation)
        terms += QStringLiteral("\n#SKONTO#TAGE=%1#PROZENT=%2#\n")
                     .arg(inv.skontoDays)
                     .arg(QString::number(inv.skontoPercent, 'f', 2));
    }
    x.el("ram:Description", terms);
    if (const QDate due = inv.dueDate(); due.isValid()) x.date("ram:DueDateDateTime", due);
    x.end();

    x.start("ram:SpecifiedTradeSettlementHeaderMonetarySummation");
    x.el("ram:LineTotalAmount", fmt::plainAmount(t.netCents));
    x.el("ram:TaxBasisTotalAmount", fmt::plainAmount(t.netCents));
    x.elAttr("ram:TaxTotalAmount", "currencyID", inv.currency, fmt::plainAmount(t.taxCents));
    if (inv.currency != QLatin1String("EUR")) {
        const qint64 eur = inv.eurRate > 0 ? fmt::roundHalfUp(static_cast<double>(t.taxCents) / inv.eurRate) : 0;
        x.elAttr("ram:TaxTotalAmount", "currencyID", QStringLiteral("EUR"), fmt::plainAmount(eur));
    }
    x.el("ram:GrandTotalAmount", fmt::plainAmount(t.grossCents));
    x.el("ram:DuePayableAmount", fmt::plainAmount(t.grossCents));
    x.end();

    if (!inv.refNumber.isEmpty()) {
        x.start("ram:InvoiceReferencedDocument");
        x.el("ram:IssuerAssignedID", inv.refNumber);
        if (inv.refDate.isValid()) x.date("ram:FormattedIssueDateTime", inv.refDate, "qdt:DateTimeString");
        x.end();
    }
    x.end(); // Settlement

    x.end(); // Transaction
    x.end(); // root
    x.w.writeEndDocument();
    return out;
}

} // namespace einvoice
