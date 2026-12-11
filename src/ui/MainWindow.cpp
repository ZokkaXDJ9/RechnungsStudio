#include "MainWindow.h"
#include "CustomerDialog.h"
#include "InvoiceEditor.h"
#include "LicenseDialog.h"
#include "SettingsDialog.h"
#include "SetupWizard.h"
#include "core/Countries.h"
#include "core/Database.h"
#include "core/Format.h"
#include "core/License.h"
#include "core/Validation.h"
#include "output/Exporter.h"
#include "output/InvoiceRenderer.h"
#include "update/Updater.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QTableWidget *makeTable(const QStringList &headers)
{
    auto *t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->hide();
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setAlternatingRowColors(true);
    t->setSortingEnabled(false);
    t->setShowGrid(false);
    t->horizontalHeader()->setHighlightSections(false);
    t->verticalHeader()->setDefaultSectionSize(30);
    return t;
}

QTableWidgetItem *cell(const QString &text, qint64 id = 0, Qt::Alignment al = Qt::AlignLeft)
{
    auto *i = new QTableWidgetItem(text);
    i->setData(Qt::UserRole, id);
    i->setTextAlignment(al | Qt::AlignVCenter);
    return i;
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("RechnungsStudio"));
    resize(1320, 820);

    m_tabs = new QTabWidget;
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(buildInvoicesTab(), QStringLiteral("Rechnungen"));
    m_tabs->addTab(buildCustomersTab(), QStringLiteral("Kunden"));
    m_tabs->addTab(buildArticlesTab(), QStringLiteral("Artikel && Leistungen"));

    auto *central = new QWidget;
    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(12, 8, 12, 8);
    m_companyLabel = new QLabel;
    m_companyLabel->setTextFormat(Qt::RichText);
    v->addWidget(m_companyLabel);
    m_licenseBanner = new QFrame;
    m_licenseBanner->setObjectName(QStringLiteral("licenseBanner"));
    m_licenseBanner->setStyleSheet(QStringLiteral("#licenseBanner { background: #F3F5F8; border-radius: 6px; }"));
    auto *licenseLayout = new QHBoxLayout(m_licenseBanner);
    m_licenseText = new QLabel;
    m_licenseText->setTextFormat(Qt::PlainText);
    m_licenseText->setWordWrap(true);
    auto *enterLicense = new QPushButton(QStringLiteral("Lizenz eingeben…"));
    connect(enterLicense, &QPushButton::clicked, this, &MainWindow::openLicense);
    licenseLayout->addWidget(m_licenseText, 1);
    licenseLayout->addWidget(enterLicense);
    v->addWidget(m_licenseBanner);
    v->addWidget(m_tabs, 1);
    setCentralWidget(central);

    m_updater = new Updater(this);
    buildMenus();
    refreshAll();
    if (!qEnvironmentVariableIsSet("RS_SCREENSHOTS"))
        QTimer::singleShot(1500, m_updater, &Updater::checkOnStartup);
    statusBar()->showMessage(QStringLiteral("Daten: %1").arg(QDir::toNativeSeparators(Database::dataDir())));
}

