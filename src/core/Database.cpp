#include "Database.h"
#include "Format.h"
#include "output/Exporter.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QVariant>

static QString nowIso()
{
    return QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
}

Database &Database::instance()
{
    static Database db;
    return db;
}

static QString &dataDirOverride()
{
    static QString dir;
    return dir;
}

void Database::setDataDirOverride(const QString &dir)
{
    dataDirOverride() = dir;
}

QString Database::dataDir()
{
    QString dir = dataDirOverride().isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                                              : dataDirOverride();
    QDir().mkpath(dir);
    return dir;
}

QString Database::archiveDir()
{
    const QString dir = dataDir() + QStringLiteral("/Archiv");
    QDir().mkpath(dir);
    return dir;
}

QString Database::defaultDbPath()
{
    return dataDir() + QStringLiteral("/rechnungen.db");
}

bool Database::exec(const QString &sql, QString *error)
{
    QSqlQuery q(m_db);
    if (!q.exec(sql)) {
        if (error) *error = q.lastError().text();
        return false;
    }
    return true;
}

bool Database::open(const QString &file, QString *error)
{
    m_file = file;
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));
    m_db.setDatabaseName(file);
    if (!m_db.open()) {
        if (error) *error = m_db.lastError().text();
        return false;
    }
    exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    exec(QStringLiteral("PRAGMA journal_mode = WAL"));
    return migrate(error);
}

void Database::close()
{
    const QString name = m_db.connectionName();
    m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(name);
}

bool Database::migrate(QString *error)
{
    const QStringList stmts = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS customers (id INTEGER PRIMARY KEY AUTOINCREMENT, number TEXT UNIQUE, "
                       "name TEXT, data TEXT NOT NULL, created_at TEXT, updated_at TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS articles (id INTEGER PRIMARY KEY AUTOINCREMENT, number TEXT, "
                       "description TEXT NOT NULL, unit TEXT, price_cents INTEGER NOT NULL, vat_rate REAL NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS invoices (id INTEGER PRIMARY KEY AUTOINCREMENT, number TEXT UNIQUE, "
                       "kind INTEGER NOT NULL DEFAULT 0, status TEXT NOT NULL DEFAULT 'draft', customer_id INTEGER, "
                       "customer_name TEXT, invoice_date TEXT, due_date TEXT, gross_cents INTEGER, currency TEXT, "
                       "data TEXT NOT NULL, pdf_file TEXT, pdf_sha256 TEXT, xml_file TEXT, finalized_at TEXT, "
                       "paid_date TEXT, created_at TEXT, updated_at TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS audit_log (id INTEGER PRIMARY KEY AUTOINCREMENT, ts TEXT NOT NULL, "
                       "action TEXT NOT NULL, invoice_id INTEGER, details TEXT)"),
        // GoBD: festgeschriebene Rechnungen sind unveränderbar; nur Zahlungsstatus/Archivverweis dürfen sich ändern.
        QStringLiteral("CREATE TRIGGER IF NOT EXISTS invoices_immutable BEFORE UPDATE ON invoices "
                       "WHEN OLD.status <> 'draft' AND (NEW.data IS NOT OLD.data OR NEW.number IS NOT OLD.number "
                       "OR NEW.kind IS NOT OLD.kind OR NEW.invoice_date IS NOT OLD.invoice_date "
                       "OR NEW.gross_cents IS NOT OLD.gross_cents OR NEW.customer_name IS NOT OLD.customer_name "
                       "OR NEW.status = 'draft' OR NEW.finalized_at IS NOT OLD.finalized_at "
                       "OR (OLD.pdf_sha256 IS NOT NULL AND NEW.pdf_sha256 IS NOT OLD.pdf_sha256)) "
                       "BEGIN SELECT RAISE(ABORT, 'Festgeschriebene Rechnungen duerfen nicht geaendert werden (GoBD).'); END"),
        QStringLiteral("CREATE TRIGGER IF NOT EXISTS invoices_nodelete BEFORE DELETE ON invoices "
                       "WHEN OLD.status <> 'draft' "
                       "BEGIN SELECT RAISE(ABORT, 'Festgeschriebene Rechnungen duerfen nicht geloescht werden (GoBD).'); END"),
        QStringLiteral("CREATE TRIGGER IF NOT EXISTS audit_noupdate BEFORE UPDATE ON audit_log "
                       "BEGIN SELECT RAISE(ABORT, 'Protokoll ist unveraenderbar.'); END"),
        QStringLiteral("CREATE TRIGGER IF NOT EXISTS audit_nodelete BEFORE DELETE ON audit_log "
                       "BEGIN SELECT RAISE(ABORT, 'Protokoll ist unveraenderbar.'); END"),
    };
    for (const QString &s : stmts)
        if (!exec(s, error)) return false;
    if (!m_db.record(QStringLiteral("invoices")).contains(QStringLiteral("xml_sha256")) &&
        !exec(QStringLiteral("ALTER TABLE invoices ADD COLUMN xml_sha256 TEXT"), error))
        return false;
    if (!exec(QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS invoice_archive_immutable BEFORE UPDATE ON invoices "
            "WHEN OLD.status <> 'draft' AND OLD.pdf_sha256 IS NOT NULL AND "
            "(NEW.pdf_file IS NOT OLD.pdf_file OR NEW.xml_file IS NOT OLD.xml_file OR NEW.xml_sha256 IS NOT OLD.xml_sha256) "
            "BEGIN SELECT RAISE(ABORT, 'Archivverweise festgeschriebener Rechnungen sind unveraenderbar.'); END"), error))
        return false;
    setValue(QStringLiteral("schema_version"), QStringLiteral("2"));
    return true;
}

