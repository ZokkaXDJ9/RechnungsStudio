#include "SettingsPages.h"
#include "PreviewWidget.h"
#include "core/Countries.h"
#include "core/Database.h"
#include "core/Format.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QSplitter>
#include <QSvgRenderer>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QLabel *hint(const QString &text)
{
    auto *l = new QLabel(text);
    l->setWordWrap(true);
    l->setTextFormat(Qt::RichText);
    l->setOpenExternalLinks(true);
    l->setProperty("hint", true);
    l->setStyleSheet(QStringLiteral("color: #5B6573;"));
    return l;
}

QLineEdit *edit(const QString &placeholder = QString())
{
    auto *e = new QLineEdit;
    e->setPlaceholderText(placeholder);
    return e;
}

void fillCountries(QComboBox *c)
{
    for (const CountryInfo &ci : countries::all()) c->addItem(ci.nameDe + QStringLiteral(" (") + ci.code + QLatin1Char(')'), ci.code);
}

void selectData(QComboBox *c, const QVariant &v)
{
    const int i = c->findData(v);
    if (i >= 0) c->setCurrentIndex(i);
}

} // namespace

// =============================================================== CompanyPage

CompanyPage::CompanyPage(QWidget *parent) : SettingsPage(parent)
{
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_name = edit(QStringLiteral("z. B. Muster Design oder Max Mustermann"));
    m_legalForm = new QComboBox;
    m_legalForm->addItems(countries::legalForms());
    m_owner = edit(QStringLiteral("Vor- und Nachname (Inhaber/in bzw. Ansprechpartner/in)"));
    m_street = edit(QStringLiteral("Straße und Hausnummer"));
    m_extra = edit(QStringLiteral("optional, z. B. Gebäude, Etage"));
    m_zip = edit(QStringLiteral("PLZ"));
    m_zip->setMaximumWidth(110);
    m_city = edit(QStringLiteral("Ort"));
    auto *zipCity = new QHBoxLayout;
    zipCity->addWidget(m_zip);
    zipCity->addWidget(m_city, 1);
    m_country = new QComboBox;
    fillCountries(m_country);
    m_phone = edit(QStringLiteral("+49 30 1234567"));
    m_email = edit(QStringLiteral("rechnung@beispiel.de"));
    m_web = edit(QStringLiteral("www.beispiel.de"));

    form->addRow(QStringLiteral("Firmen-/Name *"), m_name);
    form->addRow(QStringLiteral("Rechtsform"), m_legalForm);
    form->addRow(QStringLiteral("Inhaber/in / Ansprechpartner"), m_owner);
    form->addRow(QStringLiteral("Straße, Nr. *"), m_street);
    form->addRow(QStringLiteral("Adresszusatz"), m_extra);
    form->addRow(QStringLiteral("PLZ, Ort *"), zipCity);
    form->addRow(QStringLiteral("Land"), m_country);
    form->addRow(QStringLiteral("Telefon"), m_phone);
    form->addRow(QStringLiteral("E-Mail"), m_email);
    form->addRow(QStringLiteral("Webseite"), m_web);

    auto *v = new QVBoxLayout(this);
    v->addLayout(form);
    v->addWidget(hint(QStringLiteral(
        "Nach <b>§ 14 Abs. 4 Nr. 1 UStG</b> muss jede Rechnung den vollständigen Namen und die vollständige Anschrift "
        "des leistenden Unternehmers enthalten. Bei Einzelunternehmen ist der Vor- und Zuname der Inhaberin/des Inhabers "
        "anzugeben. Telefon und E-Mail sind für E-Rechnungen (XRechnung/ZUGFeRD) erforderlich.")));
    v->addStretch(1);

    for (QLineEdit *e : {m_name, m_owner, m_street, m_extra, m_zip, m_city, m_phone, m_email, m_web})
        connect(e, &QLineEdit::textChanged, this, &SettingsPage::changed);
    connect(m_legalForm, &QComboBox::currentIndexChanged, this, &SettingsPage::changed);
    connect(m_country, &QComboBox::currentIndexChanged, this, &SettingsPage::changed);
}

QString CompanyPage::subtitle() const
{
    return QStringLiteral("Diese Angaben erscheinen als Absender im Briefkopf und in der Fußzeile jeder Rechnung.");
}

void CompanyPage::load(const CompanySettings &s)
{
    m_name->setText(s.companyName);
    m_legalForm->setCurrentText(s.legalForm);
    m_owner->setText(s.ownerName);
    m_street->setText(s.street);
    m_extra->setText(s.addressExtra);
    m_zip->setText(s.zip);
    m_city->setText(s.city);
    selectData(m_country, s.country);
    m_phone->setText(s.phone);
    m_email->setText(s.email);
    m_web->setText(s.website);
}