void MainWindow::buildMenus()
{
    auto *tb = addToolBar(QStringLiteral("Aktionen"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextOnly);
    tb->setObjectName(QStringLiteral("mainToolbar"));

    auto *aNew = tb->addAction(QStringLiteral("＋ Neue Rechnung"), this, [this] { newInvoice(); });
    aNew->setShortcut(QKeySequence::New);
    tb->addAction(QStringLiteral("Öffnen"), this, [this] { openInvoice(currentInvoiceId()); });
    tb->addAction(QStringLiteral("Duplizieren"), this, &MainWindow::duplicateInvoice);
    tb->addSeparator();
    tb->addAction(QStringLiteral("PDF speichern"), this, &MainWindow::exportPdf);
    auto *aPrint = tb->addAction(QStringLiteral("Drucken"), this, &MainWindow::printInvoice);
    aPrint->setShortcut(QKeySequence::Print);
    tb->addAction(QStringLiteral("E-Rechnung (XML)"), this, &MainWindow::exportXml);
    tb->addSeparator();
    tb->addAction(QStringLiteral("Zahlung erfassen"), this, &MainWindow::markPaid);
    tb->addAction(QStringLiteral("Stornieren"), this, &MainWindow::cancelInvoice);
    tb->addAction(QStringLiteral("Entwurf löschen"), this, &MainWindow::deleteDraft);
    tb->addSeparator();
    tb->addAction(QStringLiteral("Einstellungen"), this, &MainWindow::openSettings);

    auto *file = menuBar()->addMenu(QStringLiteral("&Datei"));
    file->addAction(QStringLiteral("Neue Rechnung"), QKeySequence::New, this, [this] { newInvoice(); });
    file->addAction(QStringLiteral("Neuer Kunde…"), this, [this] {
        CustomerDialog dlg(Customer(), this);
        if (dlg.exec() == QDialog::Accepted) {
            Customer c = dlg.customer();
            Database::instance().saveCustomer(c);
            refreshCustomers();
        }
    });
    file->addSeparator();
    file->addAction(QStringLiteral("PDF speichern…"), this, &MainWindow::exportPdf);
    file->addAction(QStringLiteral("Drucken…"), QKeySequence::Print, this, &MainWindow::printInvoice);
    file->addSeparator();
    file->addAction(QStringLiteral("Beenden"), QKeySequence::Quit, qApp, &QApplication::quit);

    auto *extras = menuBar()->addMenu(QStringLiteral("&Extras"));
    extras->addAction(QStringLiteral("Einstellungen…"), QKeySequence::Preferences, this, &MainWindow::openSettings);
    extras->addAction(QStringLiteral("Einrichtungsassistent erneut ausführen…"), this, &MainWindow::runWizard);
    extras->addAction(QStringLiteral("Datenordner öffnen"), this,
                      [] { QDesktopServices::openUrl(QUrl::fromLocalFile(Database::dataDir())); });
    auto *updates = extras->addAction(QStringLiteral("Beim Start nach Updates suchen"));
    updates->setCheckable(true);
    connect(extras, &QMenu::aboutToShow, this, [updates] {
        updates->setChecked(Updater::automaticCheckEnabled());
    });
    connect(updates, &QAction::triggered, this, &Updater::setAutomaticCheckEnabled);

    auto *help = menuBar()->addMenu(QStringLiteral("&Hilfe"));
    help->addAction(QStringLiteral("Lizenz…"), this, &MainWindow::openLicense);
    help->addAction(QStringLiteral("Nach Updates suchen…"), m_updater, &Updater::checkInteractive);
    help->addAction(QStringLiteral("Rechtliche Grundlagen…"), this, &MainWindow::showLegal);
    help->addAction(QStringLiteral("Über RechnungsStudio…"), this, &MainWindow::showAbout);
}

QWidget *MainWindow::buildInvoicesTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    m_dashboard = new QLabel;
    m_dashboard->setTextFormat(Qt::RichText);
    m_dashboard->setStyleSheet(QStringLiteral("QLabel { background: #F3F5F8; border-radius: 8px; padding: 10px 14px; font-size: 10.5pt; }"));
    v->addWidget(m_dashboard);

    auto *filterRow = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText(QStringLiteral("Suchen nach Nummer oder Kunde…"));
    m_search->setClearButtonEnabled(true);
    m_statusFilter = new QComboBox;
    m_statusFilter->addItems({QStringLiteral("Alle"), QStringLiteral("Entwürfe"), QStringLiteral("Offen"),
                              QStringLiteral("Überfällig"), QStringLiteral("Bezahlt"), QStringLiteral("Storniert")});
    filterRow->addWidget(m_search, 1);
    filterRow->addWidget(new QLabel(QStringLiteral("Status:")));
    filterRow->addWidget(m_statusFilter);
    v->addLayout(filterRow);

    m_invoices = makeTable({QStringLiteral("Rechnungsnr."), QStringLiteral("Art"), QStringLiteral("Datum"),
                            QStringLiteral("Kunde"), QStringLiteral("Betrag"), QStringLiteral("Fällig"), QStringLiteral("Status")});
    m_invoices->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    v->addWidget(m_invoices, 1);

    connect(m_search, &QLineEdit::textChanged, this, &MainWindow::refreshInvoices);
    connect(m_statusFilter, &QComboBox::currentIndexChanged, this, &MainWindow::refreshInvoices);
    connect(m_invoices, &QTableWidget::cellDoubleClicked, this, [this] { openInvoice(currentInvoiceId()); });
    return w;
}