QString Database::value(const QString &key, const QString &def) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT value FROM settings WHERE key = ?"));
    q.addBindValue(key);
    if (q.exec() && q.next()) return q.value(0).toString();
    return def;
}

bool Database::setValue(const QString &key, const QString &value)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO settings(key, value) VALUES(?, ?) "
                             "ON CONFLICT(key) DO UPDATE SET value = excluded.value"));
    q.addBindValue(key);
    q.addBindValue(value);
    return q.exec();
}

CompanySettings Database::company() const
{
    const QByteArray json = value(QStringLiteral("company")).toUtf8();
    const QJsonObject settings = QJsonDocument::fromJson(json).object();
    CompanySettings c = CompanySettings::fromJson(settings);
    if (!settings.value(QStringLiteral("introText")).isString()) c.introText = CompanySettings::defaultIntro(QStringLiteral("de"));
    if (!settings.value(QStringLiteral("closingText")).isString()) c.closingText = CompanySettings::defaultClosing(QStringLiteral("de"));
    if (!settings.value(QStringLiteral("introTextEn")).isString()) c.introTextEn = CompanySettings::defaultIntro(QStringLiteral("en"));
    if (!settings.value(QStringLiteral("closingTextEn")).isString()) c.closingTextEn = CompanySettings::defaultClosing(QStringLiteral("en"));
    return c;
}

bool Database::saveCompany(const CompanySettings &c)
{
    return setValue(QStringLiteral("company"), QString::fromUtf8(QJsonDocument(c.toJson()).toJson(QJsonDocument::Compact)));
}

bool Database::setupDone() const
{
    return value(QStringLiteral("setup_done")) == QLatin1String("1");
}

void Database::setSetupDone(bool done)
{
    setValue(QStringLiteral("setup_done"), done ? QStringLiteral("1") : QStringLiteral("0"));
}

int Database::nextCounter(const QDate &forDate) const
{
    const CompanySettings c = company();
    int counter = value(QStringLiteral("counter_next"), QStringLiteral("1")).toInt();
    const int year = value(QStringLiteral("counter_year"), QString::number(forDate.year())).toInt();
    if (c.resetCounterYearly && year != forDate.year() && forDate.year() > year) counter = 1;
    return qMax(1, counter);
}

void Database::setNextCounter(int counter)
{
    setValue(QStringLiteral("counter_next"), QString::number(qMax(1, counter)));
    setValue(QStringLiteral("counter_year"), QString::number(QDate::currentDate().year()));
}

QString Database::previewNumber(const QDate &date) const
{
    return fmt::invoiceNumber(company().numberPattern, date, nextCounter(date));
}

// ------------------------------------------------------------------ customers

QList<Customer> Database::customers() const
{
    QList<Customer> list;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT id, number, data FROM customers ORDER BY name COLLATE NOCASE"));
    while (q.next()) {
        Customer c = Customer::fromJson(QJsonDocument::fromJson(q.value(2).toString().toUtf8()).object());
        c.id = q.value(0).toLongLong();
        c.number = q.value(1).toString();
        list << c;
    }
    return list;
}

