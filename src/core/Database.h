#pragma once

#include "Models.h"
#include "TaxRules.h"

#include <QSqlDatabase>
#include <QString>

struct YearVolumes {
    qint64 turnover = 0;  // Euro-Cent netto (§ 19 Abs. 2 UStG)
    qint64 euB2c = 0;     // EU-Fernverkäufe/TBE-Leistungen an Privatkunden
};

struct InvoiceRow {
    qint64 id = 0;
    QString number;
    InvoiceKind kind = InvoiceKind::Invoice;
    InvoiceStatus status = InvoiceStatus::Draft;
    QString customerName;
    QDate date;
    QDate dueDate;
    qint64 grossCents = 0;
    QString currency;
    QString pdfFile;
    QString xmlFile;
    QDate paidDate;
};

// Zugriff auf die lokale SQLite-Datenbank. Festgeschriebene Rechnungen werden durch
// Datenbank-Trigger gegen Änderung und Löschung geschützt (GoBD: Unveränderbarkeit).
class Database
{
public:
    static Database &instance();

    bool open(const QString &file, QString *error);
    void close();
    QString file() const { return m_file; }

    static QString dataDir();
    static void setDataDirOverride(const QString &dir);
    static QString archiveDir();
    static QString defaultDbPath();

    QString value(const QString &key, const QString &def = QString()) const;
    bool setValue(const QString &key, const QString &value);

    CompanySettings company() const;
    bool saveCompany(const CompanySettings &c);
    bool setupDone() const;
    void setSetupDone(bool done);

    int nextCounter(const QDate &forDate) const;
    void setNextCounter(int counter);
    QString previewNumber(const QDate &date) const;

    QList<Customer> customers() const;
    Customer customer(qint64 id) const;
    bool saveCustomer(Customer &c);
    bool deleteCustomer(qint64 id);

    QList<Article> articles() const;
    bool saveArticle(Article &a);
    bool deleteArticle(qint64 id);

    QList<InvoiceRow> invoiceRows() const;
    Invoice invoice(qint64 id) const;
    bool saveDraft(Invoice &inv, QString *error);
    bool deleteDraft(qint64 id, QString *error);
    bool finalize(Invoice &inv, QString *error);
    bool setStatus(qint64 id, InvoiceStatus status, const QDate &paidDate, QString *error);
    void audit(const QString &action, qint64 invoiceId, const QString &details);
    QList<QStringList> auditLog(int limit = 500) const;

    YearVolumes volumes(int year, qint64 excludeInvoiceId) const;
    taxrules::Volumes volumesFor(const QDate &date, qint64 excludeInvoiceId) const;

    bool backupTo(const QString &targetFile, QString *error);
    bool exportAuditData(const QString &parentDir, QString *targetDir, QString *error);

private:
    Database() = default;
    bool migrate(QString *error);
    bool setArchiveFiles(const Invoice &inv, QString *error);
    bool exec(const QString &sql, QString *error = nullptr);

    QSqlDatabase m_db;
    QString m_file;
};
