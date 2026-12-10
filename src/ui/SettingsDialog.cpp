#include "SettingsDialog.h"
#include "SettingsPages.h"
#include "core/Database.h"
#include "core/Validation.h"
#include "output/Exporter.h"
#include "update/Updater.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

static QWidget *scrolled(QWidget *w)
{
    auto *s = new QScrollArea;
    s->setWidgetResizable(true);
    s->setFrameShape(QFrame::NoFrame);
    s->setWidget(w);
    return s;
}

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Einstellungen"));
    resize(1100, 760);
    const CompanySettings s = Database::instance().company();
    m_company = new CompanyPage;
    m_tax = new TaxPage;
    m_bank = new BankPage;
    m_invoice = new InvoiceSettingsPage;
    m_design = new DesignPage;
    for (SettingsPage *p : std::initializer_list<SettingsPage *>{m_company, m_tax, m_bank, m_invoice, m_design}) p->load(s);
    m_invoice->setNextCounter(Database::instance().nextCounter(QDate::currentDate()));
    m_design->setCollector([this, s] {
        CompanySettings c = s;
        m_company->store(c);
        m_tax->store(c);
        m_bank->store(c);
        m_invoice->store(c);
        return c;
    });

    auto tabTitle = [](const QString &t) { return QString(t).replace(QLatin1Char('&'), QStringLiteral("&&")); };
    m_tabs = new QTabWidget;
    m_tabs->addTab(scrolled(m_company), tabTitle(m_company->title()));
    m_tabs->addTab(scrolled(m_tax), tabTitle(m_tax->title()));
    m_tabs->addTab(scrolled(m_bank), tabTitle(m_bank->title()));
    m_tabs->addTab(scrolled(m_invoice), tabTitle(m_invoice->title()));
    m_tabs->addTab(m_design, tabTitle(m_design->title()));
    m_tabs->addTab(dataTab(), QStringLiteral("Daten && Sicherung"));
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int i) {
        if (m_tabs->widget(i) == m_design) {
            CompanySettings c;
            m_company->store(c);
            m_tax->setLegalForm(c.legalForm);
            m_design->activated();
        }
        if (i == 1) {
            CompanySettings c;
            m_company->store(c);
            m_tax->setLegalForm(c.legalForm);
        }
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("Speichern"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Abbrechen"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *v = new QVBoxLayout(this);
    v->addWidget(m_tabs);
    v->addWidget(new QLabel(QStringLiteral(
        "<span style='color:#5B6573'>Änderungen gelten für neue Rechnungen. Festgeschriebene Rechnungen behalten "
        "unverändert die Angaben zum Zeitpunkt ihrer Ausstellung (GoBD).</span>")));
    v->addWidget(buttons);
}

QWidget *SettingsDialog::dataTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *info = new QLabel(QStringLiteral(
        "<p><b>Datenverzeichnis:</b> %1</p>"
        "<p>Rechnungsdaten werden lokal in einer SQLite-Datenbank gespeichert. Festgeschriebene Rechnungen werden "
        "zusätzlich als PDF/A (und ggf. XRechnung-XML) schreibgeschützt im Archiv abgelegt und mit einer SHA-256-Prüfsumme "
        "gegen Veränderung gesichert.</p>"
        "<p><b>Aufbewahrungspflicht:</b> Rechnungen sind 8 Jahre aufzubewahren (§ 14b UStG, § 147 AO, "
        "§ 257 HGB – seit 2025), E-Rechnungen im Originalformat (XML). Erstellen Sie regelmäßig Datensicherungen "
        "auf einem externen Datenträger.</p>")
                               .arg(QDir::toNativeSeparators(Database::dataDir()).toHtmlEscaped()));
    info->setWordWrap(true);
    info->setTextFormat(Qt::RichText);
    v->addWidget(info);
    m_updateCheck = new QCheckBox(QStringLiteral("Beim Start bei GitHub nach Updates suchen"));
    m_updateCheck->setChecked(Updater::automaticCheckEnabled());
    v->addWidget(m_updateCheck);

    auto *open = new QPushButton(QStringLiteral("Datenordner öffnen"));
    auto *backup = new QPushButton(QStringLiteral("Datensicherung erstellen…"));
    auto *verify = new QPushButton(QStringLiteral("Archiv-Integrität prüfen"));
    auto *auditExport = new QPushButton(QStringLiteral("Daten für Betriebsprüfung exportieren…"));
    auto *row = new QHBoxLayout;
    row->addWidget(open);
    row->addWidget(backup);
    row->addWidget(verify);
    row->addStretch(1);
    v->addLayout(row);
    v->addWidget(auditExport, 0, Qt::AlignLeft);

    auto *logLabel = new QLabel(QStringLiteral("<b>Änderungsprotokoll</b> (unveränderbar)"));
    v->addWidget(logLabel);
    auto *table = new QTableWidget;
    table->setColumnCount(4);
    table->setHorizontalHeaderLabels({QStringLiteral("Zeitpunkt"), QStringLiteral("Aktion"), QStringLiteral("Rechnung"),
                                      QStringLiteral("Details")});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    const auto log = Database::instance().auditLog();
    table->setRowCount(log.size());
    for (int r = 0; r < log.size(); ++r)
        for (int c = 0; c < 4; ++c) table->setItem(r, c, new QTableWidgetItem(log[r].value(c)));
    table->resizeColumnsToContents();
    v->addWidget(table, 1);

    connect(open, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(Database::dataDir())); });
    connect(auditExport, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Zielordner für die Datenüberlassung"));
        if (dir.isEmpty()) return;
        QString target, error;
        if (Database::instance().exportAuditData(dir, &target, &error))
            QMessageBox::information(this, QStringLiteral("Datenüberlassung"), QDir::toNativeSeparators(target));
        else
            QMessageBox::warning(this, QStringLiteral("Datenüberlassung"), error);
    });
    connect(backup, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Zielordner für die Datensicherung"));
        if (dir.isEmpty()) return;
        const QString target = dir + QStringLiteral("/RechnungsStudio-Sicherung-") +
                               QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        QDir().mkpath(target + QStringLiteral("/Archiv"));
        QString err;
        if (!Database::instance().backupTo(target + QStringLiteral("/rechnungen.db"), &err)) {
            QMessageBox::warning(this, QStringLiteral("Datensicherung"), err);
            return;
        }
        int copied = 0;
        const QString src = Database::dataDir();
        QDirIterator it(src, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            const QString rel = QDir(src).relativeFilePath(f);
            if (rel.startsWith(QLatin1String("rechnungen.db"))) continue;
            const QString dst = target + QLatin1Char('/') + rel;
            QDir().mkpath(QFileInfo(dst).path());
            if (QFile::copy(f, dst)) ++copied;
        }
        Database::instance().audit(QStringLiteral("Datensicherung"), 0, target);
        QMessageBox::information(this, QStringLiteral("Datensicherung"),
                                 QStringLiteral("Sicherung erstellt:\n%1\n\nDatenbank + %2 Dateien (Archiv, Logos).")
                                     .arg(QDir::toNativeSeparators(target)).arg(copied));
    });
    connect(verify, &QPushButton::clicked, this, [this] {
        int ok = 0, bad = 0;
        QStringList problems;
        for (const InvoiceRow &r : Database::instance().invoiceRows()) {
            if (r.status == InvoiceStatus::Draft) continue;
            const Invoice inv = Database::instance().invoice(r.id);
            const bool pdfOk = !inv.pdfSha256.isEmpty() && exporter::sha256OfFile(inv.pdfFile) == inv.pdfSha256;
            const bool xmlOk = inv.xmlFile.isEmpty() || (QFile::exists(inv.xmlFile) &&
                (inv.xmlSha256.isEmpty() || exporter::sha256OfFile(inv.xmlFile) == inv.xmlSha256));
            if (!pdfOk || !xmlOk) {
                ++bad;
                problems << inv.number;
            } else {
                ++ok;
            }
        }
        if (bad == 0)
            QMessageBox::information(this, QStringLiteral("Archiv-Integrität"),
                                     QStringLiteral("Alle %1 archivierten Rechnungen sind unverändert.").arg(ok));
        else
            QMessageBox::warning(this, QStringLiteral("Archiv-Integrität"),
                                 QStringLiteral("%1 Datei(en) fehlen oder wurden verändert:\n%2").arg(bad).arg(problems.join(QStringLiteral(", "))));
    });
    return w;
}

void SettingsDialog::accept()
{
    for (SettingsPage *p : std::initializer_list<SettingsPage *>{m_company, m_tax, m_bank, m_invoice, m_design}) {
        QString err;
        if (!p->validate(&err)) {
            QMessageBox::warning(this, p->title(), err);
            return;
        }
    }
    CompanySettings s = Database::instance().company();
    m_company->store(s);
    m_tax->store(s);
    m_bank->store(s);
    m_invoice->store(s);
    m_design->store(s);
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
    Updater::setAutomaticCheckEnabled(m_updateCheck->isChecked());
    if (m_invoice->nextCounter() != db.nextCounter(QDate::currentDate())) db.setNextCounter(m_invoice->nextCounter());
    db.audit(QStringLiteral("Einstellungen geändert"), 0, QString());
    QDialog::accept();
}
