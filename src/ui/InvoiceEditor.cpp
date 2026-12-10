#include "InvoiceEditor.h"
#include "CustomerDialog.h"
#include "LicenseDialog.h"
#include "PreviewWidget.h"
#include "core/Countries.h"
#include "core/Database.h"
#include "core/Format.h"
#include "core/Validation.h"
#include "output/Exporter.h"
#include "output/InvoiceRenderer.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QCryptographicHash>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QApplication>
#include <cstdlib>
#include <functional>

namespace {

enum Col { ColPos = 0, ColDesc, ColQty, ColUnit, ColPrice, ColVat, ColTotal, ColCount };

class DescDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        auto *e = new QPlainTextEdit(parent);
        e->setTabChangesFocus(true);
        e->setPlaceholderText(QStringLiteral("Bezeichnung (1. Zeile) – Details in weiteren Zeilen"));
        return e;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        static_cast<QPlainTextEdit *>(editor)->setPlainText(index.data(Qt::EditRole).toString());
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
    {
        model->setData(index, static_cast<QPlainTextEdit *>(editor)->toPlainText().trimmed(), Qt::EditRole);
    }
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        QRect r = option.rect;
        r.setHeight(qMax(r.height(), 96));
        editor->setGeometry(r);
    }
};

class NumberDelegate : public QStyledItemDelegate
{
public:
    NumberDelegate(int decimals, bool money, QObject *parent) : QStyledItemDelegate(parent), m_dec(decimals), m_money(money) {}
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        auto *s = new QDoubleSpinBox(parent);
        s->setDecimals(m_dec);
        s->setRange(-1e9, 1e9);
        s->setGroupSeparatorShown(true);
        s->setButtonSymbols(QAbstractSpinBox::NoButtons);
        s->setAlignment(Qt::AlignRight);
        return s;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        auto *s = static_cast<QDoubleSpinBox *>(editor);
        s->setValue(index.data(Qt::EditRole).toDouble());
        s->selectAll();
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
    {
        auto *s = static_cast<QDoubleSpinBox *>(editor);
        s->interpretText();
        model->setData(index, s->value(), Qt::EditRole);
    }
    QString displayText(const QVariant &value, const QLocale &) const override
    {
        const double v = value.toDouble();
        if (m_money) return fmt::amount(fmt::roundHalfUp(v * 100.0), QStringLiteral("de"));
        return fmt::quantity(v, QStringLiteral("de"));
    }

private:
    int m_dec;
    bool m_money;
};

class ComboDelegate : public QStyledItemDelegate
{
public:
    // vat: Steuersätze aus rates() (z. B. Sätze des Bestimmungslandes bei OSS), sonst Einheiten
    ComboDelegate(bool vat, std::function<QList<double>()> rates, QObject *parent)
        : QStyledItemDelegate(parent), m_vat(vat), m_rates(std::move(rates)) {}
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        auto *c = new QComboBox(parent);
        c->setEditable(true);
        if (m_vat) {
            for (double r : m_rates()) c->addItem(fmt::percent(r, QStringLiteral("de")), r);
        } else {
            c->addItems(countries::commonUnits());
        }
        return c;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        auto *c = static_cast<QComboBox *>(editor);
        if (m_vat) {
            const double v = index.data(Qt::EditRole).toDouble();
            const int i = c->findData(v);
            if (i >= 0) c->setCurrentIndex(i);
            else c->setCurrentText(fmt::percent(v, QStringLiteral("de")));
        } else {
            c->setCurrentText(index.data(Qt::EditRole).toString());
        }
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
    {
        auto *c = static_cast<QComboBox *>(editor);
        if (!m_vat) {
            model->setData(index, c->currentText().trimmed(), Qt::EditRole);
            return;
        }
        QString t = c->currentText();
        t.remove(QLatin1Char('%')).replace(QLatin1Char(','), QLatin1Char('.'));
        bool ok = false;
        const double v = t.trimmed().toDouble(&ok);
        if (ok && v >= 0 && v < 100) model->setData(index, v, Qt::EditRole);
    }
    QString displayText(const QVariant &value, const QLocale &) const override
    {
        if (m_vat) return fmt::percent(value.toDouble(), QStringLiteral("de"));
        return value.toString();
    }

private:
    bool m_vat;
    std::function<QList<double>()> m_rates;
};

