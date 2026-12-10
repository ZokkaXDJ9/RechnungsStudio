#include "CustomerDialog.h"
#include "core/Countries.h"
#include "core/Format.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

CustomerDialog::CustomerDialog(const Customer &c, QWidget *parent) : QDialog(parent), m_c(c)
{
    setWindowTitle(c.id ? QStringLiteral("Kunde bearbeiten") : QStringLiteral("Neuer Kunde"));
    resize(560, 640);
    auto *form = new QFormLayout;
    m_business = new QRadioButton(QStringLiteral("Unternehmen (B2B)"));
    m_private = new QRadioButton(QStringLiteral("Privatperson (B2C)"));
    auto *grp = new QButtonGroup(this);
    grp->addButton(m_business);
    grp->addButton(m_private);
    auto *typeRow = new QHBoxLayout;
    typeRow->addWidget(m_business);
    typeRow->addWidget(m_private);
    typeRow->addStretch(1);
    m_number = new QLineEdit;
    m_number->setPlaceholderText(QStringLiteral("wird automatisch vergeben"));
    m_company = new QLineEdit;
    m_contact = new QLineEdit;
    m_street = new QLineEdit;
    m_extra = new QLineEdit;
    m_zip = new QLineEdit;
    m_zip->setMaximumWidth(110);
    m_city = new QLineEdit;
    auto *zc = new QHBoxLayout;
    zc->addWidget(m_zip);
    zc->addWidget(m_city, 1);
    m_country = new QComboBox;
    for (const CountryInfo &ci : countries::all()) m_country->addItem(ci.nameDe + QStringLiteral(" (") + ci.code + QLatin1Char(')'), ci.code);
    m_email = new QLineEdit;
    m_email->setPlaceholderText(QStringLiteral("für Rechnungsversand und E-Rechnung"));
    m_phone = new QLineEdit;
    m_vat = new QLineEdit;
    m_vat->setPlaceholderText(QStringLiteral("z. B. ATU12345678 – Pflicht bei Reverse Charge / EU-Lieferungen"));
    m_leitweg = new QLineEdit;
    m_leitweg->setPlaceholderText(QStringLiteral("nur bei öffentlichen Auftraggebern (XRechnung)"));
    m_language = new QComboBox;
    m_language->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
    m_language->addItem(QStringLiteral("Englisch"), QStringLiteral("en"));
    m_notes = new QPlainTextEdit;
    m_notes->setMaximumHeight(80);

    form->addRow(QStringLiteral("Kundentyp"), typeRow);
    form->addRow(QStringLiteral("Kundennummer"), m_number);
    form->addRow(QStringLiteral("Firma"), m_company);
    form->addRow(QStringLiteral("Ansprechpartner / Name"), m_contact);
    form->addRow(QStringLiteral("Straße, Nr. *"), m_street);
    form->addRow(QStringLiteral("Adresszusatz"), m_extra);
    form->addRow(QStringLiteral("PLZ, Ort *"), zc);
    form->addRow(QStringLiteral("Land"), m_country);
    form->addRow(QStringLiteral("E-Mail"), m_email);
    form->addRow(QStringLiteral("Telefon"), m_phone);
    form->addRow(QStringLiteral("USt-IdNr."), m_vat);
    form->addRow(QStringLiteral("Leitweg-ID"), m_leitweg);
    form->addRow(QStringLiteral("Rechnungssprache"), m_language);
    form->addRow(QStringLiteral("Notizen (intern)"), m_notes);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("Speichern"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Abbrechen"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *v = new QVBoxLayout(this);
    v->addLayout(form);
    auto *h = new QLabel(QStringLiteral("<span style='color:#5B6573'>Für Unternehmen ist der Firmenname, für Privatpersonen "
                                        "der vollständige Name anzugeben (§ 14 Abs. 4 Nr. 1 UStG).</span>"));
    h->setWordWrap(true);
    v->addWidget(h);
    v->addWidget(buttons);

    (c.business ? m_business : m_private)->setChecked(true);
    m_number->setText(c.number);
    m_company->setText(c.company);
    m_contact->setText(c.contactPerson);
    m_street->setText(c.street);
    m_extra->setText(c.addressExtra);
    m_zip->setText(c.zip);
    m_city->setText(c.city);
    const int ci = m_country->findData(c.country);
    if (ci >= 0) m_country->setCurrentIndex(ci);
    m_email->setText(c.email);
    m_phone->setText(c.phone);
    m_vat->setText(c.vatId);
    m_leitweg->setText(c.leitwegId);
    m_language->setCurrentIndex(qMax(0, m_language->findData(c.language)));
    m_notes->setPlainText(c.notes);

    auto updateType = [this] {
        const bool b = m_business->isChecked();
        m_company->setEnabled(b);
        m_vat->setEnabled(b);
        m_leitweg->setEnabled(b);
    };
    connect(m_business, &QRadioButton::toggled, this, updateType);
    updateType();
}

Customer CustomerDialog::customer() const
{
    Customer c = m_c;
    c.business = m_business->isChecked();
    c.number = m_number->text().trimmed();
    c.company = c.business ? m_company->text().trimmed() : QString();
    c.contactPerson = m_contact->text().trimmed();
    c.street = m_street->text().trimmed();
    c.addressExtra = m_extra->text().trimmed();
    c.zip = m_zip->text().trimmed();
    c.city = m_city->text().trimmed();
    c.country = m_country->currentData().toString();
    c.email = m_email->text().trimmed();
    c.phone = m_phone->text().trimmed();
    c.vatId = c.business ? m_vat->text().trimmed().toUpper().remove(QLatin1Char(' ')) : QString();
    c.leitwegId = c.business ? m_leitweg->text().trimmed() : QString();
    c.language = m_language->currentData().toString();
    c.notes = m_notes->toPlainText();
    return c;
}

void CustomerDialog::accept()
{
    const Customer c = customer();
    if (c.displayName().isEmpty()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Bitte Firma oder Namen angeben."));
        return;
    }
    if (c.street.isEmpty() || c.zip.isEmpty() || c.city.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Bitte die vollständige Anschrift angeben (Pflichtangabe auf Rechnungen)."));
        return;
    }
    if (!c.vatId.isEmpty() && !fmt::looksLikeVatId(c.vatId)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Die USt-IdNr. muss mit dem Länderkürzel beginnen (z. B. FR12345678901)."));
        return;
    }
    if (!c.email.isEmpty() && !c.email.contains(QLatin1Char('@'))) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Die E-Mail-Adresse ist ungültig."));
        return;
    }
    QDialog::accept();
}