Customer Database::customer(qint64 id) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT id, number, data FROM customers WHERE id = ?"));
    q.addBindValue(id);
    Customer c;
    if (q.exec() && q.next()) {
        c = Customer::fromJson(QJsonDocument::fromJson(q.value(2).toString().toUtf8()).object());
        c.id = q.value(0).toLongLong();
        c.number = q.value(1).toString();
    }
    return c;
}

bool Database::saveCustomer(Customer &c)
{
    if (c.number.trimmed().isEmpty()) {
        const int n = value(QStringLiteral("customer_counter"), QStringLiteral("1")).toInt();
        c.number = QStringLiteral("K-%1").arg(n, 4, 10, QLatin1Char('0'));
        setValue(QStringLiteral("customer_counter"), QString::number(n + 1));
    }
    QSqlQuery q(m_db);
    const QString json = QString::fromUtf8(QJsonDocument(c.toJson()).toJson(QJsonDocument::Compact));
    if (c.id == 0) {
        q.prepare(QStringLiteral("INSERT INTO customers(number, name, data, created_at, updated_at) VALUES(?,?,?,?,?)"));
        q.addBindValue(c.number);
        q.addBindValue(c.displayName());
        q.addBindValue(json);
        q.addBindValue(nowIso());
        q.addBindValue(nowIso());
        if (!q.exec()) return false;
        c.id = q.lastInsertId().toLongLong();
        return true;
    }
    q.prepare(QStringLiteral("UPDATE customers SET number=?, name=?, data=?, updated_at=? WHERE id=?"));
    q.addBindValue(c.number);
    q.addBindValue(c.displayName());
    q.addBindValue(json);
    q.addBindValue(nowIso());
    q.addBindValue(c.id);
    return q.exec();
}

bool Database::deleteCustomer(qint64 id)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM customers WHERE id = ?"));
    q.addBindValue(id);
    return q.exec();
}

// ------------------------------------------------------------------ articles

QList<Article> Database::articles() const
{
    QList<Article> list;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT id, number, description, unit, price_cents, vat_rate FROM articles "
                          "ORDER BY description COLLATE NOCASE"));
    while (q.next()) {
        Article a;
        a.id = q.value(0).toLongLong();
        a.number = q.value(1).toString();
        a.description = q.value(2).toString();
        a.unit = q.value(3).toString();
        a.priceCents = q.value(4).toLongLong();
        a.vatRate = q.value(5).toDouble();
        list << a;
    }
    return list;
}

bool Database::saveArticle(Article &a)
{
    QSqlQuery q(m_db);
    if (a.id == 0)
        q.prepare(QStringLiteral("INSERT INTO articles(number, description, unit, price_cents, vat_rate) VALUES(?,?,?,?,?)"));
    else
        q.prepare(QStringLiteral("UPDATE articles SET number=?, description=?, unit=?, price_cents=?, vat_rate=? WHERE id=?"));
    q.addBindValue(a.number);
    q.addBindValue(a.description);
    q.addBindValue(a.unit);
    q.addBindValue(a.priceCents);
    q.addBindValue(a.vatRate);
    if (a.id != 0) q.addBindValue(a.id);
    if (!q.exec()) return false;
    if (a.id == 0) a.id = q.lastInsertId().toLongLong();
    return true;
}

bool Database::deleteArticle(qint64 id)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM articles WHERE id = ?"));
    q.addBindValue(id);
    return q.exec();
}

// ------------------------------------------------------------------ invoices

QList<InvoiceRow> Database::invoiceRows() const
{
    QList<InvoiceRow> list;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT id, number, kind, status, customer_name, invoice_date, due_date, gross_cents, "
                          "currency, pdf_file, xml_file, paid_date FROM invoices "
                          "ORDER BY (status = 'draft') DESC, invoice_date DESC, id DESC"));
    while (q.next()) {
        InvoiceRow r;
        r.id = q.value(0).toLongLong();
        r.number = q.value(1).toString();
        r.kind = static_cast<InvoiceKind>(q.value(2).toInt());
        r.status = statusFromKey(q.value(3).toString());
        r.customerName = q.value(4).toString();
        r.date = QDate::fromString(q.value(5).toString(), Qt::ISODate);
        r.dueDate = QDate::fromString(q.value(6).toString(), Qt::ISODate);
        r.grossCents = q.value(7).toLongLong();
        r.currency = q.value(8).toString();
        r.pdfFile = q.value(9).toString();
        r.xmlFile = q.value(10).toString();
        r.paidDate = QDate::fromString(q.value(11).toString(), Qt::ISODate);
        list << r;
    }
    return list;
}