void CompanyPage::store(CompanySettings &s) const
{
    s.companyName = m_name->text().trimmed();
    s.legalForm = m_legalForm->currentText();
    s.ownerName = m_owner->text().trimmed();
    s.street = m_street->text().trimmed();
    s.addressExtra = m_extra->text().trimmed();
    s.zip = m_zip->text().trimmed();
    s.city = m_city->text().trimmed();
    s.country = m_country->currentData().toString();
    s.phone = m_phone->text().trimmed();
    s.email = m_email->text().trimmed();
    s.website = m_web->text().trimmed();
}

bool CompanyPage::validate(QString *error) const
{
    if (m_name->text().trimmed().isEmpty() || m_street->text().trimmed().isEmpty() || m_zip->text().trimmed().isEmpty() ||
        m_city->text().trimmed().isEmpty()) {
        *error = QStringLiteral("Bitte Name sowie vollständige Anschrift (Straße, PLZ, Ort) angeben – "
                                "diese Angaben sind Pflicht auf jeder Rechnung (§ 14 Abs. 4 Nr. 1 UStG).");
        return false;
    }
    const QString l = m_legalForm->currentText();
    if ((l == QLatin1String("Einzelunternehmen") || l == QLatin1String("Freiberufler") || l == QLatin1String("e.K.")) &&
        m_owner->text().trimmed().isEmpty()) {
        *error = QStringLiteral("Bitte den Vor- und Nachnamen der Inhaberin/des Inhabers angeben.");
        return false;
    }
    const QString mail = m_email->text().trimmed();
    if (!mail.isEmpty() && !mail.contains(QLatin1Char('@'))) {
        *error = QStringLiteral("Die E-Mail-Adresse ist ungültig.");
        return false;
    }
    return true;
}

// =============================================================== TaxPage

TaxPage::TaxPage(QWidget *parent) : SettingsPage(parent)
{
    auto *v = new QVBoxLayout(this);

    auto *taxBox = new QGroupBox(QStringLiteral("Umsatzsteuer"));
    auto *tf = new QFormLayout(taxBox);
    m_small = new QCheckBox(QStringLiteral("Ich bin Kleinunternehmer/in nach § 19 UStG (keine Umsatzsteuer ausweisen)"));
    m_taxNo = edit(QStringLiteral("z. B. 12/345/67890"));
    m_vatId = edit(QStringLiteral("z. B. DE123456789"));
    m_rate = new QComboBox;
    m_rate->addItem(QStringLiteral("19 % (Regelsteuersatz)"), 19.0);
    m_rate->addItem(QStringLiteral("7 % (ermäßigt)"), 7.0);
    m_rate->addItem(QStringLiteral("0 %"), 0.0);
    tf->addRow(m_small);
    tf->addRow(QStringLiteral("Steuernummer"), m_taxNo);
    tf->addRow(QStringLiteral("USt-IdNr."), m_vatId);
    tf->addRow(QStringLiteral("Standard-Steuersatz"), m_rate);
    tf->addRow(hint(QStringLiteral(
        "Pflicht ist die <b>Steuernummer oder die USt-IdNr.</b> (§ 14 Abs. 4 Nr. 2 UStG). Für Geschäfte mit "
        "EU-Unternehmen (Reverse Charge, innergemeinschaftliche Lieferung) ist die USt-IdNr. zwingend. "
        "Kleinunternehmer dürfen keine Umsatzsteuer ausweisen, sonst wird sie nach § 14c UStG geschuldet; "
        "auf der Rechnung erscheint automatisch der Hinweis auf § 19 UStG.")));
    v->addWidget(taxBox);

    auto *regBox = new QGroupBox(QStringLiteral("Handelsregister / Geschäftsbriefangaben"));
    auto *rf = new QFormLayout(regBox);
    m_court = edit(QStringLiteral("z. B. Amtsgericht München"));
    m_regNo = edit(QStringLiteral("z. B. HRB 123456"));
    m_directors = edit(QStringLiteral("Vor- und Nachnamen, durch Komma getrennt"));
    rf->addRow(QStringLiteral("Registergericht"), m_court);
    rf->addRow(QStringLiteral("Registernummer"), m_regNo);
    rf->addRow(QStringLiteral("Geschäftsführung / Vorstand"), m_directors);
    m_registerHint = hint(QString());
    rf->addRow(m_registerHint);
    v->addWidget(regBox);
    v->addStretch(1);

    connect(m_small, &QCheckBox::toggled, this, [this] { updateState(); emit changed(); });
    for (QLineEdit *e : {m_taxNo, m_vatId, m_court, m_regNo, m_directors})
        connect(e, &QLineEdit::textChanged, this, &SettingsPage::changed);
    connect(m_rate, &QComboBox::currentIndexChanged, this, &SettingsPage::changed);
    updateState();
}

