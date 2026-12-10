#include "Updater.h"
#include "core/Database.h"
#include "output/Exporter.h"

#include <QApplication>
#include <QBuffer>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QVersionNumber>
#include <cstdio>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

namespace {

// Muss der AppId in installer/setup.iss entsprechen
const wchar_t *kUninstallKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{8F3C2A51-6B7D-4E2A-9C1B-5A7E3D9F0B12}_is1";

QNetworkAccessManager &network()
{
    static auto *nam = new QNetworkAccessManager(qApp);
    return *nam;
}

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", QByteArray("RechnungsStudio/") + APP_VERSION);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    req.setTransferTimeout(30000);
    return req;
}

bool isReleaseAssetHost(const QUrl &url)
{
    const QString host = url.host();
    return url.scheme() == QLatin1String("https") && url.port(443) == 443 && url.userInfo().isEmpty() &&
           (host == QLatin1String("github.com") || host == QLatin1String("release-assets.githubusercontent.com") ||
            host == QLatin1String("objects.githubusercontent.com"));
}

bool verifySetupFile(const QString &path, qint64 size, const QString &hash, QString *error)
{
    if (QFileInfo(path).size() != size) {
        *error = QStringLiteral("Die Dateigröße des Setups stimmt nicht.");
        return false;
    }
    if (exporter::sha256OfFile(path) != hash) {
        *error = QStringLiteral("Die SHA-256-Prüfsumme des Setups stimmt nicht. Die Datei wurde verworfen.");
        return false;
    }
    return true;
}

QString installLocation(HKEY root)
{
    wchar_t buf[2048];
    DWORD size = sizeof(buf);
    if (RegGetValueW(root, kUninstallKey, L"InstallLocation", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buf, &size) !=
        ERROR_SUCCESS)
        return QString();
    return QDir::cleanPath(QDir::fromNativeSeparators(QString::fromWCharArray(buf)));
}

bool parseRelease(const QByteArray &json, ReleaseInfo *info, QString *error)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    const QString tag = o.value(QStringLiteral("tag_name")).toString();
    static const QRegularExpression versionTag(QStringLiteral("\\Av[0-9]+\\.[0-9]+\\.[0-9]+\\z"));
    if (!versionTag.match(tag).hasMatch() || o.value(QStringLiteral("draft")).toBool() ||
        o.value(QStringLiteral("prerelease")).toBool()) {
        *error = QStringLiteral("Die Versionsinformationen sind ungültig.");
        return false;
    }
    info->version = tag.mid(1);
    if (QVersionNumber::fromString(info->version).isNull()) {
        *error = QStringLiteral("Unbekanntes Versionsformat: %1").arg(tag);
        return false;
    }
    info->notes = o.value(QStringLiteral("body")).toString();
    info->pageUrl = QStringLiteral("https://github.com/%1/releases/tag/%2").arg(QString::fromLatin1(Updater::kRepository), tag);
    info->setupName = QStringLiteral("RechnungsStudio-Setup-%1.exe").arg(info->version);
    const QString prefix = QStringLiteral("https://github.com/%1/releases/download/%2/")
                               .arg(QString::fromLatin1(Updater::kRepository), tag);
    for (const QJsonValue &v : o.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString name = a.value(QStringLiteral("name")).toString();
        const QString url = a.value(QStringLiteral("browser_download_url")).toString();
        if (url != prefix + name) continue;
        if (name == info->setupName) {
            info->setupUrl = QUrl(url);
            info->setupSize = qint64(a.value(QStringLiteral("size")).toDouble());
            info->setupDigest = a.value(QStringLiteral("digest")).toString();
        } else if (name == QLatin1String("SHA256SUMS.txt")) {
            info->sumsUrl = QUrl(url);
        }
    }
    if (!info->setupUrl.isValid() || !info->sumsUrl.isValid() || info->setupSize <= 0) {
        *error = QStringLiteral("Das Release %1 enthält kein vollständiges Setup.").arg(tag);
        return false;
    }
    return true;
}

} // namespace

Updater::Updater(QMainWindow *window) : QObject(window), m_window(window) {}

bool Updater::automaticCheckEnabled()
{
    return Database::instance().value(QStringLiteral("update_check"), QStringLiteral("1")) == QLatin1String("1");
}

void Updater::setAutomaticCheckEnabled(bool enabled)
{
    Database::instance().setValue(QStringLiteral("update_check"), enabled ? QStringLiteral("1") : QStringLiteral("0"));
}

