#pragma once

#include <QDate>
#include <QString>

// Lizenzierung: offline prüfbare, an den Lizenznehmer gebundene Schlüssel (ECDSA P-256).
// Ohne gültige Lizenz: 30 Tage Testzeitraum, danach Lesemodus (vorhandene Rechnungen bleiben
// zugänglich – gesetzliche Aufbewahrungs- und Zugriffspflichten, § 147 AO, § 14b UStG).
namespace license {

constexpr int kTrialDays = 30;

enum class Edition { None = 0, Purchase = 1, Subscription = 2 };
enum class State { Licensed, Trial, Expired, SubscriptionExpired };

struct KeyInfo {
    bool valid = false;
    Edition edition = Edition::None;
    quint32 serial = 0;
    QDate validUntil;   // nur Abo
};

struct Status {
    State state = State::Trial;
    QString licensee;
    KeyInfo key;
    int trialDaysLeft = 0;
};

// Preise (Endpreise nach Preisangabenverordnung)
QString priceText();
QString purchaseContact();

QString normalizeName(const QString &name);
QString formatKey(const QString &key);
KeyInfo verify(const QString &name, const QString &key);

Status status();                       // erfordert geöffnete Datenbank
bool activate(const QString &name, const QString &key, QString *error);
bool canIssueInvoices();
QString statusText(const Status &s);
QString editionName(Edition e);

} // namespace license