QString TaxPage::subtitle() const
{
    return QStringLiteral("Steuerliche Angaben und – je nach Rechtsform – Pflichtangaben auf Geschäftsbriefen.");
}

void TaxPage::setLegalForm(const QString &form)
{
    m_legalForm = form;
    updateState();
}

void TaxPage::updateState()
{
    m_rate->setEnabled(!m_small->isChecked());
    CompanySettings tmp;
    tmp.legalForm = m_legalForm;
    if (tmp.needsRegisterInfo())
        m_registerHint->setText(QStringLiteral(
            "Für die Rechtsform <b>%1</b> sind Registergericht und Registernummer auf allen Geschäftsbriefen und Rechnungen "
            "Pflicht (§ 37a HGB, § 125a HGB, § 35a GmbHG, § 80 AktG). Bei Kapitalgesellschaften zusätzlich alle "
            "Geschäftsführer/Vorstände.").arg(m_legalForm));
    else
        m_registerHint->setText(QStringLiteral(
            "Für Ihre Rechtsform sind keine Registerangaben erforderlich. Falls vorhanden, werden sie in der Fußzeile gedruckt."));
}

void TaxPage::load(const CompanySettings &s)
{
    m_small->setChecked(s.smallBusiness);
    m_taxNo->setText(s.taxNumber);
    m_vatId->setText(s.vatId);
    selectData(m_rate, s.defaultVatRate);
    m_court->setText(s.registerCourt);
    m_regNo->setText(s.registerNumber);
    m_directors->setText(s.managingDirectors);
    setLegalForm(s.legalForm);
}

void TaxPage::store(CompanySettings &s) const
{
    s.smallBusiness = m_small->isChecked();
    s.taxNumber = m_taxNo->text().trimmed();
    s.vatId = m_vatId->text().trimmed().toUpper().remove(QLatin1Char(' '));
    s.defaultVatRate = m_rate->currentData().toDouble();
    s.registerCourt = m_court->text().trimmed();
    s.registerNumber = m_regNo->text().trimmed();
    s.managingDirectors = m_directors->text().trimmed();
}

bool TaxPage::validate(QString *error) const
{
    if (m_taxNo->text().trimmed().isEmpty() && m_vatId->text().trimmed().isEmpty()) {
        *error = QStringLiteral("Bitte Steuernummer oder USt-IdNr. angeben (§ 14 Abs. 4 Nr. 2 UStG).");
        return false;
    }
    if (!m_vatId->text().trimmed().isEmpty() && !fmt::looksLikeVatId(m_vatId->text())) {
        *error = QStringLiteral("Die USt-IdNr. muss mit dem Länderkürzel beginnen, z. B. DE123456789.");
        return false;
    }
    return true;
}

// =============================================================== BankPage

BankPage::BankPage(QWidget *parent) : SettingsPage(parent)
{
    auto *form = new QFormLayout;
    m_holder = edit(QStringLiteral("leer = Firmenname"));
    m_iban = edit(QStringLiteral("DE00 0000 0000 0000 0000 00"));
    m_ibanState = new QLabel;
    m_bic = edit(QStringLiteral("optional"));
    m_bank = edit(QStringLiteral("Name der Bank"));
    m_giro = new QCheckBox(QStringLiteral("GiroCode (SEPA-QR-Code) auf Rechnungen drucken – Kunden zahlen per Scan mit der Banking-App"));
    auto *ibanRow = new QHBoxLayout;
    ibanRow->addWidget(m_iban, 1);
    ibanRow->addWidget(m_ibanState);
    form->addRow(QStringLiteral("Kontoinhaber"), m_holder);
    form->addRow(QStringLiteral("IBAN"), ibanRow);
    form->addRow(QStringLiteral("BIC"), m_bic);
    form->addRow(QStringLiteral("Bank"), m_bank);
    form->addRow(m_giro);
    auto *v = new QVBoxLayout(this);
    v->addLayout(form);
    v->addWidget(hint(QStringLiteral(
        "Die Bankverbindung ist keine gesetzliche Pflichtangabe, wird aber für Zahlungen und für E-Rechnungen "
        "(Zahlungsanweisungen, BR-DE-1) benötigt. Die IBAN wird anhand der Prüfziffer kontrolliert.")));
    v->addStretch(1);

    connect(m_iban, &QLineEdit::textChanged, this, [this](const QString &t) {
        if (t.trimmed().isEmpty()) m_ibanState->clear();
        else if (fmt::isValidIban(t)) m_ibanState->setText(QStringLiteral("<span style='color:#1B7F3B'>✔ gültig</span>"));
        else m_ibanState->setText(QStringLiteral("<span style='color:#B42318'>✖ ungültig</span>"));
        emit changed();
    });
    for (QLineEdit *e : {m_holder, m_bic, m_bank}) connect(e, &QLineEdit::textChanged, this, &SettingsPage::changed);
    connect(m_giro, &QCheckBox::toggled, this, &SettingsPage::changed);
}