QList<Article> pickArticles(QWidget *parent)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QStringLiteral("Artikel / Leistungen übernehmen"));
    dlg.resize(720, 480);
    auto *filter = new QLineEdit;
    filter->setPlaceholderText(QStringLiteral("Suchen…"));
    auto *table = new QTableWidget;
    table->setColumnCount(5);
    table->setHorizontalHeaderLabels({QStringLiteral("Nr."), QStringLiteral("Bezeichnung"), QStringLiteral("Einheit"),
                                      QStringLiteral("Preis netto"), QStringLiteral("USt")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    const QList<Article> all = Database::instance().articles();
    table->setRowCount(all.size());
    for (int r = 0; r < all.size(); ++r) {
        const Article &a = all[r];
        table->setItem(r, 0, new QTableWidgetItem(a.number));
        table->setItem(r, 1, new QTableWidgetItem(a.description.section(QLatin1Char('\n'), 0, 0)));
        table->setItem(r, 2, new QTableWidgetItem(a.unit));
        auto *p = new QTableWidgetItem(fmt::money(a.priceCents, QStringLiteral("EUR"), QStringLiteral("de")));
        p->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        table->setItem(r, 3, p);
        table->setItem(r, 4, new QTableWidgetItem(fmt::percent(a.vatRate, QStringLiteral("de"))));
    }
    QObject::connect(filter, &QLineEdit::textChanged, table, [table](const QString &t) {
        for (int r = 0; r < table->rowCount(); ++r) {
            bool match = t.isEmpty();
            for (int c = 0; c < 2 && !match; ++c)
                match = table->item(r, c)->text().contains(t, Qt::CaseInsensitive);
            table->setRowHidden(r, !match);
        }
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Übernehmen"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Abbrechen"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(table, &QTableWidget::cellDoubleClicked, &dlg, &QDialog::accept);
    auto *v = new QVBoxLayout(&dlg);
    v->addWidget(filter);
    v->addWidget(table);
    if (all.isEmpty())
        v->addWidget(new QLabel(QStringLiteral("Noch keine Artikel angelegt. Tipp: Positionen lassen sich im Rechnungseditor "
                                               "über „Als Artikel speichern“ übernehmen.")));
    v->addWidget(buttons);
    QList<Article> result;
    if (dlg.exec() != QDialog::Accepted) return result;
    for (const QModelIndex &idx : table->selectionModel()->selectedRows()) result << all.at(idx.row());
    return result;
}

} // namespace

// ============================================================================

InvoiceEditor::InvoiceEditor(const Invoice &inv, QWidget *parent) : QDialog(parent), m_inv(inv)
{
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    m_readOnly = m_inv.isFinal();
    m_company = Database::instance().company();
    m_volumeYear = m_inv.supplyDate().year();
    m_volumes = Database::instance().volumesFor(m_inv.supplyDate(), m_inv.id);
    if (!m_readOnly) {
        m_inv.seller = m_company; // Entwürfe verwenden stets die aktuellen Stammdaten
        if (m_inv.customerId > 0) {
            const Customer c = Database::instance().customer(m_inv.customerId);
            if (c.id) m_inv.customer = c;
        }
        if (m_inv.id == 0 && m_inv.items.isEmpty()) {
            // Neue Rechnung mit Standardwerten und einer leeren Position
            m_inv.language = m_inv.customerId > 0 ? m_inv.customer.language : m_company.language;
            m_inv.currency = m_company.currency;
            m_inv.paymentDays = m_company.paymentDays;
            m_inv.skontoPercent = m_company.skontoPercent;
            m_inv.skontoDays = m_company.skontoDays;
            m_inv.tax = m_company.smallBusiness ? TaxTreatment::SmallBusiness : TaxTreatment::Standard;
            m_inv.supply = static_cast<SupplyType>(qBound(0, m_company.defaultSupplyType, 2));
            m_inv.introText = m_inv.language == QLatin1String("en") ? m_company.introTextEn : m_company.introText;
            m_inv.closingText = m_inv.language == QLatin1String("en") ? m_company.closingTextEn : m_company.closingText;
            InvoiceItem it;
            it.description.clear();
            it.quantity = 1;
            it.unit = m_company.defaultUnit;
            it.unitPriceCents = 0;
            it.vatRate = m_company.defaultVatRate;
            m_inv.items << it;
        }
    }

    QString title;
    if (m_readOnly) title = InvoiceRenderer::title(m_inv) + QLatin1Char(' ') + m_inv.number + QStringLiteral(" (festgeschrieben)");
    else title = m_inv.id ? QStringLiteral("Rechnungsentwurf bearbeiten") : QStringLiteral("Neue Rechnung");
    setWindowTitle(title);
    resize(1500, 920);

    auto *left = new QWidget;
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 6, 0);
    m_formArea = new QWidget;
    auto *fv = new QVBoxLayout(m_formArea);
    fv->setContentsMargins(0, 0, 0, 0);
    fv->addWidget(buildForm());
    fv->addWidget(buildShipping());
    fv->addWidget(buildItems(), 1);
    fv->addWidget(buildTexts());
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(m_formArea);
    lv->addWidget(scroll, 1);
    lv->addWidget(buildChecks());

    m_totals = new QLabel;
    m_totals->setTextFormat(Qt::RichText);
    m_totals->setAlignment(Qt::AlignRight);
    m_totals->setStyleSheet(QStringLiteral("QLabel { background: #F3F5F8; border-radius: 6px; padding: 8px 12px; font-size: 10.5pt; }"));
    lv->addWidget(m_totals);

    // Aktionen
    auto *bar = new QHBoxLayout;
    auto *close = new QPushButton(QStringLiteral("Schließen"));
    auto *previewBtn = new QPushButton(QStringLiteral("Druckvorschau"));
    auto *print = new QPushButton(QStringLiteral("Drucken…"));
    auto *pdf = new QPushButton(QStringLiteral("PDF speichern…"));
    connect(close, &QPushButton::clicked, this, &InvoiceEditor::reject);
    connect(previewBtn, &QPushButton::clicked, this, [this] { collect(); exporter::preview(m_inv, this); });
    connect(print, &QPushButton::clicked, this, [this] { collect(); exporter::print(m_inv, this); });
    connect(pdf, &QPushButton::clicked, this, [this] { collect(); savePdfAs(m_inv, this); });
    bar->addWidget(close);
    bar->addStretch(1);
    bar->addWidget(previewBtn);
    bar->addWidget(print);
    bar->addWidget(pdf);
    if (m_readOnly) {
        auto *xml = new QPushButton(QStringLiteral("E-Rechnung (XML) speichern…"));
        connect(xml, &QPushButton::clicked, this, [this] { saveXmlAs(m_inv, this); });
        bar->addWidget(xml);
    } else {
        auto *save = new QPushButton(QStringLiteral("Entwurf speichern"));
        auto *fin = new QPushButton(QStringLiteral("Festschreiben && ausstellen…"));
        fin->setProperty("primary", true);
        fin->setDefault(false);
        save->setAutoDefault(false);
        fin->setAutoDefault(false);
        connect(save, &QPushButton::clicked, this, [this] { saveDraft(false); });
        connect(fin, &QPushButton::clicked, this, &InvoiceEditor::finalizeInvoice);
        bar->addWidget(save);
        bar->addWidget(fin);
    }
    for (QPushButton *b : {close, previewBtn, print, pdf}) b->setAutoDefault(false);
    lv->addLayout(bar);

    m_preview = new PreviewWidget;
    auto *split = new QSplitter(Qt::Horizontal);
    split->addWidget(left);
    split->addWidget(m_preview);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    split->setSizes({940, 560});
    auto *v = new QVBoxLayout(this);
    v->addWidget(split);

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(120);
    connect(m_timer, &QTimer::timeout, this, [this] {
        collect();
        if (!m_taxManual && !m_readOnly && taxrules::suggest(m_inv, m_company, m_volumes) != m_inv.tax) {
            suggestTax();
            updateState();
        }
        m_preview->setInvoice(m_inv);
        updateChecks();
        destinationChanged();
    });

    loadToUi();
    if (!m_readOnly && m_inv.id == 0 && m_inv.customerId > 0) suggestTax();
    updateChecks();
    if (m_readOnly) {
        for (QWidget *w : m_formArea->findChildren<QWidget *>()) {
            if (qobject_cast<QLineEdit *>(w)) static_cast<QLineEdit *>(w)->setReadOnly(true);
            else if (qobject_cast<QPlainTextEdit *>(w)) static_cast<QPlainTextEdit *>(w)->setReadOnly(true);
            else if (qobject_cast<QAbstractSpinBox *>(w)) static_cast<QAbstractSpinBox *>(w)->setReadOnly(true);
            else if (qobject_cast<QComboBox *>(w) || qobject_cast<QCheckBox *>(w) || qobject_cast<QPushButton *>(w))
                w->setEnabled(false);
        }
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    }
    QTimer::singleShot(0, this, [this] {
        m_preview->setInvoice(m_inv);
        if (!m_readOnly) destinationChanged();
    });
}

QWidget *InvoiceEditor::buildForm()
{
    auto *box = new QWidget;
    auto *grid = new QGridLayout(box);
    grid->setContentsMargins(0, 0, 0, 0);

    // Kunde
    auto *custBox = new QGroupBox(QStringLiteral("Rechnungsempfänger"));
    auto *cv = new QVBoxLayout(custBox);
    m_customer = new QComboBox;
    m_customer->setEditable(true);
    m_customer->setInsertPolicy(QComboBox::NoInsert);
    m_customer->completer()->setFilterMode(Qt::MatchContains);
    m_customer->completer()->setCompletionMode(QCompleter::PopupCompletion);
    m_customer->setMinimumWidth(200);
    m_customer->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_customer->setMinimumContentsLength(18);
    m_newCustomer = new QPushButton(QStringLiteral("Neu…"));
    m_editCustomer = new QPushButton(QStringLiteral("Bearbeiten…"));
    auto *crow = new QHBoxLayout;
    crow->addWidget(m_customer, 1);
    crow->addWidget(m_newCustomer);
    crow->addWidget(m_editCustomer);
    m_customerInfo = new QLabel;
    m_customerInfo->setWordWrap(true);
    m_customerInfo->setTextFormat(Qt::RichText);
    m_customerInfo->setMinimumHeight(70);
    m_customerInfo->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_customerInfo->setStyleSheet(QStringLiteral("QLabel { color: #374151; }"));
    cv->addLayout(crow);
    cv->addWidget(m_customerInfo, 1);
    grid->addWidget(custBox, 0, 0);

    // Rechnungsdaten
    auto *dataBox = new QGroupBox(QStringLiteral("Rechnungsdaten"));
    auto *df = new QFormLayout(dataBox);
    m_numberLabel = new QLabel;
    m_numberLabel->setTextFormat(Qt::RichText);
    m_numberLabel->setWordWrap(true);
    m_date = new QDateEdit;
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    m_serviceFrom = new QDateEdit;
    m_serviceFrom->setCalendarPopup(true);
    m_serviceFrom->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    m_serviceTo = new QDateEdit;
    m_serviceTo->setCalendarPopup(true);
    m_serviceTo->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    m_period = new QCheckBox(QStringLiteral("Zeitraum bis"));
    auto *srow = new QHBoxLayout;
    srow->addWidget(m_serviceFrom);
    srow->addWidget(m_period);
    srow->addWidget(m_serviceTo);
    srow->addStretch(1);
    m_days = new QSpinBox;
    m_days->setRange(0, 365);
    m_days->setSuffix(QStringLiteral(" Tage"));
    m_dueLabel = new QLabel;
    auto *drow = new QHBoxLayout;
    drow->addWidget(m_days);
    drow->addWidget(m_dueLabel);
    drow->addStretch(1);
    m_skonto = new QDoubleSpinBox;
    m_skonto->setRange(0, 20);
    m_skonto->setSuffix(QStringLiteral(" %"));
    m_skontoDays = new QSpinBox;
    m_skontoDays->setRange(0, 90);
    m_skontoDays->setSuffix(QStringLiteral(" Tage"));
    auto *skrow = new QHBoxLayout;
    skrow->addWidget(m_skonto);
    skrow->addWidget(new QLabel(QStringLiteral("innerhalb")));
    skrow->addWidget(m_skontoDays);
    skrow->addStretch(1);
    df->addRow(QStringLiteral("Rechnungsnr."), m_numberLabel);
    df->addRow(QStringLiteral("Rechnungsdatum"), m_date);
    df->addRow(QStringLiteral("Leistungsdatum"), srow);
    df->addRow(QStringLiteral("Zahlungsziel"), drow);
    df->addRow(QStringLiteral("Skonto"), skrow);
    grid->addWidget(dataBox, 0, 1);

    // Steuer & Optionen
    auto *taxBox = new QGroupBox(QStringLiteral("Steuer, Währung && Sprache"));
    auto *taxRow = new QHBoxLayout(taxBox);
    auto *tf = new QFormLayout;
    auto *tf2 = new QFormLayout;
    taxRow->addLayout(tf, 1);
    taxRow->addSpacing(16);
    taxRow->addLayout(tf2, 1);
    m_tax = new QComboBox;
    for (int t = 0; t <= 6; ++t) m_tax->addItem(taxTreatmentName(static_cast<TaxTreatment>(t)), t);
    m_tax->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_tax->setMinimumContentsLength(24);
    m_supply = new QComboBox;
    for (int s = 0; s <= 2; ++s) m_supply->addItem(supplyTypeName(static_cast<SupplyType>(s)), s);
    m_supply->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_supply->setMinimumContentsLength(24);
    m_supply->setToolTip(QStringLiteral("Die Leistungsart bestimmt den Leistungsort und damit die Besteuerung "
                                        "(§ 3, § 3a, § 3c UStG)."));
    m_taxHint = new QLabel;
    m_taxHint->setWordWrap(true);
    m_taxHint->setStyleSheet(QStringLiteral("QLabel { color: #5B6573; font-size: 8.5pt; }"));
    m_currency = new QComboBox;
    m_currency->addItems(countries::currencies());
    m_eurRate = new QDoubleSpinBox;
    m_eurRate->setDecimals(5);
    m_eurRate->setRange(0, 100000);
    m_eurRate->setPrefix(QStringLiteral("1 EUR = "));
    auto *currow = new QHBoxLayout;
    currow->addWidget(m_currency);
    currow->addWidget(m_eurRate, 1);
    m_language = new QComboBox;
    m_language->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
    m_language->addItem(QStringLiteral("Englisch"), QStringLiteral("en"));
    m_subject = new QLineEdit;
    m_subject->setPlaceholderText(QStringLiteral("optional, z. B. Projekt / Auftrag"));
    m_reference = new QLineEdit;
    m_reference->setPlaceholderText(QStringLiteral("Bestellnummer des Kunden (optional)"));
    m_realEstate = new QCheckBox(QStringLiteral("Grundstücksleistung an Privatperson (Aufbewahrungshinweis § 14 Abs. 4 Nr. 9)"));
    tf->addRow(QStringLiteral("Leistungsart"), m_supply);
    tf->addRow(QStringLiteral("Behandlung"), m_tax);
    tf->addRow(m_taxHint);
    tf->addRow(QStringLiteral("Währung"), currow);
    tf2->addRow(QStringLiteral("Sprache"), m_language);
    tf2->addRow(QStringLiteral("Betreff"), m_subject);
    tf2->addRow(QStringLiteral("Ihre Referenz"), m_reference);
    tf2->addRow(m_realEstate);
    grid->addWidget(taxBox, 1, 0, 1, 2);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);

    connect(m_customer, &QComboBox::activated, this, [this] { customerSelected(); });
    connect(m_newCustomer, &QPushButton::clicked, this, [this] {
        CustomerDialog dlg(Customer(), this);
        if (dlg.exec() != QDialog::Accepted) return;
        Customer c = dlg.customer();
        Database::instance().saveCustomer(c);
        reloadCustomers(c.id);
        customerSelected();
    });
    connect(m_editCustomer, &QPushButton::clicked, this, [this] {
        const qint64 id = m_customer->currentData().toLongLong();
        if (id <= 0) return;
        CustomerDialog dlg(Database::instance().customer(id), this);
        if (dlg.exec() != QDialog::Accepted) return;
        Customer c = dlg.customer();
        Database::instance().saveCustomer(c);
        reloadCustomers(c.id);
        customerSelected();
    });
    auto changed = [this] {
        if (m_loading) return;
        m_dirty = true;
        updateState();
        schedulePreview();
    };
    for (QDateEdit *d : {m_serviceFrom, m_serviceTo}) connect(d, &QDateEdit::dateChanged, this, changed);
    connect(m_date, &QDateEdit::dateChanged, this, [this, changed](const QDate &d) {
        if (m_loading) return;
        // Leistungsdatum folgt dem Rechnungsdatum, solange es nicht abweichend gesetzt wurde
        if (!m_period->isChecked() && m_serviceFrom->date() == m_inv.date) m_serviceFrom->setDate(d);
        changed();
    });
    connect(m_period, &QCheckBox::toggled, this, changed);
    connect(m_realEstate, &QCheckBox::toggled, this, changed);
    connect(m_days, &QSpinBox::valueChanged, this, changed);
    connect(m_skontoDays, &QSpinBox::valueChanged, this, changed);
    connect(m_skonto, &QDoubleSpinBox::valueChanged, this, changed);
    connect(m_eurRate, &QDoubleSpinBox::valueChanged, this, changed);
    connect(m_tax, &QComboBox::activated, this, [this] {
        m_taxManual = true;
        applyTreatment(static_cast<TaxTreatment>(m_tax->currentData().toInt()));
    });
    connect(m_tax, &QComboBox::currentIndexChanged, this, changed);
    connect(m_supply, &QComboBox::currentIndexChanged, this, [this, changed] {
        if (m_loading) return;
        collect();
        suggestTax();
        changed();
    });
    connect(m_currency, &QComboBox::currentIndexChanged, this, [this, changed] {
        if (m_loading) return;
        refreshTable();
        changed();
    });
    connect(m_language, &QComboBox::currentIndexChanged, this, [this, changed] {
        if (m_loading) return;
        const QString lang = m_language->currentData().toString();
        const QString oldIntro = lang == QLatin1String("en") ? m_company.introText : m_company.introTextEn;
        const QString oldClosing = lang == QLatin1String("en") ? m_company.closingText : m_company.closingTextEn;
        if (m_intro->toPlainText().trimmed() == oldIntro.trimmed())
            m_intro->setPlainText(lang == QLatin1String("en") ? m_company.introTextEn : m_company.introText);
        if (m_closing->toPlainText().trimmed() == oldClosing.trimmed())
            m_closing->setPlainText(lang == QLatin1String("en") ? m_company.closingTextEn : m_company.closingText);
        changed();
    });
    for (QLineEdit *field : {m_subject, m_reference}) {
        connect(field, &QLineEdit::textChanged, this, [this] {
            if (m_loading) return;
            m_dirty = true;
            schedulePreview();
        });
    }
    return box;
}