Invoice Database::invoice(qint64 id) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT data, status, pdf_file, pdf_sha256, xml_file, finalized_at, paid_date, number, xml_sha256 "
                             "FROM invoices WHERE id = ?"));
    q.addBindValue(id);
    Invoice inv;
    if (q.exec() && q.next()) {
        inv = Invoice::fromJson(QJsonDocument::fromJson(q.value(0).toString().toUtf8()).object());
        inv.id = id;
        inv.status = statusFromKey(q.value(1).toString());
        inv.pdfFile = q.value(2).toString();
        inv.pdfSha256 = q.value(3).toString();
        inv.xmlSha256 = q.value(8).toString();
        inv.xmlFile = q.value(4).toString();
        inv.finalizedAt = QDateTime::fromString(q.value(5).toString(), Qt::ISODateWithMs);
        inv.paidDate = QDate::fromString(q.value(6).toString(), Qt::ISODate);
        inv.number = q.value(7).toString();
    }
    return inv;
}

bool Database::saveDraft(Invoice &inv, QString *error)
{
    if (inv.isFinal()) {
        if (error) *error = QStringLiteral("Festgeschriebene Rechnungen können nicht mehr bearbeitet werden.");
        return false;
    }
    const Totals t = inv.totals();
    const QString json = QString::fromUtf8(QJsonDocument(inv.toJson()).toJson(QJsonDocument::Compact));
    QSqlQuery q(m_db);
    if (inv.id == 0) {
        q.prepare(QStringLiteral("INSERT INTO invoices(number, kind, status, customer_id, customer_name, invoice_date, "
                                 "due_date, gross_cents, currency, data, created_at, updated_at) "
                                 "VALUES(NULL, ?, 'draft', ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
        q.addBindValue(static_cast<int>(inv.kind));
        q.addBindValue(inv.customerId);
        q.addBindValue(inv.customer.displayName());
        q.addBindValue(inv.date.toString(Qt::ISODate));
        q.addBindValue(inv.dueDate().toString(Qt::ISODate));
        q.addBindValue(t.grossCents);
        q.addBindValue(inv.currency);
        q.addBindValue(json);
        q.addBindValue(nowIso());
        q.addBindValue(nowIso());
    } else {
        q.prepare(QStringLiteral("UPDATE invoices SET kind=?, customer_id=?, customer_name=?, invoice_date=?, due_date=?, "
                                 "gross_cents=?, currency=?, data=?, updated_at=? WHERE id=? AND status='draft'"));
        q.addBindValue(static_cast<int>(inv.kind));
        q.addBindValue(inv.customerId);
        q.addBindValue(inv.customer.displayName());
        q.addBindValue(inv.date.toString(Qt::ISODate));
        q.addBindValue(inv.dueDate().toString(Qt::ISODate));
        q.addBindValue(t.grossCents);
        q.addBindValue(inv.currency);
        q.addBindValue(json);
        q.addBindValue(nowIso());
        q.addBindValue(inv.id);
    }
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        return false;
    }
    if (inv.id == 0) {
        inv.id = q.lastInsertId().toLongLong();
        audit(QStringLiteral("Entwurf angelegt"), inv.id, inv.customer.displayName());
    } else if (q.numRowsAffected() != 1) {
        if (error) *error = QStringLiteral("Der Entwurf ist bereits festgeschrieben oder wurde gelöscht.");
        return false;
    }
    return true;
}

bool Database::deleteDraft(qint64 id, QString *error)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM invoices WHERE id = ? AND status = 'draft'"));
    q.addBindValue(id);
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        return false;
    }
    if (q.numRowsAffected() != 1) {
        if (error) *error = QStringLiteral("Der Entwurf ist bereits festgeschrieben oder wurde gelöscht.");
        return false;
    }
    audit(QStringLiteral("Entwurf gelöscht"), id, QString());
    return true;
}