QString BankPage::subtitle() const
{
    return QStringLiteral("Wohin sollen Ihre Kunden zahlen?");
}

void BankPage::load(const CompanySettings &s)
{
    m_holder->setText(s.bankHolder);
    m_iban->setText(fmt::formatIban(s.iban));
    m_bic->setText(s.bic);
    m_bank->setText(s.bankName);
    m_giro->setChecked(s.showGiroCode);
}

void BankPage::store(CompanySettings &s) const
{
    s.bankHolder = m_holder->text().trimmed();
    s.iban = fmt::normalizeIban(m_iban->text());
    s.bic = m_bic->text().trimmed().toUpper().remove(QLatin1Char(' '));
    s.bankName = m_bank->text().trimmed();
    s.showGiroCode = m_giro->isChecked();
}

bool BankPage::validate(QString *error) const
{
    if (!m_iban->text().trimmed().isEmpty() && !fmt::isValidIban(m_iban->text())) {
        *error = QStringLiteral("Die IBAN ist ungültig. Bitte prüfen Sie die Eingabe.");
        return false;
    }
    return true;
}

// =============================================================== InvoiceSettingsPage

InvoiceSettingsPage::InvoiceSettingsPage(QWidget *parent) : SettingsPage(parent)
{
    auto *v = new QVBoxLayout(this);
    auto *numBox = new QGroupBox(QStringLiteral("Rechnungsnummer"));
    auto *nf = new QFormLayout(numBox);
    m_pattern = edit(QStringLiteral("RE-{YYYY}-{NNNN}"));
    m_patternPreview = new QLabel;
    m_counter = new QSpinBox;
    m_counter->setRange(1, 99999999);
    m_reset = new QCheckBox(QStringLiteral("Zähler jedes Kalenderjahr neu bei 1 beginnen (nur sinnvoll mit {YYYY} im Muster)"));
    nf->addRow(QStringLiteral("Muster"), m_pattern);
    nf->addRow(QStringLiteral("Nächste laufende Nr."), m_counter);
    nf->addRow(QStringLiteral("Vorschau"), m_patternPreview);
    nf->addRow(m_reset);
    nf->addRow(hint(QStringLiteral(
        "Platzhalter: <b>{YYYY}</b> Jahr, <b>{YY}</b> Jahr zweistellig, <b>{MM}</b> Monat, <b>{NNNN}</b> fortlaufende "
        "Nummer (Anzahl N = Stellen). Die Nummer wird erst beim Festschreiben vergeben und ist garantiert einmalig "
        "(§ 14 Abs. 4 Nr. 4 UStG). Haben Sie bereits Rechnungen geschrieben, setzen Sie den Zähler entsprechend.")));
    v->addWidget(numBox);

    auto *payBox = new QGroupBox(QStringLiteral("Zahlung, Währung && Sprache"));
    auto *pf = new QFormLayout(payBox);
    m_days = new QSpinBox;
    m_days->setRange(0, 365);
    m_days->setSuffix(QStringLiteral(" Tage"));
    m_skonto = new QDoubleSpinBox;
    m_skonto->setRange(0, 20);
    m_skonto->setDecimals(2);
    m_skonto->setSuffix(QStringLiteral(" %"));
    m_skontoDays = new QSpinBox;
    m_skontoDays->setRange(0, 90);
    m_skontoDays->setSuffix(QStringLiteral(" Tage"));
    auto *skRow = new QHBoxLayout;
    skRow->addWidget(m_skonto);
    skRow->addWidget(new QLabel(QStringLiteral("bei Zahlung innerhalb von")));
    skRow->addWidget(m_skontoDays);
    skRow->addStretch(1);
    m_currency = new QComboBox;
    m_currency->addItems(countries::currencies());
    m_language = new QComboBox;
    m_language->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
    m_language->addItem(QStringLiteral("Englisch"), QStringLiteral("en"));
    m_supply = new QComboBox;
    for (const SupplyType type : {SupplyType::Goods, SupplyType::Services, SupplyType::Digital})
        m_supply->addItem(supplyTypeName(type), static_cast<int>(type));
    m_unit = new QComboBox;
    m_unit->setEditable(true);
    m_unit->addItems(countries::commonUnits());
    m_einvoice = new QComboBox;
    m_einvoice->addItem(QStringLiteral("ZUGFeRD-PDF (PDF/A-3 mit XML) + XRechnung-Datei – empfohlen"), 1);
    m_einvoice->addItem(QStringLiteral("PDF/A + separate XRechnung-Datei"), 2);
    m_einvoice->addItem(QStringLiteral("Nur PDF/A (keine E-Rechnung)"), 0);
    pf->addRow(QStringLiteral("Zahlungsziel"), m_days);
    pf->addRow(QStringLiteral("Skonto"), skRow);
    pf->addRow(QStringLiteral("Währung"), m_currency);
    pf->addRow(QStringLiteral("Rechnungssprache"), m_language);
    pf->addRow(QStringLiteral("Standard-Einheit"), m_unit);
    pf->addRow(QStringLiteral("Standard-Leistungsart"), m_supply);
    pf->addRow(QStringLiteral("E-Rechnung"), m_einvoice);
    pf->addRow(hint(QStringLiteral(
        "Seit 01.01.2025 müssen Unternehmen E-Rechnungen empfangen können. Ab 2027 (Vorjahresumsatz > 800.000 €) bzw. "
        "spätestens ab 2028 müssen inländische B2B-Rechnungen als E-Rechnung (EN 16931, z. B. XRechnung oder ZUGFeRD) "
        "ausgestellt werden (§ 14 Abs. 1 UStG, § 27 Abs. 38 UStG). Ausgenommen sind u. a. Kleinbetragsrechnungen bis 250 € "
        "und Rechnungen an Privatpersonen.")));
    v->addWidget(payBox);

    auto *textBox = new QGroupBox(QStringLiteral("Standardtexte"));
    auto *tl = new QVBoxLayout(textBox);
    m_textTabs = new QTabWidget;
    auto mk = [](QPlainTextEdit *&e) {
        e = new QPlainTextEdit;
        e->setMinimumHeight(64);
        e->setTabChangesFocus(true);
        return e;
    };
    auto *de = new QWidget;
    auto *def = new QFormLayout(de);
    def->addRow(QStringLiteral("Einleitung"), mk(m_intro));
    def->addRow(QStringLiteral("Schlusstext"), mk(m_closing));
    auto *en = new QWidget;
    auto *enf = new QFormLayout(en);
    enf->addRow(QStringLiteral("Einleitung"), mk(m_introEn));
    enf->addRow(QStringLiteral("Schlusstext"), mk(m_closingEn));
    m_textTabs->addTab(de, QStringLiteral("Deutsch"));
    m_textTabs->addTab(en, QStringLiteral("Englisch"));
    tl->addWidget(m_textTabs);
    v->addWidget(textBox);
    v->addStretch(1);

    connect(m_pattern, &QLineEdit::textChanged, this, &InvoiceSettingsPage::updatePreview);
    connect(m_counter, &QSpinBox::valueChanged, this, &InvoiceSettingsPage::updatePreview);
    for (QSpinBox *s : {m_days, m_skontoDays}) connect(s, &QSpinBox::valueChanged, this, &SettingsPage::changed);
    connect(m_skonto, &QDoubleSpinBox::valueChanged, this, &SettingsPage::changed);
    connect(m_language, &QComboBox::currentIndexChanged, this, [this] {
        m_textTabs->setCurrentIndex(m_language->currentData() == QStringLiteral("en") ? 1 : 0);
    });
    for (QComboBox *c : {m_currency, m_language, m_supply, m_einvoice})
        connect(c, &QComboBox::currentIndexChanged, this, &SettingsPage::changed);
    for (QPlainTextEdit *e : {m_intro, m_closing, m_introEn, m_closingEn})
        connect(e, &QPlainTextEdit::textChanged, this, &SettingsPage::changed);
}