QWidget *MainWindow::buildCustomersTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *row = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("＋ Neuer Kunde"));
    auto *edit = new QPushButton(QStringLiteral("Bearbeiten"));
    auto *del = new QPushButton(QStringLiteral("Löschen"));
    auto *inv = new QPushButton(QStringLiteral("Rechnung für Kunden erstellen"));
    for (QPushButton *b : {add, edit, del, inv}) row->addWidget(b);
    row->addStretch(1);
    v->addLayout(row);
    m_customers = makeTable({QStringLiteral("Kundennr."), QStringLiteral("Name"), QStringLiteral("Ort"), QStringLiteral("Land"),
                             QStringLiteral("Typ"), QStringLiteral("E-Mail"), QStringLiteral("USt-IdNr.")});
    m_customers->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    v->addWidget(m_customers, 1);

    auto editCustomer = [this] {
        const qint64 id = currentCustomerId();
        if (!id) return;
        CustomerDialog dlg(Database::instance().customer(id), this);
        if (dlg.exec() != QDialog::Accepted) return;
        Customer c = dlg.customer();
        Database::instance().saveCustomer(c);
        refreshCustomers();
    };
    connect(add, &QPushButton::clicked, this, [this] {
        CustomerDialog dlg(Customer(), this);
        if (dlg.exec() != QDialog::Accepted) return;
        Customer c = dlg.customer();
        Database::instance().saveCustomer(c);
        refreshCustomers();
    });
    connect(edit, &QPushButton::clicked, this, editCustomer);
    connect(m_customers, &QTableWidget::cellDoubleClicked, this, editCustomer);
    connect(del, &QPushButton::clicked, this, [this] {
        const qint64 id = currentCustomerId();
        if (!id) return;
        if (QMessageBox::question(this, QStringLiteral("Kunde löschen"),
                                  QStringLiteral("Kunden wirklich löschen?\n\nBereits ausgestellte Rechnungen bleiben "
                                                 "unverändert erhalten (die Empfängerdaten sind dort gespeichert).")) != QMessageBox::Yes)
            return;
        Database::instance().deleteCustomer(id);
        refreshCustomers();
    });
    connect(inv, &QPushButton::clicked, this, [this] {
        if (const qint64 id = currentCustomerId()) newInvoice(id);
    });
    return w;
}

QWidget *MainWindow::buildArticlesTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *row = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("＋ Neuer Artikel / Leistung"));
    auto *edit = new QPushButton(QStringLiteral("Bearbeiten"));
    auto *del = new QPushButton(QStringLiteral("Löschen"));
    for (QPushButton *b : {add, edit, del}) row->addWidget(b);
    row->addStretch(1);
    v->addLayout(row);
    m_articles = makeTable({QStringLiteral("Nr."), QStringLiteral("Bezeichnung"), QStringLiteral("Einheit"),
                            QStringLiteral("Preis netto"), QStringLiteral("USt")});
    m_articles->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    v->addWidget(m_articles, 1);

    auto editArticle = [this] {
        const qint64 id = currentArticleId();
        if (!id) return;
        for (const Article &a : Database::instance().articles()) {
            if (a.id != id) continue;
            ArticleDialog dlg(a, this);
            if (dlg.exec() != QDialog::Accepted) return;
            Article na = dlg.article();
            Database::instance().saveArticle(na);
            refreshArticles();
            return;
        }
    };
    connect(add, &QPushButton::clicked, this, [this] {
        Article a;
        a.unit = Database::instance().company().defaultUnit;
        a.vatRate = Database::instance().company().defaultVatRate;
        ArticleDialog dlg(a, this);
        if (dlg.exec() != QDialog::Accepted) return;
        a = dlg.article();
        Database::instance().saveArticle(a);
        refreshArticles();
    });
    connect(edit, &QPushButton::clicked, this, editArticle);
    connect(m_articles, &QTableWidget::cellDoubleClicked, this, editArticle);
    connect(del, &QPushButton::clicked, this, [this] {
        const qint64 id = currentArticleId();
        if (!id) return;
        if (QMessageBox::question(this, QStringLiteral("Artikel löschen"), QStringLiteral("Artikel wirklich löschen?")) != QMessageBox::Yes)
            return;
        Database::instance().deleteArticle(id);
        refreshArticles();
    });
    return w;
}

// ------------------------------------------------------------------ refresh

void MainWindow::refreshAll()
{
    const CompanySettings s = Database::instance().company();
    m_companyLabel->setText(QStringLiteral("<span style='font-size:14pt; font-weight:600; color:%1'>%2</span>"
                                           "<span style='color:#5B6573'>&nbsp;&nbsp;%3</span>")
                                .arg(s.accentColor.name(), s.displayName().toHtmlEscaped(),
                                     (s.street + QStringLiteral(", ") + s.zipCity()).toHtmlEscaped()));
    refreshInvoices();
    refreshCustomers();
    refreshArticles();
    refreshLicenseBanner();
}