QWidget *InvoiceEditor::buildShipping()
{
    auto *box = new QGroupBox(QStringLiteral("Lieferung && Bestimmungsort"));
    auto *v = new QVBoxLayout(box);
    m_shipTo = new QCheckBox(QStringLiteral("Lieferung an abweichende Anschrift bzw. in ein anderes Land als die Rechnungsanschrift"));
    v->addWidget(m_shipTo);
    m_shipFields = new QWidget;
    auto *f = new QFormLayout(m_shipFields);
    f->setContentsMargins(0, 0, 0, 0);
    m_shipName = new QLineEdit;
    m_shipName->setPlaceholderText(QStringLiteral("Empfänger (leer = Rechnungsempfänger)"));
    m_shipStreet = new QLineEdit;
    m_shipZip = new QLineEdit;
    m_shipZip->setMaximumWidth(110);
    m_shipCity = new QLineEdit;
    auto *zc = new QHBoxLayout;
    zc->addWidget(m_shipZip);
    zc->addWidget(m_shipCity, 1);
    m_shipCountry = new QComboBox;
    for (const CountryInfo &ci : countries::all()) m_shipCountry->addItem(ci.nameDe + QStringLiteral(" (") + ci.code + QLatin1Char(')'), ci.code);
    f->addRow(QStringLiteral("Empfänger"), m_shipName);
    f->addRow(QStringLiteral("Straße, Nr."), m_shipStreet);
    f->addRow(QStringLiteral("PLZ, Ort"), zc);
    f->addRow(QStringLiteral("Land"), m_shipCountry);
    v->addWidget(m_shipFields);
    auto *inc = new QFormLayout;
    m_incoterms = new QLineEdit;
    m_incoterms->setPlaceholderText(QStringLiteral("optional, z. B. DAP Zürich (Incoterms 2020) – empfohlen bei Warenlieferungen ins Ausland"));
    inc->addRow(QStringLiteral("Lieferbedingung"), m_incoterms);
    v->addLayout(inc);

    auto changed = [this] {
        if (m_loading) return;
        m_dirty = true;
        m_shipFields->setVisible(m_shipTo->isChecked());
        collect();
        suggestTax();
        updateState();
        schedulePreview();
    };
    connect(m_shipTo, &QCheckBox::toggled, this, changed);
    connect(m_shipCountry, &QComboBox::currentIndexChanged, this, changed);
    for (QLineEdit *e : {m_shipName, m_shipStreet, m_shipZip, m_shipCity, m_incoterms})
        connect(e, &QLineEdit::editingFinished, this, changed);
    return box;
}

