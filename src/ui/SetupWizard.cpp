#include "SetupWizard.h"
#include "SettingsPages.h"
#include "LicenseDialog.h"
#include "core/Database.h"
#include "core/License.h"
#include "core/Validation.h"

#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <functional>

namespace {

class PageWrapper : public QWizardPage
{
public:
    PageWrapper(SettingsPage *page, std::function<void()> onInit) : m_page(page), m_onInit(std::move(onInit))
    {
        setTitle(page->title());
        setSubTitle(page->subtitle());
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        if (qobject_cast<DesignPage *>(page)) {
            v->addWidget(page, 1);
        } else {
            auto *scroll = new QScrollArea;
            scroll->setWidgetResizable(true);
            scroll->setFrameShape(QFrame::NoFrame);
            scroll->setWidget(page);
            v->addWidget(scroll);
        }
    }
    void initializePage() override
    {
        if (m_onInit) m_onInit();
        m_page->activated();
    }
    bool validatePage() override
    {
        QString err;
        if (!m_page->validate(&err)) {
            QMessageBox::warning(this, m_page->title(), err);
            return false;
        }
        return true;
    }

private:
    SettingsPage *m_page;
    std::function<void()> m_onInit;
};

class IntroPage : public QWizardPage
{
public:
    IntroPage()
    {
        setTitle(QStringLiteral("Willkommen bei RechnungsStudio"));
        setSubTitle(QStringLiteral("In wenigen Schritten richten Sie alles ein, was für rechtssichere Rechnungen nötig ist."));
        auto *l = new QLabel(QStringLiteral(
            "<p style='font-size:11pt'>Dieser Assistent fragt einmalig alle Angaben ab, die das Umsatzsteuergesetz und das "
            "Handelsrecht für Rechnungen vorschreiben. Alles wird gespeichert und automatisch auf jeder Rechnung "
            "wiederverwendet – Sie müssen nichts doppelt eingeben.</p>"
            "<ol style='font-size:10.5pt; line-height:150%'>"
            "<li><b>Unternehmen / Person</b> – Name, Anschrift, Kontakt</li>"
            "<li><b>Steuern &amp; Register</b> – Steuernummer / USt-IdNr., Kleinunternehmerregelung, Handelsregister</li>"
            "<li><b>Bankverbindung</b> – IBAN mit Prüfung, optional GiroCode</li>"
            "<li><b>Rechnungen</b> – Nummernkreis, Zahlungsziel, Skonto, E-Rechnung, Texte</li>"
            "<li><b>Design &amp; Logo</b> – Logo, Farben, Schrift, Vorlage mit Live-Vorschau</li>"
            "</ol>"
            "<p style='color:#5B6573'>Berücksichtigt werden u. a. § 14 und § 14a UStG (Pflichtangaben), § 19 UStG "
            "(Kleinunternehmer), § 13b UStG (Reverse Charge), § 33 UStDV (Kleinbetragsrechnung), § 14b UStG und GoBD "
            "(Aufbewahrung, Unveränderbarkeit), § 37a HGB / § 35a GmbHG (Geschäftsbriefe), die EU-Mehrwertsteuer-"
            "Systemrichtlinie 2006/112/EG sowie die E-Rechnungsnormen EN 16931 (XRechnung, ZUGFeRD).</p>"
            "<p style='color:#5B6573'>Rechnungsdaten bleiben lokal auf diesem Computer. Alle Angaben können später unter "
            "<i>Extras → Einstellungen</i> geändert werden.</p>"));
        l->setWordWrap(true);
        l->setTextFormat(Qt::RichText);
        auto *v = new QVBoxLayout(this);
        v->addWidget(l);
        v->addStretch(1);
    }
};

class FinishPage : public QWizardPage
{
public:
    explicit FinishPage(SetupWizard *wiz) : m_wiz(wiz)
    {
        setTitle(QStringLiteral("Fertig!"));
        setSubTitle(QStringLiteral("Prüfung Ihrer Angaben"));
        m_label = new QLabel;
        m_label->setWordWrap(true);
        m_label->setTextFormat(Qt::RichText);
        auto *v = new QVBoxLayout(this);
        v->addWidget(m_label);
        v->addStretch(1);
    }
    void initializePage() override
    {
        const CompanySettings s = m_wiz->collect();
        const ValidationResult r = validation::checkCompany(s);
        QString html = QStringLiteral("<p style='font-size:11pt'>Absender: <b>%1</b><br>%2, %3</p>")
                           .arg(s.displayName().toHtmlEscaped(), s.street.toHtmlEscaped(), s.zipCity().toHtmlEscaped());
        if (r.errors.isEmpty() && r.warnings.isEmpty())
            html += QStringLiteral("<p style='color:#1B7F3B; font-size:11pt'>✔ Alle Pflichtangaben sind vollständig.</p>");
        for (const QString &e : r.errors)
            html += QStringLiteral("<p style='color:#B42318'>✖ %1</p>").arg(e.toHtmlEscaped());
        for (const QString &w : r.warnings)
            html += QStringLiteral("<p style='color:#B54708'>⚠ %1</p>").arg(w.toHtmlEscaped());
        html += QStringLiteral("<p>Klicken Sie auf <b>Fertigstellen</b>, um die Einstellungen zu speichern und Ihre erste "
                               "Rechnung zu schreiben.</p>");
        m_label->setText(html);
    }

private:
    SetupWizard *m_wiz;
    QLabel *m_label;
};

class LicensePage : public QWizardPage
{
public:
    LicensePage()
    {
        setTitle(QStringLiteral("Lizenz"));
        auto *description = new QLabel(QStringLiteral(
            "RechnungsStudio kann 30 Tage getestet werden. Anschließend stehen vorhandene Rechnungen im Lesemodus "
            "weiterhin zur Verfügung.\n\n%1\n%2").arg(license::priceText(), license::purchaseContact()));
        description->setTextFormat(Qt::PlainText);
        description->setWordWrap(true);
        m_status = new QLabel;
        m_status->setTextFormat(Qt::PlainText);
        auto *activate = new QPushButton(QStringLiteral("Lizenz eingeben…"));
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(description);
        layout->addWidget(m_status);
        layout->addWidget(activate, 0, Qt::AlignLeft);
        layout->addStretch();
        connect(activate, &QPushButton::clicked, this, [this] {
            LicenseDialog dialog(this);
            dialog.exec();
            initializePage();
        });
    }