QString InvoiceSettingsPage::subtitle() const
{
    return QStringLiteral("Nummernkreis, Zahlungsbedingungen, E-Rechnung und Standardtexte.");
}

void InvoiceSettingsPage::updatePreview()
{
    const QString p = m_pattern->text().trimmed().isEmpty() ? QStringLiteral("RE-{YYYY}-{NNNN}") : m_pattern->text().trimmed();
    m_patternPreview->setText(QStringLiteral("<b>%1</b>").arg(fmt::invoiceNumber(p, QDate::currentDate(), m_counter->value()).toHtmlEscaped()));
    emit changed();
}

int InvoiceSettingsPage::nextCounter() const { return m_counter->value(); }
void InvoiceSettingsPage::setNextCounter(int n) { m_counter->setValue(n); }

void InvoiceSettingsPage::load(const CompanySettings &s)
{
    m_pattern->setText(s.numberPattern);
    m_reset->setChecked(s.resetCounterYearly);
    m_days->setValue(s.paymentDays);
    m_skonto->setValue(s.skontoPercent);
    m_skontoDays->setValue(s.skontoDays);
    m_currency->setCurrentText(s.currency);
    selectData(m_language, s.language);
    m_supply->setCurrentIndex(qBound(0, s.defaultSupplyType, m_supply->count() - 1));
    m_unit->setCurrentText(s.defaultUnit);
    selectData(m_einvoice, s.eInvoiceMode);
    m_textTabs->setCurrentIndex(s.language == QLatin1String("en") ? 1 : 0);
    m_intro->setPlainText(s.introText);
    m_closing->setPlainText(s.closingText);
    m_introEn->setPlainText(s.introTextEn);
    m_closingEn->setPlainText(s.closingTextEn);
    updatePreview();
}

