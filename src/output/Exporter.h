#pragma once

#include "core/Models.h"

#include <QByteArray>
#include <QString>

class QWidget;

namespace exporter {
// Erzeugt ein PDF/A-Dokument. Mit embedXml wird eine ZUGFeRD/Factur-X-Hybridrechnung (PDF/A-3b)
// mit eingebetteter EN-16931-XML erzeugt.
bool writePdf(const Invoice &inv, const QString &path, bool embedXml, QString *error);
QByteArray pdfBytes(const Invoice &inv, bool embedXml, QString *error);
QByteArray xrechnungXml(const Invoice &inv);

// Legt PDF (+ XML) unveränderbar im Archiv ab, berechnet SHA-256 und speichert die Verweise.
bool archive(Invoice &inv, QString *error);

void print(const Invoice &inv, QWidget *parent);
void preview(const Invoice &inv, QWidget *parent);

QString sha256OfFile(const QString &path);
}
