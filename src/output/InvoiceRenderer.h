#pragma once

#include "core/Models.h"

#include <QFont>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QRectF>
#include <functional>

// Zeichnet eine Rechnung im Layout nach DIN 5008 (Form B) auf ein beliebiges seitenbasiertes
// Ausgabegerät (PDF, Drucker, Bild). Alle Maße intern in Millimetern.
class InvoiceRenderer
{
public:
    explicit InvoiceRenderer(const Invoice &invoice);

    // Erwartet einen aktiven Painter auf Seite 1. newPage() muss eine neue Seite beginnen.
    int paint(QPainter &p, const std::function<void()> &newPage,
              const std::function<bool()> &cancelled = {});
    QList<QImage> renderImages(double dpi, const std::function<bool()> &cancelled = {});

    // Pflichthinweise zur steuerlichen Behandlung (§ 14a UStG, § 19 UStG ...)
    static QString taxNote(const Invoice &inv, const QString &lang);
    static QString title(const Invoice &inv);

private:
    QString L(const char *de, const char *en) const;
    QString unitLabel(const QString &unit) const;
    double mm(double v) const { return v * m_px; }
    QRectF R(double x, double y, double w, double h) const { return QRectF(mm(x), mm(y), mm(w), mm(h)); }
    QFont font(double pt, int weight = QFont::Normal, bool italic = false) const;
    double textHeight(const QFont &f, double widthMm, const QString &text, int flags = Qt::TextWordWrap) const;
    double textWidth(const QFont &f, const QString &text) const;
    void text(const QFont &f, const QColor &c, double x, double y, double w, double h, int flags, const QString &t);
    void fill(double x, double y, double w, double h, const QColor &c);
    void line(double x1, double y1, double x2, double y2, const QColor &c, double widthMm);
    QColor tint(double factor) const; // Akzentfarbe aufgehellt (ohne Transparenz -> PDF/A-tauglich)

    void beginPage(bool first);
    void finishPage();
    void drawFirstPageHeader();
    void drawFollowPageHeader();
    double headerText(QFont f, const QColor &color, const QRectF &area, Qt::Alignment alignment, const QString &value);
    void drawLogo(const QRectF &areaMm, bool alignRight);
    void drawFooter();
    void drawWatermark();
    void drawTableHeader();
    void drawCarryRow(const QString &label, qint64 cents);
    double itemRowHeight(int index) const;
    void drawItemRow(int index, double rowHeight, bool zebra);
    double totalsHeight() const;
    void drawTotals();
    QString paymentText() const;
    double notesHeight() const;
    QString notesText() const;
    void drawNotes();
    bool showGiroCode() const;
    double paymentHeight() const;
    void drawPayment();
    double closingHeight() const;
    void drawClosing();
    void ensureSpace(double heightMm);

    struct Column { QString title; double width; Qt::Alignment align; };
    QList<Column> columns() const;

    Invoice m_inv;
    CompanySettings m_s;
    Totals m_totals;
    QString m_lang;
    const QList<Column> m_columns;
    QImage m_logo;
    QByteArray m_svgLogo;

    QPainter *m_p = nullptr;
    std::function<void()> m_newPage;
    double m_px = 1.0;      // Pixel pro mm
    bool m_dry = false;
    int m_page = 0;
    int m_pages = 1;
    double m_y = 0;         // aktuelle Position in mm
    qint64 m_running = 0;   // laufende Nettosumme für Übertrag

    static constexpr double kLeft = 25.0;
    static constexpr double kRight = 190.0;
    static constexpr double kWidth = kRight - kLeft;
    static constexpr double kContentBottom = 264.0;
};