void MainWindow::refreshInvoices()
{
    const QList<InvoiceRow> rows = Database::instance().invoiceRows();
    const QString search = m_search->text().trimmed();
    const int filter = m_statusFilter->currentIndex();
    const QDate today = QDate::currentDate();

    qint64 open = 0, overdue = 0, yearRevenue = 0;
    int openCount = 0, overdueCount = 0, drafts = 0;
    for (const InvoiceRow &r : rows) {
        if (r.currency != QLatin1String("EUR")) continue;
        if (r.status == InvoiceStatus::Draft) { ++drafts; continue; }
        if (r.date.year() == today.year()) yearRevenue += r.grossCents;
        if (r.status == InvoiceStatus::Final && r.kind == InvoiceKind::Invoice) {
            open += r.grossCents;
            ++openCount;
            if (r.dueDate.isValid() && r.dueDate < today) { overdue += r.grossCents; ++overdueCount; }
        }
    }
    const QString de = QStringLiteral("de");
    m_dashboard->setText(QStringLiteral(
        "Offene Posten: <b>%1</b> (%2)&nbsp;&nbsp;&nbsp;·&nbsp;&nbsp;&nbsp;"
        "<span style='color:%3'>Überfällig: <b>%4</b> (%5)</span>&nbsp;&nbsp;&nbsp;·&nbsp;&nbsp;&nbsp;"
        "Umsatz %6 (brutto): <b>%7</b>&nbsp;&nbsp;&nbsp;·&nbsp;&nbsp;&nbsp;Entwürfe: <b>%8</b>")
                             .arg(fmt::money(open, QStringLiteral("EUR"), de)).arg(openCount)
                             .arg(overdue > 0 ? QStringLiteral("#B42318") : QStringLiteral("#374151"))
                             .arg(fmt::money(overdue, QStringLiteral("EUR"), de)).arg(overdueCount)
                             .arg(today.year()).arg(fmt::money(yearRevenue, QStringLiteral("EUR"), de)).arg(drafts));

    const qint64 keep = currentInvoiceId();
    m_invoices->setRowCount(0);
    for (const InvoiceRow &r : rows) {
        const bool isOverdue = r.status == InvoiceStatus::Final && r.kind == InvoiceKind::Invoice &&
                               r.dueDate.isValid() && r.dueDate < today && r.grossCents > 0;
        switch (filter) {
        case 1: if (r.status != InvoiceStatus::Draft) continue; break;
        case 2: if (r.status != InvoiceStatus::Final) continue; break;
        case 3: if (!isOverdue) continue; break;
        case 4: if (r.status != InvoiceStatus::Paid) continue; break;
        case 5: if (r.status != InvoiceStatus::Cancelled) continue; break;
        default: break;
        }
        if (!search.isEmpty() && !r.number.contains(search, Qt::CaseInsensitive) &&
            !r.customerName.contains(search, Qt::CaseInsensitive))
            continue;
        const int row = m_invoices->rowCount();
        m_invoices->insertRow(row);
        m_invoices->setItem(row, 0, cell(r.number.isEmpty() ? QStringLiteral("(Entwurf)") : r.number, r.id));
        m_invoices->setItem(row, 1, cell(r.kind == InvoiceKind::Cancellation ? QStringLiteral("Storno") : QStringLiteral("Rechnung"), r.id));
        m_invoices->setItem(row, 2, cell(fmt::date(r.date, de), r.id));
        m_invoices->setItem(row, 3, cell(r.customerName, r.id));
        m_invoices->setItem(row, 4, cell(fmt::money(r.grossCents, r.currency, de), r.id, Qt::AlignRight));
        m_invoices->setItem(row, 5, cell(r.status == InvoiceStatus::Final ? fmt::date(r.dueDate, de) : QString(), r.id));
        QString st = statusName(r.status);
        QColor col(0x37, 0x41, 0x51);
        if (r.status == InvoiceStatus::Draft) col = QColor(0x8A, 0x94, 0xA3);
        if (r.status == InvoiceStatus::Final) col = QColor(0x1D, 0x4E, 0xD8);
        if (r.status == InvoiceStatus::Paid) {
            col = QColor(0x1B, 0x7F, 0x3B);
            if (r.paidDate.isValid()) st += QStringLiteral(" am ") + fmt::date(r.paidDate, de);
        }
        if (r.status == InvoiceStatus::Cancelled) col = QColor(0x9C, 0xA3, 0xAF);
        if (r.kind == InvoiceKind::Cancellation && r.status == InvoiceStatus::Final) { st = QStringLiteral("Storno ausgestellt"); col = QColor(0x6B, 0x72, 0x80); }
        if (isOverdue) { st = QStringLiteral("Überfällig"); col = QColor(0xB4, 0x23, 0x18); }
        auto *si = cell(QStringLiteral("● ") + st, r.id);
        si->setForeground(col);
        m_invoices->setItem(row, 6, si);
        if (r.status == InvoiceStatus::Cancelled)
            for (int c = 0; c < 6; ++c) {
                QFont f = m_invoices->item(row, c)->font();
                f.setStrikeOut(true);
                m_invoices->item(row, c)->setFont(f);
                m_invoices->item(row, c)->setForeground(QColor(0x9C, 0xA3, 0xAF));
            }
        if (r.id == keep) m_invoices->selectRow(row);
    }
    m_invoices->resizeColumnsToContents();
    m_invoices->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
}

