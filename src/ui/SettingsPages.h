#pragma once

#include "core/Models.h"

#include <QWidget>
#include <functional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTimer;
class PreviewWidget;

// Gemeinsame Basis für Einstellungsseiten (Assistent und Einstellungsdialog verwenden dieselben Seiten)
class SettingsPage : public QWidget
{
    Q_OBJECT
public:
    using QWidget::QWidget;
    virtual QString title() const = 0;
    virtual QString subtitle() const { return QString(); }
    virtual void load(const CompanySettings &s) = 0;
    virtual void store(CompanySettings &s) const = 0;
    virtual bool validate(QString *error) const { Q_UNUSED(error); return true; }
    virtual void activated() {}
signals:
    void changed();
};

class CompanyPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit CompanyPage(QWidget *parent = nullptr);
    QString title() const override { return QStringLiteral("Unternehmen / Person"); }
    QString subtitle() const override;
    void load(const CompanySettings &s) override;
    void store(CompanySettings &s) const override;
    bool validate(QString *error) const override;

private:
    QLineEdit *m_name, *m_owner, *m_street, *m_extra, *m_zip, *m_city, *m_phone, *m_email, *m_web;
    QComboBox *m_legalForm, *m_country;
};

class TaxPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit TaxPage(QWidget *parent = nullptr);
    QString title() const override { return QStringLiteral("Steuern & Register"); }
    QString subtitle() const override;
    void load(const CompanySettings &s) override;
    void store(CompanySettings &s) const override;
    bool validate(QString *error) const override;
    void setLegalForm(const QString &form);

private:
    void updateState();
    QCheckBox *m_small;
    QLineEdit *m_taxNo, *m_vatId, *m_court, *m_regNo, *m_directors;
    QComboBox *m_rate;
    QLabel *m_registerHint;
    QString m_legalForm;
};

class BankPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit BankPage(QWidget *parent = nullptr);
    QString title() const override { return QStringLiteral("Bankverbindung"); }
    QString subtitle() const override;
    void load(const CompanySettings &s) override;
    void store(CompanySettings &s) const override;
    bool validate(QString *error) const override;

private:
    QLineEdit *m_holder, *m_iban, *m_bic, *m_bank;
    QLabel *m_ibanState;
    QCheckBox *m_giro;
};

class InvoiceSettingsPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit InvoiceSettingsPage(QWidget *parent = nullptr);
    QString title() const override { return QStringLiteral("Rechnungen"); }
    QString subtitle() const override;
    void load(const CompanySettings &s) override;
    void store(CompanySettings &s) const override;
    bool validate(QString *error) const override;
    int nextCounter() const;
    void setNextCounter(int n);

private:
    void updatePreview();
    QLineEdit *m_pattern;
    QLabel *m_patternPreview;
    QSpinBox *m_counter, *m_days, *m_skontoDays;
    QCheckBox *m_reset;
    QDoubleSpinBox *m_skonto;
    QComboBox *m_currency, *m_language, *m_unit, *m_supply, *m_einvoice;
    QPlainTextEdit *m_intro, *m_closing, *m_introEn, *m_closingEn;
    QTabWidget *m_textTabs;
};

class DesignPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit DesignPage(QWidget *parent = nullptr);
    QString title() const override { return QStringLiteral("Design & Logo"); }
    QString subtitle() const override;
    void load(const CompanySettings &s) override;
    void store(CompanySettings &s) const override;
    void activated() override;
    // liefert die aktuell in allen Seiten eingegebenen Daten für die Live-Vorschau
    void setCollector(std::function<CompanySettings()> f) { m_collect = std::move(f); }

private:
    void chooseLogo();
    void chooseAccent();
    void setAccent(const QColor &c);
    void schedulePreview();
    void updatePreview();
    QString m_logoFile;
    QColor m_accent;
    QLabel *m_logoThumb;
    QPushButton *m_removeLogo, *m_colorBtn;
    QComboBox *m_logoPos, *m_style;
    QSpinBox *m_logoHeight;
    QFontComboBox *m_font;
    QCheckBox *m_fold, *m_sender;
    PreviewWidget *m_preview;
    QTimer *m_timer;
    std::function<CompanySettings()> m_collect;
};
