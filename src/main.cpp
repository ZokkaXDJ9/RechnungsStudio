#include "core/Database.h"
#include "core/Format.h"
#include "core/License.h"
#include "core/Validation.h"
#include "output/Exporter.h"
#include "output/InvoiceRenderer.h"
#include "ui/InvoiceEditor.h"
#include "ui/MainWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/SetupWizard.h"
#include "update/Updater.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QLocale>
#include <QMessageBox>
#include <QStatusBar>
#include <QStyleFactory>
#include <QTimer>
#include <QTextStream>
#include <QTranslator>
#include <QScopeGuard>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static const char *kStyleSheet = R"(
QWidget { font-family: "Segoe UI"; font-size: 9.5pt; color: #1F2933; }
QMainWindow, QDialog, QWizard { background: #FFFFFF; }
QGroupBox { border: 1px solid #E3E7ED; border-radius: 8px; margin-top: 14px; padding: 12px 8px 8px 8px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: #1F4E79; }
QGroupBox QLabel, QGroupBox QCheckBox, QGroupBox QRadioButton { font-weight: normal; }
QPushButton { background: #F3F5F8; border: 1px solid #D5DBE3; border-radius: 6px; padding: 6px 14px; }
QPushButton:hover { background: #E8ECF2; }
QPushButton:pressed { background: #DDE3EA; }
QPushButton:disabled { color: #A0A6B0; }
QPushButton[primary="true"] { background: #1F4E79; color: #FFFFFF; border: 1px solid #1F4E79; font-weight: 600; }
QPushButton[primary="true"]:hover { background: #2A5F91; }
QLineEdit, QPlainTextEdit { border: 1px solid #D5DBE3; border-radius: 5px; padding: 4px 6px; background: #FFFFFF; selection-background-color: #BFD5EE; }
QLineEdit:focus, QPlainTextEdit:focus { border: 1px solid #1F4E79; }
QLineEdit:read-only { background: #F8FAFC; }
QTableWidget { border: 1px solid #E3E7ED; border-radius: 6px; gridline-color: #EEF1F5; selection-background-color: #DCE8F5; selection-color: #111827; alternate-background-color: #F8FAFC; }
QHeaderView::section { background: #F3F5F8; border: none; border-bottom: 1px solid #E3E7ED; padding: 6px 8px; font-weight: 600; color: #374151; }
QToolBar { background: #FFFFFF; border: none; border-bottom: 1px solid #E3E7ED; spacing: 2px; padding: 4px 8px; }
QToolBar QToolButton { padding: 6px 10px; border-radius: 6px; }
QToolBar QToolButton:hover { background: #EEF2F7; }
QTabWidget::pane { border: none; }
QTabBar::tab { padding: 8px 18px; border: none; color: #5B6573; }
QTabBar::tab:selected { color: #1F4E79; border-bottom: 2px solid #1F4E79; font-weight: 600; }
QStatusBar { color: #5B6573; }
)";

// Erzeugt ohne Benutzeroberfläche Beispielrechnungen (Prüfung von PDF/ZUGFeRD/XRechnung).
static int runDemo(const QString &outDir)
{
    QDir().mkpath(outDir);
    Database::setDataDirOverride(outDir + QStringLiteral("/data"));
    QFile::remove(Database::defaultDbPath());
    QString err;
    Database &db = Database::instance();
    if (!db.open(Database::defaultDbPath(), &err)) {
        qCritical("DB: %s", qPrintable(err));
        return 1;
    }
    CompanySettings s;
    s.companyName = QStringLiteral("Muster Design Studio");
    s.legalForm = QStringLiteral("Einzelunternehmen");
    s.ownerName = QStringLiteral("Max Mustermann");
    s.street = QStringLiteral("Hauptstraße 1");
    s.zip = QStringLiteral("80331");
    s.city = QStringLiteral("München");
    s.phone = QStringLiteral("+49 89 123456");
    s.email = QStringLiteral("rechnung@muster-design.de");
    s.website = QStringLiteral("www.muster-design.de");
    s.taxNumber = QStringLiteral("143/123/45678");
    s.vatId = QStringLiteral("DE123456789");
    s.bankHolder = QStringLiteral("Max Mustermann");
    s.iban = QStringLiteral("DE89370400440532013000");
    s.bic = QStringLiteral("COBADEFFXXX");
    s.bankName = QStringLiteral("Commerzbank");
    s.skontoPercent = 2;
    s.skontoDays = 7;
    s.introText = CompanySettings::defaultIntro(QStringLiteral("de"));
    s.closingText = CompanySettings::defaultClosing(QStringLiteral("de"));
    s.introTextEn = CompanySettings::defaultIntro(QStringLiteral("en"));
    s.closingTextEn = CompanySettings::defaultClosing(QStringLiteral("en"));
    const QString logo = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("demo_logo.svg"));
    if (QFile::exists(logo)) s.logoFile = logo;
    db.saveCompany(s);
    db.setSetupDone(true);

    Customer de;
    de.company = QStringLiteral("Beispiel Handels GmbH");
    de.contactPerson = QStringLiteral("z. Hd. Frau Erika Beispiel");
    de.street = QStringLiteral("Industriestraße 42");
    de.zip = QStringLiteral("10115");
    de.city = QStringLiteral("Berlin");
    de.email = QStringLiteral("buchhaltung@beispiel-handel.de");
    db.saveCustomer(de);
    Customer at;
    at.company = QStringLiteral("Alpen Software GmbH");
    at.street = QStringLiteral("Mariahilfer Straße 10");
    at.zip = QStringLiteral("1060");
    at.city = QStringLiteral("Wien");
    at.country = QStringLiteral("AT");
    at.vatId = QStringLiteral("ATU12345678");
    at.email = QStringLiteral("office@alpen-software.at");
    at.language = QStringLiteral("en");
    db.saveCustomer(at);

    auto item = [](const QString &d, double q, const QString &u, qint64 p, double v) {
        InvoiceItem it;
        it.description = d;
        it.quantity = q;
        it.unit = u;
        it.unitPriceCents = p;
        it.vatRate = v;
        return it;
    };
    auto make = [&](const Customer &c) {
        Invoice inv;
        inv.customer = c;
        inv.customerId = c.id;
        inv.seller = db.company();
        inv.language = c.language;
        inv.introText = c.language == QLatin1String("en") ? s.introTextEn : s.introText;
        inv.closingText = c.language == QLatin1String("en") ? s.closingTextEn : s.closingText;
        inv.skontoPercent = s.skontoPercent;
        inv.skontoDays = s.skontoDays;
        return inv;
    };
    QStringList outputs;
    bool passed = true;
    QFile reportFile(QDir(outDir).filePath(QStringLiteral("pruefung.txt")));
    if (!reportFile.open(QIODevice::WriteOnly | QIODevice::Text)) return 1;
    QTextStream report(&reportFile);
    auto check = [&](const Invoice &inv, const QString &name, const taxrules::Volumes &volumes, bool expectValid) {
        const ValidationResult result = validation::checkInvoice(inv, inv.seller, volumes);
        const auto dest = taxrules::destination(inv);
        report << name << " | " << dest.label() << " | " << taxTreatmentName(inv.tax)
               << (result.ok() == expectValid ? " | OK\n" : " | FEHLER\n");
        for (const QString &message : result.errors) report << "  Fehler: " << message << '\n';
        for (const QString &message : result.warnings) report << "  Warnung: " << message << '\n';
        for (const QString &message : result.infos) report << "  Hinweis: " << message << '\n';
        for (const auto &notice : taxrules::countryNotices(inv)) report << "  Land: " << notice.text << '\n';
        report << '\n';
        passed = passed && result.ok() == expectValid;
        return result.ok();
    };
    auto finish = [&](Invoice &inv, const QString &name, const taxrules::Volumes &volumes = taxrules::Volumes{}) {
        if (!check(inv, name, volumes, true)) return;
        QString e;
        if (!db.saveDraft(inv, &e) || !db.finalize(inv, &e)) {
            qCritical("%s: %s", qPrintable(name), qPrintable(e));
            passed = false;
            return;
        }
        QFile::remove(outDir + QLatin1Char('/') + name + QStringLiteral(".pdf"));
        if (!QFile::copy(inv.pdfFile, outDir + QLatin1Char('/') + name + QStringLiteral(".pdf"))) passed = false;
        if (!inv.xmlFile.isEmpty()) {
            QFile::remove(outDir + QLatin1Char('/') + name + QStringLiteral(".xml"));
            if (!QFile::copy(inv.xmlFile, outDir + QLatin1Char('/') + name + QStringLiteral(".xml"))) passed = false;
        }
        InvoiceRenderer r(inv);
        const QList<QImage> pages = r.renderImages(110);
        for (int i = 0; i < pages.size(); ++i)
            if (!pages[i].save(outDir + QStringLiteral("/%1_p%2.png").arg(name).arg(i + 1))) passed = false;
        outputs << name;
    };

    Invoice a = make(de);
    a.subject = QStringLiteral("Website-Relaunch – Projekt 2026-17");
    a.buyerReference = QStringLiteral("PO-4711");
    a.items << item(QStringLiteral("Konzeption & Beratung\nWorkshop, Anforderungsanalyse und Feinkonzept"), 6, QStringLiteral("Std."), 9500, 19)
            << item(QStringLiteral("Umsetzung Webdesign\nResponsive Layout, 5 Unterseiten, CMS-Anbindung"), 1, QStringLiteral("Pausch."), 145000, 19)
            << item(QStringLiteral("Fachbuch „Gutes Webdesign“"), 2, QStringLiteral("Stk."), 2990, 7);
    finish(a, QStringLiteral("01_standard"));

    Invoice b = make(de);
    b.subject = QStringLiteral("Wartungsvertrag – Leistungszeitraum November");
    b.serviceFrom = QDate(QDate::currentDate().year(), 11, 1);
    b.serviceTo = QDate(QDate::currentDate().year(), 11, 30);
    for (int i = 1; i <= 34; ++i)
        b.items << item(QStringLiteral("Support-Ticket #%1\nFehleranalyse und Behebung im Kundensystem").arg(1000 + i), 0.75 + (i % 4) * 0.5,
                        QStringLiteral("Std."), 8500, 19);
    finish(b, QStringLiteral("02_mehrseitig"));

    Invoice c = make(at);
    c.tax = TaxTreatment::ReverseCharge;
    c.items << item(QStringLiteral("Software development\nBackend API, sprint 12"), 40, QStringLiteral("Std."), 11000, 19)
            << item(QStringLiteral("Code review"), 6, QStringLiteral("Std."), 11000, 19);
    finish(c, QStringLiteral("03_reverse_charge_en"));

    // Storno von Rechnung a
    Invoice st = make(de);
    st.kind = InvoiceKind::Cancellation;
    st.items = a.items;
    for (InvoiceItem &it : st.items) it.quantity = -it.quantity;
    st.refInvoiceId = a.id;
    st.refNumber = a.number;
    st.refDate = a.date;
    st.paymentDays = 0;
    st.skontoPercent = 0;
    st.skontoDays = 0;
    st.introText = QStringLiteral("Sehr geehrte Damen und Herren,\n\nhiermit stornieren wir die Rechnung Nr. %1 vom %2 vollständig.")
                       .arg(a.number, fmt::date(a.date, QStringLiteral("de")));
    finish(st, QStringLiteral("04_storno"));
    if (db.invoice(a.id).status != InvoiceStatus::Cancelled) passed = false;

    // Weitere Steuerfälle (E-Rechnungs-Kategorien K, G, O, Fremdwährung)
    Invoice ig = make(at);
    ig.supply = SupplyType::Goods;
    ig.tax = TaxTreatment::IntraCommunity;
    ig.items << item(QStringLiteral("Industriedrucker X200"), 2, QStringLiteral("Stk."), 249000, 19);
    finish(ig, QStringLiteral("07_ig_lieferung"));

    Customer ch;
    ch.company = QStringLiteral("Helvetia Maschinen AG");
    ch.street = QStringLiteral("Bahnhofstrasse 5");
    ch.zip = QStringLiteral("8001");
    ch.city = QStringLiteral("Zürich");
    ch.country = QStringLiteral("CH");
    ch.email = QStringLiteral("kreditoren@helvetia-maschinen.ch");
    db.saveCustomer(ch);
    Invoice ex = make(ch);
    ex.supply = SupplyType::Goods;
    ex.tax = TaxTreatment::Export;
    ex.currency = QStringLiteral("CHF");
    ex.eurRate = 0.94;
    ex.items << item(QStringLiteral("Ersatzteilset Hydraulik"), 3, QStringLiteral("Set"), 38000, 19);
    finish(ex, QStringLiteral("08_ausfuhr_chf"));

    Customer us;
    us.company = QStringLiteral("Silicon Apps Inc.");
    us.street = QStringLiteral("100 Market Street");
    us.zip = QStringLiteral("94105");
    us.city = QStringLiteral("San Francisco");
    us.country = QStringLiteral("US");
    us.email = QStringLiteral("ap@siliconapps.example");
    us.language = QStringLiteral("en");
    db.saveCustomer(us);
    Invoice o = make(us);
    o.tax = TaxTreatment::NonTaxable;
    o.currency = QStringLiteral("USD");
    o.eurRate = 1.08;
    o.items << item(QStringLiteral("UX consulting"), 12, QStringLiteral("Std."), 15000, 19);
    finish(o, QStringLiteral("09_nicht_steuerbar_usd"));

    Invoice fx = make(de);
    fx.currency = QStringLiteral("USD");
    fx.eurRate = 1.0825;
    fx.items << item(QStringLiteral("Lizenz Analytics-Modul"), 1, QStringLiteral("Stk."), 99000, 19);
    finish(fx, QStringLiteral("10_fremdwaehrung_mit_ust"));

    Customer atConsumer = at;
    atConsumer.id = 0;
    atConsumer.number.clear();
    atConsumer.company.clear();
    atConsumer.contactPerson = QStringLiteral("Anna Muster");
    atConsumer.vatId.clear();
    atConsumer.business = false;
    db.saveCustomer(atConsumer);
    Invoice oss = make(atConsumer);
    oss.tax = TaxTreatment::Oss;
    oss.supply = SupplyType::Digital;
    oss.items << item(QStringLiteral("Annual software subscription"), 1, QStringLiteral("Pausch."), 12000, 20);
    taxrules::Volumes highEu;
    highEu.euB2cCur = taxrules::kOssThreshold;
    finish(oss, QStringLiteral("12_oss_oesterreich"), highEu);
    Invoice missingOss = oss;
    missingOss.tax = TaxTreatment::Standard;
    check(missingOss, QStringLiteral("12b_oss_schwelle_negativtest"), highEu, false);

    Invoice canary = make(de);
    canary.tax = TaxTreatment::Export;
    canary.supply = SupplyType::Goods;
    canary.shipTo = true;
    canary.shipName = QStringLiteral("Empfang Warenlager Las Palmas");
    canary.shipStreet = QStringLiteral("Calle León y Castillo 24");
    canary.shipZip = QStringLiteral("35003");
    canary.shipCity = QStringLiteral("Las Palmas de Gran Canaria");
    canary.shipCountry = QStringLiteral("ES");
    canary.incoterms = QStringLiteral("DAP Las Palmas de Gran Canaria (Incoterms 2020)");
    canary.items << item(QStringLiteral("Messgerät mit Transportkoffer"), 2, QStringLiteral("Stk."), 42500, 19);
    finish(canary, QStringLiteral("13_kanaren_lieferanschrift"));

    Customer ni = at;
    ni.id = 0;
    ni.number.clear();
    ni.company = QStringLiteral("Belfast Instruments Ltd");
    ni.street = QStringLiteral("20 High Street");
    ni.zip = QStringLiteral("BT1 2AA");
    ni.city = QStringLiteral("Belfast");
    ni.country = QStringLiteral("GB");
    ni.vatId = QStringLiteral("XI123456789");
    ni.email = QStringLiteral("accounts@belfast.example");
    db.saveCustomer(ni);
    Invoice northernIreland = make(ni);
    northernIreland.tax = TaxTreatment::IntraCommunity;
    northernIreland.supply = SupplyType::Goods;
    northernIreland.items << item(QStringLiteral("Temperature data logger"), 3, QStringLiteral("Stk."), 22000, 19);
    finish(northernIreland, QStringLiteral("14_nordirland_xi"));

    CompanySettings leftLogo = s;
    leftLogo.logoPosition = 1;
    leftLogo.companyName = QStringLiteral("Musterwerkstatt für Gestaltung und Illustration");
    db.saveCompany(leftLogo);
    Invoice deferred = make(de);
    deferred.payableFrom = deferred.date.addDays(24);
    deferred.items << item(QStringLiteral("Entwurf und Produktion"), 1, QStringLiteral("Stk."), 45000, 19);
    check(deferred, QStringLiteral("16a_skonto_vor_zahlungsbeginn"), {}, false);
    deferred.skontoPercent = 0;
    deferred.skontoDays = 0;
    finish(deferred, QStringLiteral("16_logo_links_zahlbar_ab"));
    const Invoice reloaded = db.invoice(deferred.id);
    if (reloaded.payableFrom != deferred.payableFrom || reloaded.dueDate().isValid()) {
        qCritical("Zahlungsbeginn wurde beim Festschreiben nicht gespeichert.");
        passed = false;
    }

    // Kleinunternehmer, Stil "Klassisch", ohne Logo
    CompanySettings smallSeller = s;
    smallSeller.smallBusiness = true;
    smallSeller.vatId.clear();
    smallSeller.style = 1;
    smallSeller.logoFile.clear();
    smallSeller.accentColor = QColor(QStringLiteral("#0F766E"));
    smallSeller.fontFamily = QStringLiteral("Georgia");
    db.saveCompany(smallSeller);
    Customer priv;
    priv.business = false;
    priv.contactPerson = QStringLiteral("Lisa Privat");
    priv.street = QStringLiteral("Gartenweg 3");
    priv.zip = QStringLiteral("50667");
    priv.city = QStringLiteral("Köln");
    db.saveCustomer(priv);
    Invoice d = make(priv);
    d.seller = smallSeller;
    d.tax = TaxTreatment::SmallBusiness;
    d.realEstateNotice = true;
    d.items << item(QStringLiteral("Gartenpflege\nRasen mähen, Hecke schneiden"), 4, QStringLiteral("Std."), 3500, 19)
            << item(QStringLiteral("Grünschnitt-Entsorgung"), 1, QStringLiteral("Pausch."), 4500, 19);
    finish(d, QStringLiteral("05_kleinunternehmer_klassisch"));

    Invoice eb = make(de);
    eb.seller = smallSeller;
    eb.tax = TaxTreatment::SmallBusiness;
    eb.items << item(QStringLiteral("Logo-Entwurf"), 1, QStringLiteral("Pausch."), 60000, 19);
    finish(eb, QStringLiteral("11_kleinunternehmer_b2b"));
    taxrules::Volumes highSmall;
    highSmall.turnoverCur = taxrules::kSmallBusinessCur;
    check(eb, QStringLiteral("15_kleinunternehmer_umsatzgrenze"), highSmall, false);

    // Minimal-Stil, Entwurf mit Wasserzeichen
    CompanySettings minimal = s;
    minimal.style = 2;
    db.saveCompany(minimal);
    Invoice e = make(de);
    e.seller = minimal;
    e.items << item(QStringLiteral("Beratung"), 2, QStringLiteral("Std."), 12000, 19);
    check(e, QStringLiteral("06_entwurf_minimal"), {}, true);
    if (!exporter::writePdf(e, outDir + QStringLiteral("/06_entwurf_minimal.pdf"), false, &err)) passed = false;
    InvoiceRenderer er(e);
    if (!er.renderImages(110).first().save(outDir + QStringLiteral("/06_entwurf_minimal_p1.png"))) passed = false;

    // Integritätsprüfung der Unveränderbarkeit (GoBD-Trigger)
    Invoice tamper = db.invoice(c.id);
    tamper.status = InvoiceStatus::Draft;
    QString terr;
    tamper.items.clear();
    const bool modified = db.saveDraft(tamper, &terr) || db.invoice(c.id).items.size() != c.items.size();
    QString derr;
    const bool deleted = db.deleteDraft(c.id, &derr);
    const bool stillThere = !db.invoice(c.id).number.isEmpty();
    printf("Erzeugt: %s\n", qPrintable(outputs.join(QStringLiteral(", "))));
    printf("Unveraenderbarkeit: %s\n", (!modified && stillThere) ? "OK" : "FEHLER");
    QString exportTarget;
    const bool auditExportOk = db.exportAuditData(outDir, &exportTarget, &err);
    report << "Datenüberlassung | " << (auditExportOk ? QFileInfo(exportTarget).fileName() : err) << '\n';
    db.close();
    return passed && !modified && !deleted && stillThere && auditExportOk ? 0 : 2;
}

// Entwicklerfunktion (Umgebungsvariable RS_SCREENSHOTS): speichert Bildschirmfotos der wichtigsten Dialoge.
static void waitMs(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static int takeScreenshots(const QString &dir)
{
    QDir().mkpath(dir);
    {
        SetupWizard wiz;
        wiz.show();
        for (int i = 0; i < wiz.pageIds().size(); ++i) {
            waitMs(700);
            wiz.grab().save(dir + QStringLiteral("/wizard_%1.png").arg(i));
            wiz.next();
        }
    }
    MainWindow w;
    w.show();
    waitMs(500);
    w.statusBar()->clearMessage();
    w.grab().save(dir + QStringLiteral("/main.png"));
    {
        Invoice inv = Database::instance().invoice(1);
        inv.id = 0;
        inv.number.clear();
        inv.status = InvoiceStatus::Draft;
        InvoiceEditor ed(inv, &w);
        ed.show();
        waitMs(1200);
        ed.grab().save(dir + QStringLiteral("/editor_new.png"));
    }
    {
        InvoiceEditor ed(Database::instance().invoice(1), &w);
        ed.show();
        waitMs(1200);
        ed.grab().save(dir + QStringLiteral("/editor_final.png"));
    }
    {
        SettingsDialog dlg(&w);
        dlg.show();
        waitMs(400);
        dlg.grab().save(dir + QStringLiteral("/settings.png"));
    }
    return 0;
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("RechnungsStudio"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
    QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption dataOpt(QStringLiteral("data"), QStringLiteral("Abweichendes Datenverzeichnis"), QStringLiteral("dir"));
    QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Beispielrechnungen erzeugen"), QStringLiteral("dir"));
    parser.addOption(dataOpt);
    parser.addOption(demoOpt);
    const QCommandLineOption verifyOpt(QStringLiteral("verify-license"), QStringLiteral("Lizenz offline prüfen"), QStringLiteral("Name"));
    const QCommandLineOption keyOpt(QStringLiteral("key"), QStringLiteral("Lizenzschlüssel für die Prüfung"), QStringLiteral("Schlüssel"));
    const QCommandLineOption updateOpt(QStringLiteral("update"), QStringLiteral("Update unbeaufsichtigt installieren"));
    parser.addOptions({verifyOpt, keyOpt, updateOpt});
    parser.process(app);

    if (parser.isSet(verifyOpt) || parser.isSet(keyOpt))
        return license::verify(parser.value(verifyOpt), parser.value(keyOpt)).valid ? 0 : 1;
    if (parser.isSet(updateOpt)) return Updater::runUnattended();
    if (parser.isSet(demoOpt)) return runDemo(parser.value(demoOpt));
    const HANDLE running = CreateMutexW(nullptr, FALSE, L"RechnungsStudioRunning");
    if (!running) {
        QMessageBox::critical(nullptr, QStringLiteral("RechnungsStudio"),
                              QStringLiteral("Der Installationsschutz konnte nicht eingerichtet werden."));
        return 1;
    }
    const auto releaseMutex = qScopeGuard([running] { CloseHandle(running); });
    if (parser.isSet(dataOpt)) Database::setDataDirOverride(parser.value(dataOpt));
    const QString shotDir = qEnvironmentVariable("RS_SCREENSHOTS");

    QTranslator qtTr;
    const QStringList trDirs = {QLibraryInfo::path(QLibraryInfo::TranslationsPath),
                                QCoreApplication::applicationDirPath() + QStringLiteral("/translations")};
    for (const QString &dir : trDirs)
        if (qtTr.load(QLocale(), QStringLiteral("qtbase"), QStringLiteral("_"), dir)) {
            app.installTranslator(&qtTr);
            break;
        }

    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setStyleSheet(QString::fromUtf8(kStyleSheet));

    QString err;
    if (!Database::instance().open(Database::defaultDbPath(), &err)) {
        QMessageBox::critical(nullptr, QStringLiteral("RechnungsStudio"),
                              QStringLiteral("Die Datenbank konnte nicht geöffnet werden:\n%1").arg(err));
        return 1;
    }

    if (!Database::instance().setupDone()) {
        SetupWizard wizard;
        if (wizard.exec() != QDialog::Accepted) return 0;
    }

    if (!shotDir.isEmpty()) return takeScreenshots(shotDir);

    MainWindow w;
    w.show();
    return app.exec();
}
