#pragma once

#include <QColor>
#include <QString>

namespace guance::qt::detail {

inline QString replayColor(const QColor& color) {
    if (!color.isValid()) return QStringLiteral("transparent");
    const QString rgb = color.name(QColor::HexRgb);
    // CSS uses #RRGGBBAA; QColor::HexArgb uses #AARRGGBB.
    return color.alpha() == 255
        ? rgb
        : rgb + QStringLiteral("%1").arg(color.alpha(), 2, 16, QLatin1Char('0'));
}

} // namespace guance::qt::detail