void MainWindow::refreshCustomers()
{
    const QList<Customer> list = Database::instance().customers();
    m_customers->setRowCount(list.size());
    for (int r = 0; r < list.size(); ++r) {
        const Customer &c = list[r];
        m_customers->setItem(r, 0, cell(c.number, c.id));
        m_customers->setItem(r, 1, cell(c.displayName(), c.id));
        m_customers->setItem(r, 2, cell(c.zip + QLatin1Char(' ') + c.city, c.id));
        m_customers->setItem(r, 3, cell(countries::name(c.country), c.id));
        m_customers->setItem(r, 4, cell(c.business ? QStringLiteral("Unternehmen") : QStringLiteral("Privat"), c.id));
        m_customers->setItem(r, 5, cell(c.email, c.id));
        m_customers->setItem(r, 6, cell(c.vatId, c.id));
    }
    m_customers->resizeColumnsToContents();
    m_customers->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
}

void MainWindow::refreshArticles()
{
    const QList<Article> list = Database::instance().articles();
    m_articles->setRowCount(list.size());
    for (int r = 0; r < list.size(); ++r) {
        const Article &a = list[r];
        m_articles->setItem(r, 0, cell(a.number, a.id));
        m_articles->setItem(r, 1, cell(a.description.section(QLatin1Char('\n'), 0, 0), a.id));
        m_articles->setItem(r, 2, cell(a.unit, a.id));
        m_articles->setItem(r, 3, cell(fmt::money(a.priceCents, QStringLiteral("EUR"), QStringLiteral("de")), a.id, Qt::AlignRight));
        m_articles->setItem(r, 4, cell(fmt::percent(a.vatRate, QStringLiteral("de")), a.id));
    }
    m_articles->resizeColumnsToContents();
    m_articles->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
}

static qint64 selectedId(QTableWidget *t)
{
    const int r = t->currentRow();
    if (r < 0 || !t->item(r, 0)) return 0;
    return t->item(r, 0)->data(Qt::UserRole).toLongLong();
}

qint64 MainWindow::currentInvoiceId() const { return selectedId(m_invoices); }
qint64 MainWindow::currentCustomerId() const { return selectedId(m_customers); }
qint64 MainWindow::currentArticleId() const { return selectedId(m_articles); }

// ------------------------------------------------------------------ actions

void MainWindow::newInvoice(qint64 customerId)
{
    Invoice inv;
    if (customerId > 0) {
        inv.customerId = customerId;
        inv.customer = Database::instance().customer(customerId);
    }
    InvoiceEditor ed(inv, this);
    ed.exec();
    m_tabs->setCurrentIndex(0);
    refreshInvoices();
    refreshLicenseBanner();
}

void MainWindow::openInvoice(qint64 id)
{
    if (!id) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Bitte zuerst eine Rechnung in der Liste auswählen."));
        return;
    }
    InvoiceEditor ed(Database::instance().invoice(id), this);
    ed.exec();
    refreshInvoices();
    refreshLicenseBanner();
}

void MainWindow::duplicateInvoice()
{
    const qint64 id = currentInvoiceId();
    if (!id) return;
    const Invoice src = Database::instance().invoice(id);
    Invoice copy = src;
    copy.id = 0;
    copy.number.clear();
    copy.kind = InvoiceKind::Invoice;
    copy.status = InvoiceStatus::Draft;
    copy.date = copy.serviceFrom = QDate::currentDate();
    copy.serviceTo = {};
    copy.buyerReference.clear();
    copy.refInvoiceId = 0;
    copy.refDate = {};
    copy.refNumber.clear();
    copy.pdfFile.clear();
    copy.pdfSha256.clear();
    copy.xmlFile.clear();
    copy.finalizedAt = {};
    copy.paidDate = {};
    if (src.kind == InvoiceKind::Cancellation)
        for (InvoiceItem &it : copy.items) it.quantity = -it.quantity;
    copy.seller = Database::instance().company();
    QString err;
    if (!Database::instance().saveDraft(copy, &err)) {
        QMessageBox::warning(this, windowTitle(), err);
        return;
    }
    openInvoice(copy.id);
}

