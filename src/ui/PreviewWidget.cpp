#include "PreviewWidget.h"
#include "output/InvoiceRenderer.h"

#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QScrollBar>
#include <QVBoxLayout>

PreviewWidget::PreviewWidget(QWidget *parent) : QScrollArea(parent)
{
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_container = new QWidget;
    m_container->setObjectName(QStringLiteral("previewContainer"));
    m_container->setStyleSheet(QStringLiteral("#previewContainer { background: #E6E9EE; }"));
    m_layout = new QVBoxLayout(m_container);
    m_layout->setContentsMargins(18, 18, 18, 18);
    m_layout->setSpacing(18);
    setWidget(m_container);
    setMinimumWidth(320);
}

void PreviewWidget::setInvoice(const Invoice &inv)
{
    InvoiceRenderer r(inv);
    const double dpi = 150.0 * devicePixelRatioF();
    m_pages = r.renderImages(dpi);
    relayout();
}

void PreviewWidget::resizeEvent(QResizeEvent *e)
{
    QScrollArea::resizeEvent(e);
    relayout();
}

void PreviewWidget::relayout()
{
    const int scroll = verticalScrollBar()->value();
    while (QLayoutItem *item = m_layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const int w = qMax(200, viewport()->width() - 36);
    const qreal dpr = devicePixelRatioF();
    for (const QImage &img : m_pages) {
        QImage scaled = img.scaledToWidth(qRound(w * dpr), Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);
        auto *label = new QLabel;
        label->setPixmap(QPixmap::fromImage(scaled));
        label->setFixedSize(w, qRound(scaled.height() / dpr));
        auto *shadow = new QGraphicsDropShadowEffect(label);
        shadow->setBlurRadius(18);
        shadow->setOffset(0, 3);
        shadow->setColor(QColor(0, 0, 0, 60));
        label->setGraphicsEffect(shadow);
        m_layout->addWidget(label, 0, Qt::AlignHCenter);
    }
    m_layout->addStretch(1);
    verticalScrollBar()->setValue(scroll);
}

Invoice PreviewWidget::sampleInvoice(const CompanySettings &s)
{
    Invoice inv;
    inv.seller = s;
    inv.language = s.language;
    inv.currency = s.currency;
    inv.paymentDays = s.paymentDays;
    inv.skontoPercent = s.skontoPercent;
    inv.skontoDays = s.skontoDays;
    inv.tax = s.smallBusiness ? TaxTreatment::SmallBusiness : TaxTreatment::Standard;
    inv.introText = s.language == QLatin1String("en") ? s.introTextEn : s.introText;
    inv.closingText = s.language == QLatin1String("en") ? s.closingTextEn : s.closingText;
    inv.subject = QStringLiteral("Beispielprojekt Website-Relaunch");
    inv.customer.number = QStringLiteral("K-0001");
    inv.customer.company = QStringLiteral("Musterkunde GmbH");
    inv.customer.contactPerson = QStringLiteral("z. Hd. Frau Erika Mustermann");
    inv.customer.street = QStringLiteral("Beispielweg 12");
    inv.customer.zip = QStringLiteral("10115");
    inv.customer.city = QStringLiteral("Berlin");
    inv.customer.country = QStringLiteral("DE");
    InvoiceItem a;
    a.description = QStringLiteral("Konzeption & Beratung\nWorkshop, Anforderungsanalyse und Feinkonzept");
    a.quantity = 6;
    a.unit = QStringLiteral("Std.");
    a.unitPriceCents = 9500;
    a.vatRate = s.defaultVatRate;
    InvoiceItem b;
    b.description = QStringLiteral("Umsetzung Webdesign\nResponsive Layout, 5 Unterseiten");
    b.quantity = 1;
    b.unit = QStringLiteral("Pausch.");
    b.unitPriceCents = 145000;
    b.vatRate = s.defaultVatRate;
    InvoiceItem c;
    c.description = QStringLiteral("Fachbuch „Gutes Webdesign“");
    c.quantity = 2;
    c.unit = QStringLiteral("Stk.");
    c.unitPriceCents = 2990;
    c.vatRate = s.smallBusiness ? s.defaultVatRate : 7.0;
    inv.items << a << b << c;
    return inv;
}
