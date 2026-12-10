#pragma once

#include "core/Models.h"

#include <QAbstractScrollArea>
#include <QFutureWatcher>
#include <QImage>
#include <QList>
#include <optional>

// Zeigt die gerenderten Rechnungsseiten (WYSIWYG – identischer Renderer wie PDF/Druck)
class PreviewWidget : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit PreviewWidget(QWidget *parent = nullptr);
    ~PreviewWidget() override;
    void setInvoice(const Invoice &inv);
    static Invoice sampleInvoice(const CompanySettings &s);

protected:
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private:
    void startRender();
    void updatePageGeometry();

    QFutureWatcher<QList<QImage>> m_render;
    std::optional<Invoice> m_pendingInvoice;
    bool m_rendering = false;
    QList<QImage> m_pages;
    QSize m_pageSize;
};