    void initializePage() override { m_status->setText(license::statusText(license::status())); }

private:
    QLabel *m_status;
};

} // namespace

SetupWizard::SetupWizard(QWidget *parent) : QWizard(parent)
{
    setWindowTitle(QStringLiteral("RechnungsStudio – Einrichtung"));
    setWizardStyle(QWizard::ModernStyle);
    setOption(QWizard::NoBackButtonOnStartPage, true);
    setOption(QWizard::HaveHelpButton, false);
    setButtonText(QWizard::NextButton, QStringLiteral("Weiter >"));
    setButtonText(QWizard::BackButton, QStringLiteral("< Zurück"));
    setButtonText(QWizard::FinishButton, QStringLiteral("Fertigstellen"));
    setButtonText(QWizard::CancelButton, QStringLiteral("Abbrechen"));
    resize(1100, 780);

    m_initial = Database::instance().company();
    m_company = new CompanyPage;
    m_tax = new TaxPage;
    m_bank = new BankPage;
    m_invoice = new InvoiceSettingsPage;
    m_design = new DesignPage;
    m_company->load(m_initial);
    m_tax->load(m_initial);
    m_bank->load(m_initial);
    m_invoice->load(m_initial);
    m_invoice->setNextCounter(Database::instance().nextCounter(QDate::currentDate()));
    m_design->load(m_initial);
    m_design->setCollector([this] { return collect(); });

    addPage(new IntroPage);
    addPage(new PageWrapper(m_company, nullptr));
    addPage(new PageWrapper(m_tax, [this] {
        CompanySettings s;
        m_company->store(s);
        m_tax->setLegalForm(s.legalForm);
    }));
    addPage(new PageWrapper(m_bank, nullptr));
    addPage(new PageWrapper(m_invoice, nullptr));
    addPage(new PageWrapper(m_design, nullptr));
    addPage(new LicensePage);
    addPage(new FinishPage(this));
}

CompanySettings SetupWizard::collect() const
{
    CompanySettings s = m_initial;
    m_company->store(s);
    m_tax->store(s);
    m_bank->store(s);
    m_invoice->store(s);
    m_design->store(s);
    return s;
}

void SetupWizard::accept()
{
    const CompanySettings s = collect();
    const ValidationResult r = validation::checkCompany(s);
    if (!r.ok()) {
        QMessageBox::warning(this, windowTitle(), r.errors.join(QLatin1Char('\n')));
        return;
    }
    Database &db = Database::instance();
    if (!db.saveCompany(s)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Die Firmeneinstellungen konnten nicht gespeichert werden."));
        return;
    }
    db.setNextCounter(m_invoice->nextCounter());
    db.setSetupDone(true);
    db.audit(QStringLiteral("Einrichtung abgeschlossen"), 0, s.displayName());
    QWizard::accept();
}
