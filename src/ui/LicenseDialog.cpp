#include "LicenseDialog.h"
#include "core/Database.h"
#include "core/License.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

LicenseDialog::LicenseDialog(QWidget *parent)
    : LicenseDialog(QUrl(QStringLiteral("https://62.68.75.53/v1/redeem")), parent)
{
}

LicenseDialog::LicenseDialog(const QUrl &activationUrl, QWidget *parent)
    : QDialog(parent), m_network(new QNetworkAccessManager(this)), m_activationUrl(activationUrl)
{
    setWindowTitle(QStringLiteral("Lizenz"));
    resize(640, 560);
    m_status = new QLabel;
    m_status->setTextFormat(Qt::RichText);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("QLabel { background: #F3F5F8; border-radius: 6px; padding: 10px; }"));

    auto *prices = new QLabel(QStringLiteral(
        "<p><b>Preise</b></p>"
        "<table cellspacing='4'>"
        "<tr><td><b>Kauf</b></td><td>59,00 € einmalig</td><td style='color:#5B6573'>unbefristete Nutzung, alle künftigen Updates</td></tr>"
        "<tr><td><b>Abo</b></td><td>4,90 € pro Monat</td><td style='color:#5B6573'>monatlich kündbar, alle Updates</td></tr>"
        "</table>"
        "<p style='color:#5B6573'>Endpreise; eine gegebenenfalls anfallende Umsatzsteuer ist enthalten.</p>"
        "<p>Lizenz erwerben: <a href='mailto:leander.volprich@web.de'>leander.volprich@web.de</a> · "
        "<a href='https://zetalon-studios.com'>zetalon-studios.com</a></p>"));
    prices->setTextFormat(Qt::RichText);
    prices->setOpenExternalLinks(true);
    prices->setWordWrap(true);

    m_name = new QLineEdit;
    m_name->setPlaceholderText(QStringLiteral("Name des Lizenznehmers, wie mit dem Schlüssel mitgeteilt"));
    m_key = new QPlainTextEdit;
    m_key->setPlaceholderText(QStringLiteral("12345-67890-12345"));
    m_key->setMaximumHeight(90);
    m_key->setTabChangesFocus(true);
    QFont mono(QStringLiteral("Consolas"));
    mono.setPointSize(10);
    m_key->setFont(mono);
    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Lizenznehmer"), m_name);
    form->addRow(QStringLiteral("Aktivierungscode oder Lizenzschlüssel"), m_key);

    auto *hint = new QLabel(QStringLiteral(
        "Ohne Lizenz kann RechnungsStudio 30 Tage uneingeschränkt getestet werden. Danach – oder wenn ein Abo "
        "abgelaufen ist – bleiben alle vorhandenen Rechnungen zugänglich: ansehen, drucken, exportieren, Zahlungen "
        "erfassen und Datensicherung. Neue Rechnungen und Stornorechnungen können erst wieder mit gültiger Lizenz "
        "festgeschrieben werden. Der Schlüssel ist an den Namen des Lizenznehmers gebunden; Groß-/Kleinschreibung und "
        "Leerzeichen spielen keine Rolle. Bei einem 15-stelligen Code werden Lizenznehmer und Code bei der Aktivierung "
        "per HTTPS an den Lizenzserver gesendet. Die weitere Prüfung erfolgt offline."));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("QLabel { color: #5B6573; }"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Close);
    m_activate = buttons->button(QDialogButtonBox::Ok);
    m_activate->setText(QStringLiteral("Aktivieren"));
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Schließen"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(this, &QDialog::rejected, this, [this] {
        if (m_pending) m_pending->abort();
    });

    auto *v = new QVBoxLayout(this);
    v->addWidget(m_status);
    v->addWidget(prices);
    v->addLayout(form);
    v->addWidget(hint);
    v->addStretch(1);
    v->addWidget(buttons);
    refresh();
}

