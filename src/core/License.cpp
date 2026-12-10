#include "License.h"
#include "Database.h"
#include "LicensePublicKey.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QtEndian>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

namespace license {

namespace {

const QLatin1String kAlphabet("0123456789ABCDEFGHJKMNPQRSTVWXYZ"); // Crockford Base32
constexpr int kKeyBytes = 1 + 1 + 4 + 2 + 64;
const QDate kEpoch(2020, 1, 1);

QString normalizeKey(const QString &key)
{
    QString out;
    for (QChar c : key.toUpper()) {
        if (c == QLatin1Char('O')) c = QLatin1Char('0');
        else if (c == QLatin1Char('I') || c == QLatin1Char('L')) c = QLatin1Char('1');
        if (c.isLetterOrNumber()) out += c;
    }
    return out;
}

QByteArray decodeBase32(const QString &s)
{
    QByteArray out;
    quint32 buffer = 0;
    int bits = 0;
    for (QChar c : s) {
        const int v = kAlphabet.indexOf(c);
        if (v < 0) return QByteArray();
        buffer = (buffer << 5) | quint32(v);
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            out.append(char((buffer >> bits) & 0xFF));
        }
        buffer &= (1u << bits) - 1;
    }
    return out;
}

bool verifySignature(const QByteArray &hash, const QByteArray &signature)
{
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) == 0) {
        if (BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, const_cast<PUCHAR>(kLicensePublicKey),
                                sizeof(kLicensePublicKey), 0) == 0) {
            ok = BCryptVerifySignature(key, nullptr, reinterpret_cast<PUCHAR>(const_cast<char *>(hash.constData())),
                                       ULONG(hash.size()),
                                       reinterpret_cast<PUCHAR>(const_cast<char *>(signature.constData())),
                                       ULONG(signature.size()), 0) == 0;
            BCryptDestroyKey(key);
        }
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    return ok;
}

QSettings &registry()
{
    static QSettings s(QStringLiteral("HKEY_CURRENT_USER\\Software\\RechnungsStudio"), QSettings::NativeFormat);
    return s;
}

// Beginn des Testzeitraums: frühester bekannter Wert aus Datenbank und Registry
QDate trialStart()
{
    Database &db = Database::instance();
    const QDate fromDb = QDate::fromString(db.value(QStringLiteral("trial_start")), Qt::ISODate);
    const QDate fromReg = QDate::fromString(registry().value(QStringLiteral("TrialStart")).toString(), Qt::ISODate);
    QDate start = QDate::currentDate();
    if (fromDb.isValid() && fromDb < start) start = fromDb;
    if (fromReg.isValid() && fromReg < start) start = fromReg;
    if (fromDb != start) db.setValue(QStringLiteral("trial_start"), start.toString(Qt::ISODate));
    if (fromReg != start) registry().setValue(QStringLiteral("TrialStart"), start.toString(Qt::ISODate));
    return start;
}

// Schutz gegen Zurückstellen der Systemuhr
QDate effectiveToday()
{
    Database &db = Database::instance();
    QDate today = QDate::currentDate();
    const QDate lastSeen = QDate::fromString(db.value(QStringLiteral("license_last_seen")), Qt::ISODate);
    if (lastSeen.isValid() && lastSeen > today) today = lastSeen;
    else db.setValue(QStringLiteral("license_last_seen"), today.toString(Qt::ISODate));
    return today;
}

} // namespace

QString priceText()
{
    return QStringLiteral("Kauf: 59,00 € einmalig – unbefristete Nutzung inklusive aller künftigen Updates\n"
                          "Abo: 4,90 € pro Monat – monatlich kündbar, inklusive aller Updates\n"
                          "Endpreise; eine gegebenenfalls anfallende Umsatzsteuer ist enthalten.");
}

QString purchaseContact()
{
    return QStringLiteral("leander.volprich@web.de · zetalon-studios.com");
}

QString editionName(Edition e)
{
    switch (e) {
    case Edition::Purchase: return QStringLiteral("Kauflizenz");
    case Edition::Subscription: return QStringLiteral("Abo-Lizenz");
    case Edition::None: break;
    }
    return QString();
}

QString normalizeName(const QString &name)
{
    return name.normalized(QString::NormalizationForm_C).simplified().toLower();
}

QString formatKey(const QString &key)
{
    const QString k = normalizeKey(key);
    QStringList parts;
    for (int i = 0; i < k.size(); i += 5) parts << k.mid(i, 5);
    return parts.join(QLatin1Char('-'));
}

