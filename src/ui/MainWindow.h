#pragma once

#include <QMainWindow>

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;
class QTabWidget;
class QFrame;
class Updater;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    QWidget *buildInvoicesTab();
    QWidget *buildCustomersTab();
    QWidget *buildArticlesTab();
    void buildMenus();

    void refreshAll();
    void refreshInvoices();
    void refreshCustomers();
    void refreshArticles();
    qint64 currentInvoiceId() const;
    qint64 currentCustomerId() const;
    qint64 currentArticleId() const;

    void newInvoice(qint64 customerId = 0);
    void openInvoice(qint64 id);
    void duplicateInvoice();
    void deleteDraft();
    void markPaid();
    void cancelInvoice();
    void exportPdf();
    void printInvoice();
    void exportXml();
    void openSettings();
    void runWizard();
    void showAbout();
    void showLegal();
    void openLicense();
    void refreshLicenseBanner();

    QTabWidget *m_tabs;
    QTableWidget *m_invoices, *m_customers, *m_articles;
    QLineEdit *m_search;
    QComboBox *m_statusFilter;
    QLabel *m_dashboard;
    QLabel *m_companyLabel;
    QFrame *m_licenseBanner;
    QLabel *m_licenseText;
    Updater *m_updater;
};