QWidget *InvoiceEditor::buildChecks()
{
    auto *box = new QGroupBox(QStringLiteral("Prüfung && Hinweise"));
    auto *v = new QVBoxLayout(box);
    v->setContentsMargins(8, 4, 8, 6);
    m_checks = new QLabel;
    m_checks->setTextFormat(Qt::RichText);
    m_checks->setWordWrap(true);
    m_checks->setOpenExternalLinks(true);
    m_checks->setTextInteractionFlags(Qt::TextBrowserInteraction);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(m_checks);
    scroll->setMaximumHeight(150);
    scroll->setMinimumHeight(60);
    v->addWidget(scroll);
    return box;
}

void InvoiceEditor::updateChecks()
{
    Invoice inv = m_inv;
    const ValidationResult r = validation::checkInvoice(inv, m_readOnly ? m_inv.seller : m_company, m_volumes);
    const taxrules::Destination d = taxrules::destination(inv);
    QString html = QStringLiteral("<div style='color:#374151'>Bestimmungsort: <b>%1</b> · %2 · %3</div>")
                       .arg(d.label().toHtmlEscaped(), supplyTypeName(inv.supply).toHtmlEscaped(),
                            inv.customer.business ? QStringLiteral("Unternehmen") : QStringLiteral("Privatperson"));
    if (m_readOnly) html += QStringLiteral("<div style='color:#5B6573'>Festgeschriebene Rechnung – Prüfung nach heutigem Stand.</div>");
    if (r.errors.isEmpty() && r.warnings.isEmpty())
        html += QStringLiteral("<div style='color:#1B7F3B'>Keine weiteren Hinweise zu den erfassten Angaben.</div>");
    for (const QString &e : r.errors) html += QStringLiteral("<div style='color:#B42318'>✖ %1</div>").arg(e.toHtmlEscaped());
    for (const QString &w : r.warnings) html += QStringLiteral("<div style='color:#B54708'>⚠ %1</div>").arg(w.toHtmlEscaped());
    for (const QString &i : r.infos) html += QStringLiteral("<div style='color:#475467'>ℹ %1</div>").arg(i.toHtmlEscaped());
    m_checks->setText(html);
}

void InvoiceEditor::destinationChanged()
{
    if (m_readOnly || m_inv.customer.displayName().isEmpty()) return;
    const taxrules::Destination d = taxrules::destination(m_inv);
    const QString key = d.country + QLatin1Char('|') + d.territory + QLatin1Char('|') + QString::number(int(m_inv.supply)) +
                        QLatin1Char('|') + QString::number(m_inv.customer.business);
    if (key == m_destinationKey) return;
    m_destinationKey = key;
    // Inländische Standardfälle ohne Besonderheiten erzeugen keine Meldung
    if ((d.country == m_company.country && d.territory.isEmpty()) || m_shownDestinations.contains(key) ||
        QApplication::activeModalWidget() != this)
        return;
    m_shownDestinations.insert(key);
    QList<taxrules::Notice> notices = taxrules::countryNotices(m_inv);
    for (const taxrules::Notice &n : taxrules::analyze(m_inv, m_company, m_volumes))
        if (n.severity != taxrules::Severity::Info) notices << n;
    QString html = QStringLiteral("<p><b>%1 an %2 in %3</b></p><p>Vorgeschlagene Behandlung: <b>%4</b></p><ul>")
                       .arg(supplyTypeName(m_inv.supply).toHtmlEscaped(),
                            m_inv.customer.business ? QStringLiteral("ein Unternehmen") : QStringLiteral("eine Privatperson"),
                            d.label().toHtmlEscaped(),
                            taxTreatmentName(taxrules::suggest(m_inv, m_company, m_volumes)).toHtmlEscaped());
    for (const taxrules::Notice &n : notices) {
        const QString color = n.severity == taxrules::Severity::Error ? QStringLiteral("#B42318")
                              : n.severity == taxrules::Severity::Warning ? QStringLiteral("#B54708")
                                                                          : QStringLiteral("#374151");
        html += QStringLiteral("<li style='color:%1'>%2</li>").arg(color, n.text.toHtmlEscaped());
    }
    html += QStringLiteral("</ul><p style='color:#5B6573'>Angaben nach Stand Dezember 2026 ohne Gewähr; maßgeblich sind die "
                           "Vorschriften des Ziellandes. Alle Hinweise stehen auch im Bereich „Prüfung & Hinweise“.</p>");
    QMessageBox box(QMessageBox::Information, QStringLiteral("Hinweise für %1").arg(d.label()), html, QMessageBox::Ok, this);
    box.setTextFormat(Qt::RichText);
    box.exec();
}

QList<double> InvoiceEditor::availableRates() const
{
    QList<double> rates;
    if (static_cast<TaxTreatment>(m_tax->currentData().toInt()) == TaxTreatment::Oss) {
        const taxrules::Destination d = taxrules::destination(m_inv);
        rates = taxrules::destinationVatRates(d, m_inv.supplyDate());
        if (!rates.isEmpty()) return rates;
    }
    for (double r : {19.0, 7.0, 0.0})
        if (!rates.contains(r)) rates << r;
    return rates;
}

void InvoiceEditor::applyTreatment(TaxTreatment t)
{
    // Steuersätze an die Behandlung anpassen: OSS -> Regelsatz des Bestimmungslandes, sonst Standardsatz
    const taxrules::Destination d = taxrules::destination(m_inv);
    const QList<double> dest = taxrules::destinationVatRates(d, m_inv.supplyDate());
    for (InvoiceItem &it : m_inv.items) {
        if (t == TaxTreatment::Oss && !dest.isEmpty() && !dest.contains(it.vatRate)) {
            it.vatRate = dest.first();
        } else if (t == TaxTreatment::Standard && it.vatRate != 19.0 && it.vatRate != 7.0 && it.vatRate != 0.0) {
            it.vatRate = m_company.defaultVatRate;
        }
    }
    refreshTable();
}

