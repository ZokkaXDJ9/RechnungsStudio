#pragma once

#include "core/Models.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QPlainTextEdit;
class QRadioButton;

class CustomerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CustomerDialog(const Customer &c, QWidget *parent = nullptr);
    Customer customer() const;
    void accept() override;

private:
    Customer m_c;
    QRadioButton *m_business, *m_private;
    QLineEdit *m_number, *m_company, *m_contact, *m_street, *m_extra, *m_zip, *m_city, *m_email, *m_phone, *m_vat, *m_leitweg;
    QComboBox *m_country, *m_language;
    QPlainTextEdit *m_notes;
};

class ArticleDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ArticleDialog(const Article &a, QWidget *parent = nullptr);
    Article article() const;
    void accept() override;

private:
    Article m_a;
    QLineEdit *m_number;
    QPlainTextEdit *m_desc;
    QComboBox *m_unit, *m_vat;
    QDoubleSpinBox *m_price;
};
