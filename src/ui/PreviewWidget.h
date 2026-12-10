#pragma once

#include "core/Models.h"

#include <QImage>
#include <QList>
#include <QScrollArea>

class QVBoxLayout;

// Zeigt die gerenderten Rechnungsseiten (WYSIWYG – identischer Renderer wie PDF/Druck)
class PreviewWidget : public QScrollArea
{
    Q_OBJECT
public:
    explicit PreviewWidget(QWidget *parent = nullptr);
    void setInvoice(const Invoice &inv);
    static Invoice sampleInvoice(const CompanySettings &s);

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    void relayout();
    QList<QImage> m_pages;
    QWidget *m_container;
    QVBoxLayout *m_layout;
};
