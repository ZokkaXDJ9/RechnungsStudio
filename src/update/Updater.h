#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <functional>

class QMainWindow;
class QIODevice;

struct ReleaseInfo {
    QString version;
    QString notes;
    QString pageUrl;
    QString setupName;
    QUrl setupUrl;
    qint64 setupSize = 0;
    QString setupDigest; // "sha256:…" laut GitHub (falls vorhanden)
    QUrl sumsUrl;
};

// Aktualisierung über GitHub Releases. Einziger Netzwerkzugriff der Anwendung; es werden keine
// Nutzer- oder Rechnungsdaten übertragen. Setup-Dateien werden vor der Ausführung über Größe und
// SHA-256 (SHA256SUMS.txt und GitHub-Digest) geprüft.
class Updater : public QObject
{
    Q_OBJECT
public:
    static constexpr const char *kRepository = "ZokkaXDJ9/RechnungsStudio";
    enum class InstallMode { NotInstalled, CurrentUser, AllUsers };

    explicit Updater(QMainWindow *window);

    void checkOnStartup();
    void checkInteractive();

    static bool automaticCheckEnabled();
    static void setAutomaticCheckEnabled(bool enabled);
    static InstallMode installMode();
    // Für Administratoren/Skripte: prüfen, laden, verifizieren und still installieren (ohne Rückfragen)
    static int runUnattended();

private:
    using Progress = std::function<bool(qint64 received, qint64 total)>;
    static void fetchLatest(QObject *context, std::function<void(bool ok, const ReleaseInfo &, const QString &error)> done);
    static bool fetchLatestBlocking(ReleaseInfo *info, QString *error);
    static bool download(const QUrl &url, QIODevice *target, qint64 maxSize, const Progress &progress, QString *error);
    static bool downloadAndVerify(const ReleaseInfo &info, const QString &setupPath, const Progress &progress, QString *error);
    static bool launchInstaller(const QString &setupPath, bool relaunch, bool silent, QString *error);
    static bool isNewer(const QString &version);

    void offer(const ReleaseInfo &info);
    void install(const ReleaseInfo &info);

    QMainWindow *m_window;
    bool m_busy = false;
};