void InvoiceSettingsPage::store(CompanySettings &s) const
{
    s.numberPattern = m_pattern->text().trimmed().isEmpty() ? QStringLiteral("RE-{YYYY}-{NNNN}") : m_pattern->text().trimmed();
    s.resetCounterYearly = m_reset->isChecked();
    s.paymentDays = m_days->value();
    s.skontoPercent = m_skonto->value();
    s.skontoDays = m_skontoDays->value();
    s.currency = m_currency->currentText();
    s.language = m_language->currentData().toString();
    s.defaultSupplyType = m_supply->currentData().toInt();
    s.defaultUnit = m_unit->currentText().trimmed();
    s.eInvoiceMode = m_einvoice->currentData().toInt();
    s.introText = m_intro->toPlainText().trimmed();
    s.closingText = m_closing->toPlainText().trimmed();
    s.introTextEn = m_introEn->toPlainText().trimmed();
    s.closingTextEn = m_closingEn->toPlainText().trimmed();
}

bool InvoiceSettingsPage::validate(QString *error) const
{
    const QString p = m_pattern->text();
    if (!p.contains(QStringLiteral("{N"))) {
        *error = QStringLiteral("Das Nummernmuster muss einen Zähler-Platzhalter wie {NNNN} enthalten.");
        return false;
    }
    if (m_reset->isChecked() && !p.contains(QStringLiteral("{YY")) && !p.contains(QStringLiteral("{JJ"))) {
        *error = QStringLiteral("Bei jährlichem Zurücksetzen muss das Jahr ({YYYY} oder {YY}) Teil der Nummer sein, "
                                "sonst entstehen doppelte Rechnungsnummern.");
        return false;
    }
    if ((m_skonto->value() > 0) != (m_skontoDays->value() > 0)) {
        *error = QStringLiteral("Für Skonto bitte sowohl Prozentsatz als auch Frist angeben.");
        return false;
    }
    if (m_skontoDays->value() > m_days->value() && m_skonto->value() > 0) {
        *error = QStringLiteral("Die Skontofrist darf nicht länger als das Zahlungsziel sein.");
        return false;
    }
    return true;
}

// =============================================================== DesignPage