void LicenseDialog::refresh()
{
    const license::Status s = license::status();
    QString color = QStringLiteral("#1B7F3B");
    if (s.state == license::State::Trial) color = s.trialDaysLeft <= 7 ? QStringLiteral("#B54708") : QStringLiteral("#1D4ED8");
    if (s.state == license::State::Expired || s.state == license::State::SubscriptionExpired) color = QStringLiteral("#B42318");
    m_status->setText(QStringLiteral("<span style='font-size:11pt; color:%1'><b>%2</b></span>")
                          .arg(color, license::statusText(s).toHtmlEscaped()));
    if (m_name->text().isEmpty()) {
        const CompanySettings c = Database::instance().company();
        m_name->setText(!s.licensee.isEmpty() ? s.licensee : (!c.companyName.isEmpty() ? c.displayName() : c.ownerName));
    }
}

void LicenseDialog::accept()
{
    if (m_pending) return;
    const QString name = m_name->text().simplified();
    const QString entered = m_key->toPlainText();
    QString code = entered;
    code.removeIf([](QChar ch) { return ch.isSpace() || ch == QLatin1Char('-'); });
    static const QRegularExpression shortCode(QStringLiteral("\\A[0-9]{15}\\z"));
    if (shortCode.match(code).hasMatch()) {
        if (name.isEmpty() || name.size() > 256) {
            QMessageBox::warning(this, windowTitle(), QStringLiteral("Bitte den Namen des Lizenznehmers eingeben."));
            return;
        }
        redeem(name, code);
    } else {
        activateKey(name, entered);
    }
}

void LicenseDialog::redeem(const QString &name, const QString &code)
{
    if (!m_activationUrl.isValid() || m_activationUrl.scheme() != QLatin1String("https") ||
        m_activationUrl.host().isEmpty() || !m_activationUrl.userInfo().isEmpty()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Der Lizenzserver ist nicht korrekt eingerichtet."));
        return;
    }
    QNetworkRequest request(m_activationUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(10000);
    const QJsonObject data{{QStringLiteral("name"), name}, {QStringLiteral("code"), code}};
    auto *reply = m_network->post(request, QJsonDocument(data).toJson(QJsonDocument::Compact));
    m_pending = reply;
    m_activate->setEnabled(false);
    m_name->setEnabled(false);
    m_key->setEnabled(false);
    m_activate->setText(QStringLiteral("Aktivierung läuft…"));
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64 total) {
        if (received > 4096 || total > 4096) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, name] {
        reply->deleteLater();
        m_pending = nullptr;
        m_activate->setEnabled(true);
        m_name->setEnabled(true);
        m_key->setEnabled(true);
        m_activate->setText(QStringLiteral("Aktivieren"));
        if (!isVisible()) return;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200 && reply->error() == QNetworkReply::NoError) {
            const auto body = reply->read(4097);
            const auto key = QJsonDocument::fromJson(body).object().value(QStringLiteral("key")).toString();
            if (body.size() <= 4096 && !key.isEmpty() && key.size() <= 256) {
                activateKey(name, key);
                return;
            }
        }
        QString error = QStringLiteral("Der Lizenzserver ist derzeit nicht erreichbar. Bitte versuchen Sie es später erneut.");
        if (status == 404)
            error = QStringLiteral("Name und Aktivierungscode konnten nicht zugeordnet werden.");
        else if (status == 429)
            error = QStringLiteral("Zu viele Aktivierungsversuche. Bitte warten Sie eine Minute.");
        QMessageBox::warning(this, windowTitle(), error);
    });
}

void LicenseDialog::activateKey(const QString &name, const QString &key)
{
    QString err;
    if (!license::activate(name, key, &err)) {
        QMessageBox::warning(this, windowTitle(), err);
        return;
    }
    QMessageBox::information(this, windowTitle(), license::statusText(license::status()));
    QDialog::accept();
}

bool LicenseDialog::ensureCanIssue(QWidget *parent)
{
    if (license::canIssueInvoices()) return true;
    QMessageBox box(QMessageBox::Information, QStringLiteral("Lizenz erforderlich"),
                    QStringLiteral("<p><b>%1</b></p><p>Im Lesemodus können vorhandene Rechnungen angesehen, gedruckt und "
                                   "exportiert werden. Zum Festschreiben neuer Rechnungen wird eine gültige Lizenz benötigt.</p>")
                        .arg(license::statusText(license::status()).toHtmlEscaped()),
                    QMessageBox::NoButton, parent);
    QPushButton *enter = box.addButton(QStringLiteral("Lizenz eingeben…"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Abbrechen"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == enter) {
        LicenseDialog dlg(parent);
        dlg.exec();
    }
    return license::canIssueInvoices();
}