// =================================================================== ArticleDialog

ArticleDialog::ArticleDialog(const Article &a, QWidget *parent) : QDialog(parent), m_a(a)
{
    setWindowTitle(a.id ? QStringLiteral("Artikel / Leistung bearbeiten") : QStringLiteral("Neuer Artikel / Leistung"));
    resize(520, 380);
    auto *form = new QFormLayout;
    m_number = new QLineEdit(a.number);
    m_number->setPlaceholderText(QStringLiteral("optional"));
    m_desc = new QPlainTextEdit(a.description);
    m_desc->setPlaceholderText(QStringLiteral("Erste Zeile = Bezeichnung, weitere Zeilen = Beschreibung"));
    m_unit = new QComboBox;
    m_unit->setEditable(true);
    m_unit->addItems(countries::commonUnits());
    m_unit->setCurrentText(a.unit);
    m_price = new QDoubleSpinBox;
    m_price->setRange(-1e9, 1e9);
    m_price->setDecimals(2);
    m_price->setGroupSeparatorShown(true);
    m_price->setValue(a.priceCents / 100.0);
    m_vat = new QComboBox;
    m_vat->addItem(QStringLiteral("19 %"), 19.0);
    m_vat->addItem(QStringLiteral("7 %"), 7.0);
    m_vat->addItem(QStringLiteral("0 %"), 0.0);
    m_vat->setCurrentIndex(qMax(0, m_vat->findData(a.vatRate)));
    form->addRow(QStringLiteral("Artikelnummer"), m_number);
    form->addRow(QStringLiteral("Bezeichnung *"), m_desc);
    form->addRow(QStringLiteral("Einheit"), m_unit);
    form->addRow(QStringLiteral("Einzelpreis (netto)"), m_price);
    form->addRow(QStringLiteral("USt-Satz"), m_vat);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("Speichern"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Abbrechen"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *v = new QVBoxLayout(this);
    v->addLayout(form);
    v->addWidget(buttons);
}

Article ArticleDialog::article() const
{
    Article a = m_a;
    a.number = m_number->text().trimmed();
    a.description = m_desc->toPlainText().trimmed();
    a.unit = m_unit->currentText().trimmed();
    a.priceCents = fmt::roundHalfUp(m_price->value() * 100.0);
    a.vatRate = m_vat->currentData().toDouble();
    return a;
}

void ArticleDialog::accept()
{
    if (m_desc->toPlainText().trimmed().isEmpty()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Bitte eine Bezeichnung angeben."));
        return;
    }
    QDialog::accept();
}
