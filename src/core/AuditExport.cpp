#include "Database.h"
#include "output/Exporter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QXmlStreamWriter>

namespace {

struct Table {
    const char *name;
    const char *sql;
    QStringList columns;
    int keyColumns;
    QList<int> integers;
};

const Table tables[] = {
    {"Rechnungen", "SELECT id,number,status,kind,customer_id,customer_name,invoice_date,due_date,paid_date,"
                   "currency,gross_cents,finalized_at,created_at,updated_at,"
                   "CASE WHEN pdf_file <> '' THEN 'Archiv/'||id||'.pdf' END,pdf_sha256,"
                   "CASE WHEN xml_file <> '' THEN 'Archiv/'||id||'.xml' END,xml_sha256,data FROM invoices ORDER BY id",
     {QStringLiteral("Rechnungs-ID"), QStringLiteral("Nummer"), QStringLiteral("Status"),
      QStringLiteral("Belegart"), QStringLiteral("Kunden-ID"), QStringLiteral("Empfänger"),
      QStringLiteral("Rechnungsdatum"), QStringLiteral("Fälligkeitsdatum"), QStringLiteral("Zahlungsdatum"),
      QStringLiteral("Währung"), QStringLiteral("Bruttobetrag in Cent"), QStringLiteral("Festgeschrieben am"),
      QStringLiteral("Erstellt am"), QStringLiteral("Aktualisiert am"), QStringLiteral("PDF-Datei"),
      QStringLiteral("PDF SHA-256"), QStringLiteral("XML-Datei"), QStringLiteral("XML SHA-256"),
      QStringLiteral("Belegdaten (JSON)")},
     1, {0, 3, 4, 10}},
    {"Positionen", "SELECT i.id,CAST(p.key AS INTEGER)+1,json_extract(p.value,'$.description'),"
                   "json_extract(p.value,'$.quantity'),json_extract(p.value,'$.unit'),"
                   "json_extract(p.value,'$.unitPriceCents'),json_extract(p.value,'$.vatRate') "
                   "FROM invoices i JOIN json_each(i.data,'$.items') p ORDER BY i.id,CAST(p.key AS INTEGER)",
     {QStringLiteral("Rechnungs-ID"), QStringLiteral("Position"), QStringLiteral("Beschreibung"),
      QStringLiteral("Menge"), QStringLiteral("Einheit"), QStringLiteral("Nettostückpreis in Cent"),
      QStringLiteral("Umsatzsteuersatz")}, 2, {0, 1, 5}},
    {"Kunden", "SELECT id,number,name,json_extract(data,'$.street'),json_extract(data,'$.zip'),"
               "json_extract(data,'$.city'),json_extract(data,'$.country'),json_extract(data,'$.vatId'),"
               "created_at,updated_at,data FROM customers ORDER BY id",
     {QStringLiteral("Kunden-ID"), QStringLiteral("Kundennummer"), QStringLiteral("Name"),
      QStringLiteral("Straße"), QStringLiteral("Postleitzahl"), QStringLiteral("Ort"), QStringLiteral("Land"),
      QStringLiteral("USt-IdNr."), QStringLiteral("Erstellt am"), QStringLiteral("Aktualisiert am"),
      QStringLiteral("Stammdaten (JSON)")}, 1, {0}},
    {"Protokoll", "SELECT id,ts,action,invoice_id,details FROM audit_log ORDER BY id",
     {QStringLiteral("Protokoll-ID"), QStringLiteral("Zeitpunkt"), QStringLiteral("Aktion"),
      QStringLiteral("Rechnungs-ID"), QStringLiteral("Details")}, 1, {0, 3}},
};

void writeDescription(QXmlStreamWriter &xml, const Table &table)
{
    const QString name = QString::fromLatin1(table.name);
    xml.writeStartElement(QStringLiteral("Table"));
    xml.writeTextElement(QStringLiteral("URL"), name + QStringLiteral(".csv"));
    xml.writeTextElement(QStringLiteral("Name"), name);
    xml.writeEmptyElement(QStringLiteral("UTF8"));
    xml.writeStartElement(QStringLiteral("VariableLength"));
    xml.writeTextElement(QStringLiteral("ColumnDelimiter"), QStringLiteral(";"));
    xml.writeTextElement(QStringLiteral("TextEncapsulator"), QStringLiteral("\""));
    for (int i = 0; i < table.columns.size(); ++i) {
        xml.writeStartElement(i < table.keyColumns ? QStringLiteral("VariablePrimaryKey") : QStringLiteral("VariableColumn"));
        xml.writeTextElement(QStringLiteral("Name"), table.columns[i]);
        xml.writeEmptyElement(table.integers.contains(i) ? QStringLiteral("Numeric") : QStringLiteral("AlphaNumeric"));
        xml.writeEndElement();
    }
    if (name == QLatin1String("Positionen") || name == QLatin1String("Protokoll")) {
        xml.writeStartElement(QStringLiteral("ForeignKey"));
        xml.writeTextElement(QStringLiteral("Name"), QStringLiteral("Rechnungs-ID"));
        xml.writeTextElement(QStringLiteral("References"), QStringLiteral("Rechnungen"));
        xml.writeEndElement();
    }
    xml.writeEndElement();
    xml.writeEndElement();
}

bool writeCsv(const QDir &dir, const Table &table, const QSqlDatabase &database, QString *error)
{
    QSqlQuery query(database);
    query.setForwardOnly(true);
    if (!query.exec(QString::fromLatin1(table.sql))) {
        *error = query.lastError().text();
        return false;
    }
    QFile file(dir.filePath(QString::fromLatin1(table.name) + QStringLiteral(".csv")));
    if (!file.open(QIODevice::WriteOnly)) {
        *error = file.errorString();
        return false;
    }
    while (query.next()) {
        QStringList row;
        for (int i = 0; i < table.columns.size(); ++i) {
            QString value = query.value(i).toString();
            if (!table.integers.contains(i))
                value = QLatin1Char('"') + value.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
            row << value;
        }
        const QByteArray bytes = (row.join(QLatin1Char(';')) + QStringLiteral("\r\n")).toUtf8();
        if (file.write(bytes) != bytes.size()) {
            *error = file.errorString();
            return false;
        }
    }
    if (query.lastError().isValid()) {
        *error = query.lastError().text();
        return false;
    }
    if (!file.flush()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

// Lokale DTD für die hier verwendete Teilmenge des Beschreibungsstandards 1.1.
constexpr auto indexDtd = R"dtd(<!ELEMENT DataSet (Version, Media+)>
<!ELEMENT Version (#PCDATA)>
<!ELEMENT Media (Name, Table+)>
<!ELEMENT Table (URL, Name, UTF8, VariableLength)>
<!ELEMENT Name (#PCDATA)>
<!ELEMENT URL (#PCDATA)>
<!ELEMENT UTF8 EMPTY>
<!ELEMENT VariableLength (ColumnDelimiter, TextEncapsulator, VariablePrimaryKey+, VariableColumn*, ForeignKey*)>
<!ELEMENT ColumnDelimiter (#PCDATA)>
<!ELEMENT TextEncapsulator (#PCDATA)>
<!ELEMENT VariablePrimaryKey (Name, (Numeric | AlphaNumeric))>
<!ELEMENT VariableColumn (Name, (Numeric | AlphaNumeric))>
<!ELEMENT Numeric EMPTY>
<!ELEMENT AlphaNumeric EMPTY>
<!ELEMENT ForeignKey (Name+, References)>
<!ELEMENT References (#PCDATA)>
)dtd";

bool writeIndex(const QDir &dir, QString *error)
{
    QFile dtd(dir.filePath(QStringLiteral("rechnungsstudio-gdpdu.dtd")));
    const QByteArray definition(indexDtd);
    if (!dtd.open(QIODevice::WriteOnly) || dtd.write(definition) != definition.size() || !dtd.flush()) {
        *error = dtd.errorString();
        return false;
    }
    QFile index(dir.filePath(QStringLiteral("index.xml")));
    if (!index.open(QIODevice::WriteOnly)) {
        *error = index.errorString();
        return false;
    }
    QXmlStreamWriter xml(&index);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeDTD(QStringLiteral("<!DOCTYPE DataSet SYSTEM \"rechnungsstudio-gdpdu.dtd\">"));
    xml.writeStartElement(QStringLiteral("DataSet"));
    xml.writeTextElement(QStringLiteral("Version"), QStringLiteral("1.1"));
    xml.writeStartElement(QStringLiteral("Media"));
    xml.writeTextElement(QStringLiteral("Name"), QStringLiteral("RechnungsStudio"));
    for (const Table &table : tables) writeDescription(xml, table);
    xml.writeEndDocument();
    if (xml.hasError() || !index.flush()) {
        *error = index.errorString();
        return false;
    }
    return true;
}

} // namespace

bool Database::exportAuditData(const QString &parentDir, QString *targetDir, QString *error)
{
    QDir parent(parentDir);
    QTemporaryDir staging(parent.filePath(QStringLiteral(".RechnungsStudio-Export-XXXXXX")));
    if (!staging.isValid()) {
        *error = staging.errorString();
        return false;
    }
    const QDir dir(staging.path());
    if (!dir.mkdir(QStringLiteral("Archiv"))) {
        *error = QStringLiteral("Der Archivordner konnte nicht angelegt werden.");
        return false;
    }
    if (!m_db.transaction()) {
        *error = m_db.lastError().text();
        return false;
    }
    auto rollback = qScopeGuard([this] { m_db.rollback(); });
    for (const Table &table : tables)
        if (!writeCsv(dir, table, m_db, error)) return false;
    if (!writeIndex(dir, error)) return false;

    QSqlQuery archive(m_db);
    if (!archive.exec(QStringLiteral("SELECT id,number,pdf_file,pdf_sha256,xml_file,xml_sha256 FROM invoices "
                                     "WHERE status <> 'draft'"))) {
        *error = archive.lastError().text();
        return false;
    }
    while (archive.next()) {
        const QString basename = dir.filePath(QStringLiteral("Archiv/") + archive.value(0).toString());
        const QString pdf = basename + QStringLiteral(".pdf");
        const QString xml = archive.value(4).toString();
        const QString hash = archive.value(3).toString();
        const QString xmlHash = archive.value(5).toString();
        const QString xmlCopy = basename + QStringLiteral(".xml");
        const auto writable = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
        const bool pdfCopied = QFile::copy(archive.value(2).toString(), pdf);
        const bool xmlCopied = !xml.isEmpty() && QFile::copy(xml, xmlCopy);
        if (pdfCopied) QFile::setPermissions(pdf, writable);
        if (xmlCopied) QFile::setPermissions(xmlCopy, writable);
        if (!pdfCopied || hash.isEmpty() || exporter::sha256OfFile(pdf) != hash ||
            (!xml.isEmpty() && (!xmlCopied || (!xmlHash.isEmpty() && exporter::sha256OfFile(xmlCopy) != xmlHash)))) {
            *error = QStringLiteral("Archivdatei der Rechnung %1 fehlt, ist verändert oder konnte nicht kopiert werden.")
                         .arg(archive.value(1).toString());
            return false;
        }
    }
    if (archive.lastError().isValid() || !m_db.commit()) {
        *error = archive.lastError().isValid() ? archive.lastError().text() : m_db.lastError().text();
        return false;
    }
    rollback.dismiss();
    const QString suffix = QFileInfo(staging.path()).fileName().right(6);
    const QString name = QStringLiteral("RechnungsStudio-Betriebsprüfung-%1-%2")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")), suffix);
    if (!parent.rename(QFileInfo(staging.path()).fileName(), name)) {
        *error = QStringLiteral("Der Exportordner konnte nicht fertiggestellt werden.");
        return false;
    }
    *targetDir = parent.absoluteFilePath(name);
    audit(QStringLiteral("Datenüberlassung exportiert"), 0, *targetDir);
    return true;
}
