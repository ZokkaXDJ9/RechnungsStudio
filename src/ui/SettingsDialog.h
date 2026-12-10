#pragma once

#include <QDialog>

class CompanyPage;
class TaxPage;
class BankPage;
class InvoiceSettingsPage;
class QCheckBox;
class DesignPage;
class QTabWidget;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);
    void accept() override;

private:
    QWidget *dataTab();
    QTabWidget *m_tabs;
    QCheckBox *m_updateCheck;
    CompanyPage *m_company;
    TaxPage *m_tax;
    BankPage *m_bank;
    InvoiceSettingsPage *m_invoice;
    DesignPage *m_design;
};
