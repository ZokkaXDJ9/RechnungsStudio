#include "Format.h"

#include <QLocale>
#include <QRegularExpression>
#include <cmath>
#include <cstdlib>

namespace fmt {

qint64 roundHalfUp(double value)
{
    // small epsilon compensates binary representation errors (e.g. 2.675 -> 267.49999)
    if (value >= 0)
        return static_cast<qint64>(std::floor(value + 0.5 + 1e-7));
    return -static_cast<qint64>(std::floor(-value + 0.5 + 1e-7));
}

static QLocale localeFor(const QString &lang)
{
    return lang == QLatin1String("en") ? QLocale(QLocale::English, QLocale::UnitedKingdom)
                                       : QLocale(QLocale::German, QLocale::Germany);
}

QString currencySymbol(const QString &currency)
{
    if (currency == QLatin1String("EUR")) return QStringLiteral("€");
    if (currency == QLatin1String("USD")) return QStringLiteral("$");
    if (currency == QLatin1String("GBP")) return QStringLiteral("£");
    if (currency == QLatin1String("JPY")) return QStringLiteral("¥");
    return currency;
}

QString amount(qint64 cents, const QString &lang)
{
    QLocale loc = localeFor(lang);
    loc.setNumberOptions(QLocale::DefaultNumberOptions);
    return loc.toString(static_cast<double>(cents) / 100.0, 'f', 2);
}

QString money(qint64 cents, const QString &currency, const QString &lang)
{
    const QString sym = currencySymbol(currency);
    const QString num = amount(cents, lang);
    if (lang == QLatin1String("en") && sym.size() == 1)
        return (cents < 0 ? QStringLiteral("-") : QString()) + sym + amount(std::llabs(cents), lang);
    return num + QChar(0x00A0) + sym;
}

QString plainAmount(qint64 cents)
{
    const bool neg = cents < 0;
    const qint64 a = std::llabs(cents);
    return QStringLiteral("%1%2.%3").arg(neg ? QStringLiteral("-") : QString()).arg(a / 100).arg(a % 100, 2, 10, QLatin1Char('0'));
}

QString plainNumber(double value, int maxDecimals)
{
    QString s = QString::number(value, 'f', maxDecimals);
    if (s.contains(QLatin1Char('.'))) {
        while (s.endsWith(QLatin1Char('0'))) s.chop(1);
        if (s.endsWith(QLatin1Char('.'))) s.chop(1);
    }
    if (s == QLatin1String("-0")) s = QStringLiteral("0");
    return s;
}

QString quantity(double qty, const QString &lang)
{
    QLocale loc = localeFor(lang);
    QString s = loc.toString(qty, 'f', 3);
    const QChar dp = loc.decimalPoint().at(0);
    if (s.contains(dp)) {
        while (s.endsWith(QLatin1Char('0'))) s.chop(1);
        if (s.endsWith(dp)) s.chop(1);
    }
    return s;
}

QString percent(double rate, const QString &lang)
{
    return quantity(rate, lang) + QChar(0x00A0) + QLatin1Char('%');
}

QString date(const QDate &d, const QString &lang)
{
    if (!d.isValid()) return QString();
    return lang == QLatin1String("en") ? d.toString(QStringLiteral("dd/MM/yyyy"))
                                       : d.toString(QStringLiteral("dd.MM.yyyy"));
}

bool parseMoney(const QString &text, qint64 *cents)
{
    QString s = text;
    s.remove(QRegularExpression(QStringLiteral("[^0-9,.\\-]")));
    if (s.isEmpty()) return false;
    const int lastComma = s.lastIndexOf(QLatin1Char(','));
    const int lastDot = s.lastIndexOf(QLatin1Char('.'));
    if (lastComma > lastDot) {           // German: 1.234,56
        s.remove(QLatin1Char('.'));
        s.replace(QLatin1Char(','), QLatin1Char('.'));
    } else {                             // English: 1,234.56
        s.remove(QLatin1Char(','));
    }
    bool ok = false;
    const double v = s.toDouble(&ok);
    if (!ok) return false;
    *cents = roundHalfUp(v * 100.0);
    return true;
}

QString normalizeIban(const QString &iban)
{
    QString s = iban.toUpper();
    s.remove(QRegularExpression(QStringLiteral("[^A-Z0-9]")));
    return s;
}

bool isValidIban(const QString &ibanIn)
{
    const QString iban = normalizeIban(ibanIn);
    if (iban.size() < 15 || iban.size() > 34) return false;
    if (!iban.at(0).isLetter() || !iban.at(1).isLetter() || !iban.at(2).isDigit() || !iban.at(3).isDigit())
        return false;
    const QString rearranged = iban.mid(4) + iban.left(4);
    int rem = 0;
    for (const QChar c : rearranged) {
        if (c.isDigit()) {
            rem = (rem * 10 + c.digitValue()) % 97;
        } else if (c >= QLatin1Char('A') && c <= QLatin1Char('Z')) {
            const int v = c.unicode() - 'A' + 10;
            rem = (rem * 100 + v) % 97;
        } else {
            return false;
        }
    }
    return rem == 1;
}

QString formatIban(const QString &ibanIn)
{
    const QString iban = normalizeIban(ibanIn);
    QString out;
    for (int i = 0; i < iban.size(); ++i) {
        if (i > 0 && i % 4 == 0) out += QLatin1Char(' ');
        out += iban.at(i);
    }
    return out;
}

bool looksLikeVatId(const QString &vatId)
{
    static const QRegularExpression re(QStringLiteral("^[A-Z]{2}[0-9A-Z+*]{2,13}$"));
    QString s = vatId.toUpper();
    s.remove(QLatin1Char(' '));
    return re.match(s).hasMatch();
}

QString invoiceNumber(const QString &pattern, const QDate &d, int counter)
{
    QString s = pattern;
    s.replace(QStringLiteral("{YYYY}"), QString::number(d.year()));
    s.replace(QStringLiteral("{JJJJ}"), QString::number(d.year()));
    s.replace(QStringLiteral("{YY}"), QStringLiteral("%1").arg(d.year() % 100, 2, 10, QLatin1Char('0')));
    s.replace(QStringLiteral("{JJ}"), QStringLiteral("%1").arg(d.year() % 100, 2, 10, QLatin1Char('0')));
    s.replace(QStringLiteral("{MM}"), QStringLiteral("%1").arg(d.month(), 2, 10, QLatin1Char('0')));
    s.replace(QStringLiteral("{DD}"), QStringLiteral("%1").arg(d.day(), 2, 10, QLatin1Char('0')));
    static const QRegularExpression re(QStringLiteral("\\{(N+)\\}"));
    QRegularExpressionMatch m = re.match(s);
    if (m.hasMatch()) {
        const int width = static_cast<int>(m.capturedLength(1));
        s.replace(m.capturedStart(0), m.capturedLength(0), QStringLiteral("%1").arg(counter, width, 10, QLatin1Char('0')));
    } else {
        s += QString::number(counter);
    }
    return s;
}

QString sanitizeFileName(const QString &name)
{
    QString s = name;
    s.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    return s.trimmed();
}

} // namespace fmt
