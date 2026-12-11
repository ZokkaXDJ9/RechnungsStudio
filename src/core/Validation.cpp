#include "Validation.h"
#include "Countries.h"
#include "Format.h"
#include "TaxRules.h"

#include <cstdlib>
namespace validation {

ValidationResult checkCompany(const CompanySettings &c)
{
    ValidationResult r;
    if (c.companyName.trimmed().isEmpty()) r.errors << QStringLiteral("Name bzw. Firmenname des Rechnungsstellers fehlt.");
    if (c.street.trimmed().isEmpty() || c.zip.trimmed().isEmpty() || c.city.trimmed().isEmpty())
        r.errors << QStringLiteral("Vollständige Anschrift des Rechnungsstellers fehlt (§ 14 Abs. 4 Nr. 1 UStG).");
    if (c.taxNumber.trimmed().isEmpty() && c.vatId.trimmed().isEmpty())
        r.errors << QStringLiteral("Steuernummer oder USt-IdNr. fehlt (§ 14 Abs. 4 Nr. 2 UStG).");
    if (!c.vatId.trimmed().isEmpty() && !fmt::looksLikeVatId(c.vatId))
        r.warnings << QStringLiteral("Die eigene USt-IdNr. hat ein ungewöhnliches Format (erwartet z. B. DE123456789).");
    if (!c.iban.trimmed().isEmpty() && !fmt::isValidIban(c.iban))
        r.errors << QStringLiteral("Die IBAN ist ungültig (Prüfziffer stimmt nicht).");
    if (c.needsRegisterInfo() && (c.registerCourt.trimmed().isEmpty() || c.registerNumber.trimmed().isEmpty()))
        r.warnings << QStringLiteral("Für die Rechtsform %1 sind Registergericht und Registernummer auf Geschäftsbriefen "
                                     "anzugeben (§ 37a HGB, § 35a GmbHG, § 80 AktG).").arg(c.legalForm);
    const QStringList kap = {QStringLiteral("GmbH"), QStringLiteral("UG (haftungsbeschränkt)"), QStringLiteral("AG"),
                             QStringLiteral("GmbH & Co. KG")};
    if (kap.contains(c.legalForm) && c.managingDirectors.trimmed().isEmpty())
        r.warnings << QStringLiteral("Bei %1 müssen alle Geschäftsführer bzw. Vorstände auf Geschäftsbriefen genannt werden.")
                          .arg(c.legalForm);
    if (c.country != QLatin1String("DE"))
        r.warnings << QStringLiteral("RechnungsStudio ist auf in Deutschland ansässige Unternehmen ausgelegt und prüft nach deutschem "
                                     "Umsatzsteuerrecht. Bei Sitz in einem anderen Land gelten dessen Regeln.");
    return r;
}

ValidationResult checkInvoice(const Invoice &inv, const CompanySettings &seller, const taxrules::Volumes &volumes)
{
    ValidationResult r = checkCompany(seller);
    const Totals t = inv.totals();
    const bool smallAmount = inv.currency == QLatin1String("EUR") && std::llabs(t.grossCents) <= 25000 &&
                             (inv.tax == TaxTreatment::Standard || inv.tax == TaxTreatment::SmallBusiness);

    if (smallAmount) {
        // Kleinbetragsrechnung (§ 33 UStDV): Empfänger und Steuernummer sind entbehrlich
        QStringList relaxed;
        for (const QString &e : r.errors)
            if (e.contains(QStringLiteral("Steuernummer"))) relaxed << e;
        for (const QString &e : relaxed) {
            r.errors.removeAll(e);
            r.warnings << e + QStringLiteral(" (Bei einer Kleinbetragsrechnung bis 250 € nicht zwingend.)");
        }
    }

    const Customer &c = inv.customer;
    const bool addressMissing = c.displayName().trimmed().isEmpty() || c.street.trimmed().isEmpty() ||
                                c.city.trimmed().isEmpty() || c.country.trimmed().isEmpty() ||
                                (c.country == QLatin1String("DE") && c.zip.trimmed().isEmpty());
    if (addressMissing) {
        const QString msg = QStringLiteral("Vollständiger Name und Anschrift des Leistungsempfängers fehlen (§ 14 Abs. 4 Nr. 1 UStG).");
        if (smallAmount) r.warnings << msg + QStringLiteral(" (Bei Kleinbetragsrechnung nicht zwingend.)");
        else r.errors << msg;
    }

    if (inv.items.isEmpty()) r.errors << QStringLiteral("Die Rechnung enthält keine Positionen.");
    for (int i = 0; i < inv.items.size(); ++i) {
        const InvoiceItem &it = inv.items.at(i);
        if (it.description.trimmed().isEmpty())
            r.errors << QStringLiteral("Position %1: Menge und handelsübliche Bezeichnung der Leistung fehlen (§ 14 Abs. 4 Nr. 5 UStG).").arg(i + 1);
        if (it.quantity == 0.0)
            r.errors << QStringLiteral("Position %1: Die Menge darf nicht 0 sein.").arg(i + 1);
        if (it.unitPriceCents < 0)
            r.warnings << QStringLiteral("Position %1: Negativer Einzelpreis – für Rabatte besser eine negative Menge verwenden.").arg(i + 1);
    }

    if (!inv.serviceFrom.isValid())
        r.errors << QStringLiteral("Zeitpunkt der Lieferung bzw. Leistung fehlt (§ 14 Abs. 4 Nr. 6 UStG).");
    if (!inv.date.isValid())
        r.errors << QStringLiteral("Das Ausstellungsdatum fehlt (§ 14 Abs. 4 Nr. 3 UStG).");
    if (inv.hasServicePeriod() && inv.serviceTo < inv.serviceFrom)
        r.errors << QStringLiteral("Das Ende des Leistungszeitraums liegt vor dessen Beginn.");
    if (inv.payableFrom.isValid()) {
        if (inv.skontoPercent > 0 && inv.skontoDays > 0 && inv.date.addDays(inv.skontoDays) < inv.payableFrom)
            r.errors << QStringLiteral("Die Skontofrist endet vor dem Datum „Zahlbar ab“.");
    } else if (inv.paymentDays < 0) {
        r.errors << QStringLiteral("Das Zahlungsziel darf nicht negativ sein.");
    }

    if (seller.smallBusiness && inv.tax == TaxTreatment::Standard && t.taxCents != 0)
        r.errors << QStringLiteral("Als Kleinunternehmer (§ 19 UStG) darf keine Umsatzsteuer ausgewiesen werden – sonst wird sie "
                                   "nach § 14c UStG geschuldet. Bitte steuerliche Behandlung „Kleinunternehmer“ wählen.");
    if (!seller.smallBusiness && inv.tax == TaxTreatment::SmallBusiness)
        r.errors << QStringLiteral("Die Kleinunternehmerregelung ist in den Einstellungen nicht aktiviert.");

    if (inv.shipTo && (inv.shipCity.trimmed().isEmpty() || inv.shipCountry.isEmpty()))
        r.errors << QStringLiteral("Abweichende Lieferanschrift: Ort und Land angeben.");

    // Leistungsort, Sonderfälle, Schwellenwerte, Fristen, Sanktionen und Länderregeln
    for (const taxrules::Notice &n : taxrules::analyze(inv, seller, volumes)) {
        if (n.severity == taxrules::Severity::Error) r.errors << n.text;
        else if (n.severity == taxrules::Severity::Warning) r.warnings << n.text;
        else r.infos << n.text;
    }
    for (const taxrules::Notice &n : taxrules::countryNotices(inv)) {
        if (n.severity == taxrules::Severity::Info) r.infos << n.text;
        else if (!r.warnings.contains(n.text)) r.warnings << n.text;
    }
    // E-Rechnung ist Pflicht: fehlende EN-16931-Angaben verhindern das Ausstellen
    if (taxrules::eInvoiceMandatory(inv, seller, volumes)) {
        const ValidationResult e = checkEInvoice(inv, seller);
        for (const QString &x : e.errors)
            r.errors << x + QStringLiteral(" (E-Rechnung ist für diese Rechnung Pflicht, § 14 Abs. 1 UStG.)");
    }
    if (inv.currency != QLatin1String("EUR") && t.taxCents != 0 && inv.eurRate <= 0.0)
        r.errors << QStringLiteral("Bei Fremdwährung muss der Umsatzsteuerbetrag auch in Euro angegeben werden – Umrechnungskurs fehlt.");

    if (inv.kind == InvoiceKind::Cancellation && inv.refNumber.isEmpty())
        r.errors << QStringLiteral("Stornorechnung ohne Bezug auf die ursprüngliche Rechnung.");

    if (inv.date > QDate::currentDate().addDays(1))
        r.warnings << QStringLiteral("Das Rechnungsdatum liegt in der Zukunft.");
    return r;
}

ValidationResult checkEInvoice(const Invoice &inv, const CompanySettings &seller)
{
    ValidationResult r;
    if (seller.email.trimmed().isEmpty())
        r.errors << QStringLiteral("E-Rechnung: E-Mail-Adresse des Rechnungsstellers fehlt (elektronische Adresse BT-34, Kontakt BT-43).");
    if (seller.phone.trimmed().isEmpty())
        r.errors << QStringLiteral("E-Rechnung: Telefonnummer des Rechnungsstellers fehlt (XRechnung BR-DE-6).");
    if (inv.customer.email.trimmed().isEmpty())
        r.errors << QStringLiteral("E-Rechnung: E-Mail-Adresse des Kunden fehlt (elektronische Adresse BT-49).");
    if (inv.customer.zip.trimmed().isEmpty() || inv.customer.city.trimmed().isEmpty())
        r.errors << QStringLiteral("E-Rechnung: PLZ und Ort des Kunden sind Pflicht (BR-DE-8/9).");
    if (seller.iban.trimmed().isEmpty())
        r.warnings << QStringLiteral("E-Rechnung: Keine IBAN hinterlegt – Zahlungsinformationen fehlen (BR-DE-1).");
    if (inv.tax == TaxTreatment::NonTaxable)
        r.warnings << QStringLiteral("E-Rechnung (Kategorie O): Die USt-IdNr. des Verkäufers wird nicht übertragen, nur die Steuernummer.");
    return r;
}

} // namespace validation