KeyInfo verify(const QString &name, const QString &key)
{
    KeyInfo info;
    const QString n = normalizeName(name);
    if (n.isEmpty()) return info;
    const QByteArray raw = decodeBase32(normalizeKey(key));
    if (raw.size() != kKeyBytes || raw.at(0) != 1) return info;
    const int edition = static_cast<unsigned char>(raw.at(1));
    if (edition != 1 && edition != 2) return info;
    const quint32 serial = qFromBigEndian<quint32>(raw.constData() + 2);
    const quint16 expiryDays = qFromBigEndian<quint16>(raw.constData() + 6);
    if ((edition == 2) != (expiryDays != 0)) return info;
    const QDate until = expiryDays ? kEpoch.addDays(expiryDays) : QDate();
    const QString message = QStringLiteral("RechnungsStudio-Lizenz-v1\n") + n + QLatin1Char('\n') + QString::number(serial) +
                            QLatin1Char('\n') + QString::number(edition) + QLatin1Char('\n') +
                            (until.isValid() ? until.toString(Qt::ISODate) : QStringLiteral("-"));
    const QByteArray hash = QCryptographicHash::hash(message.toUtf8(), QCryptographicHash::Sha256);
    if (!verifySignature(hash, raw.mid(8, 64))) return info;
    info.valid = true;
    info.edition = static_cast<Edition>(edition);
    info.serial = serial;
    info.validUntil = until;
    return info;
}

Status status()
{
    Status s;
    Database &db = Database::instance();
    const QDate today = effectiveToday();
    const QJsonObject activation = QJsonDocument::fromJson(db.value(QStringLiteral("license_activation")).toUtf8()).object();
    const QString name = activation.value(QStringLiteral("name")).toString(db.value(QStringLiteral("license_name")));
    const QString key = activation.value(QStringLiteral("key")).toString(db.value(QStringLiteral("license_key")));
    if (!key.isEmpty()) {
        s.key = verify(name, key);
        if (s.key.valid) {
            s.licensee = name;
            if (s.key.edition == Edition::Purchase || today <= s.key.validUntil) {
                s.state = State::Licensed;
                return s;
            }
            s.state = State::SubscriptionExpired;
            return s;
        }
    }
    s.trialDaysLeft = kTrialDays - int(trialStart().daysTo(today));
    s.state = s.trialDaysLeft > 0 ? State::Trial : State::Expired;
    return s;
}

bool activate(const QString &name, const QString &key, QString *error)
{
    const KeyInfo info = verify(name, key);
    if (!info.valid) {
        if (error)
            *error = QStringLiteral("Der Lizenzschlüssel ist ungültig oder gehört zu einem anderen Lizenznehmer. Bitte "
                                    "Namen und Schlüssel genau so eingeben, wie sie Ihnen mitgeteilt wurden.");
        return false;
    }
    if (info.edition == Edition::Subscription && info.validUntil < effectiveToday()) {
        if (error)
            *error = QStringLiteral("Dieser Abo-Schlüssel ist am %1 abgelaufen. Bitte verwenden Sie den Schlüssel für "
                                    "den aktuellen Abrechnungszeitraum.")
                         .arg(info.validUntil.toString(QStringLiteral("dd.MM.yyyy")));
        return false;
    }
    Database &db = Database::instance();
    const QJsonObject activation{{QStringLiteral("name"), name.simplified()}, {QStringLiteral("key"), formatKey(key)}};
    if (!db.setValue(QStringLiteral("license_activation"), QString::fromUtf8(QJsonDocument(activation).toJson(QJsonDocument::Compact)))) {
        if (error) *error = QStringLiteral("Die Lizenz konnte nicht gespeichert werden.");
        return false;
    }
    return true;
}

bool canIssueInvoices()
{
    const State st = status().state;
    return st == State::Licensed || st == State::Trial;
}

QString statusText(const Status &s)
{
    switch (s.state) {
    case State::Licensed:
        if (s.key.edition == Edition::Subscription)
            return QStringLiteral("Abo-Lizenz für %1 (Nr. %2), gültig bis %3")
                .arg(s.licensee, QString::number(s.key.serial), s.key.validUntil.toString(QStringLiteral("dd.MM.yyyy")));
        return QStringLiteral("Kauflizenz für %1 (Nr. %2), unbefristet").arg(s.licensee, QString::number(s.key.serial));
    case State::Trial:
        return QStringLiteral("Testversion – noch %1 %2").arg(s.trialDaysLeft).arg(s.trialDaysLeft == 1 ? QStringLiteral("Tag") : QStringLiteral("Tage"));
    case State::Expired:
        return QStringLiteral("Testzeitraum abgelaufen – Lesemodus");
    case State::SubscriptionExpired:
        return QStringLiteral("Abo-Lizenz abgelaufen am %1 – Lesemodus").arg(s.key.validUntil.toString(QStringLiteral("dd.MM.yyyy")));
    }
    return QString();
}

} // namespace license