bool Database::finalize(Invoice &inv, QString *error)
{
    if (inv.isFinal()) {
        if (error) *error = QStringLiteral("Rechnung ist bereits festgeschrieben.");
        return false;
    }
    if (!m_db.transaction()) {
        if (error) *error = m_db.lastError().text();
        return false;
    }
    auto fail = [&](const QString &msg) {
        m_db.rollback();
        if (error) *error = msg;
        return false;
    };

    // Fortlaufende, einmalige Rechnungsnummer (§ 14 Abs. 4 Nr. 4 UStG)
    const CompanySettings company = this->company();
    int counter = nextCounter(inv.date);
    QString number;
    for (int guard = 0; guard < 100000; ++guard, ++counter) {
        number = fmt::invoiceNumber(company.numberPattern, inv.date, counter);
        QSqlQuery chk(m_db);
        chk.prepare(QStringLiteral("SELECT COUNT(*) FROM invoices WHERE number = ?"));
        chk.addBindValue(number);
        if (!chk.exec() || !chk.next()) return fail(chk.lastError().text());
        if (chk.value(0).toInt() == 0) break;
    }

    Invoice saved = inv;
    saved.number = number;
    saved.seller = company;   // Absenderdaten einfrieren
    saved.status = InvoiceStatus::Final;
    saved.finalizedAt = QDateTime::currentDateTime();
    if (saved.id == 0) {
        Invoice tmp = saved;
        tmp.status = InvoiceStatus::Draft;
        QString err;
        if (!saveDraft(tmp, &err)) return fail(err);
        saved.id = tmp.id;
    }

    const Totals t = saved.totals();
    const QString json = QString::fromUtf8(QJsonDocument(saved.toJson()).toJson(QJsonDocument::Compact));
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE invoices SET number=?, kind=?, status='final', customer_id=?, customer_name=?, "
                             "invoice_date=?, due_date=?, gross_cents=?, currency=?, data=?, finalized_at=?, updated_at=? "
                             "WHERE id=? AND status='draft'"));
    q.addBindValue(number);
    q.addBindValue(static_cast<int>(saved.kind));
    q.addBindValue(saved.customerId);
    q.addBindValue(saved.customer.displayName());
    q.addBindValue(saved.date.toString(Qt::ISODate));
    q.addBindValue(saved.dueDate().toString(Qt::ISODate));
    q.addBindValue(t.grossCents);
    q.addBindValue(saved.currency);
    q.addBindValue(json);
    q.addBindValue(saved.finalizedAt.toString(Qt::ISODateWithMs));
    q.addBindValue(nowIso());
    q.addBindValue(saved.id);
    if (!q.exec() || q.numRowsAffected() != 1)
        return fail(q.lastError().text().isEmpty() ? QStringLiteral("Rechnung konnte nicht festgeschrieben werden.")
                                                   : q.lastError().text());

    if (saved.kind == InvoiceKind::Cancellation) {
        QSqlQuery original(m_db);
        original.prepare(QStringLiteral("UPDATE invoices SET status='cancelled', updated_at=? WHERE id=? AND number=? "
                                        "AND kind=0 AND status IN ('final','paid')"));
        original.addBindValue(nowIso());
        original.addBindValue(saved.refInvoiceId);
        original.addBindValue(saved.refNumber);
        if (!original.exec()) return fail(original.lastError().text());
        if (original.numRowsAffected() != 1)
            return fail(QStringLiteral("Die ursprüngliche Rechnung konnte nicht storniert werden."));
        audit(QStringLiteral("Storniert durch %1").arg(saved.number), saved.refInvoiceId, QString());
    }
    if (!exporter::archive(saved, error)) {
        m_db.rollback();
        return false;
    }
    auto removeFiles = qScopeGuard([&] {
        QFile::remove(saved.pdfFile);
        if (!saved.xmlFile.isEmpty()) QFile::remove(saved.xmlFile);
    });
    if (!setArchiveFiles(saved, error)) {
        m_db.rollback();
        return false;
    }
    if (!setValue(QStringLiteral("counter_next"), QString::number(counter + 1)) ||
        !setValue(QStringLiteral("counter_year"), QString::number(saved.date.year())))
        return fail(QStringLiteral("Die nächste Rechnungsnummer konnte nicht gespeichert werden."));
    audit(QStringLiteral("Festgeschrieben"), saved.id,
          QStringLiteral("%1, Brutto %2 %3").arg(number, fmt::plainAmount(t.grossCents), saved.currency));
    if (!m_db.commit()) return fail(m_db.lastError().text());
    removeFiles.dismiss();
    const auto readOnly = QFileDevice::ReadOwner | QFileDevice::ReadUser | QFileDevice::ReadGroup | QFileDevice::ReadOther;
    QFile::setPermissions(saved.pdfFile, readOnly);
    if (!saved.xmlFile.isEmpty()) QFile::setPermissions(saved.xmlFile, readOnly);
    inv = saved;
    return true;
}