Updater::InstallMode Updater::installMode()
{
    const QString app = QDir::cleanPath(QCoreApplication::applicationDirPath());
    if (installLocation(HKEY_LOCAL_MACHINE).compare(app, Qt::CaseInsensitive) == 0) return InstallMode::AllUsers;
    if (installLocation(HKEY_CURRENT_USER).compare(app, Qt::CaseInsensitive) == 0) return InstallMode::CurrentUser;
    return InstallMode::NotInstalled;
}

bool Updater::isNewer(const QString &version)
{
    return QVersionNumber::fromString(version) > QVersionNumber::fromString(QStringLiteral(APP_VERSION));
}

void Updater::fetchLatest(QObject *context, std::function<void(bool, const ReleaseInfo &, const QString &)> done)
{
    const QUrl url(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(QString::fromLatin1(kRepository)));
    QNetworkRequest req = request(url);
    req.setRawHeader("Accept", "application/vnd.github+json");
    QNetworkReply *reply = network().get(req);
    QObject::connect(reply, &QNetworkReply::redirected, reply, [reply](const QUrl &) { reply->abort(); });
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > 1024 * 1024) reply->abort();
    });
    QObject::connect(reply, &QNetworkReply::finished, context, [reply, done]() {
        reply->deleteLater();
        ReleaseInfo info;
        QString error;
        if (reply->error() != QNetworkReply::NoError) {
            const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            error = httpStatus > 0 ? QStringLiteral("GitHub hat keine Release-Daten geliefert (HTTP %1).").arg(httpStatus)
                                   : QStringLiteral("Keine Verbindung zu GitHub: %1").arg(reply->errorString());
            done(false, info, error);
            return;
        }
        const bool ok = parseRelease(reply->read(1024 * 1024), &info, &error);
        done(ok, info, error);
    });
}

bool Updater::fetchLatestBlocking(ReleaseInfo *info, QString *error)
{
    QEventLoop loop;
    bool result = false;
    fetchLatest(&loop, [&](bool ok, const ReleaseInfo &i, const QString &e) {
        result = ok;
        *info = i;
        *error = e;
        loop.quit();
    });
    loop.exec();
    return result;
}