void MainWindow::deleteDraft()
{
    const qint64 id = currentInvoiceId();
    if (!id) return;
    const Invoice inv = Database::instance().invoice(id);
    if (inv.isFinal()) {
        QMessageBox::information(this, windowTitle(),
                                 QStringLiteral("Festgeschriebene Rechnungen dürfen nicht gelöscht werden (GoBD, § 14b UStG). "
                                                "Verwenden Sie stattdessen „Stornieren“."));
        return;
    }
    if (QMessageBox::question(this, windowTitle(), QStringLiteral("Entwurf wirklich löschen?")) != QMessageBox::Yes) return;
    QString err;
    if (!Database::instance().deleteDraft(id, &err)) QMessageBox::warning(this, windowTitle(), err);
    refreshInvoices();
}

void MainWindow::markPaid()
{
    const qint64 id = currentInvoiceId();
    if (!id) return;
    const Invoice inv = Database::instance().invoice(id);
    if (inv.kind == InvoiceKind::Cancellation || (inv.status != InvoiceStatus::Final && inv.status != InvoiceStatus::Paid)) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Zahlungen können nur für offene, festgeschriebene Rechnungen erfasst werden."));
        return;
    }
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Zahlungseingang"));
    auto *form = new QFormLayout(&dlg);
    auto *date = new QDateEdit(inv.paidDate.isValid() ? inv.paidDate : QDate::currentDate());
    date->setCalendarPopup(true);
    date->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    auto *paid = new QCheckBox(QStringLiteral("Rechnung ist bezahlt"));
    paid->setChecked(true);
    form->addRow(QStringLiteral("Rechnung"), new QLabel(inv.number + QStringLiteral(" – ") +
                                                       fmt::money(inv.totals().grossCents, inv.currency, QStringLiteral("de"))));
    form->addRow(QStringLiteral("Zahlungsdatum"), date);
    form->addRow(paid);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(bb);
    if (dlg.exec() != QDialog::Accepted) return;
    QString err;
    if (!Database::instance().setStatus(id, paid->isChecked() ? InvoiceStatus::Paid : InvoiceStatus::Final,
                                        paid->isChecked() ? date->date() : QDate(), &err))
        QMessageBox::warning(this, windowTitle(), err);
    refreshInvoices();
}

