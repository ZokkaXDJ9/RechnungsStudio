#include "Exporter.h"
#include "InvoiceRenderer.h"
#include "XRechnungWriter.h"
#include "core/Database.h"
#include "core/Format.h"
#include "core/Validation.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPageLayout>
#include <QPaintEngine>
#include <QPainter>
#include <QPdfWriter>
#include <QPrintDialog>
#include <QPrintEngine>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QUuid>
#include <QVariant>

namespace exporter {

namespace {

QByteArray objectBody(const QByteArray &pdf, int obj)
{
    const QByteArray head = QByteArray::number(obj) + " 0 obj\n";
    int start = -1;
    for (int from = 0;;) {
        const int idx = pdf.indexOf(head, from);
        if (idx < 0) break;
        if (idx == 0 || pdf.at(idx - 1) == '\n' || pdf.at(idx - 1) == '\r') start = idx + head.size(); // letzte Definition gewinnt
        from = idx + 1;
    }
    if (start < 0) return QByteArray();
    const int end = pdf.indexOf("endobj", start);
    return end < 0 ? QByteArray() : pdf.mid(start, end - start);
}

int refAfter(const QByteArray &text, const char *key)
{
    const QRegularExpression re(QString::fromLatin1(key) + QStringLiteral("\\s*\\[?\\s*(\\d+)\\s+0\\s+R"));
    const QRegularExpressionMatch m = re.match(QString::fromLatin1(text));
    return m.hasMatch() ? m.captured(1).toInt() : -1;
}

QByteArray pdfDate(const QDateTime &dt)
{
    const int off = dt.offsetFromUtc() / 60;
    const QChar sign = off >= 0 ? QLatin1Char('+') : QLatin1Char('-');
    return QStringLiteral("D:%1%2%3'%4'")
        .arg(dt.toString(QStringLiteral("yyyyMMddHHmmss")))
        .arg(sign)
        .arg(std::abs(off) / 60, 2, 10, QLatin1Char('0'))
        .arg(std::abs(off) % 60, 2, 10, QLatin1Char('0'))
        .toLatin1();
}

QByteArray facturXXmp()
{
    return QByteArrayLiteral(
        "<rdf:Description xmlns:fx=\"urn:factur-x:pdfa:CrossIndustryDocument:invoice:1p0#\" rdf:about=\"\">\n"
        "<fx:DocumentType>INVOICE</fx:DocumentType>\n"
        "<fx:DocumentFileName>factur-x.xml</fx:DocumentFileName>\n"
        "<fx:Version>1.0</fx:Version>\n"
        "<fx:ConformanceLevel>EN 16931</fx:ConformanceLevel>\n"
        "</rdf:Description>\n"
        "<rdf:Description xmlns:pdfaExtension=\"http://www.aiim.org/pdfa/ns/extension/\" "
        "xmlns:pdfaSchema=\"http://www.aiim.org/pdfa/ns/schema#\" "
        "xmlns:pdfaProperty=\"http://www.aiim.org/pdfa/ns/property#\" rdf:about=\"\">\n"
        "<pdfaExtension:schemas><rdf:Bag><rdf:li rdf:parseType=\"Resource\">\n"
        "<pdfaSchema:schema>Factur-X PDFA Extension Schema</pdfaSchema:schema>\n"
        "<pdfaSchema:namespaceURI>urn:factur-x:pdfa:CrossIndustryDocument:invoice:1p0#</pdfaSchema:namespaceURI>\n"
        "<pdfaSchema:prefix>fx</pdfaSchema:prefix>\n"
        "<pdfaSchema:property><rdf:Seq>\n"
        "<rdf:li rdf:parseType=\"Resource\"><pdfaProperty:name>DocumentFileName</pdfaProperty:name>"
        "<pdfaProperty:valueType>Text</pdfaProperty:valueType><pdfaProperty:category>external</pdfaProperty:category>"
        "<pdfaProperty:description>The name of the embedded XML document</pdfaProperty:description></rdf:li>\n"
        "<rdf:li rdf:parseType=\"Resource\"><pdfaProperty:name>DocumentType</pdfaProperty:name>"
        "<pdfaProperty:valueType>Text</pdfaProperty:valueType><pdfaProperty:category>external</pdfaProperty:category>"
        "<pdfaProperty:description>The type of the hybrid document in capital letters, e.g. INVOICE or ORDER</pdfaProperty:description></rdf:li>\n"
        "<rdf:li rdf:parseType=\"Resource\"><pdfaProperty:name>Version</pdfaProperty:name>"
        "<pdfaProperty:valueType>Text</pdfaProperty:valueType><pdfaProperty:category>external</pdfaProperty:category>"
        "<pdfaProperty:description>The actual version of the standard applying to the embedded XML document</pdfaProperty:description></rdf:li>\n"
        "<rdf:li rdf:parseType=\"Resource\"><pdfaProperty:name>ConformanceLevel</pdfaProperty:name>"
        "<pdfaProperty:valueType>Text</pdfaProperty:valueType><pdfaProperty:category>external</pdfaProperty:category>"
        "<pdfaProperty:description>The conformance level of the embedded XML document</pdfaProperty:description></rdf:li>\n"
        "</rdf:Seq></pdfaSchema:property>\n"
        "</rdf:li></rdf:Bag></pdfaExtension:schemas>\n"
        "</rdf:Description>\n");
}

// Nachbearbeitung des von Qt erzeugten PDF/A-1b per inkrementellem Update:
//  - XMP-Metadaten bereinigen (pdf:Trapped ist in PDF/A nicht als vordefinierte Eigenschaft zulässig)
//  - optional: Erweiterung zu PDF/A-3b mit eingebetteter factur-x.xml (ZUGFeRD 2.x / Factur-X)
//    inkl. /AF, /AFRelationship und XMP-Erweiterungsschema.
bool finishPdfA(QByteArray &pdf, const QByteArray *xml, QString *error)
{
    auto fail = [&](const QString &m) {
        if (error) *error = QStringLiteral("PDF/A-Nachbearbeitung fehlgeschlagen: ") + m;
        return false;
    };
    const int sx = pdf.lastIndexOf("startxref");
    const int tr = pdf.lastIndexOf("trailer");
    if (sx < 0 || tr < 0 || tr > sx) return fail(QStringLiteral("Trailer nicht gefunden"));
    const qint64 prevXref = pdf.mid(sx + 9, 32).trimmed().split('\n').first().trimmed().toLongLong();
    const QByteArray trailer = pdf.mid(tr, sx - tr);

    const QRegularExpressionMatch sizeM = QRegularExpression(QStringLiteral("/Size\\s+(\\d+)")).match(QString::fromLatin1(trailer));
    const QRegularExpressionMatch idM = QRegularExpression(QStringLiteral("/ID\\s*(\\[[^\\]]*\\])")).match(QString::fromLatin1(trailer));
    const int size = sizeM.hasMatch() ? sizeM.captured(1).toInt() : -1;
    const int root = refAfter(trailer, "/Root");
    const int info = refAfter(trailer, "/Info");
    if (size < 0 || root < 0 || !idM.hasMatch()) return fail(QStringLiteral("Trailer unvollständig"));

    QByteArray catalog = objectBody(pdf, root);
    const int namesObj = refAfter(catalog, "/Names");
    const int metaObj = refAfter(catalog, "/Metadata");
    if (catalog.isEmpty() || namesObj < 0 || metaObj < 0) return fail(QStringLiteral("Katalog unvollständig"));

    const QByteArray metaBody = objectBody(pdf, metaObj);
    const int ms = metaBody.indexOf("stream\n");
    const int me = metaBody.lastIndexOf("\nendstream");
    if (ms < 0 || me < 0) return fail(QStringLiteral("XMP-Metadaten nicht gefunden"));
    QByteArray xmp = metaBody.mid(ms + 7, me - ms - 7);
    if (!xmp.contains("pdfaid:part=\"1\"")) return fail(QStringLiteral("PDF/A-Kennung nicht gefunden"));
    // ISO 19005-1 6.7.9 / ISO 19005-3 6.6.2.3.1
    xmp.replace(" pdf:Trapped=\"False\"", "");
    xmp.replace("pdf:Trapped=\"False\"", "");
    if (xml) {
        xmp.replace("pdfaid:part=\"1\"", "pdfaid:part=\"3\"");
        const int rdfEnd = xmp.lastIndexOf("</rdf:RDF>");
        if (rdfEnd < 0) return fail(QStringLiteral("XMP ungültig"));
        xmp.insert(rdfEnd, facturXXmp());
    }

    QByteArray names = objectBody(pdf, namesObj).trimmed();
    if (!names.startsWith("<<")) return fail(QStringLiteral("Names-Dictionary ungültig"));

    int next = size;
    const int efObj = xml ? next++ : -1;
    const int fsObj = xml ? next++ : -1;

    QMap<int, qint64> offsets;
    QByteArray up;
    if (!pdf.endsWith('\n')) up += '\n';
    auto beginObj = [&](int n) {
        offsets.insert(n, pdf.size() + up.size());
        up += QByteArray::number(n) + " 0 obj\n";
    };

    beginObj(metaObj); // Metadaten-Objekt wird ersetzt
    up += "<<\n/Type /Metadata /Subtype /XML\n/Length " + QByteArray::number(xmp.size()) + "\n>>\nstream\n";
    up += xmp;
    up += "\nendstream\nendobj\n";

    if (xml) {
        const QByteArray compressed = qCompress(*xml, 9).mid(4); // zlib-Stream ohne Qt-Längenpräfix
        beginObj(efObj);
        up += "<<\n/Type /EmbeddedFile\n/Subtype /text#2Fxml\n/Filter /FlateDecode\n/Params << /ModDate (" +
              pdfDate(QDateTime::currentDateTime()) + ") /Size " + QByteArray::number(xml->size()) +
              " >>\n/Length " + QByteArray::number(compressed.size()) + "\n>>\nstream\n";
        up += compressed;
        up += "\nendstream\nendobj\n";

        beginObj(fsObj);
        up += "<<\n/Type /Filespec\n/F (factur-x.xml)\n/UF (factur-x.xml)\n/Desc (Factur-X/ZUGFeRD Rechnungsdaten)\n"
              "/AFRelationship /Alternative\n/EF << /F " + QByteArray::number(efObj) + " 0 R /UF " +
              QByteArray::number(efObj) + " 0 R >>\n>>\nendobj\n";

        beginObj(namesObj);
        QByteArray newNames = names;
        newNames.insert(2, "\n/EmbeddedFiles << /Names [(factur-x.xml) " + QByteArray::number(fsObj) + " 0 R] >>");
        up += newNames + "\nendobj\n";

        beginObj(root);
        QByteArray cat = catalog.trimmed();
        const int close = cat.lastIndexOf(">>");
        cat.insert(close, "/AF [" + QByteArray::number(fsObj) + " 0 R]\n");
        up += cat + "\nendobj\n";
    }

    const qint64 xrefPos = pdf.size() + up.size();
    up += "xref\n";
    for (auto it = offsets.constBegin(); it != offsets.constEnd(); ++it) {
        up += QByteArray::number(it.key()) + " 1\n";
        up += QByteArray::number(it.value()).rightJustified(10, '0') + " 00000 n \n";
    }
    up += "trailer\n<<\n/Size " + QByteArray::number(next) + "\n";
    if (info >= 0) up += "/Info " + QByteArray::number(info) + " 0 R\n";
    up += "/Root " + QByteArray::number(root) + " 0 R\n";
    up += "/ID " + idM.captured(1).toLatin1() + "\n";
    up += "/Prev " + QByteArray::number(prevXref) + "\n>>\nstartxref\n" + QByteArray::number(xrefPos) + "\n%%EOF\n";
    pdf += up;
    return true;
}

bool paintInvoice(const Invoice &inv, QPagedPaintDevice *device, QPainter &p)
{
    InvoiceRenderer r(inv);
    bool ok = true;
    r.paint(p, [device, &ok]() {
        ok = ok && device->newPage();
    });
    return ok;
}

bool isArchiveDestination(const QString &path, const QString &original)
{
    const QFileInfo target(path);
    const QString parent = QFileInfo(target.absolutePath()).canonicalFilePath();
    const QString canonical = target.canonicalFilePath();
    const QString resolved = canonical.isEmpty() ? QDir(parent).filePath(target.fileName()) : canonical;
    const QString archive = QFileInfo(Database::archiveDir()).canonicalFilePath();
    return (!archive.isEmpty() && resolved.startsWith(archive + QLatin1Char('/'), Qt::CaseInsensitive)) ||
           (!canonical.isEmpty() && canonical.compare(QFileInfo(original).canonicalFilePath(), Qt::CaseInsensitive) == 0);
}

} // namespace

QByteArray xrechnungXml(const Invoice &inv)
{
    return einvoice::generateCii(inv, einvoice::Profile::XRechnung);
}

QString saveDocument(QWidget *parent, const QString &title, const QString &name, const QString &original,
                     const std::function<QByteArray(QString *)> &document)
{
    auto &db = Database::instance();
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString fallbackDir = !downloads.isEmpty() && QFileInfo(downloads).isDir() ? downloads : QDir::homePath();
    const QString defaultDir = !documents.isEmpty() && QFileInfo(documents).isDir() ? documents : fallbackDir;
    const QString lastDir = db.value(QStringLiteral("export_folder"));
    const QString suffix = QFileInfo(name).suffix();
    QFileDialog picker(parent);
    picker.setOption(QFileDialog::DontUseNativeDialog);
    picker.setWindowTitle(title);
    picker.setAcceptMode(QFileDialog::AcceptSave);
    picker.setFileMode(QFileDialog::AnyFile);
    picker.setNameFilter(suffix == QLatin1String("xml") ? QStringLiteral("XRechnung (*.xml)")
                                                       : QStringLiteral("PDF-Dokument (*.pdf)"));
    picker.setDefaultSuffix(suffix);
    picker.setDirectory(!lastDir.isEmpty() && QFileInfo(lastDir).isDir() ? lastDir : defaultDir);
    picker.selectFile(name);

    QByteArray bytes;
    while (picker.exec() == QDialog::Accepted) {
        const QString path = picker.selectedFiles().value(0);
        if (path.isEmpty()) return {};
        if (isArchiveDestination(path, original)) {
            QMessageBox::warning(parent, title, QStringLiteral("Bitte wählen Sie einen Zielpfad außerhalb des Archivs."));
            picker.setDirectory(fallbackDir);
            picker.selectFile(QFileInfo(path).fileName());
            continue;
        }
        if (bytes.isEmpty()) {
            QString error;
            bytes = document(&error);
            if (bytes.isEmpty()) {
                QMessageBox::warning(parent, title, error.isEmpty() ? QStringLiteral("Es konnten keine Daten exportiert werden.") : error);
                return {};
            }
        }
        QString error;
        {
            QSaveFile target(path);
            if (target.open(QIODevice::WriteOnly) && target.write(bytes) == bytes.size() && target.commit()) {
                db.setValue(QStringLiteral("export_folder"), QFileInfo(path).absolutePath());
                return path;
            }
            error = target.errorString();
        }
        QMessageBox blocked(QMessageBox::Warning, title,
                            QStringLiteral("Die Datei konnte am gewählten Ort nicht gespeichert werden."
                                           "\n\n%1\n%2\n\nWählen Sie bei Bedarf einen anderen Ordner.")
                                .arg(QDir::toNativeSeparators(path), error),
                            QMessageBox::Cancel, parent);
        blocked.setTextFormat(Qt::PlainText);
        auto *choose = blocked.addButton(QStringLiteral("Anderen Ordner wählen"), QMessageBox::AcceptRole);
        blocked.exec();
        if (blocked.clickedButton() != choose) return {};
        picker.setDirectory(fallbackDir);
        picker.selectFile(QFileInfo(path).fileName());
    }
    return {};
}

QByteArray pdfBytes(const Invoice &inv, bool embedXml, QString *error)
{
    QByteArray data;
    QBuffer buf(&data);
    buf.open(QIODevice::WriteOnly);
    {
        QPdfWriter writer(&buf);
        writer.setPdfVersion(QPagedPaintDevice::PdfVersion_A1b);
        writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0),
                                         QPageLayout::Millimeter));
        writer.setResolution(1200);
        writer.setCreator(QStringLiteral("RechnungsStudio " APP_VERSION));
        QString title = InvoiceRenderer::title(inv);
        if (!inv.number.isEmpty()) title += QLatin1Char(' ') + inv.number;
        writer.setTitle(title);
        QPainter p;
        if (!p.begin(&writer)) {
            if (error) *error = QStringLiteral("PDF konnte nicht erzeugt werden.");
            return QByteArray();
        }
        paintInvoice(inv, &writer, p);
        p.end();
    }
    buf.close();
    if (embedXml) {
        const QByteArray xml = einvoice::generateCii(inv, einvoice::Profile::ZugferdEN16931);
        if (!finishPdfA(data, &xml, error)) return QByteArray();
    } else if (!finishPdfA(data, nullptr, error)) {
        return QByteArray();
    }
    return data;
}