bool Updater::download(const QUrl &url, QIODevice *target, qint64 maxSize, const Progress &progress,
                       QString *error)
{
    QNetworkReply *reply = network().get(request(url));
    QObject::connect(reply, &QNetworkReply::redirected, reply, [reply](const QUrl &next) {
        if (isReleaseAssetHost(next)) emit reply->redirectAllowed();
        else reply->abort();
    });
    QEventLoop loop;
    qint64 received = 0;
    bool aborted = false;
    QObject::connect(reply, &QNetworkReply::readyRead, &loop, [&]() {
        const QByteArray chunk = reply->readAll();
        received += chunk.size();
        if (received > maxSize) {
            *error = QStringLiteral("Die Datei ist größer als erwartet.");
            aborted = true;
            reply->abort();
            return;
        }
        if (target->write(chunk) != chunk.size()) {
            *error = target->errorString();
            aborted = true;
            reply->abort();
            return;
        }
    });
    QObject::connect(reply, &QNetworkReply::downloadProgress, &loop, [&](qint64 r, qint64 total) {
        if (progress && !aborted && !progress(r, total > 0 ? total : maxSize)) {
            *error = QStringLiteral("Der Download wurde abgebrochen.");
            aborted = true;
            reply->abort();
        }
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) loop.exec();
    if (!aborted && reply->bytesAvailable() > 0) {
        const QByteArray rest = reply->readAll();
        received += rest.size();
        if (received > maxSize) {
            *error = QStringLiteral("Die Datei ist größer als erwartet.");
            aborted = true;
        } else if (target->write(rest) != rest.size()) {
            *error = target->errorString();
            aborted = true;
        }
    }
    const bool ok = !aborted && reply->error() == QNetworkReply::NoError && isReleaseAssetHost(reply->url());
    if (!ok && !aborted) *error = QStringLiteral("Download fehlgeschlagen: %1").arg(reply->errorString());
    reply->deleteLater();
    return ok;
}

bool Updater::downloadAndVerify(const ReleaseInfo &info, const QString &setupPath, const Progress &progress, QString *error)
{
    constexpr qint64 maxSetupBytes = 250 * 1024 * 1024;
    if (info.setupSize <= 0 || info.setupSize > maxSetupBytes) {
        *error = QStringLiteral("Die angegebene Setup-Dateigröße liegt außerhalb des zulässigen Bereichs.");
        return false;
    }
    QByteArray sums;
    {
        QBuffer buf(&sums);
        buf.open(QIODevice::WriteOnly);
        if (!download(info.sumsUrl, &buf, 64 * 1024, nullptr, error)) return false;
    }
    QString expected;
    for (const QByteArray &line : sums.split('\n')) {
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() >= 2 && QString::fromLatin1(parts.last()).remove(QLatin1Char('*')) == info.setupName)
            expected = QString::fromLatin1(parts.first()).toLower();
    }
    static const QRegularExpression sha256(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (!sha256.match(expected).hasMatch()) {
        *error = QStringLiteral("Keine Prüfsumme für %1 gefunden.").arg(info.setupName);
        return false;
    }
    if (info.setupDigest.startsWith(QLatin1String("sha256:")) && info.setupDigest.mid(7).toLower() != expected) {
        *error = QStringLiteral("Die Prüfsummen des Releases stimmen nicht überein.");
        return false;
    }

    QFile file(setupPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        *error = QStringLiteral("Die Update-Datei kann nicht gespeichert werden: %1").arg(file.errorString());
        return false;
    }
    bool ok = download(info.setupUrl, &file, info.setupSize, progress, error);
    if (ok && !file.flush()) {
        *error = file.errorString();
        ok = false;
    }
    file.close();
    return ok && verifySetupFile(setupPath, info.setupSize, expected, error);
}

bool Updater::launchInstaller(const QString &setupPath, bool relaunch, bool silent, QString *error)
{
    const InstallMode mode = installMode();
    if (mode == InstallMode::NotInstalled) {
        *error = QStringLiteral("Nur über das Setup installierte Programme können automatisch aktualisiert werden.");
        return false;
    }
    QStringList args = {silent ? QStringLiteral("/VERYSILENT") : QStringLiteral("/SILENT"), QStringLiteral("/SUPPRESSMSGBOXES"),
                        QStringLiteral("/NORESTART"), QStringLiteral("/NOCLOSEAPPLICATIONS"),
                        QStringLiteral("/UPDATEFROMAPP=1"),
                        mode == InstallMode::AllUsers ? QStringLiteral("/ALLUSERS") : QStringLiteral("/CURRENTUSER"),
                        QStringLiteral("/DIR=\"%1\"").arg(QDir::toNativeSeparators(QCoreApplication::applicationDirPath()))};
    if (relaunch) args << QStringLiteral("/RELAUNCH=1");
    const std::wstring file = QDir::toNativeSeparators(setupPath).toStdWString();
    const std::wstring params = args.join(QLatin1Char(' ')).toStdWString();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOASYNC;
    // Installation für alle Benutzer: Administratorabfrage vor dem Beenden, damit ein Abbruch erkannt wird
    sei.lpVerb = mode == InstallMode::AllUsers ? L"runas" : L"open";
    sei.lpFile = file.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        *error = GetLastError() == ERROR_CANCELLED
                     ? QStringLiteral("Die Administratorabfrage wurde abgebrochen. Das Update wurde nicht installiert.")
                     : QStringLiteral("Das Setup konnte nicht gestartet werden.");
        return false;
    }
    return true;
}

void Updater::checkOnStartup()
{
    if (m_busy || !automaticCheckEnabled() || qEnvironmentVariableIsSet("RS_SCREENSHOTS")) return;
    m_busy = true;
    fetchLatest(this, [this](bool ok, const ReleaseInfo &info, const QString &) {
        if (ok && isNewer(info.version) && QApplication::activeModalWidget()) {
            m_window->statusBar()->showMessage(
                QStringLiteral("RechnungsStudio %1 ist verfügbar – Hilfe → Nach Updates suchen").arg(info.version));
        } else if (ok && isNewer(info.version)) {
            offer(info);
        }
        m_busy = false;
    });
}

