#pragma once

#include "core/Models.h"
#include "core/TaxRules.h"

#include <QSet>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTableWidgetItem;
class QTimer;
class PreviewWidget;

class InvoiceEditor : public QDialog
{
    Q_OBJECT
public:
    explicit InvoiceEditor(const Invoice &inv, QWidget *parent = nullptr);
    Invoice invoice() const { return m_inv; }

    // gemeinsame Aktionen (auch vom Hauptfenster genutzt)
    static void savePdfAs(const Invoice &inv, QWidget *parent);
    static void saveXmlAs(const Invoice &inv, QWidget *parent);

protected:
    void reject() override;

private:
    QWidget *buildForm();
    QWidget *buildItems();
    QWidget *buildTexts();
    QWidget *buildShipping();
    QWidget *buildChecks();
    void updateChecks();
    void destinationChanged();
    void applyTreatment(TaxTreatment t);
    QList<double> availableRates() const;
    void loadToUi();
    void collect();
    void reloadCustomers(qint64 selectId);
    void customerSelected();
    void suggestTax();
    void refreshTable();
    void syncFromTable(QTableWidgetItem *cell);
    void updateTotals();
    void updateState();
    void schedulePreview();
    void addItem(const InvoiceItem &it);
    void moveRow(int delta);
    bool saveDraft(bool quiet);
    void finalizeInvoice();

    Invoice m_inv;
    CompanySettings m_company;
    bool m_readOnly = false;
    bool m_dirty = false;
    bool m_loading = false;
    bool m_taxManual = false;
    taxrules::Volumes m_volumes;
    int m_volumeYear = 0;
    QString m_destinationKey;
    QSet<QString> m_shownDestinations;

    QComboBox *m_customer;
    QPushButton *m_newCustomer, *m_editCustomer;
    QLabel *m_customerInfo, *m_numberLabel, *m_dueLabel, *m_totals, *m_taxHint;
    QDateEdit *m_date, *m_serviceFrom, *m_serviceTo, *m_payableFrom;
    QCheckBox *m_period, *m_realEstate;
    QComboBox *m_paymentMode;
    QSpinBox *m_days, *m_skontoDays;
    QDoubleSpinBox *m_skonto, *m_eurRate;
    QComboBox *m_tax, *m_currency, *m_language, *m_supply, *m_shipCountry;
    QCheckBox *m_shipTo;
    QLineEdit *m_shipName, *m_shipStreet, *m_shipZip, *m_shipCity, *m_incoterms;
    QWidget *m_shipFields;
    QLabel *m_checks;
    QLineEdit *m_subject, *m_reference;
    QPlainTextEdit *m_intro, *m_closing;
    QTableWidget *m_table;
    QWidget *m_formArea;
    PreviewWidget *m_preview;
    QTimer *m_timer;
};
