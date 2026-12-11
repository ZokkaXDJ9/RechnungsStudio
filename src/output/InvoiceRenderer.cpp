#include "InvoiceRenderer.h"
#include "GiroCode.h"
#include "core/Countries.h"
#include "core/Format.h"
#include "core/TaxRules.h"

#include <QFile>
#include <QFontMetricsF>
#include <QHash>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QTextOption>
#include <cmath>
#include <cstdlib>

namespace {
const QColor kText(0x1F, 0x29, 0x33);
const QColor kMuted(0x6B, 0x72, 0x80);
const QColor kLine(0xD9, 0xDE, 0xE4);
const QColor kFaint(0xEC, 0xEF, 0xF3);
constexpr double kPad = 1.5;           // Zellen-Innenabstand (mm)
constexpr double kHeaderRowH = 7.5;
constexpr double kCarryRowH = 6.5;
}

InvoiceRenderer::InvoiceRenderer(const Invoice &invoice)
    : m_inv(invoice), m_s(invoice.seller), m_totals(invoice.totals()), m_lang(invoice.language), m_columns(columns())
{
    if (!m_s.logoFile.isEmpty() && QFile::exists(m_s.logoFile)) {
        if (m_s.logoFile.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
            QFile f(m_s.logoFile);
            if (f.open(QIODevice::ReadOnly)) {
                const QByteArray svg = f.readAll();
                if (!QSvgRenderer(svg).defaultSize().isEmpty()) m_svgLogo = svg;
            }
        } else {
            QImage src(m_s.logoFile);
            if (!src.isNull()) {
                if (src.width() > 2400) src = src.scaledToWidth(2400, Qt::SmoothTransformation);
                // Transparenz auf Weiß reduzieren (PDF/A-1 erlaubt keine Transparenz)
                m_logo = QImage(src.size(), QImage::Format_RGB32);
                m_logo.fill(Qt::white);
                QPainter lp(&m_logo);
                lp.drawImage(0, 0, src);
            }
        }
    }
}

QString InvoiceRenderer::L(const char *de, const char *en) const
{
    return m_lang == QLatin1String("en") ? QString::fromUtf8(en) : QString::fromUtf8(de);
}

QString InvoiceRenderer::unitLabel(const QString &unit) const
{
    if (m_lang != QLatin1String("en")) return unit;
    static const QHash<QString, QString> en = {
        {QStringLiteral("Stk."), QStringLiteral("pcs")},     {QStringLiteral("Stück"), QStringLiteral("pcs")},
        {QStringLiteral("Std."), QStringLiteral("hrs")},     {QStringLiteral("Stunden"), QStringLiteral("hrs")},
        {QStringLiteral("Tag"), QStringLiteral("day")},      {QStringLiteral("Tage"), QStringLiteral("days")},
        {QStringLiteral("Woche"), QStringLiteral("week")},   {QStringLiteral("Monat"), QStringLiteral("month")},
        {QStringLiteral("Jahr"), QStringLiteral("year")},    {QStringLiteral("Pausch."), QStringLiteral("flat")},
        {QStringLiteral("Paar"), QStringLiteral("pair")},    {QStringLiteral("Paket"), QStringLiteral("pkg")},
    };
    return en.value(unit, unit);
}

QString InvoiceRenderer::title(const Invoice &inv)
{
    const bool en = inv.language == QLatin1String("en");
    if (inv.kind == InvoiceKind::Cancellation) return en ? QStringLiteral("Cancellation Invoice") : QStringLiteral("Stornorechnung");
    return en ? QStringLiteral("Invoice") : QStringLiteral("Rechnung");
}

