#pragma once

#include <QDate>
#include <QString>

// Formatting and small helpers. All monetary amounts are handled as integer cents
// to avoid floating point rounding errors (commercial rounding, half away from zero).
namespace fmt {

qint64 roundHalfUp(double value);

// "1.234,56 €" (de) or "€1,234.56" (en)
QString money(qint64 cents, const QString &currency, const QString &lang);
// "1.234,56" / "1,234.56" without currency
QString amount(qint64 cents, const QString &lang);
// "1234.56" machine readable (XML)
QString plainAmount(qint64 cents);
QString plainNumber(double value, int maxDecimals = 4);
QString quantity(double qty, const QString &lang);
QString percent(double rate, const QString &lang);
QString date(const QDate &d, const QString &lang);
QString currencySymbol(const QString &currency);

// Parses "1.234,56", "1234.56", "1 234,56 €" ... into cents. Returns false on error.
bool parseMoney(const QString &text, qint64 *cents);

// IBAN check (ISO 13616, mod 97). Accepts spaces.
bool isValidIban(const QString &iban);
QString formatIban(const QString &iban);
QString normalizeIban(const QString &iban);

// Very light syntactic check of an EU VAT id (country prefix + 2..12 alphanumerics).
bool looksLikeVatId(const QString &vatId);

// Replaces {YYYY} {YY} {MM} {DD} and {N...} (zero padded counter, width = number of N)
QString invoiceNumber(const QString &pattern, const QDate &date, int counter);

QString sanitizeFileName(const QString &name);

} // namespace fmt
