#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QPlainTextEdit;

class LicenseDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LicenseDialog(QWidget *parent = nullptr);
    void accept() override;

    // true, wenn Rechnungen ausgestellt werden dürfen; bietet sonst die Lizenzeingabe an
    static bool ensureCanIssue(QWidget *parent);

private:
    void refresh();
    QLabel *m_status;
    QLineEdit *m_name;
    QPlainTextEdit *m_key;
};