QWidget *InvoiceEditor::buildItems()
{
    auto *box = new QGroupBox(QStringLiteral("Positionen"));
    auto *v = new QVBoxLayout(box);
    m_table = new QTableWidget(0, ColCount);
    m_table->setHorizontalHeaderLabels({QStringLiteral("Pos."), QStringLiteral("Beschreibung"), QStringLiteral("Menge"),
                                        QStringLiteral("Einheit"), QStringLiteral("Einzelpreis (netto)"),
                                        QStringLiteral("USt."), QStringLiteral("Gesamt (netto)")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                             QAbstractItemView::AnyKeyPressed | QAbstractItemView::SelectedClicked);
    m_table->setWordWrap(true);
    m_table->setMinimumHeight(220);
    m_table->setAlternatingRowColors(true);
    auto *h = m_table->horizontalHeader();
    h->setSectionResizeMode(ColDesc, QHeaderView::Stretch);
    h->setMinimumSectionSize(40);
    const QList<QPair<int, int>> widths = {{ColPos, 44}, {ColQty, 80}, {ColUnit, 84}, {ColPrice, 130}, {ColVat, 66}, {ColTotal, 120}};
    for (const auto &w : widths) {
        h->setSectionResizeMode(w.first, QHeaderView::Fixed);
        m_table->setColumnWidth(w.first, w.second);
    }
    m_table->setItemDelegateForColumn(ColDesc, new DescDelegate(m_table));
    m_table->setItemDelegateForColumn(ColQty, new NumberDelegate(3, false, m_table));
    m_table->setItemDelegateForColumn(ColUnit, new ComboDelegate(false, [] { return QList<double>(); }, m_table));
    m_table->setItemDelegateForColumn(ColPrice, new NumberDelegate(2, true, m_table));
    m_table->setItemDelegateForColumn(ColVat, new ComboDelegate(true, [this] { return availableRates(); }, m_table));
    v->addWidget(m_table, 1);

    auto *row = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("+ Position"));
    auto *fromArticle = new QPushButton(QStringLiteral("+ Aus Artikelstamm…"));
    auto *dup = new QPushButton(QStringLiteral("Duplizieren"));
    auto *up = new QPushButton(QStringLiteral("▲"));
    auto *down = new QPushButton(QStringLiteral("▼"));
    auto *remove = new QPushButton(QStringLiteral("Entfernen"));
    auto *asArticle = new QPushButton(QStringLiteral("Als Artikel speichern…"));
    up->setToolTip(QStringLiteral("Position nach oben"));
    down->setToolTip(QStringLiteral("Position nach unten"));
    for (QPushButton *b : {add, fromArticle, dup, up, down, remove, asArticle}) {
        b->setAutoDefault(false);
        row->addWidget(b);
    }
    row->addStretch(1);
    v->addLayout(row);
    auto *tip = new QLabel(QStringLiteral("Tipp: Doppelklick zum Bearbeiten. In der Beschreibung ist die 1. Zeile die "
                                          "Bezeichnung, weitere Zeilen erscheinen als Detailtext. Rabatte als eigene Position "
                                          "mit negativer Menge."));
    tip->setWordWrap(true);
    tip->setStyleSheet(QStringLiteral("QLabel { color: #5B6573; font-size: 8.5pt; }"));
    v->addWidget(tip);

    connect(add, &QPushButton::clicked, this, [this] {
        InvoiceItem it;
        it.unit = m_company.defaultUnit;
        it.vatRate = m_company.defaultVatRate;
        addItem(it);
        m_table->editItem(m_table->item(m_table->rowCount() - 1, ColDesc));
    });
    connect(fromArticle, &QPushButton::clicked, this, [this] {
        for (const Article &a : pickArticles(this)) {
            InvoiceItem it;
            it.description = a.description;
            it.unit = a.unit;
            it.unitPriceCents = a.priceCents;
            it.vatRate = a.vatRate;
            // leere Standardposition ersetzen
            if (m_inv.items.size() == 1 && m_inv.items.first().description.isEmpty() && m_inv.items.first().unitPriceCents == 0) {
                m_inv.items.clear();
                refreshTable();
            }
            addItem(it);
        }
    });
    connect(dup, &QPushButton::clicked, this, [this] {
        const int r = m_table->currentRow();
        if (r >= 0 && r < m_inv.items.size()) addItem(m_inv.items.at(r));
    });
    connect(up, &QPushButton::clicked, this, [this] { moveRow(-1); });
    connect(down, &QPushButton::clicked, this, [this] { moveRow(1); });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int r = m_table->currentRow();
        if (r < 0 || r >= m_inv.items.size()) return;
        m_inv.items.removeAt(r);
        refreshTable();
        m_dirty = true;
        updateTotals();
        schedulePreview();
    });
    connect(asArticle, &QPushButton::clicked, this, [this] {
        const int r = m_table->currentRow();
        if (r < 0 || r >= m_inv.items.size()) return;
        Article a;
        a.description = m_inv.items[r].description;
        a.unit = m_inv.items[r].unit;
        a.priceCents = m_inv.items[r].unitPriceCents;
        a.vatRate = m_inv.items[r].vatRate;
        ArticleDialog dlg(a, this);
        if (dlg.exec() != QDialog::Accepted) return;
        a = dlg.article();
        Database::instance().saveArticle(a);
    });
    connect(m_table, &QTableWidget::itemChanged, this, &InvoiceEditor::syncFromTable);
    return box;
}

QWidget *InvoiceEditor::buildTexts()
{
    auto *box = new QGroupBox(QStringLiteral("Texte"));
    auto *f = new QFormLayout(box);
    m_intro = new QPlainTextEdit;
    m_intro->setMaximumHeight(80);
    m_intro->setTabChangesFocus(true);
    m_closing = new QPlainTextEdit;
    m_closing->setMaximumHeight(70);
    m_closing->setTabChangesFocus(true);
    f->addRow(QStringLiteral("Einleitung"), m_intro);
    f->addRow(QStringLiteral("Schlusstext"), m_closing);
    for (QPlainTextEdit *e : {m_intro, m_closing})
        connect(e, &QPlainTextEdit::textChanged, this, [this] {
            if (m_loading) return;
            m_dirty = true;
            schedulePreview();
        });
    return box;
}

void InvoiceEditor::reloadCustomers(qint64 selectId)
{
    const bool wasLoading = m_loading;
    m_loading = true;
    m_customer->clear();
    m_customer->addItem(QStringLiteral("— Kunde auswählen —"), 0);
    int sel = 0;
    for (const Customer &c : Database::instance().customers()) {
        m_customer->addItem(QStringLiteral("%1  ·  %2 (%3)").arg(c.displayName(), c.city, c.number), c.id);
        if (c.id == selectId) sel = m_customer->count() - 1;
    }
    if (m_readOnly || (selectId > 0 && sel == 0)) {
        // Kunde nicht (mehr) im Stamm: Snapshot anzeigen
        m_customer->addItem(m_inv.customer.displayName() + QStringLiteral(" (Rechnungsdaten)"), -1);
        sel = m_customer->count() - 1;
    }
    m_customer->setCurrentIndex(sel);
    if (m_customer->lineEdit()) m_customer->lineEdit()->setCursorPosition(0);
    m_loading = wasLoading;
}

void InvoiceEditor::customerSelected()
{
    const qint64 id = m_customer->currentData().toLongLong();
    if (id > 0) {
        m_inv.customer = Database::instance().customer(id);
        m_inv.customerId = id;
        if (!m_loading && m_inv.customer.language != m_language->currentData().toString())
            m_language->setCurrentIndex(qMax(0, m_language->findData(m_inv.customer.language)));
        suggestTax();
    } else if (id == 0) {
        m_inv.customer = Customer();
        m_inv.customerId = 0;
    }
    m_dirty = true;
    updateState();
    schedulePreview();
}