QString InvoiceRenderer::taxNote(const Invoice &inv, const QString &lang)
{
    const bool en = lang == QLatin1String("en");
    const taxrules::Destination d = taxrules::destination(inv);
    const bool domestic = taxrules::zoneFor(inv, d) == taxrules::Zone::Domestic;
    switch (inv.tax) {
    case TaxTreatment::SmallBusiness:
        return en ? QStringLiteral("VAT-exempt supply under the small business scheme (§ 19 of the German VAT Act, UStG).")
                  : QStringLiteral("Umsatzsteuerfreie Leistung aufgrund der Kleinunternehmerregelung gemäß § 19 UStG.");
    case TaxTreatment::ReverseCharge:
        if (domestic)
            return en ? QStringLiteral("Reverse charge (Steuerschuldnerschaft des Leistungsempfängers, § 13b UStG).")
                      : QStringLiteral("Steuerschuldnerschaft des Leistungsempfängers gemäß § 13b UStG.");
        if (d.servicesZone == taxrules::Zone::ThirdCountry)
            return en ? QStringLiteral("Reverse charge: the recipient accounts for tax under the law of the country of supply.")
                      : QStringLiteral("Steuerschuldnerschaft des Leistungsempfängers nach dem Recht des Leistungsorts.");
        return en ? QStringLiteral("Reverse charge – VAT liability of the recipient (Art. 196 Directive 2006/112/EC; "
                                   "Steuerschuldnerschaft des Leistungsempfängers, § 14a (1) UStG).")
                  : QStringLiteral("Steuerschuldnerschaft des Leistungsempfängers (Reverse Charge, § 14a Abs. 1 UStG, Art. 196 "
                                   "MwStSystRL). Die Umsatzsteuer ist vom Leistungsempfänger anzumelden und abzuführen.");
    case TaxTreatment::IntraCommunity:
        return en ? QStringLiteral("VAT-exempt intra-Community supply (§ 4 No. 1b in conjunction with § 6a UStG, Art. 138 Directive 2006/112/EC).")
                  : QStringLiteral("Steuerfreie innergemeinschaftliche Lieferung gemäß § 4 Nr. 1b i. V. m. § 6a UStG.");
    case TaxTreatment::Export:
        return en ? QStringLiteral("VAT-exempt export delivery (§ 4 No. 1a in conjunction with § 6 UStG, Art. 146 Directive 2006/112/EC).")
                  : QStringLiteral("Steuerfreie Ausfuhrlieferung gemäß § 4 Nr. 1a i. V. m. § 6 UStG.");
    case TaxTreatment::NonTaxable:
        if (inv.supply == SupplyType::Goods)
            return en ? QStringLiteral("The supply is not taxable in Germany.")
                      : QStringLiteral("Nicht im Inland steuerbare Lieferung.");
        if (inv.supply == SupplyType::Digital && !inv.customer.business)
            return en ? QStringLiteral("Not taxable in Germany – the place of supply is the customer's residence (§ 3a (5) UStG).")
                      : QStringLiteral("Nicht im Inland steuerbare Leistung – Leistungsort ist der Wohnsitz des Leistungsempfängers "
                                       "(§ 3a Abs. 5 UStG).");
        if (!inv.customer.business)
            return en ? QStringLiteral("Not taxable in Germany – the place of supply is the customer's residence (§ 3a (4) UStG).")
                      : QStringLiteral("Nicht im Inland steuerbare Leistung – Leistungsort ist der Wohnsitz des Leistungsempfängers "
                                       "(§ 3a Abs. 4 UStG).");
        return en ? QStringLiteral("Not taxable in Germany – the place of supply is outside Germany (§ 3a (2) UStG).")
                  : QStringLiteral("Nicht im Inland steuerbare Leistung – der Leistungsort liegt im Ausland (§ 3a Abs. 2 UStG).");
    case TaxTreatment::Oss: {
        const QString country = countries::name(d.country, lang);
        if (inv.supply == SupplyType::Goods)
            return en ? QStringLiteral("Distance sale: VAT of the country of destination (%1) according to § 3c UStG, declared "
                                       "via the One-Stop-Shop (OSS).").arg(country)
                      : QStringLiteral("Fernverkauf: Umsatzsteuer des Bestimmungslandes %1 gemäß § 3c UStG, Erklärung im "
                                       "One-Stop-Shop-Verfahren (OSS).").arg(country);
        if (inv.supply == SupplyType::Services)
            return en ? QStringLiteral("VAT of the country of supply (%1), declared via the One-Stop-Shop (OSS).").arg(country)
                      : QStringLiteral("Umsatzsteuer des Leistungsorts %1, Erklärung im One-Stop-Shop-Verfahren (OSS).").arg(country);
        return en ? QStringLiteral("VAT of the customer's country (%1) according to § 3a (5) UStG, declared via the "
                                   "One-Stop-Shop (OSS).").arg(country)
                  : QStringLiteral("Umsatzsteuer des Wohnsitzstaates %1 gemäß § 3a Abs. 5 UStG, Erklärung im "
                                   "One-Stop-Shop-Verfahren (OSS).").arg(country);
    }
    case TaxTreatment::Standard:
        break;
    }
    return QString();
}