void MainWindow::cancelInvoice()
{
    const qint64 id = currentInvoiceId();
    if (!id) return;
    const Invoice orig = Database::instance().invoice(id);
    if (orig.status == InvoiceStatus::Draft) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Entwürfe können einfach gelöscht oder bearbeitet werden."));
        return;
    }
    if (orig.status == InvoiceStatus::Cancelled || orig.kind == InvoiceKind::Cancellation) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Diese Rechnung wurde bereits storniert bzw. ist selbst eine Stornorechnung."));
        return;
    }
    const bool mayIssue = LicenseDialog::ensureCanIssue(this);
    refreshLicenseBanner();
    if (!mayIssue) return;
    QMessageBox box(QMessageBox::Question, QStringLiteral("Rechnung stornieren"),
                    QStringLiteral("<p>Rechnung <b>%1</b> stornieren?</p><p>Es wird eine Stornorechnung mit eigener Nummer und "
                                   "negativen Beträgen erstellt, die auf die Originalrechnung verweist. Die Originalrechnung "
                                   "bleibt unverändert archiviert (GoBD). Senden Sie die Stornorechnung Ihrem Kunden zu.</p>")
                        .arg(orig.number.toHtmlEscaped()),
                    QMessageBox::Yes | QMessageBox::Cancel, this);
    auto *correct = new QCheckBox(QStringLiteral("Anschließend korrigierte Rechnung als neuen Entwurf anlegen"));
    correct->setChecked(true);
    box.setCheckBox(correct);
    box.button(QMessageBox::Yes)->setText(QStringLiteral("Stornieren"));
    box.button(QMessageBox::Cancel)->setText(QStringLiteral("Abbrechen"));
    if (box.exec() != QMessageBox::Yes) return;

    Invoice st;
    st.kind = InvoiceKind::Cancellation;
    st.customerId = orig.customerId;
    st.customer = orig.customer;
    st.items = orig.items;
    for (InvoiceItem &it : st.items) it.quantity = -it.quantity;
    st.date = QDate::currentDate();
    st.serviceFrom = orig.serviceFrom;
    st.serviceTo = orig.serviceTo;
    st.paymentDays = 0;
    st.tax = orig.tax;
    st.supply = orig.supply;
    st.shipTo = orig.shipTo;
    st.shipName = orig.shipName;
    st.shipStreet = orig.shipStreet;
    st.shipZip = orig.shipZip;
    st.shipCity = orig.shipCity;
    st.shipCountry = orig.shipCountry;
    st.incoterms = orig.incoterms;
    st.currency = orig.currency;
    st.eurRate = orig.eurRate;
    st.language = orig.language;
    st.buyerReference = orig.buyerReference;
    st.realEstateNotice = orig.realEstateNotice;
    st.refInvoiceId = orig.id;
    st.refNumber = orig.number;
    st.refDate = orig.date;
    const bool en = st.language == QLatin1String("en");
    st.introText = en ? QStringLiteral("Dear Sir or Madam,\n\nwe hereby cancel invoice no. %1 dated %2 in full.")
                            .arg(orig.number, fmt::date(orig.date, st.language))
                      : QStringLiteral("Sehr geehrte Damen und Herren,\n\nhiermit stornieren wir die Rechnung Nr. %1 vom %2 vollständig.")
                            .arg(orig.number, fmt::date(orig.date, st.language));
    const CompanySettings company = Database::instance().company();
    st.closingText = en ? company.closingTextEn : company.closingText;
    st.seller = company;

    QString err;
    if (!Database::instance().saveDraft(st, &err) || !Database::instance().finalize(st, &err)) {
        QMessageBox::critical(this, windowTitle(), err);
        refreshInvoices();
        return;
    }
    refreshInvoices();

    QMessageBox done(QMessageBox::Information, QStringLiteral("Storno"),
                     QStringLiteral("Stornorechnung <b>%1</b> wurde erstellt.").arg(st.number.toHtmlEscaped()), QMessageBox::NoButton, this);
    QPushButton *pdf = done.addButton(QStringLiteral("PDF speichern…"), QMessageBox::AcceptRole);
    QPushButton *pr = done.addButton(QStringLiteral("Drucken…"), QMessageBox::AcceptRole);
    done.addButton(QStringLiteral("Weiter"), QMessageBox::RejectRole);
    done.exec();
    if (done.clickedButton() == pdf) InvoiceEditor::savePdfAs(st, this);
    else if (done.clickedButton() == pr) exporter::print(st, this);

    if (correct->isChecked()) {
        Invoice copy;
        copy.customerId = orig.customerId;
        copy.customer = orig.customer;
        copy.items = orig.items;
        copy.tax = orig.tax;
        copy.supply = orig.supply;
        copy.shipTo = orig.shipTo;
        copy.shipName = orig.shipName;
        copy.shipStreet = orig.shipStreet;
        copy.shipZip = orig.shipZip;
        copy.shipCity = orig.shipCity;
        copy.shipCountry = orig.shipCountry;
        copy.incoterms = orig.incoterms;
        copy.currency = orig.currency;
        copy.eurRate = orig.eurRate;
        copy.language = orig.language;
        copy.subject = orig.subject;
        copy.buyerReference = orig.buyerReference;
        copy.introText = orig.introText;
        copy.closingText = orig.closingText;
        copy.serviceFrom = orig.serviceFrom;
        copy.serviceTo = orig.serviceTo;
        copy.paymentDays = orig.paymentDays;
        copy.payableFrom = orig.payableFrom;
        copy.skontoPercent = orig.skontoPercent;
        copy.skontoDays = orig.skontoDays;
        copy.realEstateNotice = orig.realEstateNotice;
        copy.seller = company;
        if (Database::instance().saveDraft(copy, &err)) openInvoice(copy.id);
    }
}

void MainWindow::exportPdf()
{
    const qint64 id = currentInvoiceId();
    if (!id) return;
    Invoice inv = Database::instance().invoice(id);
    if (!inv.isFinal()) inv.seller = Database::instance().company();
    InvoiceEditor::savePdfAs(inv, this);
}

void MainWindow::printInvoice()
{
    const qint64 id = currentInvoiceId();
    if (!id) return;
    Invoice inv = Database::instance().invoice(id);
    if (!inv.isFinal()) inv.seller = Database::instance().company();
    exporter::print(inv, this);
}

void MainWindow::exportXml()
{
    const qint64 id = currentInvoiceId();
    if (!id) return;
    InvoiceEditor::saveXmlAs(Database::instance().invoice(id), this);
}

void MainWindow::openSettings()
{
    SettingsDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) refreshAll();
}

void MainWindow::runWizard()
{
    SetupWizard wiz(this);
    wiz.exec();
    refreshAll();
}

void MainWindow::openLicense()
{
    LicenseDialog dialog(this);
    dialog.exec();
    refreshLicenseBanner();
}