void InvoiceEditor::suggestTax()
{
    if (m_taxManual || m_readOnly) return;
    // Leistungsort aus Leistungsart, Kundentyp, Bestimmungsland und Schwellenwerten (taxrules)
    const TaxTreatment t = taxrules::suggest(m_inv, m_company, m_volumes);
    const bool wasLoading = m_loading;
    m_loading = true;
    m_tax->setCurrentIndex(m_tax->findData(static_cast<int>(t)));
    m_loading = wasLoading;
    m_inv.tax = t;
    applyTreatment(t);
}

void InvoiceEditor::loadToUi()
{
    m_loading = true;
    reloadCustomers(m_inv.customerId);
    m_date->setDate(m_inv.date);
    m_serviceFrom->setDate(m_inv.serviceFrom.isValid() ? m_inv.serviceFrom : m_inv.date);
    m_period->setChecked(m_inv.hasServicePeriod());
    m_serviceTo->setDate(m_inv.serviceTo.isValid() ? m_inv.serviceTo : m_serviceFrom->date());
    m_days->setValue(m_inv.paymentDays);
    m_skonto->setValue(m_inv.skontoPercent);
    m_skontoDays->setValue(m_inv.skontoDays);
    m_tax->setCurrentIndex(m_tax->findData(static_cast<int>(m_inv.tax)));
    m_supply->setCurrentIndex(m_supply->findData(static_cast<int>(m_inv.supply)));
    m_shipTo->setChecked(m_inv.shipTo);
    m_shipFields->setVisible(m_inv.shipTo);
    m_shipName->setText(m_inv.shipName);
    m_shipStreet->setText(m_inv.shipStreet);
    m_shipZip->setText(m_inv.shipZip);
    m_shipCity->setText(m_inv.shipCity);
    m_shipCountry->setCurrentIndex(qMax(0, m_shipCountry->findData(m_inv.shipCountry)));
    m_incoterms->setText(m_inv.incoterms);
    m_currency->setCurrentText(m_inv.currency);
    m_eurRate->setValue(m_inv.eurRate);
    m_language->setCurrentIndex(qMax(0, m_language->findData(m_inv.language)));
    m_subject->setText(m_inv.subject);
    m_reference->setText(m_inv.buyerReference);
    m_realEstate->setChecked(m_inv.realEstateNotice);
    m_intro->setPlainText(m_inv.introText);
    m_closing->setPlainText(m_inv.closingText);
    m_taxManual = m_inv.id != 0;
    m_loading = false;
    refreshTable();
    updateState();
}

void InvoiceEditor::collect()
{
    if (m_readOnly) return;
    m_inv.seller = m_company;
    m_inv.date = m_date->date();
    m_inv.serviceFrom = m_serviceFrom->date();
    m_inv.serviceTo = m_period->isChecked() ? m_serviceTo->date() : QDate();
    if (const int year = m_inv.supplyDate().year(); year != m_volumeYear) {
        m_volumeYear = year;
        m_volumes = Database::instance().volumesFor(m_inv.supplyDate(), m_inv.id);
    }
    m_inv.paymentDays = m_days->value();
    m_inv.skontoPercent = m_skonto->value();
    m_inv.skontoDays = m_skontoDays->value();
    m_inv.tax = static_cast<TaxTreatment>(m_tax->currentData().toInt());
    m_inv.supply = static_cast<SupplyType>(m_supply->currentData().toInt());
    m_inv.shipTo = m_shipTo->isChecked();
    m_inv.shipName = m_shipName->text().trimmed();
    m_inv.shipStreet = m_shipStreet->text().trimmed();
    m_inv.shipZip = m_shipZip->text().trimmed();
    m_inv.shipCity = m_shipCity->text().trimmed();
    m_inv.shipCountry = m_shipCountry->currentData().toString();
    m_inv.incoterms = m_incoterms->text().trimmed();
    m_inv.currency = m_currency->currentText();
    m_inv.eurRate = m_inv.currency == QLatin1String("EUR") ? 1.0 : m_eurRate->value();
    m_inv.language = m_language->currentData().toString();
    m_inv.subject = m_subject->text().trimmed();
    m_inv.buyerReference = m_reference->text().trimmed();
    m_inv.realEstateNotice = m_realEstate->isChecked();
    m_inv.introText = m_intro->toPlainText();
    m_inv.closingText = m_closing->toPlainText();
}

void InvoiceEditor::refreshTable()
{
    m_loading = true;
    m_table->setRowCount(m_inv.items.size());
    const TaxTreatment tt = static_cast<TaxTreatment>(m_tax->currentData().toInt());
    const bool vatEditable = tt == TaxTreatment::Standard || tt == TaxTreatment::Oss;
    for (int r = 0; r < m_inv.items.size(); ++r) {
        const InvoiceItem &it = m_inv.items.at(r);
        auto mk = [](const QVariant &v, Qt::Alignment al, bool editable) {
            auto *i = new QTableWidgetItem;
            i->setData(Qt::EditRole, v);
            i->setTextAlignment(al | Qt::AlignVCenter);
            if (!editable) i->setFlags(i->flags() & ~Qt::ItemIsEditable);
            return i;
        };
        m_table->setItem(r, ColPos, mk(r + 1, Qt::AlignCenter, false));
        m_table->setItem(r, ColDesc, mk(it.description, Qt::AlignLeft, true));
        m_table->setItem(r, ColQty, mk(it.quantity, Qt::AlignRight, true));
        m_table->setItem(r, ColUnit, mk(it.unit, Qt::AlignLeft, true));
        m_table->setItem(r, ColPrice, mk(it.unitPriceCents / 100.0, Qt::AlignRight, true));
        auto *vat = mk(it.vatRate, Qt::AlignRight, vatEditable);
        if (!vatEditable) vat->setForeground(QColor(0xA0, 0xA6, 0xB0));
        m_table->setItem(r, ColVat, vat);
        auto *tot = mk(QString(), Qt::AlignRight, false);
        tot->setText(fmt::money(it.netCents(), m_currency->currentText(), QStringLiteral("de")));
        QFont f = tot->font();
        f.setBold(true);
        tot->setFont(f);
        m_table->setItem(r, ColTotal, tot);
        if (it.description.isEmpty()) m_table->item(r, ColDesc)->setToolTip(QStringLiteral("Doppelklick zum Bearbeiten"));
    }
    m_table->resizeRowsToContents();
    m_loading = false;
    updateTotals();
}

void InvoiceEditor::syncFromTable(QTableWidgetItem *cell)
{
    if (m_loading || m_readOnly) return;
    const int row = cell->row();
    InvoiceItem &it = m_inv.items[row];
    it.description = m_table->item(row, ColDesc)->data(Qt::EditRole).toString();
    it.quantity = m_table->item(row, ColQty)->data(Qt::EditRole).toDouble();
    it.unit = m_table->item(row, ColUnit)->data(Qt::EditRole).toString();
    it.unitPriceCents = fmt::roundHalfUp(m_table->item(row, ColPrice)->data(Qt::EditRole).toDouble() * 100.0);
    it.vatRate = m_table->item(row, ColVat)->data(Qt::EditRole).toDouble();
    m_dirty = true;
    m_loading = true;
    m_table->item(row, ColTotal)->setText(fmt::money(it.netCents(), m_currency->currentText(), QStringLiteral("de")));
    if (cell->column() == ColDesc) m_table->resizeRowToContents(row);
    m_loading = false;
    updateTotals();
    schedulePreview();
}

void InvoiceEditor::addItem(const InvoiceItem &it)
{
    m_inv.items << it;
    refreshTable();
    m_table->selectRow(m_inv.items.size() - 1);
    m_dirty = true;
    schedulePreview();
}

void InvoiceEditor::moveRow(int delta)
{
    const int r = m_table->currentRow();
    const int t = r + delta;
    if (r < 0 || t < 0 || t >= m_inv.items.size()) return;
    m_inv.items.swapItemsAt(r, t);
    refreshTable();
    m_table->selectRow(t);
    m_dirty = true;
    schedulePreview();
}