bool Database::setArchiveFiles(const Invoice &inv, QString *error)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE invoices SET pdf_file=?, pdf_sha256=?, xml_file=?, xml_sha256=?, updated_at=? "
                             "WHERE id=? AND status <> 'draft' AND pdf_sha256 IS NULL"));
    q.addBindValue(inv.pdfFile);
    q.addBindValue(inv.pdfSha256);
    q.addBindValue(inv.xmlFile);
    q.addBindValue(inv.xmlSha256);
    q.addBindValue(nowIso());
    q.addBindValue(inv.id);
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        return false;
    }
    if (q.numRowsAffected() != 1) {
        if (error) *error = QStringLiteral("Archivverweise konnten nicht gespeichert werden.");
        return false;
    }
    audit(QStringLiteral("Archiviert"), inv.id, QStringLiteral("SHA-256 %1").arg(inv.pdfSha256));
    return true;
}

bool Database::setStatus(qint64 id, InvoiceStatus status, const QDate &paidDate, QString *error)
{
    if (status != InvoiceStatus::Final && status != InvoiceStatus::Paid) {
        if (error) *error = QStringLiteral("Ungültiger Zahlungsstatus.");
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE invoices SET status=?, paid_date=?, updated_at=? "
                             "WHERE id=? AND status IN ('final','paid') AND kind=0"));
    q.addBindValue(statusKey(status));
    q.addBindValue(paidDate.isValid() ? paidDate.toString(Qt::ISODate) : QVariant());
    q.addBindValue(nowIso());
    q.addBindValue(id);
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        return false;
    }
    if (q.numRowsAffected() != 1) {
        if (error) *error = QStringLiteral("Der Zahlungsstatus dieser Rechnung kann nicht mehr geändert werden.");
        return false;
    }
    audit(QStringLiteral("Status: %1").arg(statusName(status)), id,
          paidDate.isValid() ? paidDate.toString(Qt::ISODate) : QString());
    return true;
}

void Database::audit(const QString &action, qint64 invoiceId, const QString &details)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO audit_log(ts, action, invoice_id, details) VALUES(?,?,?,?)"));
    q.addBindValue(nowIso());
    q.addBindValue(action);
    q.addBindValue(invoiceId > 0 ? QVariant(invoiceId) : QVariant());
    q.addBindValue(details);
    q.exec();
}

QList<QStringList> Database::auditLog(int limit) const
{
    QList<QStringList> list;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT a.ts, a.action, COALESCE(i.number, ''), a.details FROM audit_log a "
                             "LEFT JOIN invoices i ON i.id = a.invoice_id ORDER BY a.id DESC LIMIT ?"));
    q.addBindValue(limit);
    q.exec();
    while (q.next())
        list << QStringList{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString()};
    return list;
}

YearVolumes Database::volumes(int year, qint64 excludeInvoiceId) const
{
    YearVolumes v;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT id FROM invoices WHERE status <> 'draft' AND id <> ? AND "
                             "substr(COALESCE(NULLIF(json_extract(data,'$.serviceTo'),''), "
                             "NULLIF(json_extract(data,'$.serviceFrom'),''),invoice_date),1,4) = ?"));
    q.addBindValue(excludeInvoiceId);
    q.addBindValue(QString::number(year));
    q.exec();
    QList<qint64> ids;
    while (q.next()) ids << q.value(0).toLongLong();
    for (qint64 id : ids) {
        const Invoice inv = invoice(id);
        const qint64 net = taxrules::netEur(inv);
        if (taxrules::countsTowardsTurnover(inv)) v.turnover += net;
        if (taxrules::isEuB2cDistance(inv)) v.euB2c += net;
    }
    return v;
}

taxrules::Volumes Database::volumesFor(const QDate &date, qint64 excludeInvoiceId) const
{
    const YearVolumes prev = volumes(date.year() - 1, excludeInvoiceId);
    const YearVolumes cur = volumes(date.year(), excludeInvoiceId);
    taxrules::Volumes v;
    v.turnoverPrev = prev.turnover;
    v.turnoverCur = cur.turnover;
    v.euB2cPrev = prev.euB2c;
    v.euB2cCur = cur.euB2c;
    return v;
}

bool Database::backupTo(const QString &targetFile, QString *error)
{
    QFile::remove(targetFile);
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("VACUUM INTO ?"));
    q.addBindValue(targetFile);
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        return false;
    }
    return true;
}
