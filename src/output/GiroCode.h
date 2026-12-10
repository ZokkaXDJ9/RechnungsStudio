#pragma once

#include <QPainter>
#include <QRectF>
#include <QString>

// EPC069-12 "GiroCode" / SEPA-QR-Code für Überweisungen
namespace girocode {
QString payload(const QString &name, const QString &iban, const QString &bic, qint64 cents, const QString &remittance);
// Zeichnet den QR-Code (inkl. 4 Module Ruhezone) vektoriell in rect.
bool draw(QPainter &p, const QRectF &rect, const QString &payload, const QColor &color = Qt::black);
}