void InvoiceEditor::updateTotals()
{
    Invoice tmp = m_inv;
    if (!m_readOnly) tmp.tax = static_cast<TaxTreatment>(m_tax->currentData().toInt());
    const Totals t = tmp.totals();
    const QString cur = m_readOnly ? m_inv.currency : m_currency->currentText();
    QString html = QStringLiteral("Netto: <b>%1</b>").arg(fmt::money(t.netCents, cur, QStringLiteral("de")));
    if (tmp.chargesVat())
        for (const TaxGroup &g : t.groups)
            html += QStringLiteral("&nbsp;&nbsp;·&nbsp;&nbsp;USt. %1: <b>%2</b>")
                        .arg(fmt::percent(g.rate, QStringLiteral("de")), fmt::money(g.taxCents, cur, QStringLiteral("de")));
    html += QStringLiteral("&nbsp;&nbsp;·&nbsp;&nbsp;<span style='font-size:12pt'>Gesamt: <b>%1</b></span>")
                .arg(fmt::money(t.grossCents, cur, QStringLiteral("de")));
    if (cur == QLatin1String("EUR") && std::llabs(t.grossCents) <= 25000 &&
        (tmp.tax == TaxTreatment::Standard || tmp.tax == TaxTreatment::SmallBusiness))
        html += QStringLiteral("<br><span style='color:#5B6573; font-size:8.5pt'>Kleinbetragsrechnung (≤ 250 € brutto, § 33 UStDV)</span>");
    m_totals->setText(html);
}

void InvoiceEditor::updateState()
{
    const TaxTreatment t = static_cast<TaxTreatment>(m_tax->currentData().toInt());
    m_serviceTo->setEnabled(m_period->isChecked() && !m_readOnly);
    m_eurRate->setVisible(m_currency->currentText() != QLatin1String("EUR"));
    m_dueLabel->setText(QStringLiteral("fällig am %1").arg(fmt::date(m_date->date().addDays(m_days->value()), QStringLiteral("de"))));
    if (m_readOnly) {
        m_numberLabel->setText(QStringLiteral("<b>%1</b> <span style='color:#1B7F3B'>(festgeschrieben am %2)</span>")
                                   .arg(m_inv.number.toHtmlEscaped(), m_inv.finalizedAt.toString(QStringLiteral("dd.MM.yyyy HH:mm"))));
    } else {
        m_numberLabel->setText(QStringLiteral("<span style='color:#5B6573'>wird beim Festschreiben vergeben (voraussichtl. %1)</span>")
                                   .arg(Database::instance().previewNumber(m_date->date()).toHtmlEscaped()));
    }
    const Customer &c = m_inv.customer;
    if (c.displayName().isEmpty()) {
        m_customerInfo->setText(QStringLiteral("<span style='color:#8A94A3'>Bitte einen Kunden auswählen oder neu anlegen.</span>"));
    } else {
        QStringList lines = c.addressLines(false);
        for (QString &l : lines) l = l.toHtmlEscaped();
        lines << countries::name(c.country).toHtmlEscaped();
        QString extra;
        if (!c.vatId.isEmpty()) extra += QStringLiteral("<br>USt-IdNr.: ") + c.vatId.toHtmlEscaped();
        if (!c.email.isEmpty()) extra += QStringLiteral("<br>") + c.email.toHtmlEscaped();
        extra += QStringLiteral("<br><i>%1</i>").arg(c.business ? QStringLiteral("Unternehmen") : QStringLiteral("Privatperson"));
        m_customerInfo->setText(lines.join(QStringLiteral("<br>")) + QStringLiteral("<span style='color:#5B6573'>") + extra +
                                QStringLiteral("</span>"));
    }
    m_editCustomer->setEnabled(!m_readOnly && m_customer->currentData().toLongLong() > 0);

    QString hint;
    switch (t) {
    case TaxTreatment::Standard: hint = QStringLiteral("USt wird je Position mit dem gewählten Satz ausgewiesen."); break;
    case TaxTreatment::SmallBusiness: hint = QStringLiteral("Keine USt; Hinweis auf die Steuerbefreiung nach § 19 UStG wird gedruckt."); break;
    case TaxTreatment::Oss: hint = QStringLiteral("USt des Bestimmungslandes (Satz je Position wählbar); Erklärung über OSS beim BZSt."); break;
    case TaxTreatment::ReverseCharge: hint = QStringLiteral("Netto-Rechnung; Kunde schuldet die USt. USt-IdNr. beider Parteien erforderlich."); break;
    case TaxTreatment::IntraCommunity: hint = QStringLiteral("Warenlieferung in anderen EU-Staat an Unternehmer mit USt-IdNr."); break;
    case TaxTreatment::Export: hint = QStringLiteral("Warenlieferung in ein Land außerhalb der EU (Ausfuhrnachweis nötig)."); break;
    case TaxTreatment::NonTaxable: hint = QStringLiteral("z. B. Dienstleistung an Unternehmen außerhalb der EU (Leistungsort im Ausland)."); break;
    }
    const TaxTreatment suggested = taxrules::suggest(m_inv, m_company, m_volumes);
    if (!m_readOnly && suggested != t)
        hint += QStringLiteral(" Vorschlag laut Prüfung: „%1“.").arg(taxTreatmentName(suggested));
    m_taxHint->setText(hint);
    updateTotals();
}

void InvoiceEditor::schedulePreview()
{
    if (!m_loading) m_timer->start();
}