bool writePdf(const Invoice &inv, const QString &path, bool embedXml, QString *error)
{
    const QByteArray data = pdfBytes(inv, embedXml, error);
    if (data.isEmpty()) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("Datei kann nicht geschrieben werden: %1").arg(f.errorString());
        return false;
    }
    if (f.write(data) != data.size() || !f.commit()) {
        if (error) *error = QStringLiteral("Datei kann nicht geschrieben werden: %1").arg(f.errorString());
        return false;
    }
    return true;
}

QString sha256OfFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f)) return QString();
    return QString::fromLatin1(h.result().toHex());
}

bool archive(Invoice &inv, QString *error)
{
    if (!inv.isFinal() || inv.number.isEmpty()) {
        if (error) *error = QStringLiteral("Nur festgeschriebene Rechnungen werden archiviert.");
        return false;
    }
    const QString dir = Database::archiveDir() + QLatin1Char('/') + QString::number(inv.date.year());
    QDir().mkpath(dir);
    QString base = dir + QLatin1Char('/') + fmt::sanitizeFileName(inv.number);
    if (QFile::exists(base + QStringLiteral(".pdf")) || QFile::exists(base + QStringLiteral("_xrechnung.xml")))
        base += QLatin1Char('_') + QUuid::createUuid().toString(QUuid::Id128);
    const QString pdf = base + QStringLiteral(".pdf");

    // E-Rechnung nur für Unternehmenskunden und wenn alle EN-16931-Pflichtfelder vorhanden sind
    const bool eOk = inv.customer.business && validation::checkEInvoice(inv, inv.seller).ok();
    const int mode = eOk ? inv.seller.eInvoiceMode : 0;
    if (!writePdf(inv, pdf, mode == 1, error)) return false;
    const auto sha = sha256OfFile(pdf);
    QString xmlPath;
    auto rollback = qScopeGuard([&] {
        QFile::remove(pdf);
        if (!xmlPath.isEmpty()) QFile::remove(xmlPath);
    });
    if (sha.isEmpty()) {
        if (error) *error = QStringLiteral("Die archivierte PDF-Datei konnte nicht geprüft werden.");
        return false;
    }
    if (mode == 1 || mode == 2) {
        xmlPath = base + QStringLiteral("_xrechnung.xml");
        QSaveFile xf(xmlPath);
        const QByteArray xml = xrechnungXml(inv);
        if (xml.isEmpty() || !xf.open(QIODevice::WriteOnly) || xf.write(xml) != xml.size() || !xf.commit()) {
            if (error) *error = QStringLiteral("Die E-Rechnung konnte nicht archiviert werden: %1").arg(xf.errorString());
            return false;
        }
        inv.xmlSha256 = QString::fromLatin1(QCryptographicHash::hash(xml, QCryptographicHash::Sha256).toHex());
    }
    inv.pdfFile = pdf;
    inv.pdfSha256 = sha;
    inv.xmlFile = xmlPath;
    rollback.dismiss();
    return true;
}