DesignPage::DesignPage(QWidget *parent) : SettingsPage(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto *split = new QSplitter(Qt::Horizontal);
    auto *left = new QWidget;
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 8, 0);

    auto *logoBox = new QGroupBox(QStringLiteral("Logo"));
    auto *lf = new QVBoxLayout(logoBox);
    m_logoThumb = new QLabel(QStringLiteral("Kein Logo gewählt"));
    m_logoThumb->setAlignment(Qt::AlignCenter);
    m_logoThumb->setMinimumHeight(90);
    m_logoThumb->setStyleSheet(QStringLiteral("QLabel { border: 1px dashed #B8C0CC; border-radius: 6px; background: white; color: #8A94A3; }"));
    auto *choose = new QPushButton(QStringLiteral("Logo auswählen…"));
    m_removeLogo = new QPushButton(QStringLiteral("Entfernen"));
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(choose);
    btnRow->addWidget(m_removeLogo);
    auto *lform = new QFormLayout;
    m_logoPos = new QComboBox;
    m_logoPos->addItem(QStringLiteral("Rechts"), 0);
    m_logoPos->addItem(QStringLiteral("Links"), 1);
    m_logoHeight = new QSpinBox;
    m_logoHeight->setRange(10, 32);
    m_logoHeight->setSuffix(QStringLiteral(" mm"));
    lform->addRow(QStringLiteral("Position"), m_logoPos);
    lform->addRow(QStringLiteral("Max. Höhe"), m_logoHeight);
    lf->addWidget(m_logoThumb);
    lf->addLayout(btnRow);
    lf->addLayout(lform);
    lv->addWidget(logoBox);

    auto *styleBox = new QGroupBox(QStringLiteral("Gestaltung"));
    auto *sf = new QFormLayout(styleBox);
    m_style = new QComboBox;
    m_style->addItem(QStringLiteral("Modern – farbige Akzente"), 0);
    m_style->addItem(QStringLiteral("Klassisch – Linien"), 1);
    m_style->addItem(QStringLiteral("Minimal – schlicht"), 2);
    m_colorBtn = new QPushButton;
    m_colorBtn->setMinimumWidth(120);
    auto *swatches = new QHBoxLayout;
    swatches->setSpacing(4);
    const QStringList presets = {QStringLiteral("#1F4E79"), QStringLiteral("#0F766E"), QStringLiteral("#7C2D12"),
                                 QStringLiteral("#6D28D9"), QStringLiteral("#B91C1C"), QStringLiteral("#374151"),
                                 QStringLiteral("#C2410C"), QStringLiteral("#15803D")};
    for (const QString &p : presets) {
        auto *b = new QPushButton;
        b->setFixedSize(22, 22);
        b->setToolTip(p);
        b->setStyleSheet(QStringLiteral("QPushButton { background: %1; border: 1px solid #FFFFFF; border-radius: 11px; }"
                                        "QPushButton:hover { border: 2px solid #111827; }").arg(p));
        connect(b, &QPushButton::clicked, this, [this, p] { setAccent(QColor(p)); });
        swatches->addWidget(b);
    }
    swatches->addStretch(1);
    m_font = new QFontComboBox;
    m_font->setFontFilters(QFontComboBox::ScalableFonts | QFontComboBox::ProportionalFonts);
    m_fold = new QCheckBox(QStringLiteral("Falz- und Lochmarken drucken (DIN 5008)"));
    m_sender = new QCheckBox(QStringLiteral("Absenderzeile über der Anschrift (für Fensterumschläge)"));
    sf->addRow(QStringLiteral("Vorlage"), m_style);
    sf->addRow(QStringLiteral("Akzentfarbe"), m_colorBtn);
    sf->addRow(QString(), swatches);
    sf->addRow(QStringLiteral("Schriftart"), m_font);
    sf->addRow(m_fold);
    sf->addRow(m_sender);
    lv->addWidget(styleBox);
    lv->addWidget(hint(QStringLiteral("Das Layout folgt DIN 5008 (Form B) und passt in Fensterumschläge DIN lang. "
                                      "Rechts sehen Sie eine Live-Vorschau mit Beispieldaten.")));
    lv->addStretch(1);

    m_preview = new PreviewWidget;
    m_preview->setMinimumHeight(520);
    split->addWidget(left);
    split->addWidget(m_preview);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({360, 520});
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->addWidget(split, 1);

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(50);
    connect(m_timer, &QTimer::timeout, this, &DesignPage::updatePreview);

    connect(choose, &QPushButton::clicked, this, &DesignPage::chooseLogo);
    connect(m_removeLogo, &QPushButton::clicked, this, [this] {
        m_logoFile.clear();
        m_logoThumb->setPixmap(QPixmap());
        m_logoThumb->setText(QStringLiteral("Kein Logo gewählt"));
        m_removeLogo->setEnabled(false);
        schedulePreview();
    });
    connect(m_colorBtn, &QPushButton::clicked, this, &DesignPage::chooseAccent);
    for (QComboBox *c : {m_logoPos, m_style}) connect(c, &QComboBox::currentIndexChanged, this, &DesignPage::schedulePreview);
    connect(m_logoHeight, &QSpinBox::valueChanged, this, &DesignPage::schedulePreview);
    connect(m_font, &QFontComboBox::currentFontChanged, this, &DesignPage::schedulePreview);
    connect(m_fold, &QCheckBox::toggled, this, &DesignPage::schedulePreview);
    connect(m_sender, &QCheckBox::toggled, this, &DesignPage::schedulePreview);
}

QString DesignPage::subtitle() const
{
    return QStringLiteral("Gestalten Sie Ihre Rechnungen – Logo, Farbe, Schrift und Vorlage.");
}