bool InvoiceEditor::saveDraft(bool quiet)
{
    collect();
    QString err;
    if (!Database::instance().saveDraft(m_inv, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Speichern fehlgeschlagen:\n") + err);
        return false;
    }
    m_dirty = false;
    if (!quiet) {
        setWindowTitle(QStringLiteral("Rechnungsentwurf bearbeiten"));
        QMessageBox::information(this, windowTitle(), QStringLiteral("Entwurf gespeichert."));
    }
    return true;
}

void InvoiceEditor::finalizeInvoice()
{
    collect();
    if (!LicenseDialog::ensureCanIssue(this)) return;
    m_volumes = Database::instance().volumesFor(m_inv.supplyDate(), m_inv.id);
    const ValidationResult r = validation::checkInvoice(m_inv, m_company, m_volumes);
    if (!r.ok()) {
        QString msg = QStringLiteral("<p>Die Rechnung kann noch nicht ausgestellt werden:</p><ul>");
        for (const QString &e : r.errors) msg += QStringLiteral("<li>%1</li>").arg(e.toHtmlEscaped());
        msg += QStringLiteral("</ul>");
        QMessageBox::warning(this, QStringLiteral("Prüfung"), msg);
        return;
    }
    QStringList warnings = r.warnings;
    if (m_company.eInvoiceMode != 0 && m_inv.customer.business) {
        const ValidationResult e = validation::checkEInvoice(m_inv, m_company);
        for (const QString &x : e.errors)
            warnings << x + QStringLiteral(" → Es wird nur ein PDF/A ohne E-Rechnungsdaten erzeugt.");
        warnings << e.warnings;
    }

    QString msg = QStringLiteral(
        "<p><b>Rechnung jetzt festschreiben und ausstellen?</b></p>"
        "<p>Die Rechnung erhält die Nummer <b>%1</b> und wird unveränderbar archiviert (PDF/A, SHA-256). "
        "Nach dem Festschreiben sind Änderungen und Löschen nicht mehr möglich (GoBD). Korrekturen erfolgen "
        "über eine Stornorechnung.</p>")
                      .arg(Database::instance().previewNumber(m_inv.date).toHtmlEscaped());
    if (!warnings.isEmpty()) {
        msg += QStringLiteral("<p style='color:#B54708'><b>Bitte prüfen und bestätigen:</b></p><ul>");
        for (const QString &w : warnings) msg += QStringLiteral("<li>%1</li>").arg(w.toHtmlEscaped());
        msg += QStringLiteral("</ul>");
    }
    QMessageBox box(QMessageBox::Question, QStringLiteral("Festschreiben"), msg, QMessageBox::Yes | QMessageBox::Cancel, this);
    box.button(QMessageBox::Yes)->setText(QStringLiteral("Festschreiben"));
    box.button(QMessageBox::Cancel)->setText(QStringLiteral("Abbrechen"));
    QCheckBox *confirm = nullptr;
    if (!warnings.isEmpty()) {
        confirm = new QCheckBox(QStringLiteral("Ich habe die Hinweise geprüft."));
        box.setCheckBox(confirm);
        box.button(QMessageBox::Yes)->setEnabled(false);
        connect(confirm, &QCheckBox::toggled, box.button(QMessageBox::Yes), &QWidget::setEnabled);
    }
    if (box.exec() != QMessageBox::Yes) return;

    if (!saveDraft(true)) return;
    QString err;
    if (!Database::instance().finalize(m_inv, &err)) {
        QMessageBox::critical(this, QStringLiteral("Festschreiben"), err);
        return;
    }
    m_dirty = false;
    QMessageBox done(QMessageBox::Information, QStringLiteral("Rechnung ausgestellt"),
                     QStringLiteral("Rechnung <b>%1</b> wurde festgeschrieben und archiviert.<br><br>Was möchten Sie tun?")
                         .arg(m_inv.number.toHtmlEscaped()),
                     QMessageBox::NoButton, this);
    QPushButton *pdf = done.addButton(QStringLiteral("PDF speichern…"), QMessageBox::AcceptRole);
    QPushButton *print = done.addButton(QStringLiteral("Drucken…"), QMessageBox::AcceptRole);
    done.addButton(QStringLiteral("Fertig"), QMessageBox::RejectRole);
    done.exec();
    if (done.clickedButton() == pdf) savePdfAs(m_inv, this);
    else if (done.clickedButton() == print) exporter::print(m_inv, this);
    QDialog::accept();
}

void InvoiceEditor::reject()
{
    if (!m_readOnly && m_dirty) {
        QMessageBox box(QMessageBox::Question, windowTitle(), QStringLiteral("Änderungen am Entwurf speichern?"),
                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        box.button(QMessageBox::Save)->setText(QStringLiteral("Speichern"));
        box.button(QMessageBox::Discard)->setText(QStringLiteral("Verwerfen"));
        box.button(QMessageBox::Cancel)->setText(QStringLiteral("Abbrechen"));
        const int res = box.exec();
        if (res == QMessageBox::Cancel) return;
        if (res == QMessageBox::Save && !saveDraft(true)) return;
    }
    QDialog::reject();
}

static bool isArchiveDestination(const QString &path, const QString &original)
{
    const QFileInfo target(path);
    const QString parent = QFileInfo(target.absolutePath()).canonicalFilePath();
    const QString canonical = target.canonicalFilePath();
    const QString resolved = canonical.isEmpty() ? QDir(parent).filePath(target.fileName()) : canonical;
    const QString archive = QFileInfo(Database::archiveDir()).canonicalFilePath();
    return (!archive.isEmpty() && resolved.startsWith(archive + QLatin1Char('/'), Qt::CaseInsensitive)) ||
           (!canonical.isEmpty() && canonical.compare(QFileInfo(original).canonicalFilePath(), Qt::CaseInsensitive) == 0);
}

static bool exportBytes(const QString &path, const QByteArray &data, QString *error)
{
    if (data.isEmpty()) {
        *error = QStringLiteral("Es konnten keine Daten exportiert werden.");
        return false;
    }
    QSaveFile target(path);
    if (!target.open(QIODevice::WriteOnly) || target.write(data) != data.size() || !target.commit()) {
        *error = target.errorString();
        return false;
    }
    return true;
}

static bool copyArchivedFile(const QString &original, const QString &hash, const QString &path, QString *error)
{
    QFile source(original);
    if (!source.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Archivdatei nicht verfügbar: %1").arg(source.errorString());
        return false;
    }
    const QByteArray bytes = source.readAll();
    if (source.error() != QFileDevice::NoError || bytes.isEmpty() ||
        (!hash.isEmpty() && QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) != hash)) {
        *error = QStringLiteral("Die Integrität der Archivdatei konnte nicht bestätigt werden.");
        return false;
    }
    return exportBytes(path, bytes, error);
}

void InvoiceEditor::savePdfAs(const Invoice &inv, QWidget *parent)
{
    const QString base = inv.isFinal() ? fmt::sanitizeFileName(InvoiceRenderer::title(inv) + QLatin1Char('_') + inv.number)
                                       : QStringLiteral("Rechnungsentwurf");
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QFileDialog dialog(parent);
    dialog.setOption(QFileDialog::DontUseNativeDialog);
    dialog.setWindowTitle(QStringLiteral("PDF speichern"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilter(QStringLiteral("PDF-Dokument (*.pdf)"));
    dialog.setDefaultSuffix(QStringLiteral("pdf"));
    dialog.setDirectory(!dir.isEmpty() && QFileInfo(dir).isDir() ? dir : QDir::homePath());
    dialog.selectFile(base + QStringLiteral(".pdf"));
    if (dialog.exec() != QDialog::Accepted) return;
    const QString path = dialog.selectedFiles().value(0);
    if (path.isEmpty()) return;
    if (isArchiveDestination(path, inv.pdfFile)) {
        QMessageBox::warning(parent, QStringLiteral("PDF speichern"), QStringLiteral("Bitte wählen Sie einen Zielpfad außerhalb des Archivs."));
        return;
    }
    QString err;
    const bool ok = inv.isFinal() && !inv.pdfFile.isEmpty() ? copyArchivedFile(inv.pdfFile, inv.pdfSha256, path, &err)
                                                            : exporter::writePdf(inv, path, false, &err);
    if (!ok) {
        QMessageBox::warning(parent, QStringLiteral("PDF speichern"), err);
        return;
    }
    if (inv.id > 0) Database::instance().audit(QStringLiteral("PDF exportiert"), inv.id, path);
    QMessageBox::information(parent, QStringLiteral("PDF speichern"), QStringLiteral("PDF gespeichert:\n%1").arg(QDir::toNativeSeparators(path)));
}

void InvoiceEditor::saveXmlAs(const Invoice &inv, QWidget *parent)
{
    if (!inv.isFinal()) {
        QMessageBox::information(parent, QStringLiteral("E-Rechnung"), QStringLiteral("E-Rechnungen können nur für festgeschriebene Rechnungen erzeugt werden."));
        return;
    }
    const ValidationResult r = inv.xmlFile.isEmpty() ? validation::checkEInvoice(inv, inv.seller) : ValidationResult{};
    if (!r.ok()) {
        QMessageBox::warning(parent, QStringLiteral("E-Rechnung"), QStringLiteral("Für eine gültige E-Rechnung fehlen Angaben:\n\n• ") +
                                                                       r.errors.join(QStringLiteral("\n• ")));
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getSaveFileName(parent, QStringLiteral("XRechnung speichern"),
                                                      dir + QLatin1Char('/') + fmt::sanitizeFileName(inv.number) + QStringLiteral("_xrechnung.xml"),
                                                      QStringLiteral("XRechnung (*.xml)"));
    if (path.isEmpty()) return;
    if (isArchiveDestination(path, inv.xmlFile)) {
        QMessageBox::warning(parent, QStringLiteral("E-Rechnung"), QStringLiteral("Bitte wählen Sie einen Zielpfad außerhalb des Archivs."));
        return;
    }
    QString err;
    const bool ok = inv.xmlFile.isEmpty() ? exportBytes(path, exporter::xrechnungXml(inv), &err)
                                          : copyArchivedFile(inv.xmlFile, inv.xmlSha256, path, &err);
    if (!ok) {
        QMessageBox::warning(parent, QStringLiteral("E-Rechnung"), err);
        return;
    }
    Database::instance().audit(QStringLiteral("XRechnung exportiert"), inv.id, path);
    QMessageBox::information(parent, QStringLiteral("E-Rechnung"), QStringLiteral("XRechnung gespeichert:\n%1").arg(QDir::toNativeSeparators(path)));
}