static void setupPrinter(QPrinter &printer, const Invoice &inv)
{
    printer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0),
                                      QPageLayout::Millimeter));
    printer.setFullPage(true);
    QString name = InvoiceRenderer::title(inv);
    if (!inv.number.isEmpty()) name += QLatin1Char(' ') + inv.number;
    printer.setDocName(name);
}

static bool renderPrintJob(const Invoice &inv, QPrinter &printer)
{
    QPainter painter;
    if (!painter.begin(&printer)) return false;
    const bool pagesWritten = paintInvoice(inv, &printer, painter);
    return painter.end() && pagesWritten;
}

static void sendToPrinter(const Invoice &inv, QPrinter &printer, QWidget *parent)
{
#ifdef Q_OS_WIN
    if (printer.outputFormat() == QPrinter::NativeFormat &&
        printer.printerName().compare(QStringLiteral("Microsoft Print to PDF"), Qt::CaseInsensitive) == 0) {
        const QString title = QStringLiteral("Microsoft Print to PDF");
        const QString name = fmt::sanitizeFileName(printer.docName()) + QStringLiteral(".pdf");
        const QString path = saveDocument(parent, title, name, inv.pdfFile, [&inv, &printer](QString *error) -> QByteArray {
            const QTemporaryDir spool;
            if (spool.isValid()) {
                const QString output = QDir::toNativeSeparators(spool.filePath(QStringLiteral("Druck.pdf")));
                auto *engine = printer.printEngine();
                const QVariant previous = engine->property(QPrintEngine::PPK_OutputFileName);
                const auto restore = qScopeGuard([&] { engine->setProperty(QPrintEngine::PPK_OutputFileName, previous); });
                // Den Dateinamen an den Windows-Treiber geben, ohne auf Qt-PDF-Druck umzustellen.
                engine->setProperty(QPrintEngine::PPK_OutputFileName, output);
                if (renderPrintJob(inv, printer)) {
                    QFile printed(output);
                    if (printed.open(QIODevice::ReadOnly)) {
                        const auto bytes = printed.readAll();
                        if (bytes.startsWith("%PDF-") && bytes.right(32).trimmed().endsWith("%%EOF")) return bytes;
                    }
                }
            }
            *error = QStringLiteral("Microsoft Print to PDF konnte den Druckauftrag nicht als PDF abschließen.");
            return {};
        });
        if (path.isEmpty()) return;
        if (inv.id > 0) Database::instance().audit(QStringLiteral("Gedruckt"), inv.id, title);
        QMessageBox::information(parent, title, QStringLiteral("PDF gespeichert:\n%1").arg(QDir::toNativeSeparators(path)));
        return;
    }
#endif
    if (!renderPrintJob(inv, printer)) {
        QMessageBox::warning(parent, QStringLiteral("Rechnung drucken"), QStringLiteral("Der Druckauftrag konnte nicht abgeschlossen werden."));
        return;
    }
    if (inv.id > 0) Database::instance().audit(QStringLiteral("Gedruckt"), inv.id, printer.printerName());
}

void print(const Invoice &inv, QWidget *parent)
{
    QPrinter printer(QPrinter::HighResolution);
    setupPrinter(printer, inv);
    QPrintDialog dlg(&printer, parent);
    dlg.setWindowTitle(QStringLiteral("Rechnung drucken"));
    if (dlg.exec() != QDialog::Accepted) return;
    sendToPrinter(inv, printer, parent);
}

void preview(const Invoice &inv, QWidget *parent)
{
    QPrinter printer(QPrinter::HighResolution);
    setupPrinter(printer, inv);
    QPrintPreviewDialog dlg(&printer, parent);
    dlg.setWindowTitle(QStringLiteral("Druckvorschau"));
    dlg.resize(1000, 900);
    QObject::connect(&dlg, &QPrintPreviewDialog::paintRequested, &dlg, [&inv, &dlg](QPrinter *pr) {
        // Qt zeichnet die Vorschauseiten in QPicture. Beim Drucken ist wieder der Drucker aktiv.
        if (pr->paintEngine()->type() == QPaintEngine::Picture)
            renderPrintJob(inv, *pr);
        else
            sendToPrinter(inv, *pr, &dlg);
    });
    dlg.exec();
}

} // namespace exporter