void MainWindow::refreshLicenseBanner()
{
    const auto status = license::status();
    m_licenseText->setText(license::statusText(status));
    m_licenseBanner->setVisible(status.state != license::State::Licensed);
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, QStringLiteral("Über RechnungsStudio"),
                       QStringLiteral("<h3>RechnungsStudio %1</h3>"
                                      "<p>Zetalon Studios · Rechnungsprogramm mit PDF/A, ZUGFeRD und XRechnung.</p>"
                                      "<p>Datenverzeichnis:<br>%2</p>"
                                      "<p><b>Verwendete Open-Source-Komponenten</b><br>"
                                      "Qt %3 – LGPL v3 (The Qt Company)<br>"
                                      "QR Code generator library – MIT License (Project Nayuki)</p>"
                                      "<p>%4<br>%5<br>%6</p>"
                                      "<p>Die Updateprüfung ruft GitHub auf. Rechnungs- und Lizenzdaten bleiben lokal.</p>"
                                      "<p style='color:#5B6573'>Hinweis: Die Software unterstützt bei der Einhaltung der "
                                      "gesetzlichen Vorgaben, ersetzt aber keine steuerliche Beratung.</p>")
                           .arg(QStringLiteral(APP_VERSION), QDir::toNativeSeparators(Database::dataDir()).toHtmlEscaped(),
                                QString::fromLatin1(qVersion()), license::statusText(license::status()).toHtmlEscaped(),
                                license::priceText().toHtmlEscaped(), license::purchaseContact().toHtmlEscaped()));
}

void MainWindow::showLegal()
{
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Rechtliche Grundlagen"));
    box.setTextFormat(Qt::RichText);
    box.setText(QStringLiteral(
        "<h3>Rechnungsprüfung und Archivierung</h3>"
        "<p><b>Pflichtangaben (§ 14 Abs. 4 UStG, Art. 226 MwStSystRL)</b><br>"
        "Name/Anschrift beider Parteien · Steuernummer oder USt-IdNr. · Rechnungsdatum · fortlaufende, einmalige "
        "Rechnungsnummer · Menge und Bezeichnung · Leistungsdatum bzw. -zeitraum · Entgelt nach Steuersätzen aufgeschlüsselt · "
        "Steuersatz und Steuerbetrag bzw. Hinweis auf Steuerbefreiung · vereinbarte Entgeltminderungen (Skonto) · "
        "Aufbewahrungshinweis bei Grundstücksleistungen an Privatpersonen.</p>"
        "<p><b>Sonderfälle</b><br>§ 19 UStG Kleinunternehmer · § 13b UStG / Art. 196 MwStSystRL Reverse Charge · "
        "§ 4 Nr. 1b, § 6a UStG innergemeinschaftliche Lieferung · § 4 Nr. 1a, § 6 UStG Ausfuhr · § 3a UStG Leistungsort · "
        "§ 33 UStDV Kleinbetragsrechnung bis 250 € · Art. 230 MwStSystRL Steuerbetrag in EUR bei Fremdwährung.</p>"
        "<p><b>Grenzüberschreitende Umsätze</b><br>Das Programm weist je nach Bestimmungsland und Leistungsart auf "
        "umsatzsteuerliche Sondergebiete, das EU-OSS-Verfahren (§ 18j UStG) und mögliche Sanktionen hin. "
        "Prüfen Sie die Anwendbarkeit für den konkreten Umsatz und Vertragspartner.</p>"
        "<p><b>Geschäftsbriefe</b><br>§ 37a, § 125a HGB, § 35a GmbHG, § 80 AktG: Rechtsform, Sitz, Registergericht, "
        "Registernummer, Geschäftsführung.</p>"
        "<p><b>GoBD &amp; Aufbewahrung</b><br>Festgeschriebene Rechnungen sind unveränderbar (Datenbank-Schutz), werden als "
        "PDF/A mit SHA-256-Prüfsumme archiviert, Korrekturen nur per Stornorechnung; lückenloses Änderungsprotokoll. "
        "Aufbewahrungsfrist für Rechnungen: 8 Jahre (§ 14b UStG, § 147 AO).</p>"
        "<p><b>E-Rechnung (Wachstumschancengesetz)</b><br>Empfang seit 01.01.2025 Pflicht; Ausstellung im inländischen "
        "B2B-Bereich grundsätzlich ab 2027 bei mehr als 800.000 € Vorjahresumsatz, ab 2028 nach Ablauf der allgemeinen "
        "Übergangsfrist. Ausnahmen gelten unter anderem für Kleinbetragsrechnungen und Kleinunternehmer. "
        "RechnungsStudio erzeugt ZUGFeRD/Factur-X "
        "(PDF/A-3, Profil EN 16931) und XRechnung 3.0 (CII).</p>"
        "<p><b>Datenschutz (DSGVO)</b><br>Alle Daten werden ausschließlich lokal gespeichert.</p>"
        "<p style='color:#5B6573'>Diese Übersicht ersetzt keine Steuerberatung. Prüfen Sie Sonderfälle mit Ihrer "
        "Steuerberatung.</p>"));
    box.exec();
}