void Updater::checkInteractive()
{
    if (m_busy) return;
    m_busy = true;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    fetchLatest(this, [this](bool ok, const ReleaseInfo &info, const QString &error) {
        QApplication::restoreOverrideCursor();
        const auto resetBusy = qScopeGuard([this] { m_busy = false; });
        if (!ok) {
            QMessageBox::warning(m_window, QStringLiteral("Updates"), error);
            return;
        }
        if (!isNewer(info.version)) {
            QMessageBox::information(m_window, QStringLiteral("Updates"),
                                     QStringLiteral("RechnungsStudio %1 ist aktuell.").arg(QStringLiteral(APP_VERSION)));
            return;
        }
        offer(info);
    });
}

void Updater::offer(const ReleaseInfo &info)
{
    QMessageBox box(QMessageBox::Question, QStringLiteral("Update verfügbar"),
                    QStringLiteral("<p><b>RechnungsStudio %1 ist verfügbar.</b> Installiert ist %2.</p>"
                                   "<p>Jetzt herunterladen und installieren? RechnungsStudio wird dazu beendet und danach "
                                   "neu gestartet. Rechnungen, Archiv, Lizenz und Einstellungen bleiben unverändert.</p>")
                        .arg(info.version.toHtmlEscaped(), QStringLiteral(APP_VERSION)),
                    QMessageBox::NoButton, m_window);
    if (!info.notes.isEmpty()) box.setDetailedText(info.notes);
    QPushButton *yes = box.addButton(QStringLiteral("Jetzt aktualisieren"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Später"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == yes) install(info);
}

void Updater::install(const ReleaseInfo &info)
{
    if (installMode() == InstallMode::NotInstalled) {
        if (QMessageBox::question(m_window, QStringLiteral("Update"),
                                  QStringLiteral("Dieses Programm wurde nicht über das Setup installiert und kann nicht "
                                                 "automatisch aktualisiert werden. Release-Seite im Browser öffnen?")) ==
            QMessageBox::Yes)
            QDesktopServices::openUrl(QUrl(info.pageUrl));
        return;
    }
    QProgressDialog dlg(QStringLiteral("RechnungsStudio %1 wird heruntergeladen…").arg(info.version),
                        QStringLiteral("Abbrechen"), 0, 1000, m_window);
    dlg.setWindowTitle(QStringLiteral("Update"));
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setMinimumDuration(0);
    dlg.setValue(0);
    QTemporaryDir downloadDir(QDir::temp().filePath(QStringLiteral("RechnungsStudio-Update-XXXXXX")));
    if (!downloadDir.isValid()) {
        QMessageBox::warning(m_window, QStringLiteral("Update"), downloadDir.errorString());
        return;
    }
    const QString setup = QDir(downloadDir.path()).filePath(info.setupName);
    QString error;
    const bool ok = downloadAndVerify(info, setup, [&dlg](qint64 r, qint64 total) {
        dlg.setValue(total > 0 ? int(r * 1000 / total) : 0);
        return !dlg.wasCanceled();
    }, &error);
    dlg.close();
    if (!ok) {
        QMessageBox::warning(m_window, QStringLiteral("Update"), error);
        return;
    }
    if (!launchInstaller(setup, true, true, &error)) {
        QMessageBox::warning(m_window, QStringLiteral("Update"), error);
        return;
    }
    downloadDir.setAutoRemove(false);
    Database::instance().audit(QStringLiteral("Update gestartet"), 0,
                               QStringLiteral("%1 → %2").arg(QStringLiteral(APP_VERSION), info.version));
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}

int Updater::runUnattended()
{
    ReleaseInfo info;
    QString error;
    if (!fetchLatestBlocking(&info, &error)) {
        fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    if (!isNewer(info.version)) {
        printf("RechnungsStudio %s ist aktuell.\n", APP_VERSION);
        return 0;
    }
    if (installMode() == InstallMode::NotInstalled) {
        fprintf(stderr, "Nur installierte Programme können automatisch aktualisiert werden.\n");
        return 1;
    }
    QTemporaryDir downloadDir(QDir::temp().filePath(QStringLiteral("RechnungsStudio-Update-XXXXXX")));
    if (!downloadDir.isValid()) {
        fprintf(stderr, "%s\n", qPrintable(downloadDir.errorString()));
        return 1;
    }
    const QString setup = QDir(downloadDir.path()).filePath(info.setupName);
    if (!downloadAndVerify(info, setup, nullptr, &error) || !launchInstaller(setup, false, true, &error)) {
        fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    downloadDir.setAutoRemove(false);
    printf("Update auf %s gestartet.\n", qPrintable(info.version));
    return 0;
}
