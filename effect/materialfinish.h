// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "componentmaterials.h"
#include <QVector4D>

namespace GlassMaterials {

inline constexpr float maxHighlightStrength = 3;

struct Finish {
    QVector4D top;
    QVector4D center;
    QVector4D bottom;
    float midpoint;
    float fill;
};

inline Finish finish(const QJsonObject &values, bool dark)
{
    const bool enabled = values.value(QStringLiteral("DarkGradientOverlay")).toBool();
    const float strength = !enabled ? 0 : dark ? number(values, "DarkGradientStrength", 1, 0, 1) : 1;
    const auto stop = [&](const QString &position, const char *opacity) {
        const auto key = QStringLiteral("Gradient") + position +
            (dark ? QStringLiteral("DarkColor") : QStringLiteral("Color"));
        const QColor color(values.value(key).toString());
        const auto rgb = color.isValid() ? color : QColor(Qt::black);
        return QVector4D(rgb.redF(), rgb.greenF(), rgb.blueF(), strength * number(values, opacity, 0, 0, 1));
    };
    return {stop(QStringLiteral("Top"), "GradientTopOpacity"),
        stop(QStringLiteral("Center"), "GradientCenterOpacity"),
        stop(QStringLiteral("Bottom"), "GradientBottomOpacity"),
        float(number(values, "GradientCenterPosition", .55, 0, 1)),
        float(1 - number(values, dark ? "SurfaceTransparencyDark" : "SurfaceTransparencyLight",
                         dark ? 93 : 82, 0, 100) / 100)};
}

}
