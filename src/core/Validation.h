#pragma once

#include "Models.h"
#include "TaxRules.h"

#include <QStringList>

struct ValidationResult {
    QStringList errors;    // verhindern das Festschreiben
    QStringList warnings;  // Hinweise, die bestätigt werden müssen
    QStringList infos;     // ergänzende Hinweise
    bool ok() const { return errors.isEmpty(); }
};

namespace validation {
// Prüft die Pflichtangaben nach § 14 Abs. 4 UStG, § 33 UStDV (Kleinbetragsrechnung),
// § 14a UStG (Sonderfälle), die Geschäftsbriefangaben (§ 37a HGB, § 35a GmbHG) sowie Leistungsort,
// Schwellenwerte, Fristen, Sanktionen und Länderregeln (taxrules).
ValidationResult checkInvoice(const Invoice &inv, const CompanySettings &seller, const taxrules::Volumes &volumes = {});
// Zusätzliche Pflichtfelder der E-Rechnung (EN 16931 / XRechnung 3.0)
ValidationResult checkEInvoice(const Invoice &inv, const CompanySettings &seller);
// Mindestangaben des Rechnungsstellers
ValidationResult checkCompany(const CompanySettings &c);
}