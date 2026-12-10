#pragma once

#include "core/Models.h"

#include <QByteArray>

// Strukturierte E-Rechnung im UN/CEFACT Cross Industry Invoice (CII) Format nach EN 16931.
// XRechnung 3.0 (KoSIT) bzw. ZUGFeRD 2.x / Factur-X Profil "EN 16931".
namespace einvoice {
enum class Profile { XRechnung, ZugferdEN16931 };
QByteArray generateCii(const Invoice &inv, Profile profile);
}