QFont InvoiceRenderer::font(double pt, int weight, bool italic) const
{
    QFont f(m_s.fontFamily.isEmpty() ? QStringLiteral("Segoe UI") : m_s.fontFamily);
    f.setPointSizeF(pt);
    f.setWeight(static_cast<QFont::Weight>(weight));
    f.setItalic(italic);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

double InvoiceRenderer::textHeight(const QFont &f, double widthMm, const QString &t, int flags) const
{
    if (t.isEmpty()) return 0.0;
    QFontMetricsF fm(f, m_p->device());
    return fm.boundingRect(QRectF(0, 0, mm(widthMm), 1e7), flags, t).height() / m_px;
}

double InvoiceRenderer::textWidth(const QFont &f, const QString &t) const
{
    QFontMetricsF fm(f, m_p->device());
    return fm.horizontalAdvance(t) / m_px;
}

void InvoiceRenderer::text(const QFont &f, const QColor &c, double x, double y, double w, double h, int flags,
                           const QString &t)
{
    if (m_dry || t.isEmpty()) return;
    m_p->setFont(f);
    m_p->setPen(c);
    m_p->drawText(R(x, y, w, h), flags, t);
}

void InvoiceRenderer::fill(double x, double y, double w, double h, const QColor &c)
{
    if (m_dry) return;
    m_p->fillRect(R(x, y, w, h), c);
}

void InvoiceRenderer::line(double x1, double y1, double x2, double y2, const QColor &c, double widthMm)
{
    if (m_dry) return;
    QPen pen(c, mm(widthMm));
    pen.setCapStyle(Qt::FlatCap);
    m_p->setPen(pen);
    m_p->drawLine(QPointF(mm(x1), mm(y1)), QPointF(mm(x2), mm(y2)));
}

QColor InvoiceRenderer::tint(double factor) const
{
    const QColor a = m_s.accentColor;
    return QColor(qRound(a.red() + (255 - a.red()) * factor), qRound(a.green() + (255 - a.green()) * factor),
                  qRound(a.blue() + (255 - a.blue()) * factor));
}

// ------------------------------------------------------------------ pages

int InvoiceRenderer::paint(QPainter &p, const std::function<void()> &newPage,
                          const std::function<bool()> &cancelled)
{
    m_p = &p;
    m_newPage = newPage;
    m_px = p.device()->logicalDpiX() / 25.4;
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    for (int pass = 0; pass < 2; ++pass) {
        if (cancelled && cancelled()) return 0;
        m_dry = pass == 0;
        m_page = 0;
        m_running = 0;
        beginPage(true);
        drawFirstPageHeader();
        drawTableHeader();
        for (int i = 0; i < m_inv.items.size(); ++i) {
            if (cancelled && cancelled()) return 0;
            const double h = itemRowHeight(i);
            if (m_y + h > kContentBottom - kCarryRowH && i > 0) {
                drawCarryRow(L("Zwischensumme (Übertrag)", "Subtotal (carried forward)"), m_running);
                finishPage();
                beginPage(false);
                drawFollowPageHeader();
                drawTableHeader();
                drawCarryRow(L("Übertrag", "Brought forward"), m_running);
            }
            drawItemRow(i, h, i % 2 == 1);
            m_running += m_inv.items.at(i).netCents();
            m_y += h;
        }
        m_y += 4;
        ensureSpace(totalsHeight());
        drawTotals();
        if (notesHeight() > 0) {
            ensureSpace(notesHeight());
            drawNotes();
        }
        ensureSpace(paymentHeight());
        drawPayment();
        ensureSpace(closingHeight());
        drawClosing();
        finishPage();
        if (m_dry) m_pages = m_page;
    }
    return m_pages;
}

QList<QImage> InvoiceRenderer::renderImages(double dpi, const std::function<bool()> &cancelled)
{
    const int w = qRound(210.0 / 25.4 * dpi);
    const int h = qRound(297.0 / 25.4 * dpi);
    const int dpm = qRound(dpi / 0.0254);
    auto makePage = [&]() {
        QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
        img.setDotsPerMeterX(dpm);
        img.setDotsPerMeterY(dpm);
        img.fill(Qt::white);
        return img;
    };
    QList<QImage> done;
    QImage current = makePage();
    QPainter p(&current);
    const int pageCount = paint(p, [&]() {
        p.end();
        done.append(current);
        current = makePage();
        p.begin(&current);
    }, cancelled);
    p.end();
    if (pageCount == 0) return {};
    done.append(current);
    return done;
}

void InvoiceRenderer::beginPage(bool first)
{
    if (!first && !m_dry) m_newPage();
    ++m_page;
    m_y = 0;
    if (!m_dry && m_s.style == 0) fill(0, 0, 210, 3.2, m_s.accentColor);
}

void InvoiceRenderer::finishPage()
{
    drawFooter();
    if (m_inv.status == InvoiceStatus::Draft) drawWatermark();
}

void InvoiceRenderer::ensureSpace(double heightMm)
{
    if (m_y + heightMm <= kContentBottom) return;
    finishPage();
    beginPage(false);
    drawFollowPageHeader();
}

void InvoiceRenderer::drawLogo(const QRectF &area, bool alignRight)
{
    QSizeF src;
    if (!m_logo.isNull()) src = m_logo.size();
    else if (!m_svgLogo.isEmpty()) src = QSvgRenderer(m_svgLogo).defaultSize();
    if (src.isEmpty()) return;
    const double aspect = src.width() / src.height();
    double h = area.height();
    double w = h * aspect;
    if (w > area.width()) {
        w = area.width();
        h = w / aspect;
    }
    const double x = alignRight ? area.right() - w : area.left();
    if (m_dry) return;
    if (!m_logo.isNull()) {
        m_p->drawImage(R(x, area.top(), w, h), m_logo);
    } else {
        // SVG auf weißem Grund rastern (600 dpi) -> PDF/A-kompatibel, ohne Transparenz
        const QSize px(qMax(1, qRound(w / 25.4 * 600)), qMax(1, qRound(h / 25.4 * 600)));
        QImage img(px, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter sp(&img);
        sp.setRenderHint(QPainter::Antialiasing);
        QSvgRenderer(m_svgLogo).render(&sp, QRectF(QPointF(0, 0), QSizeF(px)));
        sp.end();
        m_p->drawImage(R(x, area.top(), w, h), img);
    }
}

double InvoiceRenderer::headerText(QFont f, const QColor &color, const QRectF &area,
                                   Qt::Alignment alignment, const QString &value)
{
    if (value.isEmpty()) return 0.0;
    const QRectF bounds = R(area.x(), area.y(), area.width(), area.height());
    QTextOption options(alignment);
    options.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    auto measure = [&] {
        m_p->setFont(f);
        return m_p->boundingRect(bounds, value, options).size();
    };
    QSizeF size = measure();
    while ((size.height() > bounds.height() || size.width() > bounds.width()) && f.pointSizeF() > 1.0) {
        f.setPointSizeF(qMax(1.0, f.pointSizeF() * 0.9));
        size = measure();
    }
    if (!m_dry) {
        m_p->setPen(color);
        m_p->drawText(bounds, value, options);
    }
    return size.height() / m_px;
}

void InvoiceRenderer::drawFirstPageHeader()
{
    const bool logoRight = m_s.logoPosition == 0;
    const double logoH = qBound(10, m_s.logoHeightMm, 32);
    const bool hasLogo = !m_logo.isNull() || !m_svgLogo.isEmpty();

    // Falz- und Lochmarken (DIN 5008)
    if (m_s.foldMarks) {
        line(4, 105, 9, 105, kMuted, 0.2);
        line(4, 210, 9, 210, kMuted, 0.2);
        line(4, 148.5, 11, 148.5, kMuted, 0.2);
    }

    double textLeft = kLeft;
    double nameWidth = kWidth;
    double dividerY = 40;
    if (hasLogo) {
        constexpr double logoW = 72;
        constexpr double gap = 7;
        const QRectF area(logoRight ? kRight - logoW : kLeft, 12, logoW, logoH);
        drawLogo(area, logoRight);
        nameWidth -= logoW + gap;
        if (!logoRight) textLeft += logoW + gap;
        dividerY = qMax(dividerY, area.bottom() + 1);
    }
    const bool textRight = hasLogo ? !logoRight : logoRight;
    const Qt::Alignment align = (textRight ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignTop;
    QStringList sub;
    if (!m_s.ownerName.isEmpty() && m_s.ownerName != m_s.companyName) sub << m_s.ownerName;
    if (!m_s.website.isEmpty()) sub << m_s.website;
    const double nameHeight = headerText(font(m_s.style == 1 ? 19 : 18, QFont::Bold), m_s.accentColor,
                                         QRectF(textLeft, 13, nameWidth, sub.isEmpty() ? 26 : 17), align, m_s.displayName());
    const double subTop = qMax(22.5, 13 + nameHeight + 1.0);
    headerText(font(8.5), kMuted, QRectF(textLeft, subTop, nameWidth, 39 - subTop), align,
               sub.join(QStringLiteral("  ·  ")));
    if (m_s.style == 1) line(kLeft, dividerY, kRight, dividerY, m_s.accentColor, 0.35);

    // Rücksendeangabe (Absenderzeile) im Anschriftfeld
    if (m_s.showSenderLine) {
        QStringList sender{m_s.displayName(), m_s.street, m_s.zipCity()};
        sender.removeAll(QString());
        const QString s = sender.join(QStringLiteral(" · "));
        const QFont sf = font(6.8);
        text(sf, kMuted, kLeft, 50.2, 85, 4, Qt::AlignLeft | Qt::AlignVCenter, s);
        line(kLeft, 54.2, kLeft + qMin(85.0, textWidth(sf, s) + 1), 54.2, kLine, 0.15);
    }

    // Anschrift des Leistungsempfängers (Anschriftzone ab 62,7 mm)
    const bool foreign = !m_inv.customer.country.isEmpty() && m_inv.customer.country != m_s.country;
    QStringList addr = m_inv.customer.addressLines(false);
    if (foreign) addr << countries::name(m_inv.customer.country, m_lang).toUpper();
    const QFont af = font(10);
    const QString addrText = addr.join(QLatin1Char('\n'));
    const double addrH = textHeight(af, 85, addrText);
    text(af, kText, kLeft, 62.7, 85, addrH + 1, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, addrText);
    double addrBottom = 62.7 + addrH;
    if (m_inv.shipTo) {
        // abweichende Lieferanschrift unterhalb der Empfängeranschrift
        QStringList ship{m_inv.shipName, m_inv.shipStreet, (m_inv.shipZip + QLatin1Char(' ') + m_inv.shipCity).trimmed()};
        if (m_inv.shipCountry != m_s.country) ship << countries::name(m_inv.shipCountry, m_lang);
        ship.removeAll(QString());
        const QString st = L("Lieferanschrift: ", "Delivery address: ") + ship.join(QStringLiteral(", "));
        const QFont sf = font(8);
        const double sh = textHeight(sf, 85, st);
        text(sf, kMuted, kLeft, addrBottom + 2.5, 85, sh + 1, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, st);
        addrBottom += 2.5 + sh;
    }

    // Informationsblock
    QList<QPair<QString, QString>> info;
    const bool draft = m_inv.status == InvoiceStatus::Draft;
    info << qMakePair(L("Rechnungsnr.", "Invoice no."), draft ? L("ENTWURF", "DRAFT") : m_inv.number);
    info << qMakePair(L("Rechnungsdatum", "Invoice date"), fmt::date(m_inv.date, m_lang));
    if (m_inv.hasServicePeriod())
        info << qMakePair(L("Leistungszeitraum", "Service period"),
                          fmt::date(m_inv.serviceFrom, m_lang) + QStringLiteral(" – ") + fmt::date(m_inv.serviceTo, m_lang));
    else
        info << qMakePair(L("Leistungsdatum", "Delivery date"), fmt::date(m_inv.serviceFrom, m_lang));
    if (!m_inv.customer.number.isEmpty()) info << qMakePair(L("Kundennr.", "Customer no."), m_inv.customer.number);
    if (!m_inv.customer.vatId.isEmpty()) info << qMakePair(L("Ihre USt-IdNr.", "Your VAT ID"), m_inv.customer.vatId);
    if (!m_inv.buyerReference.isEmpty()) info << qMakePair(L("Ihre Referenz", "Your reference"), m_inv.buyerReference);
    if (!m_inv.incoterms.trimmed().isEmpty()) info << qMakePair(L("Lieferbedingung", "Delivery terms"), m_inv.incoterms.trimmed());
    if (m_totals.grossCents > 0) {
        if (m_inv.payableFrom.isValid())
            info << qMakePair(L("Zahlbar ab", "Payable from"), fmt::date(m_inv.payableFrom, m_lang));
        else
            info << qMakePair(L("Zahlbar bis", "Payment due"), fmt::date(m_inv.dueDate(), m_lang));
    }
    if (!m_s.ownerName.isEmpty()) info << qMakePair(L("Ansprechpartner", "Contact"), m_s.ownerName);

    const double ix = 125, labelW = 29, valW = kRight - ix - labelW;
    double iy = 50.0;
    const QFont lf = font(8);
    const QFont vf = font(8, QFont::DemiBold);
    for (const auto &kv : info) {
        const double h = qMax(4.4, textHeight(vf, valW, kv.second) + 0.9);
        text(lf, kMuted, ix, iy, labelW, h, Qt::AlignLeft | Qt::AlignTop, kv.first);
        text(vf, kText, ix + labelW, iy, valW, h, Qt::AlignRight | Qt::AlignTop | Qt::TextWordWrap, kv.second);
        iy += h;
    }

    // Titel
    m_y = qMax(98.0, qMax(addrBottom, iy) + 7);
    QString t = title(m_inv);
    if (!draft) t += L(" Nr. ", " No. ") + m_inv.number;
    const QFont tf = font(16, QFont::Bold);
    text(tf, m_s.accentColor, kLeft, m_y, kWidth, 9, Qt::AlignLeft | Qt::AlignTop, t);
    m_y += textHeight(tf, kWidth, t) + 1.2;
    if (m_inv.kind == InvoiceKind::Cancellation) {
        const QString ref = L("zur Rechnung Nr. %1 vom %2", "for invoice no. %1 dated %2")
                                .arg(m_inv.refNumber, fmt::date(m_inv.refDate, m_lang));
        text(font(9.5, QFont::DemiBold), kMuted, kLeft, m_y, kWidth, 5, Qt::AlignLeft | Qt::AlignTop, ref);
        m_y += 5.2;
    }
    if (!m_inv.subject.isEmpty()) {
        const QFont sf = font(10, QFont::DemiBold);
        const double h = textHeight(sf, kWidth, m_inv.subject);
        text(sf, kText, kLeft, m_y, kWidth, h + 1, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_inv.subject);
        m_y += h + 1;
    }
    m_y += 3;
    if (!m_inv.introText.trimmed().isEmpty()) {
        const QFont itf = font(9.5);
        const double h = textHeight(itf, kWidth, m_inv.introText.trimmed());
        text(itf, kText, kLeft, m_y, kWidth, h + 1, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_inv.introText.trimmed());
        m_y += h + 4;
    }
}

void InvoiceRenderer::drawFollowPageHeader()
{
    const bool logoRight = m_s.logoPosition == 0;
    const bool hasLogo = !m_logo.isNull() || !m_svgLogo.isEmpty();
    const QRectF area(logoRight ? kRight - 60 : kLeft, 10, 60, 11);
    if (hasLogo) drawLogo(area, logoRight);
    else
        headerText(font(11, QFont::Bold), m_s.accentColor, QRectF(area.x(), 9, area.width(), 15),
                   (logoRight ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, m_s.displayName());
    QString t = title(m_inv);
    if (m_inv.status != InvoiceStatus::Draft) t += QLatin1Char(' ') + m_inv.number;
    t += QStringLiteral("  ·  ") + fmt::date(m_inv.date, m_lang);
    const double tx = logoRight ? kLeft : kRight - 100;
    text(font(8.5, QFont::DemiBold), kMuted, tx, 12, 100, 8,
         (logoRight ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, t);
    line(kLeft, 25, kRight, 25, m_s.style == 0 ? tint(0.6) : kLine, 0.25);
    m_y = 31;
}

void InvoiceRenderer::drawFooter()
{
    const double top = 268.5;
    line(kLeft, top, kRight, top, m_s.style == 0 ? m_s.accentColor : kLine, m_s.style == 0 ? 0.45 : 0.25);
    if (!m_dry && m_pages > 1) {
        text(font(7.5), kMuted, kLeft, top - 4.6, kWidth, 4, Qt::AlignRight | Qt::AlignVCenter,
             L("Seite %1 von %2", "Page %1 of %2").arg(m_page).arg(m_pages));
    }

    QStringList c1{m_s.displayName(), m_s.street, m_s.addressExtra, m_s.zipCity()};
    if (m_s.country != QLatin1String("DE")) c1 << countries::name(m_s.country, m_lang);
    QStringList c2;
    if (!m_s.phone.isEmpty()) c2 << L("Tel. ", "Phone ") + m_s.phone;
    if (!m_s.email.isEmpty()) c2 << m_s.email;
    if (!m_s.website.isEmpty()) c2 << m_s.website;
    QStringList c3;
    if (!m_s.bankName.isEmpty()) c3 << m_s.bankName;
    if (!m_s.iban.isEmpty()) c3 << QStringLiteral("IBAN ") + fmt::formatIban(m_s.iban);
    if (!m_s.bic.isEmpty()) c3 << QStringLiteral("BIC ") + m_s.bic.toUpper();
    if (!m_s.bankHolder.isEmpty() && m_s.bankHolder != m_s.displayName())
        c3 << L("Kontoinhaber: ", "Account holder: ") + m_s.bankHolder;
    QStringList c4;
    if (!m_s.taxNumber.isEmpty()) c4 << L("Steuernr. ", "Tax no. ") + m_s.taxNumber;
    if (!m_s.vatId.isEmpty()) c4 << L("USt-IdNr. ", "VAT ID ") + m_s.vatId;
    if (!m_s.registerCourt.isEmpty() || !m_s.registerNumber.isEmpty())
        c4 << (m_s.registerCourt + QLatin1Char(' ') + m_s.registerNumber).trimmed();
    if (!m_s.managingDirectors.isEmpty()) {
        const bool ag = m_s.legalForm == QLatin1String("AG");
        c4 << (ag ? L("Vorstand: ", "Board: ") : L("Geschäftsführung: ", "Managing directors: ")) + m_s.managingDirectors;
    } else if (!m_s.ownerName.isEmpty() && (m_s.legalForm == QLatin1String("Einzelunternehmen") ||
                                            m_s.legalForm == QLatin1String("e.K.") ||
                                            m_s.legalForm == QLatin1String("Freiberufler"))) {
        c4 << L("Inhaber/in: ", "Owner: ") + m_s.ownerName;
    }
    QList<QStringList> cols{c1, c2, c3, c4};
    for (QStringList &c : cols) c.removeAll(QString());
    cols.removeIf([](const QStringList &c) { return c.isEmpty(); });
    if (cols.isEmpty()) return;
    const double colW = kWidth / cols.size();
    const QFont ff = font(6.8);
    const QFont fb = font(6.8, QFont::DemiBold);
    for (int i = 0; i < cols.size(); ++i) {
        const double x = kLeft + i * colW;
        double y = top + 2.2;
        for (int j = 0; j < cols[i].size(); ++j) {
            const QFont &f = (i == 0 && j == 0) ? fb : ff;
            const double h = textHeight(f, colW - 2, cols[i][j]);
            text(f, i == 0 && j == 0 ? kText : kMuted, x, y, colW - 2, h + 0.5,
                 Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, cols[i][j]);
            y += h + 0.15;
        }
    }
}

void InvoiceRenderer::drawWatermark()
{
    if (m_dry) return;
    m_p->save();
    m_p->translate(mm(105), mm(150));
    m_p->rotate(-35);
    QFont f = font(96, QFont::Black);
    QPainterPath path;
    const QString t = L("ENTWURF", "DRAFT");
    QFontMetricsF fm(f, m_p->device());
    path.addText(-fm.horizontalAdvance(t) / 2.0, fm.ascent() / 3.0, f, t);
    m_p->setBrush(Qt::NoBrush);
    m_p->setPen(QPen(QColor(0xD6, 0xDA, 0xE0), mm(0.5)));
    m_p->drawPath(path);
    m_p->restore();
}

// ------------------------------------------------------------------ table

QList<InvoiceRenderer::Column> InvoiceRenderer::columns() const
{
    bool showVat = false;
    if (m_inv.chargesVat() && !m_inv.items.isEmpty()) {
        const double r0 = m_inv.items.first().vatRate;
        for (const InvoiceItem &it : m_inv.items)
            if (!qFuzzyCompare(it.vatRate + 1.0, r0 + 1.0)) showVat = true;
    }
    QList<Column> cols;
    cols << Column{L("Pos.", "Item"), 10, Qt::AlignLeft};
    cols << Column{L("Beschreibung", "Description"), 0, Qt::AlignLeft};
    cols << Column{L("Menge", "Qty"), 15, Qt::AlignRight};
    cols << Column{L("Einheit", "Unit"), 15, Qt::AlignLeft};
    cols << Column{L("Einzelpreis", "Unit price"), 25, Qt::AlignRight};
    if (showVat) cols << Column{L("USt.", "VAT"), 13, Qt::AlignRight};
    cols << Column{L("Gesamt", "Amount"), 27, Qt::AlignRight};
    double fixed = 0;
    for (const Column &c : cols) fixed += c.width;
    cols[1].width = kWidth - fixed;
    return cols;
}

void InvoiceRenderer::drawTableHeader()
{
    const auto &cols = m_columns;
    const double h = kHeaderRowH;
    QColor tc = kText;
    QFont f = font(8, QFont::Bold);
    if (m_s.style == 0) {
        fill(kLeft, m_y, kWidth, h, m_s.accentColor);
        tc = Qt::white;
    } else if (m_s.style == 1) {
        line(kLeft, m_y, kRight, m_y, m_s.accentColor, 0.5);
        line(kLeft, m_y + h, kRight, m_y + h, m_s.accentColor, 0.25);
        tc = m_s.accentColor;
    } else {
        line(kLeft, m_y + h, kRight, m_y + h, kText, 0.3);
        tc = kMuted;
        f = font(7.6, QFont::Bold);
    }
    double x = kLeft;
    for (const Column &c : cols) {
        text(f, tc, x + kPad, m_y, c.width - 2 * kPad, h, c.align.toInt() | Qt::AlignVCenter, c.title);
        x += c.width;
    }
    m_y += h;
}

void InvoiceRenderer::drawCarryRow(const QString &label, qint64 cents)
{
    const double h = kCarryRowH;
    fill(kLeft, m_y, kWidth, h, m_s.style == 0 ? tint(0.88) : kFaint);
    const QFont f = font(8.5, QFont::DemiBold);
    text(f, kText, kLeft + kPad, m_y, kWidth - 40, h, Qt::AlignLeft | Qt::AlignVCenter, label);
    text(f, kText, kRight - 40, m_y, 40 - kPad, h, Qt::AlignRight | Qt::AlignVCenter,
         fmt::money(cents, m_inv.currency, m_lang));
    m_y += h;
}

double InvoiceRenderer::itemRowHeight(int index) const
{
    const auto &cols = m_columns;
    const double w = cols[1].width - 2 * kPad;
    const QString desc = m_inv.items.at(index).description.trimmed();
    const QString head = desc.section(QLatin1Char('\n'), 0, 0);
    const QString rest = desc.section(QLatin1Char('\n'), 1).trimmed();
    double h = textHeight(font(9, QFont::DemiBold), w, head.isEmpty() ? QStringLiteral(" ") : head);
    if (!rest.isEmpty()) h += 0.6 + textHeight(font(8), w, rest);
    return h + 2 * kPad + 0.4;
}

void InvoiceRenderer::drawItemRow(int index, double rowH, bool zebra)
{
    const InvoiceItem &it = m_inv.items.at(index);
    const auto &cols = m_columns;
    if (m_s.style == 0 && zebra) fill(kLeft, m_y, kWidth, rowH, tint(0.94));
    if (m_s.style != 0) line(kLeft, m_y + rowH, kRight, m_y + rowH, kLine, 0.18);

    const QString desc = it.description.trimmed();
    const QString head = desc.section(QLatin1Char('\n'), 0, 0);
    const QString rest = desc.section(QLatin1Char('\n'), 1).trimmed();
    const QFont nf = font(8.6);
    const double top = m_y + kPad;
    const double lineH = textHeight(font(9, QFont::DemiBold), 100, QStringLiteral("Xg"));

    double x = kLeft;
    for (int c = 0; c < cols.size(); ++c) {
        const Column &col = cols[c];
        const double cw = col.width - 2 * kPad;
        const int al = col.align.toInt() | Qt::AlignVCenter;
        if (c == 0) {
            text(nf, kMuted, x + kPad, top, cw, lineH, al, QString::number(index + 1));
        } else if (c == 1) {
            const QFont hf = font(9, QFont::DemiBold);
            const double hh = textHeight(hf, cw, head);
            text(hf, kText, x + kPad, top, cw, hh + 0.5, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, head);
            if (!rest.isEmpty()) {
                const QFont df = font(8);
                text(df, kMuted, x + kPad, top + hh + 0.6, cw, textHeight(df, cw, rest) + 0.5,
                     Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, rest);
            }
        } else if (col.title == L("Menge", "Qty")) {
            text(nf, kText, x + kPad, top, cw, lineH, al, fmt::quantity(it.quantity, m_lang));
        } else if (col.title == L("Einheit", "Unit")) {
            text(nf, kText, x + kPad, top, cw, lineH, al, unitLabel(it.unit));
        } else if (col.title == L("Einzelpreis", "Unit price")) {
            text(nf, kText, x + kPad, top, cw, lineH, al, fmt::money(it.unitPriceCents, m_inv.currency, m_lang));
        } else if (col.title == L("USt.", "VAT")) {
            text(nf, kText, x + kPad, top, cw, lineH, al, fmt::percent(it.vatRate, m_lang));
        } else {
            text(font(8.6, QFont::DemiBold), kText, x + kPad, top, cw, lineH, al,
                 fmt::money(it.netCents(), m_inv.currency, m_lang));
        }
        x += col.width;
    }
}

// ------------------------------------------------------------------ totals & texts

double InvoiceRenderer::totalsHeight() const
{
    double h = 0;
    if (m_inv.tax != TaxTreatment::SmallBusiness) h += 5.2;                       // Summe netto
    if (m_inv.chargesVat()) h += 5.2 * m_totals.groups.size();                   // USt-Zeilen
    h += 2 + 9.5;                                                                 // Gesamt
    if (m_inv.currency != QLatin1String("EUR") && m_totals.taxCents != 0) h += 5;
    if (showGiroCode()) h = qMax(h, 26.0);
    return h + 3;
}

void InvoiceRenderer::drawTotals()
{
    const double x = 100, w = kRight - x, rowH = 5.2;
    const double startY = m_y;
    const QFont lf = font(9);
    const QFont vf = font(9, QFont::DemiBold);
    const QString cur = m_inv.currency;
    auto row = [&](const QString &label, qint64 cents) {
        text(lf, kText, x + kPad, m_y, w - 35, rowH, Qt::AlignLeft | Qt::AlignVCenter, label);
        text(vf, kText, kRight - 35, m_y, 35 - kPad, rowH, Qt::AlignRight | Qt::AlignVCenter, fmt::money(cents, cur, m_lang));
        m_y += rowH;
    };
    if (m_inv.tax != TaxTreatment::SmallBusiness)
        row(L("Summe netto", "Subtotal (net)"), m_totals.netCents);
    if (m_inv.chargesVat()) {
        // OSS: Steuersatz des Bestimmungslandes kenntlich machen
        const QString rateSuffix = m_inv.tax == TaxTreatment::Oss
                                       ? QStringLiteral(" (") + countries::name(taxrules::destination(m_inv).country, m_lang) + QLatin1Char(')')
                                       : QString();
        for (const TaxGroup &g : m_totals.groups)
            row(L("zzgl. %1 USt.%3 auf %2", "plus %1 VAT%3 on %2")
                    .arg(fmt::percent(g.rate, m_lang), fmt::money(g.baseCents, cur, m_lang), rateSuffix),
                g.taxCents);
    }
    m_y += 2;
    const double th = 9.5;
    QString label = m_inv.chargesVat() ? L("Gesamtbetrag (brutto)", "Total amount (gross)")
                                                        : L("Gesamtbetrag", "Total amount");
    const QFont tf = font(10.5, QFont::Bold);
    QColor tc = kText;
    if (m_s.style == 0) {
        fill(x, m_y, w, th, m_s.accentColor);
        tc = Qt::white;
    } else if (m_s.style == 1) {
        line(x, m_y, kRight, m_y, m_s.accentColor, 0.35);
        line(x, m_y + th, kRight, m_y + th, m_s.accentColor, 0.25);
        line(x, m_y + th + 0.8, kRight, m_y + th + 0.8, m_s.accentColor, 0.25);
        tc = m_s.accentColor;
    } else {
        line(x, m_y, kRight, m_y, kText, 0.3);
    }
    text(tf, tc, x + kPad + 0.6, m_y, w - 40, th, Qt::AlignLeft | Qt::AlignVCenter, label);
    text(tf, tc, kRight - 45, m_y, 45 - kPad - 0.6, th, Qt::AlignRight | Qt::AlignVCenter,
         fmt::money(m_totals.grossCents, cur, m_lang));
    m_y += th;
    if (m_inv.currency != QLatin1String("EUR") && m_totals.taxCents != 0 && m_inv.eurRate > 0) {
        // Art. 230 MwStSystRL: Steuerbetrag in Landeswährung
        const qint64 eur = fmt::roundHalfUp(static_cast<double>(m_totals.taxCents) / m_inv.eurRate);
        QString rate = fmt::plainNumber(m_inv.eurRate, 5);
        if (m_lang != QLatin1String("en")) rate.replace(QLatin1Char('.'), QLatin1Char(','));
        const QString t = L("Umsatzsteuer in EUR (Kurs 1 EUR = %1 %2): %3", "VAT in EUR (rate 1 EUR = %1 %2): %3")
                              .arg(rate, cur, fmt::money(eur, QStringLiteral("EUR"), m_lang));
        text(font(7.8), kMuted, x, m_y + 1, w, 4, Qt::AlignRight | Qt::AlignVCenter, t);
        m_y += 5;
    }
    if (showGiroCode()) {
        // GiroCode (EPC-QR) links neben dem Rechnungsbetrag
        const QString ref = (m_inv.status == InvoiceStatus::Draft ? title(m_inv) : m_inv.number) + QLatin1Char(' ') +
                            m_inv.customer.number;
        const QString data = girocode::payload(m_s.bankHolder.isEmpty() ? m_s.displayName() : m_s.bankHolder, m_s.iban,
                                               m_s.bic, m_totals.grossCents, ref.trimmed());
        const double qrTop = startY + qMax(0.0, (m_y - startY - 25.0));
        if (!m_dry) girocode::draw(*m_p, R(kLeft - 1.4, qrTop, 25, 25), data);
        const double cx = kLeft + 26;
        const QFont hf = font(8.5, QFont::Bold);
        const QFont cf = font(7.6);
        const QString head = L("Bequem bezahlen per GiroCode", "Pay easily with GiroCode");
        const QString body = L("QR-Code mit der Banking-App scannen – Empfänger, IBAN, Betrag und Verwendungszweck werden "
                               "automatisch übernommen.",
                               "Scan the QR code with your banking app – payee, IBAN, amount and reference are filled in "
                               "automatically.");
        const double cw = x - cx - 6;
        const double hh = textHeight(hf, cw, head);
        const double bh = textHeight(cf, cw, body);
        const double cy = qrTop + (25.0 - hh - 1 - bh) / 2.0;
        text(hf, m_s.style == 2 ? kText : m_s.accentColor, cx, cy, cw, hh + 0.5, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, head);
        text(cf, kMuted, cx, cy + hh + 1, cw, bh + 0.5, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, body);
        m_y = qMax(m_y, qrTop + 25.0);
    }
    m_y += 3;
}

double InvoiceRenderer::notesHeight() const
{
    const QString t = notesText();
    if (t.isEmpty()) return 0;
    return textHeight(font(8.5), kWidth - 9, t) + 6 + 4;
}

QString InvoiceRenderer::notesText() const
{
    QStringList notes;
    const QString tn = taxNote(m_inv, m_lang);
    if (!tn.isEmpty()) notes << tn;
    if (m_inv.kind == InvoiceKind::Cancellation)
        notes << L("Diese Stornorechnung hebt die Rechnung Nr. %1 vom %2 vollständig auf.",
                   "This cancellation invoice fully reverses invoice no. %1 dated %2.")
                     .arg(m_inv.refNumber, fmt::date(m_inv.refDate, m_lang));
    if (m_inv.realEstateNotice)
        notes << L("Sie sind gesetzlich verpflichtet, diese Rechnung, einen Zahlungsbeleg oder eine andere beweiskräftige "
                   "Unterlage zwei Jahre lang aufzubewahren (§ 14 Abs. 4 Nr. 9, § 14b Abs. 1 Satz 5 UStG).",
                   "You are legally obliged to keep this invoice, a receipt or other conclusive document for two years "
                   "(§ 14 (4) No. 9, § 14b (1) UStG).");
    return notes.join(QLatin1Char('\n'));
}

void InvoiceRenderer::drawNotes()
{
    const QString t = notesText();
    const QFont f = font(8.5);
    const double h = textHeight(f, kWidth - 9, t) + 6;
    fill(kLeft, m_y, kWidth, h, m_s.style == 2 ? kFaint : tint(0.93));
    fill(kLeft, m_y, 1.1, h, m_s.style == 2 ? kMuted : m_s.accentColor);
    text(f, kText, kLeft + 5, m_y + 3, kWidth - 9, h - 6, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, t);
    m_y += h + 4;
}

QString InvoiceRenderer::paymentText() const
{
    const qint64 gross = m_totals.grossCents;
    const QString amount = fmt::money(std::llabs(gross), m_inv.currency, m_lang);
    const QString number = m_inv.status == InvoiceStatus::Draft ? L("(Rechnungsnummer)", "(invoice number)") : m_inv.number;
    QString t;
    if (gross < 0) {
        t = L("Der Betrag von %1 wird Ihnen erstattet bzw. mit offenen Forderungen verrechnet.",
              "The amount of %1 will be refunded to you or offset against open receivables.").arg(amount);
    } else if (gross == 0) {
        t = L("Es ist keine Zahlung erforderlich.", "No payment is required.");
    } else {
        if (m_inv.payableFrom.isValid())
            t = L("Bitte überweisen Sie den Gesamtbetrag von %1 ab dem %2 ohne Abzug unter Angabe der Rechnungsnummer %3.",
                  "Please transfer the total amount of %1 on or after %2 without deduction, quoting invoice number %3.")
                    .arg(amount, fmt::date(m_inv.payableFrom, m_lang), number);
        else if (m_inv.paymentDays <= 0)
            t = L("Bitte überweisen Sie den Gesamtbetrag von %1 sofort ohne Abzug unter Angabe der Rechnungsnummer %2.",
                  "Please transfer the total amount of %1 immediately without deduction, quoting invoice number %2.")
                    .arg(amount, number);
        else
            t = L("Bitte überweisen Sie den Gesamtbetrag von %1 bis zum %2 ohne Abzug unter Angabe der Rechnungsnummer %3.",
                  "Please transfer the total amount of %1 by %2 without deduction, quoting invoice number %3.")
                    .arg(amount, fmt::date(m_inv.dueDate(), m_lang), number);
        if (m_inv.skontoPercent > 0 && m_inv.skontoDays > 0) {
            const qint64 discount = fmt::roundHalfUp(static_cast<double>(gross) * m_inv.skontoPercent / 100.0);
            t += QLatin1Char(' ') +
                 L("Bei Zahlung bis zum %1 gewähren wir %2 Skonto (%3); der Zahlbetrag beträgt dann %4.",
                   "If paid by %1, a %2 early payment discount (%3) applies; the amount payable is then %4.")
                     .arg(fmt::date(m_inv.date.addDays(m_inv.skontoDays), m_lang), fmt::percent(m_inv.skontoPercent, m_lang),
                          fmt::money(discount, m_inv.currency, m_lang), fmt::money(gross - discount, m_inv.currency, m_lang));
        }
    }
    if (gross > 0 && !m_s.iban.isEmpty()) {
        QStringList bank;
        bank << QStringLiteral("IBAN ") + fmt::formatIban(m_s.iban);
        if (!m_s.bic.isEmpty()) bank << QStringLiteral("BIC ") + m_s.bic.toUpper();
        if (!m_s.bankName.isEmpty()) bank << m_s.bankName;
        t += QStringLiteral("\n") + bank.join(QStringLiteral("  ·  "));
    }
    return t;
}

bool InvoiceRenderer::showGiroCode() const
{
    return m_s.showGiroCode && m_inv.currency == QLatin1String("EUR") && m_totals.grossCents > 0 &&
           fmt::isValidIban(m_s.iban);
}

double InvoiceRenderer::paymentHeight() const
{
    return 6 + textHeight(font(9), kWidth, paymentText()) + 4;
}

void InvoiceRenderer::drawPayment()
{
    text(font(9.5, QFont::Bold), m_s.style == 2 ? kText : m_s.accentColor, kLeft, m_y, kWidth, 5,
         Qt::AlignLeft | Qt::AlignVCenter, L("Zahlungsinformationen", "Payment information"));
    m_y += 6;
    const QString t = paymentText();
    const QFont f = font(9);
    const double h = textHeight(f, kWidth, t);
    text(f, kText, kLeft, m_y, kWidth, h + 1, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, t);
    m_y += h + 4;
}

double InvoiceRenderer::closingHeight() const
{
    QString t = m_inv.closingText.trimmed();
    if (!m_s.ownerName.isEmpty()) t += QStringLiteral("\n") + m_s.ownerName;
    return textHeight(font(9.5), kWidth, t) + 2;
}

void InvoiceRenderer::drawClosing()
{
    const QString t = m_inv.closingText.trimmed();
    const QFont f = font(9.5);
    const double h = textHeight(f, kWidth, t);
    text(f, kText, kLeft, m_y, kWidth, h + 1, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, t);
    m_y += h;
    if (!m_s.ownerName.isEmpty()) {
        const QFont nf = font(9.5, QFont::DemiBold);
        const double nh = textHeight(nf, kWidth, m_s.ownerName);
        text(nf, kText, kLeft, m_y + 0.5, kWidth, nh + 1, Qt::AlignLeft | Qt::AlignTop, m_s.ownerName);
        m_y += nh + 0.5;
    }
    m_y += 2;
}
