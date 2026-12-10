#pragma once

#include "core/Models.h"

#include <QWizard>

class CompanyPage;
class TaxPage;
class BankPage;
class InvoiceSettingsPage;
class DesignPage;
class SettingsPage;

// Einrichtungsassistent beim ersten Start: erfasst alle Angaben, die für eine
// rechtskonforme Rechnung benötigt werden, und speichert sie dauerhaft.
class SetupWizard : public QWizard
{
    Q_OBJECT
public:
    explicit SetupWizard(QWidget *parent = nullptr);
    void accept() override;
    CompanySettings collect() const;

private:
    QWizardPage *wrap(SettingsPage *page);
    CompanyPage *m_company;
    TaxPage *m_tax;
    BankPage *m_bank;
    InvoiceSettingsPage *m_invoice;
    DesignPage *m_design;
    CompanySettings m_initial;
};
