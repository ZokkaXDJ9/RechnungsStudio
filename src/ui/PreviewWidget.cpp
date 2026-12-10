#include "PreviewWidget.h"
#include "output/InvoiceRenderer.h"

#include <QPaintEvent>
#include <QPainter>
#include <QPromise>
#include <QScrollBar>
#include <QThreadPool>
#include <limits>
#include <utility>

namespace {
constexpr int kPageMargin = 18;
constexpr double kPreviewDpi = 120.0;
}

PreviewWidget::PreviewWidget(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumWidth(320);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    connect(&m_render, &QFutureWatcherBase::finished, this, [this] {
        m_rendering = false;
        if (m_pendingInvoice) {
            startRender();
        } else if (m_render.future().resultCount() > 0) {
            m_pages = m_render.future().takeResult();
            updatePageGeometry();
        }
    });
}

PreviewWidget::~PreviewWidget()
{
    m_render.cancel();
}

void PreviewWidget::setInvoice(const Invoice &inv)
{
    m_pendingInvoice = inv;
    if (m_rendering) {
        m_render.cancel();
    } else {
        startRender();
    }
}

void PreviewWidget::startRender()
{
    m_rendering = true;
    Invoice invoice = std::move(*m_pendingInvoice);
    m_pendingInvoice.reset();
    QPromise<QList<QImage>> result;
    result.start();
    m_render.setFuture(result.future());
    QThreadPool::globalInstance()->start([invoice = std::move(invoice), result = std::move(result)]() mutable {
        if (!result.isCanceled()) {
            InvoiceRenderer renderer(invoice);
            auto pages = renderer.renderImages(kPreviewDpi, [&result] { return result.isCanceled(); });
            result.addResult(std::move(pages));
        }
        result.finish();
    });
}

void PreviewWidget::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    updatePageGeometry();
}

void PreviewWidget::updatePageGeometry()
{
    const QSize available = maximumViewportSize();
    constexpr int readableWidth = 520;
    const int widthForHeight = (available.height() - 2 * kPageMargin) * 210 / 297;
    int width = qBound(1, qMax(readableWidth, widthForHeight), qMax(1, available.width() - 2 * kPageMargin));
    auto contentHeight = [this](int pageHeight) -> qint64 {
        return kPageMargin + qint64(m_pages.size()) * (pageHeight + kPageMargin);
    };
    auto pageHeight = [](int pageWidth) { return qRound(pageWidth * 297.0 / 210.0); };
    auto *bar = verticalScrollBar();
    // Aus der Breite ohne Scrollleiste ableiten, damit ihre Sichtbarkeit stabil bleibt.
    const bool scroll = !m_pages.isEmpty() && contentHeight(pageHeight(width)) > available.height();
    if (scroll) {
        width = qMax(1, width - bar->sizeHint().width());
    }
    m_pageSize = QSize(width, pageHeight(width));
    const qint64 overflow = contentHeight(m_pageSize.height()) - available.height();
    bar->setPageStep(available.height());
    bar->setRange(0, scroll ? int(qBound(qint64(1), overflow, qint64(std::numeric_limits<int>::max()))) : 0);
    viewport()->update();
}

void PreviewWidget::paintEvent(QPaintEvent *e)
{
    QPainter painter(viewport());
    painter.fillRect(e->rect(), QColor(0xE6, 0xE9, 0xEE));
    if (m_pages.isEmpty()) return;

    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const int x = (viewport()->width() - m_pageSize.width()) / 2;
    const int offset = verticalScrollBar()->value();
    const int stride = m_pageSize.height() + kPageMargin;
    const qsizetype first = qMax<qint64>(0, qint64(e->rect().top()) + offset - kPageMargin) / stride;
    for (qsizetype i = first; i < m_pages.size(); ++i) {
        const qint64 y = kPageMargin + qint64(i) * stride - offset;
        if (y - 1 > e->rect().bottom()) break;
        const QRect page(QPoint(x, int(y)), m_pageSize);
        painter.fillRect(page.adjusted(-1, -1, 1, 1), QColor(0xCC, 0xD3, 0xDC));
        painter.drawImage(page, m_pages.at(i));
    }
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
