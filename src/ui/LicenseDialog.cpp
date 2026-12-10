#include "LicenseDialog.h"
#include "core/Database.h"
#include "core/License.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

LicenseDialog::LicenseDialog(QWidget *parent) : QDialog(parent)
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
    m_key->setPlaceholderText(QStringLiteral("XXXXX-XXXXX-XXXXX-…"));
    m_key->setMaximumHeight(90);
    m_key->setTabChangesFocus(true);
    QFont mono(QStringLiteral("Consolas"));
    mono.setPointSize(10);
    m_key->setFont(mono);
    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Lizenznehmer"), m_name);
    form->addRow(QStringLiteral("Lizenzschlüssel"), m_key);

    auto *hint = new QLabel(QStringLiteral(
        "Ohne Lizenz kann RechnungsStudio 30 Tage uneingeschränkt getestet werden. Danach – oder wenn ein Abo "
        "abgelaufen ist – bleiben alle vorhandenen Rechnungen zugänglich: ansehen, drucken, exportieren, Zahlungen "
        "erfassen und Datensicherung. Neue Rechnungen und Stornorechnungen können erst wieder mit gültiger Lizenz "
        "festgeschrieben werden. Der Schlüssel ist an den Namen des Lizenznehmers gebunden; Groß-/Kleinschreibung und "
        "Leerzeichen spielen keine Rolle. Die Prüfung erfolgt offline."));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("QLabel { color: #5B6573; }"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Close);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Aktivieren"));
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Schließen"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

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
    QString err;
    if (!license::activate(m_name->text(), m_key->toPlainText(), &err)) {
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
