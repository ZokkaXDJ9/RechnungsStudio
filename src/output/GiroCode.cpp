#include "GiroCode.h"
#include "core/Format.h"

#include <qrcodegen.hpp>

#include <QPainterPath>

namespace girocode {

QString payload(const QString &name, const QString &iban, const QString &bic, qint64 cents, const QString &remittance)
{
    QStringList lines;
    lines << QStringLiteral("BCD")                       // Service Tag
          << QStringLiteral("002")                       // Version
          << QStringLiteral("1")                         // UTF-8
          << QStringLiteral("SCT")                       // SEPA Credit Transfer
          << bic.trimmed().toUpper().remove(QLatin1Char(' '))
          << name.left(70)
          << fmt::normalizeIban(iban)
          << QStringLiteral("EUR") + fmt::plainAmount(cents)
          << QString()                                   // Purpose
          << QString()                                   // strukturierte Referenz
          << remittance.left(140);                       // Verwendungszweck
    return lines.join(QLatin1Char('\n'));
}

bool draw(QPainter &p, const QRectF &rect, const QString &data, const QColor &color)
{
    try {
        const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(data.toUtf8().constData(), qrcodegen::QrCode::Ecc::MEDIUM);
        const int size = qr.getSize();
        const int border = 2;
        const double side = qMin(rect.width(), rect.height());
        const double module = side / (size + 2 * border);
        const QPointF origin(rect.left() + (rect.width() - side) / 2.0 + border * module,
                             rect.top() + (rect.height() - side) / 2.0 + border * module);
        QPainterPath path;
        path.setFillRule(Qt::WindingFill);
        for (int y = 0; y < size; ++y) {
            int runStart = -1;
            for (int x = 0; x <= size; ++x) {
                const bool dark = x < size && qr.getModule(x, y);
                if (dark && runStart < 0) runStart = x;
                if (!dark && runStart >= 0) {
                    // leichte Überlappung verhindert Haarlinien zwischen Modulen
                    path.addRect(QRectF(origin.x() + runStart * module, origin.y() + y * module,
                                        (x - runStart) * module + module * 0.02, module * 1.02));
                    runStart = -1;
                }
            }
        }
        p.save();
        p.setPen(Qt::NoPen);
        p.fillRect(QRectF(rect.left() + (rect.width() - side) / 2.0, rect.top() + (rect.height() - side) / 2.0, side, side),
                   Qt::white);
        p.setBrush(color);
        p.drawPath(path);
        p.restore();
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace girocode