void DesignPage::chooseAccent()
{
    const QColor previous = m_accent;
    QColorDialog dialog(previous, this);
    dialog.setWindowTitle(QStringLiteral("Akzentfarbe wählen"));
    dialog.setOption(QColorDialog::DontUseNativeDialog);
    connect(&dialog, &QColorDialog::currentColorChanged, this, &DesignPage::setAccent);

    // Den Farbdialog links neben der Vorschau platzieren, soweit der Bildschirm Platz bietet.
    dialog.adjustSize();
    const QRect screenArea = screen()->availableGeometry();
    const QPoint previewOrigin = m_preview->mapToGlobal(QPoint(0, 0));
    const int maxX = qMax(screenArea.left(), screenArea.right() + 1 - dialog.width());
    const int maxY = qMax(screenArea.top(), screenArea.bottom() + 1 - dialog.height());
    dialog.move(qBound(screenArea.left(), previewOrigin.x() - dialog.width() - 8, maxX),
                qBound(screenArea.top(), previewOrigin.y(), maxY));

    setAccent(dialog.exec() == QDialog::Accepted ? dialog.selectedColor() : previous);
}

void DesignPage::setAccent(const QColor &c)
{
    if (!c.isValid() || c == m_accent) return;
    m_accent = c;
    const QString text = c.lightness() > 150 ? QStringLiteral("#111827") : QStringLiteral("#FFFFFF");
    m_colorBtn->setText(c.name().toUpper());
    m_colorBtn->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; border-radius: 4px; padding: 4px 10px; }")
                                  .arg(c.name(), text));
    schedulePreview();
}

static QPixmap logoThumb(const QString &file)
{
    if (file.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
        QSvgRenderer r(file);
        QSize s = r.defaultSize().scaled(240, 80, Qt::KeepAspectRatio);
        QPixmap pm(s);
        pm.fill(Qt::white);
        QPainter p(&pm);
        r.render(&p);
        return pm;
    }
    return QPixmap(file).scaled(240, 80, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

void DesignPage::chooseLogo()
{
    const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("Logo auswählen"), QString(),
                                                      QStringLiteral("Bilder (*.png *.jpg *.jpeg *.svg *.bmp *.gif)"));
    if (file.isEmpty()) return;
    QImageReader reader(file);
    if (!file.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) && !reader.canRead()) {
        QMessageBox::warning(this, QStringLiteral("Logo"), QStringLiteral("Die Bilddatei kann nicht gelesen werden."));
        return;
    }
    // Kopie im Datenverzeichnis ablegen; alte Kopien bleiben erhalten, da festgeschriebene Rechnungen darauf verweisen.
    const QString target = Database::dataDir() + QStringLiteral("/logo_") +
                           QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")) + QLatin1Char('.') +
                           QFileInfo(file).suffix().toLower();
    if (!QFile::copy(file, target)) {
        QMessageBox::warning(this, QStringLiteral("Logo"), QStringLiteral("Das Logo konnte nicht gespeichert werden."));
        return;
    }
    m_logoFile = target;
    m_logoThumb->setPixmap(logoThumb(target));
    m_removeLogo->setEnabled(true);
    schedulePreview();
}

void DesignPage::load(const CompanySettings &s)
{
    m_logoFile = s.logoFile;
    if (!m_logoFile.isEmpty() && QFile::exists(m_logoFile)) {
        m_logoThumb->setPixmap(logoThumb(m_logoFile));
        m_removeLogo->setEnabled(true);
    } else {
        m_logoFile.clear();
        m_removeLogo->setEnabled(false);
    }
    selectData(m_logoPos, s.logoPosition);
    m_logoHeight->setValue(s.logoHeightMm);
    selectData(m_style, s.style);
    m_font->setCurrentFont(QFont(s.fontFamily));
    m_fold->setChecked(s.foldMarks);
    m_sender->setChecked(s.showSenderLine);
    setAccent(s.accentColor);
}

void DesignPage::store(CompanySettings &s) const
{
    s.logoFile = m_logoFile;
    s.logoPosition = m_logoPos->currentData().toInt();
    s.logoHeightMm = m_logoHeight->value();
    s.style = m_style->currentData().toInt();
    s.fontFamily = m_font->currentFont().family();
    s.foldMarks = m_fold->isChecked();
    s.showSenderLine = m_sender->isChecked();
    s.accentColor = m_accent;
}

void DesignPage::activated()
{
    schedulePreview();
}

void DesignPage::schedulePreview()
{
    emit changed();
    // Während des Ziehens im Farbdialog regelmäßig die jeweils letzte Farbe anzeigen.
    if (!m_timer->isActive()) m_timer->start();
}

void DesignPage::updatePreview()
{
    if (!isVisible()) return;
    CompanySettings s = m_collect ? m_collect() : CompanySettings();
    store(s);
    if (s.companyName.isEmpty()) s.companyName = QStringLiteral("Ihr Unternehmen");
    m_preview->setInvoice(PreviewWidget::sampleInvoice(s));
}
