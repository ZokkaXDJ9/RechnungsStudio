#pragma once

#include <QDialog>
#include <QUrl>

class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QPlainTextEdit;
class QPushButton;

class LicenseDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LicenseDialog(QWidget *parent = nullptr);
    explicit LicenseDialog(const QUrl &activationUrl, QWidget *parent = nullptr);
    void accept() override;

    // true, wenn Rechnungen ausgestellt werden dürfen; bietet sonst die Lizenzeingabe an
    static bool ensureCanIssue(QWidget *parent);

private:
    void refresh();
    void redeem(const QString &name, const QString &code);
    void activateKey(const QString &name, const QString &key);
    QLabel *m_status;
    QLineEdit *m_name;
    QPlainTextEdit *m_key;
    QPushButton *m_activate;
    QNetworkAccessManager *m_network;
    QNetworkReply *m_pending = nullptr;
    const QUrl m_activationUrl;
};
